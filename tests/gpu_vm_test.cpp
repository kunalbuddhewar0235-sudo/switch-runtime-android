#include "../app/src/main/cpp/gpu_vm.hpp"

#include <cassert>
#include <cstdint>
#include <limits>

int main() {
    using namespace switchruntime;

    GpuVmAddressSpace vm;
    assert(vm.mapping_count() == 0);
    assert(vm.generation() == 1);

    // No assumed hardware page size or alignment: ranges are opaque byte ranges
    // at this layer. Alignment policy belongs to verified guest API semantics.
    assert(vm.map(0x100003, 0x800005, 0x3000));
    assert(vm.mapping_count() == 1);
    assert(vm.generation() == 2);

    GpuVmTranslation result{};
    assert(vm.translate(0x100003, 1, result));
    assert(result.guest_address == 0x800005);
    assert(result.contiguous_size == 0x3000);
    assert(result.generation == 2);

    assert(vm.translate(0x100103, 0x100, result));
    assert(result.guest_address == 0x800105);
    assert(result.contiguous_size == 0x2f00);

    // Exact end is exclusive; crossing a mapping boundary is rejected.
    assert(!vm.translate(0x103002, 2, result));
    assert(!vm.translate(0x103003, 1, result));
    assert(!vm.translate(0x100003, 0, result));

    assert(vm.map(0x200000, 0x900000, 0x1000));
    assert(vm.mapping_count() == 2);
    assert(vm.generation() == 3);
    assert(vm.map(0x1fffff, 0xa00000, 2).status == GpuVmStatus::Overlap);
    assert(vm.map(0x100100, 0xa00000, 0x100).status == GpuVmStatus::Overlap);
    assert(vm.map(0, 0, 0).status == GpuVmStatus::InvalidRange);
    assert(vm.map(std::numeric_limits<std::uint64_t>::max() - 3, 0, 8).status ==
           GpuVmStatus::AddressOverflow);

    assert(vm.unmap(0x100003));
    assert(vm.mapping_count() == 1);
    assert(vm.generation() == 4);
    assert(!vm.translate(0x100003, 1, result));
    assert(vm.translate(0x200000, 0x1000, result));
    assert(result.guest_address == 0x900000);
    assert(vm.unmap(0x200000));
    assert(vm.unmap(0x200000).status == GpuVmStatus::NotFound);

    // A failed map/unmap must not publish a new generation.
    const auto generation = vm.generation();
    assert(vm.map(0, 0, 0).status == GpuVmStatus::InvalidRange);
    assert(vm.generation() == generation);
    return 0;
}
