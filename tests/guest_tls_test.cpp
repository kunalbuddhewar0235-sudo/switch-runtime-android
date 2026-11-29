#include "../app/src/main/cpp/guest_tls.hpp"

#include <cassert>
#include <cstdint>
#include <vector>
#include <utility>

int main() {
    switchruntime::MemoryLedger ledger(4096, 4096);
    const std::vector<std::uint8_t> initial{0x11, 0x22, 0x33, 0x44, 0, 0, 0, 0};
    switchruntime::GuestTlsAllocator allocator(ledger, initial, 64);
    assert(allocator.valid());
    assert(allocator.template_size() == initial.size());

    switchruntime::GuestTlsBlock first;
    switchruntime::GuestTlsBlock second;
    assert(allocator.allocate(first));
    assert(allocator.allocate(second));
    assert(first.data() != nullptr && second.data() != nullptr);
    assert(reinterpret_cast<std::uintptr_t>(first.data()) % 64 == 0);
    assert(reinterpret_cast<std::uintptr_t>(second.data()) % 64 == 0);
    assert(first.size() == initial.size());
    for (std::size_t i = 0; i < initial.size(); ++i) {
        assert(first.data()[i] == initial[i]);
        assert(second.data()[i] == initial[i]);
    }

    first.data()[0] = 0xFE;
    assert(second.data()[0] == 0x11); // per-thread copies are independent

    const auto used_with_two = ledger.snapshot().guest_used_bytes;
    assert(used_with_two == 2 * (initial.size() + 63));

    switchruntime::GuestTlsBlock moved(std::move(first));
    assert(moved);
    assert(!first);
    assert(moved.data()[0] == 0xFE);
    {
        switchruntime::GuestTlsBlock replacement;
        assert(allocator.allocate(replacement));
        assert(ledger.snapshot().guest_used_bytes == 3 * (initial.size() + 63));
    }
    assert(ledger.snapshot().guest_used_bytes == used_with_two);

    // An invalid alignment is rejected without charging memory.
    switchruntime::GuestTlsAllocator invalid(ledger, initial, 24);
    switchruntime::GuestTlsBlock rejected;
    assert(!invalid.valid());
    assert(!invalid.allocate(rejected));
    assert(ledger.snapshot().guest_used_bytes == used_with_two);

    // Budget exhaustion fails cleanly.
    switchruntime::MemoryLedger tiny_ledger(32, 32);
    switchruntime::GuestTlsAllocator tiny(tiny_ledger, initial, 64);
    switchruntime::GuestTlsBlock no_space;
    assert(!tiny.allocate(no_space));
    assert(tiny_ledger.snapshot().guest_used_bytes == 0);

    // Releasing all blocks returns the guest accounting to zero.
    moved = switchruntime::GuestTlsBlock{};
    second = switchruntime::GuestTlsBlock{};
    assert(ledger.snapshot().guest_used_bytes == 0);
    return 0;
}
