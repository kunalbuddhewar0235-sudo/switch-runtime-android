#include "../app/src/main/cpp/guest_execution_state.hpp"
#include "../app/src/main/cpp/guest_memory.hpp"
#include "../app/src/main/cpp/guest_stack.hpp"
#include "../app/src/main/cpp/guest_tls.hpp"
#include "../app/src/main/cpp/guest_tls_mapping.hpp"

#include <cassert>
#include <cstdint>
#include <vector>
#include <utility>

int main() {
    using namespace switchruntime;
    MemoryLedger ledger(1U << 20U, 1U << 20U);
    GuestMemory memory(ledger);

    assert(memory.map(0x40000000, 4096,
                      GuestPermission::Read | GuestPermission::Write));
    const std::uint32_t nop = 0xD503201F;
    assert(memory.write(0x40000000, &nop, sizeof(nop)));
    assert(memory.protect(0x40000000, GuestPermission::Read | GuestPermission::Execute));

    const std::vector<std::uint8_t> tls_template{0, 0, 0, 0};
    GuestTlsAllocator allocator(ledger, tls_template, 16, 0);
    GuestTlsBlock tls_block;
    assert(allocator.allocate(tls_block));
    GuestTlsMapping tls_mapping;
    assert(GuestTlsMapping::map(memory, 0x71000000, tls_block, tls_mapping));

    GuestStack stack;
    assert(GuestStack::map(memory, 0x70000000, 0x4000, stack));
    GuestThread thread;
    assert(thread.initialize(0x40000000, std::move(stack), std::move(tls_mapping)));
    assert(thread.make_runnable());

    GuestExecutionState state;
    assert(state.phase() == GuestExecutionPhase::Idle);
    assert(state.prepare(thread));
    assert(state.phase() == GuestExecutionPhase::Prepared);
    assert(!state.prepare(thread));
    assert(!state.finish(GuestExitRecord{GuestExitKind::GuestExit}));
    assert(state.enter());
    assert(!state.enter());

    GuestExitRecord yield{};
    yield.kind = GuestExitKind::Yield;
    yield.guest_pc = 0x40000004;
    assert(state.suspend(yield));
    assert(state.phase() == GuestExecutionPhase::Suspended);
    assert(state.exit_record().kind == GuestExitKind::Yield);
    assert(state.exit_record().guest_pc == 0x40000004);
    assert(!state.fault(GuestExitRecord{GuestExitKind::SynchronousFault}));
    assert(state.resume());
    assert(state.phase() == GuestExecutionPhase::Prepared);
    assert(state.exit_record().kind == GuestExitKind::None);

    assert(state.enter());
    GuestExitRecord service{};
    service.kind = GuestExitKind::ServiceCall;
    service.service_number = 0x55;
    service.guest_pc = 0x40000008;
    assert(state.suspend(service));
    assert(state.exit_record().service_number == 0x55);
    assert(state.resume());
    assert(state.enter());

    GuestExitRecord fault{};
    fault.kind = GuestExitKind::SynchronousFault;
    fault.signal_number = 11;
    fault.signal_code = 1;
    fault.guest_pc = 0x4000000C;
    fault.fault_address = 0xDEADBEEF;
    assert(state.fault(fault));
    assert(state.phase() == GuestExecutionPhase::Faulted);
    assert(state.exit_record().fault_address == 0xDEADBEEF);
    assert(!state.enter());
    assert(state.reset());
    assert(state.phase() == GuestExecutionPhase::Idle);

    assert(state.prepare(thread));
    assert(state.enter());
    GuestExitRecord exit{};
    exit.kind = GuestExitKind::GuestExit;
    exit.guest_pc = 0x40000010;
    exit.result = 42;
    assert(state.finish(exit));
    assert(state.phase() == GuestExecutionPhase::Exited);
    assert(state.exit_record().result == 42);
    assert(state.reset());

    thread.exit();
    return 0;
}
