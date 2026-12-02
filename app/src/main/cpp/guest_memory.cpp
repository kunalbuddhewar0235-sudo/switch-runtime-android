#include "guest_memory.hpp"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>
#include <limits>
#include <new>
#include <sys/mman.h>
#include <unistd.h>
#include <cerrno>
#include <cstdint>

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

namespace switchruntime {
namespace {
constexpr std::size_t kGuestPageSize = 4096;

int native_protection(GuestPermission permissions) {
    int protection = PROT_NONE;
    // Keep execute-only guest pages readable to this host-side inspection API;
    // GuestMemory::read still enforces the guest's stricter logical permission.
    if (has_permission(permissions, GuestPermission::Read) ||
        has_permission(permissions, GuestPermission::Execute)) protection |= PROT_READ;
    if (has_permission(permissions, GuestPermission::Write)) protection |= PROT_WRITE;
    if (has_permission(permissions, GuestPermission::Execute)) protection |= PROT_EXEC;
    return protection;
}

bool range_has_permission(const std::vector<GuestPermission>& pages,
                          std::size_t offset, std::size_t size,
                          GuestPermission required) {
    if (size == 0) return true;
    const std::size_t first = offset / kGuestPageSize;
    const std::size_t last = (offset + size - 1) / kGuestPageSize;
    if (last >= pages.size()) return false;
    for (std::size_t page = first; page <= last; ++page) {
        if (!has_permission(pages[page], required)) return false;
    }
    return true;
}
} // namespace

GuestMemory::GuestMemory(MemoryLedger& ledger) : ledger_(ledger) {}

GuestMemory::~GuestMemory() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& entry : regions_) {
        ::munmap(entry.second.bytes, entry.second.size);
        ledger_.release_guest(entry.second.size);
    }
}

bool GuestMemory::map(std::uint64_t address, std::size_t size, GuestPermission permissions) {
    constexpr std::uint64_t page = kGuestPageSize;
    const long host_page_size = ::sysconf(_SC_PAGESIZE);
    if (host_page_size <= 0 || static_cast<std::uint64_t>(host_page_size) != page ||
        size == 0 || (address & (page - 1)) != 0 || (size & (page - 1)) != 0 ||
        permissions == GuestPermission::None ||
        address > std::numeric_limits<std::uint64_t>::max() - size) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto next = regions_.lower_bound(address);
    if (next != regions_.end() && address + size > next->first) return false;
    if (next != regions_.begin()) {
        const auto& previous = *std::prev(next);
        if (previous.first + previous.second.size > address) return false;
    }
    if (!ledger_.reserve_guest(size)) return false;

    if (address > std::numeric_limits<std::uintptr_t>::max()) {
        ledger_.release_guest(size);
        return false;
    }
    void* requested = reinterpret_cast<void*>(static_cast<std::uintptr_t>(address));
    // Reserve the exact guest VA without replacing any Android mapping.
    // MAP_FIXED_NOREPLACE is collision-safe; unlike MAP_FIXED it never
    // unmaps an existing process mapping.
    void* backing = ::mmap(requested, size, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                           -1, 0);
    if (backing == MAP_FAILED && errno == EINVAL) {
        // Older Android kernels may not recognize MAP_FIXED_NOREPLACE.
        // A plain hint is safe only when the kernel returns the exact address;
        // otherwise immediately unmap the unrelated hint result.
        backing = ::mmap(requested, size, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    if (backing == MAP_FAILED || backing != requested) {
        if (backing != MAP_FAILED) ::munmap(backing, size);
        ledger_.release_guest(size);
        return false;
    }
    // Anonymous private mappings are guaranteed zero-filled by the kernel.
    // Keep them lazy: eagerly memset()ing the whole guest range faults every
    // page in and duplicates the zeroing work already provided on first touch.
    // Horizon's firmware has a dedicated 64-byte DC ZVA zeroing path; we do
    // not execute that privileged/host-specific instruction in guest memory.
    if (::mprotect(backing, size, native_protection(permissions)) != 0) {
        ::munmap(backing, size);
        ledger_.release_guest(size);
        return false;
    }
    try {
        Region region{size, std::vector<GuestPermission>(size / page, permissions), backing};
        regions_.emplace(address, std::move(region));
    } catch (const std::bad_alloc&) {
        ::munmap(backing, size);
        ledger_.release_guest(size);
        return false;
    }
    return true;
}

bool GuestMemory::protect(std::uint64_t address, GuestPermission permissions) {
    if (permissions == GuestPermission::None) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(address);
    if (it == regions_.end()) return false;
    if (::mprotect(it->second.bytes, it->second.size, native_protection(permissions)) != 0)
        return false;
    std::fill(it->second.page_permissions.begin(), it->second.page_permissions.end(), permissions);
    return true;
}

bool GuestMemory::protect_page(std::uint64_t page_address, GuestPermission permissions) {
    constexpr std::uint64_t page = kGuestPageSize;
    if ((page_address & (page - 1)) != 0 || permissions == GuestPermission::None) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.upper_bound(page_address);
    if (it == regions_.begin()) return false;
    --it;
    const auto offset = page_address - it->first;
    if (offset >= it->second.size || (offset & (page - 1)) != 0) return false;
    auto* page_bytes = static_cast<std::uint8_t*>(it->second.bytes) + offset;
    if (::mprotect(page_bytes, page, native_protection(permissions)) != 0) return false;
    it->second.page_permissions[static_cast<std::size_t>(offset / page)] = permissions;
    return true;
}

bool GuestMemory::unmap(std::uint64_t address) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(address);
    if (it == regions_.end()) return false;
    const auto size = it->second.size;
    void* backing = it->second.bytes;
    if (::munmap(backing, size) != 0) return false;
    regions_.erase(it);
    ledger_.release_guest(size);
    return true;
}

bool GuestMemory::read(std::uint64_t address, void* output, std::size_t size) const {
    if (output == nullptr && size != 0) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) return false;
    --it;
    const auto offset = address - it->first;
    if (offset > it->second.size || size > it->second.size - static_cast<std::size_t>(offset) ||
        !range_has_permission(it->second.page_permissions, static_cast<std::size_t>(offset),
                              size, GuestPermission::Read)) return false;
    if (size != 0) std::memcpy(output, static_cast<const std::uint8_t*>(it->second.bytes) + offset, size);
    return true;
}

