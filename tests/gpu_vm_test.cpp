#include "../app/src/main/cpp/gpu_vm.hpp"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <limits>
#include <thread>
#include <vector>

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

    // Readers retain immutable snapshots while a writer publishes new ones.
    assert(vm.map(0x300000, 0xa00000, 0x2000));
    std::atomic<bool> start{false};
    std::atomic<bool> failed{false};
    std::vector<std::thread> readers;
    for (int i = 0; i < 4; ++i) {
        readers.emplace_back([&] {
            while (!start.load(std::memory_order_acquire)) {}
            std::uint64_t last_generation = 0;
            for (int n = 0; n < 20000; ++n) {
                GpuVmTranslation observed{};
                if (!vm.translate(0x300100, 0x80, observed) ||
                    observed.guest_address != 0xa00100 ||
                    observed.generation < last_generation) {
                    failed.store(true, std::memory_order_release);
                    return;
                }
                last_generation = observed.generation;
            }
        });
    }
    start.store(true, std::memory_order_release);
    for (int n = 0; n < 1000; ++n) {
        assert(vm.map(0x400000, 0xb00000, 0x1000));
        assert(vm.unmap(0x400000));
    }
    for (auto& reader : readers) reader.join();
    assert(!failed.load(std::memory_order_acquire));
    return 0;
}
