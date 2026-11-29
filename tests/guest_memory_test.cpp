#include "../app/src/main/cpp/guest_memory.hpp"
#include <array>
#include <cassert>
#include <cstdint>

int main() {
    switchruntime::MemoryLedger ledger(16384, 12288);
    switchruntime::GuestMemory memory(ledger);
    using switchruntime::GuestPermission;
    assert(memory.map(0x10000, 4096, GuestPermission::Read | GuestPermission::Write | GuestPermission::Execute));
    const auto* direct = memory.host_address(0x10020, data.size(), GuestPermission::Read);
    assert(direct == reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10020)));
    assert(!memory.map(0x10000, 4096, GuestPermission::Read));
    const std::array<std::uint8_t, 4> data{1,2,3,4};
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
    assert(ledger.snapshot().guest_used_bytes == 0);
    return 0;
}
