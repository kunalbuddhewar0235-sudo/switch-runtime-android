#include "gpu_vm.hpp"

#include <algorithm>
#include <limits>
#include <new>

namespace switchruntime {
namespace {

bool range_end(std::uint64_t base, std::uint64_t size,
               std::uint64_t& end) noexcept {
    if (size == 0) return false;
    if (base > std::numeric_limits<std::uint64_t>::max() - size) return false;
    end = base + size;
    return true;
}

} // namespace

GpuVmAddressSpace::GpuVmAddressSpace()
    : snapshot_(std::make_shared<const Snapshot>()) {}

GpuVmResult GpuVmAddressSpace::map(std::uint64_t gpu_address,
                                   std::uint64_t guest_address,
                                   std::uint64_t size) {
    std::uint64_t gpu_end = 0;
    std::uint64_t guest_end = 0;
    if (size == 0) return {GpuVmStatus::InvalidRange};
    if (!range_end(gpu_address, size, gpu_end) ||
        !range_end(guest_address, size, guest_end))
        return {GpuVmStatus::AddressOverflow};
    (void)guest_end; // Validate backing-range overflow; end is not otherwise needed here.

    std::lock_guard<std::mutex> lock(writer_mutex_);
    const auto current = snapshot_.load(std::memory_order_acquire);

    std::shared_ptr<Snapshot> next;
    try {
        next = std::make_shared<Snapshot>(*current);
    } catch (const std::bad_alloc&) {
        return {GpuVmStatus::OutOfMemory};
    }
    const auto it = std::lower_bound(
        next->mappings.begin(), next->mappings.end(), gpu_address,
        [](const GpuVmMapping& mapping, std::uint64_t address) {
            return mapping.gpu_address < address;
        });

    if (it != next->mappings.end() && gpu_end > it->gpu_address)
        return {GpuVmStatus::Overlap};
    if (it != next->mappings.begin()) {
        const auto& previous = *std::prev(it);
        const auto previous_end = previous.gpu_address + previous.size;
        if (previous_end > gpu_address) return {GpuVmStatus::Overlap};
    }

    try {
        next->mappings.insert(it, GpuVmMapping{gpu_address, guest_address, size});
    } catch (const std::bad_alloc&) {
        return {GpuVmStatus::OutOfMemory};
    }

    if (current->generation == std::numeric_limits<std::uint64_t>::max())
        return {GpuVmStatus::AddressOverflow};
    next->generation = current->generation + 1;
    snapshot_.store(std::static_pointer_cast<const Snapshot>(next),
                    std::memory_order_release);
    return {GpuVmStatus::Success};
}

GpuVmResult GpuVmAddressSpace::unmap(std::uint64_t gpu_address) {
    std::lock_guard<std::mutex> lock(writer_mutex_);
    const auto current = snapshot_.load(std::memory_order_acquire);
    const auto it = std::lower_bound(
        current->mappings.begin(), current->mappings.end(), gpu_address,
        [](const GpuVmMapping& mapping, std::uint64_t address) {
            return mapping.gpu_address < address;
        });
    if (it == current->mappings.end() || it->gpu_address != gpu_address)
        return {GpuVmStatus::NotFound};
    if (current->generation == std::numeric_limits<std::uint64_t>::max())
        return {GpuVmStatus::AddressOverflow};

    std::shared_ptr<Snapshot> next;
    try {
        next = std::make_shared<Snapshot>(*current);
    } catch (const std::bad_alloc&) {
        return {GpuVmStatus::OutOfMemory};
    }
    const auto erase_it = std::lower_bound(
        next->mappings.begin(), next->mappings.end(), gpu_address,
        [](const GpuVmMapping& mapping, std::uint64_t address) {
            return mapping.gpu_address < address;
        });
    next->mappings.erase(erase_it);
    next->generation = current->generation + 1;
    snapshot_.store(std::static_pointer_cast<const Snapshot>(next),
                    std::memory_order_release);
    return {GpuVmStatus::Success};
}

bool GpuVmAddressSpace::translate(std::uint64_t gpu_address,
                                  std::uint64_t requested_size,
                                  GpuVmTranslation& out) const noexcept {
    if (requested_size == 0 ||
        gpu_address > std::numeric_limits<std::uint64_t>::max() - requested_size)
        return false;

    const auto current = snapshot_.load(std::memory_order_acquire);
    const auto it = std::upper_bound(
        current->mappings.begin(), current->mappings.end(), gpu_address,
        [](std::uint64_t address, const GpuVmMapping& mapping) {
            return address < mapping.gpu_address;
        });
    if (it == current->mappings.begin()) return false;
    const auto& mapping = *std::prev(it);
    const auto offset = gpu_address - mapping.gpu_address;
    if (offset >= mapping.size || requested_size > mapping.size - offset)
        return false;
    if (mapping.guest_address >
        std::numeric_limits<std::uint64_t>::max() - offset)
        return false;

    out.guest_address = mapping.guest_address + offset;
    out.contiguous_size = mapping.size - offset;
    out.generation = current->generation;
    return true;
}

std::uint64_t GpuVmAddressSpace::generation() const noexcept {
    return snapshot_.load(std::memory_order_acquire)->generation;
}

std::size_t GpuVmAddressSpace::mapping_count() const noexcept {
    return snapshot_.load(std::memory_order_acquire)->mappings.size();
}

} // namespace switchruntime
