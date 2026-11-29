#include "../app/src/main/cpp/guest_execution.hpp"
#include "../app/src/main/cpp/guest_stack.hpp"

#include <cassert>
#include <cstdint>
#include <vector>
#include <utility>

int main() {
    switchruntime::MemoryLedger ledger(1 << 20, 1 << 20);
    switchruntime::GuestMemory memory(ledger);
    const std::vector<std::uint8_t> template_bytes{1, 2, 3, 4, 0, 0, 0, 0};
    switchruntime::GuestTlsAllocator allocator(ledger, template_bytes, 16);

    // Simulated guest code is readable/executable to the guest, but remains
    // non-executable host vector storage; the gate must refuse native entry.
    assert(memory.map(0x40001000, 4096,
                      switchruntime::GuestPermission::Read | switchruntime::GuestPermission::Write));
    const std::uint32_t nop = 0xD503201F;
    assert(memory.write(0x40001000, &nop, sizeof(nop)));
    assert(memory.protect(0x40001000, switchruntime::GuestPermission::Read |
                                        switchruntime::GuestPermission::Execute));

    switchruntime::GuestTlsBlock tls;
    assert(allocator.allocate(tls));
    switchruntime::GuestStack stack;
    assert(switchruntime::GuestStack::map(memory, 0x70001000, 0x4000, stack));
    assert(stack.valid());
    assert(stack.top() == 0x70005000);

    switchruntime::GuestThread thread;
    assert(thread.initialize(0x40001000, std::move(stack), 0x71000000, std::move(tls)));
    assert(!stack.valid());
    assert(!tls);
    const auto& initial = thread.context();
    assert(initial.pc == 0x40001000);
    assert(initial.sp == 0x70005000);
    assert(initial.guest_tp == 0x71000000);
    assert(initial.stack_base == 0x70001000);
    assert(initial.stack_size == 0x4000);
    assert(initial.state == switchruntime::GuestThreadState::Created);

    std::uint8_t stack_byte = 0x5A;
    assert(memory.write(initial.sp - 1, &stack_byte, 1));
    std::uint8_t stack_copy = 0;
    assert(memory.read(initial.sp - 1, &stack_copy, 1));
    assert(stack_copy == stack_byte);
    assert(!memory.read(0x70000000, &stack_copy, 1)); // unmapped guard gap

    assert(!thread.mark_running());
    assert(thread.make_runnable());
    const auto gate = switchruntime::GuestExecutionGate::inspect(thread, memory);
    assert(gate.status == switchruntime::GuestEntryStatus::NativeExecutableMappingUnavailable);
    assert(gate.first_instruction == nop);
    assert(thread.mark_running());
    assert(thread.mark_blocked());
    assert(thread.resume());
    assert(thread.mark_running());
    assert(thread.context().x[0] == 0);
    assert(thread.context().v[0][0] == 0);
    assert(thread.context().fpcr == 0);
    assert(thread.context().fpsr == 0);

    // Invalid stack setup is rejected without consuming ownership.
    switchruntime::GuestTlsBlock tls2;
    assert(allocator.allocate(tls2));
    switchruntime::GuestStack invalid_stack;
    assert(!switchruntime::GuestStack::map(memory, 0x70002001, 0x4000, invalid_stack));
    assert(!invalid_stack.valid());
    assert(tls2);

    // TLS address is mandatory when a non-empty TLS block exists.
    switchruntime::GuestTlsBlock tls3;
    assert(allocator.allocate(tls3));
    switchruntime::GuestStack stack2;
    assert(switchruntime::GuestStack::map(memory, 0x70006000, 0x4000, stack2));
    switchruntime::GuestThread invalid_tls_address;
    assert(!invalid_tls_address.initialize(0x40001000, std::move(stack2), 0, std::move(tls3)));
    assert(stack2.valid());
    assert(tls3);

    thread.exit();
    assert(thread.context().state == switchruntime::GuestThreadState::Exited);
    assert(!thread.tls_block());
    assert(ledger.snapshot().guest_used_bytes == 4096 + 0x4000 + (tls2.size() + allocator.alignment() - 1) + (tls3.size() + allocator.alignment() - 1));
    tls2 = switchruntime::GuestTlsBlock{};
    tls3 = switchruntime::GuestTlsBlock{};
    stack2 = switchruntime::GuestStack{};
    assert(ledger.snapshot().guest_used_bytes == 4096);
    assert(memory.unmap(0x40001000));
    assert(ledger.snapshot().guest_used_bytes == 0);
    return 0;
}
