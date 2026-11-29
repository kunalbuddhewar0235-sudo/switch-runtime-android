#pragma once

#include "guest_thread.hpp"

#include <cstddef>
#include <cstdint>
#include <csignal>

namespace switchruntime {

#if defined(__aarch64__)
// Controlled AAPCS64 cooperative entry boundary. It captures GPRs x0-x17
// and x19-x30 plus all 128 bits of v0-v31 on normal return or a redirected
// synchronous signal. It restores the host callee-saved state, TPIDR_EL0,
// FPCR/FPSR, SP, x18 and d8-d15. x18 is reserved by Android and carries the
// private host frame; x16 is IP0 scratch at entry. Resume is supported only
// at explicit BRK/SVC trap boundaries, not at arbitrary asynchronous PCs.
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
