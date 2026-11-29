#include "../app/src/main/cpp/guest_context_boundary.hpp"
#include "../app/src/main/cpp/guest_execution.hpp"
#include "../app/src/main/cpp/guest_stack.hpp"
#include "../app/src/main/cpp/guest_tls_mapping.hpp"

#include <cassert>
#include <cstdint>
#include <vector>
#include <utility>

int main() {
    switchruntime::MemoryLedger ledger(1 << 20, 1 << 20);
    switchruntime::GuestMemory memory(ledger);
    const std::vector<std::uint8_t> template_bytes{1, 2, 3, 4, 0, 0, 0, 0};
    switchruntime::GuestTlsAllocator allocator(ledger, template_bytes, 16, 0x20);

    assert(memory.map(0x40001000, 4096,
                      switchruntime::GuestPermission::Read | switchruntime::GuestPermission::Write));
    const std::uint32_t nop = 0xD503201F;
    assert(memory.write(0x40001000, &nop, sizeof(nop)));
    assert(memory.protect(0x40001000, switchruntime::GuestPermission::Read |
                                        switchruntime::GuestPermission::Execute));

    switchruntime::GuestTlsBlock tls;
    assert(allocator.allocate(tls));
    switchruntime::GuestTlsMapping tls_mapping;
    assert(switchruntime::GuestTlsMapping::map(memory, 0x71000000, tls, tls_mapping));
    assert(tls_mapping.address() == 0x71000000);
    assert(tls_mapping.size() == template_bytes.size());
    assert(tls_mapping.tls_address() == 0x71000010);
    std::uint64_t tcb[2]{};
    assert(memory.read(0x71000000, tcb, sizeof(tcb)));
    assert(tcb[0] == tls_mapping.tls_address() + 8);
    assert(tcb[1] == 0);
    std::uint64_t dtv[2]{};
    assert(memory.read(tcb[0], dtv, sizeof(dtv)));
    assert(dtv[0] == 1 && dtv[1] == tls_mapping.tls_address());
    std::uint8_t tls_copy[8]{};
    assert(memory.read(tls_mapping.tls_address(), tls_copy, sizeof(tls_copy)));
    for (std::size_t i = 0; i < template_bytes.size(); ++i)
        assert(tls_copy[i] == template_bytes[i]);
    std::uint8_t changed_tls = 0xA5;
    assert(memory.write(tls_mapping.tls_address(), &changed_tls, 1));
    assert(memory.read(tls_mapping.tls_address(), tls_copy, 1) && tls_copy[0] == changed_tls);
    std::uint32_t tls_instruction = 0;
    assert(!memory.fetch_u32(tls_mapping.tls_address(), tls_instruction));
    tls = switchruntime::GuestTlsBlock{}; // guest mapping is now authoritative
    assert(ledger.snapshot().guest_used_bytes == 4096 + 4096);

    switchruntime::GuestStack stack;
    assert(switchruntime::GuestStack::map(memory, 0x70001000, 0x4000, stack));
    switchruntime::GuestThread missing_tls_thread;
    switchruntime::GuestStack missing_tls_stack;
    assert(switchruntime::GuestStack::map(memory, 0x73000000, 0x1000, missing_tls_stack));
    switchruntime::GuestTlsMapping no_tls_mapping;
    assert(!missing_tls_thread.initialize(0x40001000, std::move(missing_tls_stack),
                                          std::move(no_tls_mapping)));
    assert(missing_tls_stack.valid()); // failed init must not consume ownership
    missing_tls_stack.reset();

    // Stack and TLS mappings must belong to the same GuestMemory instance.
    switchruntime::GuestMemory other_memory(ledger);
    switchruntime::GuestTlsBlock cross_tls;
    assert(allocator.allocate(cross_tls));
    switchruntime::GuestTlsMapping cross_mapping;
    assert(switchruntime::GuestTlsMapping::map(other_memory, 0x74000000, cross_tls,
                                                cross_mapping));
    switchruntime::GuestStack cross_stack;
    assert(switchruntime::GuestStack::map(memory, 0x74001000, 0x1000, cross_stack));
    switchruntime::GuestThread cross_thread;
    assert(!cross_thread.initialize(0x40001000, std::move(cross_stack),
                                    std::move(cross_mapping)));
    assert(cross_stack.valid() && cross_mapping.valid());
    cross_stack.reset();
    cross_mapping.reset();
    cross_tls = switchruntime::GuestTlsBlock{};

    switchruntime::GuestThread thread;
    assert(thread.initialize(0x40001000, std::move(stack), std::move(tls_mapping)));
    assert(!stack.valid());
    assert(!tls_mapping.valid());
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
    assert(!memory.read(0x70000000, &stack_copy, 1));

    assert(!thread.mark_running());
    assert(thread.make_runnable());
    const auto gate = switchruntime::GuestExecutionGate::inspect(thread, memory);
    assert(gate.status == switchruntime::GuestEntryStatus::NativeContextBackendUnavailable);
    assert(gate.first_instruction == nop);
    const auto boundary = switchruntime::GuestContextBoundary::prepare(thread, memory);
    assert(boundary.status == switchruntime::GuestBoundaryStatus::NativeBackendUnavailable);
    assert(boundary.boundary.guest_state_validated);
    assert(boundary.boundary.guest_thread_pointer == 0x71000000);
    assert(thread.mark_running());
    assert(thread.mark_blocked());
    assert(thread.resume());
    assert(thread.mark_running());

    switchruntime::GuestTlsBlock bad_tls;
    assert(allocator.allocate(bad_tls));
    switchruntime::GuestTlsMapping invalid_mapping;
    assert(!switchruntime::GuestTlsMapping::map(memory, 0x71000008, bad_tls, invalid_mapping));
    assert(!invalid_mapping.valid());
    assert(bad_tls);

    thread.exit();
    assert(thread.context().state == switchruntime::GuestThreadState::Exited);
    assert(!thread.tls_mapping().valid());
    assert(!thread.initialized());
    assert(!thread.make_runnable());
    assert(ledger.snapshot().guest_used_bytes == 4096 + bad_tls.size() + allocator.alignment() - 1);
    bad_tls = switchruntime::GuestTlsBlock{};
    assert(ledger.snapshot().guest_used_bytes == 4096);

    // A module with no PT_TLS image still needs a valid guest TCB/DTV.
    const std::vector<std::uint8_t> empty_template;
    switchruntime::GuestTlsAllocator empty_allocator(ledger, empty_template, 16, 0);
    switchruntime::GuestTlsBlock empty_tls;
    assert(empty_allocator.allocate(empty_tls));
    switchruntime::GuestTlsMapping empty_mapping;
    assert(switchruntime::GuestTlsMapping::map(memory, 0x72000000, empty_tls, empty_mapping));
    assert(empty_mapping.tls_address() == 0x72000010);
    std::uint64_t empty_tcb[2]{};
    assert(memory.read(0x72000000, empty_tcb, sizeof(empty_tcb)));
    std::uint64_t empty_dtv[2]{};
    assert(memory.read(empty_tcb[0], empty_dtv, sizeof(empty_dtv)));
    assert(empty_dtv[0] == 1 && empty_dtv[1] == empty_mapping.tls_address());
    assert(empty_tcb[0] >= empty_mapping.tls_address() + 1);
    empty_mapping.reset();
    assert(ledger.snapshot().guest_used_bytes == 4096);

    assert(memory.unmap(0x40001000));
    assert(ledger.snapshot().guest_used_bytes == 0);
    return 0;
}
