#include "guest_memory.hpp"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>
#include <limits>
#include <new>

namespace switchruntime {
GuestMemory::GuestMemory(MemoryLedger& ledger) : ledger_(ledger) {}

GuestMemory::~GuestMemory() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& entry : regions_) ledger_.release_guest(entry.second.size);
}

bool GuestMemory::map(std::uint64_t address, std::size_t size, GuestPermission permissions) {
    constexpr std::uint64_t page = 4096;
    if (size == 0 || (address & (page - 1)) != 0 || (size & (page - 1)) != 0 ||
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
    try {
        Region region{size, permissions, std::vector<std::uint8_t>(size, 0)};
        regions_.emplace(address, std::move(region));
    } catch (const std::bad_alloc&) {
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
    it->second.permissions = permissions;
    return true;
}

bool GuestMemory::unmap(std::uint64_t address) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(address);
    if (it == regions_.end()) return false;
    const auto size = it->second.size;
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
    if (!has_permission(it->second.permissions, GuestPermission::Read) ||
        offset > it->second.size || size > it->second.size - static_cast<std::size_t>(offset)) return false;
    if (size != 0) std::memcpy(output, it->second.bytes.data() + offset, size);
    return true;
}

bool GuestMemory::write(std::uint64_t address, const void* input, std::size_t size) {
    if (input == nullptr && size != 0) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) return false;
    --it;
    const auto offset = address - it->first;
    if (!has_permission(it->second.permissions, GuestPermission::Write) ||
        offset > it->second.size || size > it->second.size - static_cast<std::size_t>(offset)) return false;
    if (size != 0) std::memcpy(it->second.bytes.data() + offset, input, size);
    return true;
}

bool GuestMemory::fetch_u32(std::uint64_t address, std::uint32_t& instruction) const {
    if ((address & 3U) != 0) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) return false;
    --it;
    const auto offset = address - it->first;
    if (!has_permission(it->second.permissions, GuestPermission::Execute) ||
        offset > it->second.size || sizeof(instruction) > it->second.size - static_cast<std::size_t>(offset)) return false;
    std::memcpy(&instruction, it->second.bytes.data() + offset, sizeof(instruction));
    return true;
}

std::size_t GuestMemory::region_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return regions_.size();
}
} // namespace switchruntime
