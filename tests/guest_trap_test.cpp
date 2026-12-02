#include "../app/src/main/cpp/guest_trap.hpp"
#include <cassert>

static constexpr std::uint64_t esr_for(unsigned ec) {
    return static_cast<std::uint64_t>(ec) << 26U;
}

int main() {
    using namespace switchruntime;
    auto svc = classify_guest_trap(esr_for(0x15));
    assert(svc.kind == GuestTrapKind::SupervisorCall);
    assert(svc.disposition == GuestTrapDisposition::HorizonServicePending);

    auto brk = classify_guest_trap(esr_for(0x3c));
    assert(brk.kind == GuestTrapKind::Breakpoint);
    assert(brk.disposition == GuestTrapDisposition::DebuggerPending);

    auto instruction = classify_guest_trap(esr_for(0x20));
    assert(instruction.kind == GuestTrapKind::InstructionAbort);
    assert(instruction.disposition == GuestTrapDisposition::GuestMemoryFault);

    auto data = classify_guest_trap(esr_for(0x25));
    assert(data.kind == GuestTrapKind::DataAbort);
    assert(data.disposition == GuestTrapDisposition::GuestMemoryFault);

    auto unknown = classify_guest_trap(esr_for(0x00));
    assert(unknown.kind == GuestTrapKind::Unsupported);
    assert(unknown.disposition == GuestTrapDisposition::FatalUnsupportedTrap);
    return 0;
}
