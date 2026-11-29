#pragma once

#include "guest_svc.hpp"

#include <cstddef>
#include <cstdint>

namespace switchruntime {

enum class GuestRunStatus : std::uint8_t {
    Returned,
    Yielded,
    Faulted,
    InvalidTrap,
    SignalSetupFailed,
    SignalMaskFailed,
    InvalidInitialContext,
    TrapLimitExceeded,
    NotAarch64
};

struct GuestRunResult final {
    GuestRunStatus status = GuestRunStatus::InvalidInitialContext;
    GuestTrapRecord trap{};
    std::size_t trap_count = 0;
};

// Runs an AArch64 guest function using cooperative BRK boundaries. SVC
// instructions must first be rewritten in instruction-only code ranges.
// Unknown services return -ENOSYS. This is not a full Switch kernel ABI.
GuestRunResult run_guest_cooperative(
    GuestAarch64Context& context,
    const GuestSvcDispatcher& dispatcher,
    std::size_t max_traps = 1024) noexcept;

} // namespace switchruntime
