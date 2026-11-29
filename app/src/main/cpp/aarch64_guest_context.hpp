#pragma once

#include "guest_thread.hpp"

#include <cstddef>
#include <cstdint>
#include <csignal>

namespace switchruntime {

#if defined(__aarch64__)
// Controlled AAPCS64 function-call boundary. It captures GPRs x0-x17 and
// x19-x30 plus all 128 bits of v0-v31 on return, and restores the host
// callee-saved state, host TPIDR_EL0, FPCR/FPSR, SP, x18 and d8-d15.
// x18 is reserved by Android and used as a private frame pointer during the
// diagnostic; x16 is the branch/IP0 scratch register and x30 is the return LR.
// This is not a resumable arbitrary-context switch and does not catch faults.
extern "C" std::uint64_t switchruntime_aarch64_guest_context_call(
    GuestAarch64Context* context) noexcept;

extern "C" const std::uint8_t switchruntime_guest_register_pattern_start[];
extern "C" const std::uint8_t switchruntime_guest_register_pattern_end[];
extern "C" const std::uint8_t switchruntime_guest_fault_pattern_start[];
extern "C" const std::uint8_t switchruntime_guest_fault_pattern_end[];
extern "C" void switchruntime_aarch64_guest_signal_handler(
    int, siginfo_t*, void*) noexcept;
extern "C" void switchruntime_aarch64_guest_signal_return() noexcept;
#endif

} // namespace switchruntime
