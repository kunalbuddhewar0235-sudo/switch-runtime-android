#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace switchruntime {

// A guest-visible GPU VA range backed by a range in GuestMemory.
// This layer intentionally does not encode Tegra page-table descriptors,
// page sizes, access bits, sparse-page semantics, or hardware TLB behavior.
struct GpuVmMapping {
    std::uint64_t gpu_address = 0;
    std::uint64_t guest_address = 0;
    std::uint64_t size = 0;
};

struct GpuVmTranslation {
    std::uint64_t guest_address = 0;
    std::uint64_t contiguous_size = 0;
    std::uint64_t generation = 0;
};

enum class GpuVmStatus : std::uint8_t {
    Success,
    InvalidRange,
    AddressOverflow,
    Overlap,
    NotFound,
    OutOfMemory
};

struct GpuVmResult {
    GpuVmStatus status = GpuVmStatus::NotFound;
    explicit operator bool() const noexcept { return status == GpuVmStatus::Success; }
};

// CPU-side guest GPU-VA mapping index. Readers acquire an immutable snapshot
// and perform a binary search without taking the writer mutex. Writers use
// copy-on-write publication and advance the generation on every mutation.
//
// Translation only resolves GPU VA -> GuestMemory guest VA. The caller must
// still validate backing lifetime/access using GuestMemory's lease API before
// dereferencing memory or submitting it to Vulkan.
class GpuVmAddressSpace final {
public:
    GpuVmAddressSpace();

    GpuVmAddressSpace(const GpuVmAddressSpace&) = delete;
    GpuVmAddressSpace& operator=(const GpuVmAddressSpace&) = delete;

    GpuVmResult map(std::uint64_t gpu_address,
                    std::uint64_t guest_address,
                    std::uint64_t size);

    GpuVmResult unmap(std::uint64_t gpu_address);

    bool translate(std::uint64_t gpu_address,
                   std::uint64_t requested_size,
                   GpuVmTranslation& out) const noexcept;

    std::uint64_t generation() const noexcept;
    std::size_t mapping_count() const noexcept;

private:
    struct Snapshot {
        std::uint64_t generation = 1;
        std::vector<GpuVmMapping> mappings;
    };

    mutable std::mutex writer_mutex_;
    std::atomic<std::shared_ptr<const Snapshot>> snapshot_;
};

} // namespace switchruntime
