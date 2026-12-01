#include "../app/src/main/cpp/guest_memory.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <sys/mman.h>
#include <unistd.h>

int main() {
    switchruntime::MemoryLedger ledger(16384, 12288);
    switchruntime::GuestMemory memory(ledger);
    using switchruntime::GuestPermission;
    assert(memory.map(0x10000, 4096, GuestPermission::Read | GuestPermission::Write | GuestPermission::Execute));
    // Firmware analysis shows explicit zeroing paths; host anonymous mappings
    // must provide the same observable zero-initialization without eager faults.
    std::array<std::uint8_t, 16> initially_zero{};
    std::array<std::uint8_t, 16> first_read{};
    assert(memory.read(0x10000, first_read.data(), first_read.size()));
    assert(first_read == initially_zero);
    assert(!memory.map(0x10000, 4096, GuestPermission::Read));
    const std::array<std::uint8_t, 4> data{1,2,3,4};
    {
        const auto direct = memory.host_address_lease(
            0x10020, data.size(), GuestPermission::Read);
        assert(direct);
        assert(direct.get() ==
               reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10020)));
        // The lease intentionally keeps the region locked until this scope ends.
    }
    assert(memory.check_access(0x10020, data.size(), GuestPermission::Read));
    assert(memory.check_access(0x10020, data.size(), GuestPermission::Write));
    assert(memory.write(0x10020, data.data(), data.size()));
    std::array<std::uint8_t, 4> copy{};
    assert(memory.read(0x10020, copy.data(), copy.size()));
    assert(memory.check_access(0x10020, copy.size(), GuestPermission::Read));
    assert(copy == data);
    assert(!memory.read(0x10FFF, copy.data(), copy.size()));
    std::uint32_t word = 0xD503201F;
    assert(memory.write(0x10000, &word, sizeof(word)));
    std::uint32_t fetched = 0;
    assert(memory.fetch_u32(0x10000, fetched) && fetched == word);
    assert(memory.protect_page(0x10000, GuestPermission::Read));
    assert(!memory.write(0x10000, &word, sizeof(word)));
    assert(memory.read(0x10000, &fetched, sizeof(fetched)));
    assert(memory.protect_page(0x10000, GuestPermission::Read | GuestPermission::Write | GuestPermission::Execute));
    assert(memory.write(0x10000, &word, sizeof(word)));
    assert(memory.unmap(0x10000));
    assert(!memory.unmap(0x10000));

    // A collision with an unrelated host mapping must fail without replacing it.
    void* occupied = ::mmap(nullptr, 4096, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(occupied != MAP_FAILED);
    *static_cast<volatile std::uint8_t*>(occupied) = 0xA7;
    const auto occupied_address = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(occupied));
    assert(!memory.map(occupied_address, 4096, GuestPermission::Read));
    assert(*static_cast<volatile std::uint8_t*>(occupied) == 0xA7);
    assert(::munmap(occupied, 4096) == 0);
    assert(ledger.snapshot().guest_used_bytes == 0);
    return 0;
}
