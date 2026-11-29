#include "../app/src/main/cpp/guest_thread.hpp"

#include <cassert>
#include <cstdint>
#include <vector>
#include <utility>

int main() {
    switchruntime::MemoryLedger ledger(4096, 4096);
    const std::vector<std::uint8_t> template_bytes{1, 2, 3, 4, 0, 0, 0, 0};
    switchruntime::GuestTlsAllocator allocator(ledger, template_bytes, 16);
    switchruntime::GuestTlsBlock tls;
    assert(allocator.allocate(tls));

    switchruntime::GuestThread thread;
    assert(thread.initialize(0x40001000, 0x70000000, 0x4000, 0x71000000,
                             std::move(tls)));
    assert(!tls);
    const auto& initial = thread.context();
    assert(initial.pc == 0x40001000);
    assert(initial.sp == 0x70004000);
    assert(initial.guest_tp == 0x71000000);
    assert(initial.stack_base == 0x70000000);
    assert(initial.stack_size == 0x4000);
    assert(initial.state == switchruntime::GuestThreadState::Created);

    assert(!thread.mark_running());
    assert(thread.make_runnable());
    assert(thread.mark_running());
    assert(thread.mark_blocked());
    assert(thread.resume());
    assert(thread.mark_running());
    assert(thread.context().x[0] == 0);
    assert(thread.context().v[0][0] == 0);
    assert(thread.context().fpcr == 0);
    assert(thread.context().fpsr == 0);

    // Invalid stack alignment and invalid entry alignment are rejected.
    switchruntime::GuestTlsBlock tls2;
    assert(allocator.allocate(tls2));
    switchruntime::GuestThread invalid_stack;
    assert(!invalid_stack.initialize(0x40001000, 0x70000000, 0x4001,
                                     0x71000000, std::move(tls2)));
    assert(tls2);

    switchruntime::GuestTlsBlock tls3;
    assert(allocator.allocate(tls3));
    switchruntime::GuestThread invalid_pc;
    assert(!invalid_pc.initialize(0x40001002, 0x70000000, 0x4000,
                                  0x71000000, std::move(tls3)));
    assert(tls3);

    thread.exit();
    assert(thread.context().state == switchruntime::GuestThreadState::Exited);
    assert(!thread.tls_block());

    // Failed initialization leaves TLS ownership with the caller.
    tls2 = switchruntime::GuestTlsBlock{};
    tls3 = switchruntime::GuestTlsBlock{};
    assert(ledger.snapshot().guest_used_bytes == 0);
    return 0;
}