bool GuestMemory::write(std::uint64_t address, const void* input, std::size_t size) {
    if (input == nullptr && size != 0) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) return false;
    --it;
    const auto offset = address - it->first;
    if (offset > it->second.size || size > it->second.size - static_cast<std::size_t>(offset) ||
        !range_has_permission(it->second.page_permissions, static_cast<std::size_t>(offset),
                              size, GuestPermission::Write)) return false;
    if (size != 0) std::memcpy(static_cast<std::uint8_t*>(it->second.bytes) + offset, input, size);
    return true;
}

bool GuestMemory::fetch_u32(std::uint64_t address, std::uint32_t& instruction) const {
    if ((address & 3U) != 0) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) return false;
    --it;
    const auto offset = address - it->first;
    if (offset > it->second.size ||
        sizeof(instruction) > it->second.size - static_cast<std::size_t>(offset) ||
        !range_has_permission(it->second.page_permissions, static_cast<std::size_t>(offset),
                              sizeof(instruction), GuestPermission::Execute)) return false;
    std::memcpy(&instruction, static_cast<const std::uint8_t*>(it->second.bytes) + offset,
                sizeof(instruction));
    return true;
}

bool GuestMemory::check_access(std::uint64_t address, std::size_t size,
                               GuestPermission required) const {
    if (required == GuestPermission::None) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) return false;
    --it;
    const auto offset = address - it->first;
    if (offset > it->second.size ||
        size > it->second.size - static_cast<std::size_t>(offset)) return false;
    return range_has_permission(it->second.page_permissions,
                                static_cast<std::size_t>(offset), size, required);
}

GuestMemory::HostAddressLease GuestMemory::host_address_lease(
    std::uint64_t address, std::size_t size, GuestPermission required) const {
    std::unique_lock<std::mutex> lock(mutex_);
    if (required == GuestPermission::None ||
        address > std::numeric_limits<std::uintptr_t>::max()) return {};
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) return {};
    --it;
    const auto offset = address - it->first;
    if (offset > it->second.size ||
        size > it->second.size - static_cast<std::size_t>(offset) ||
        !range_has_permission(it->second.page_permissions,
                              static_cast<std::size_t>(offset), size, required))
        return {};
    const void* pointer =
        static_cast<const std::uint8_t*>(it->second.bytes) + offset;
    return HostAddressLease(std::move(lock), pointer);
}

std::size_t GuestMemory::region_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return regions_.size();
}
} // namespace switchruntime
