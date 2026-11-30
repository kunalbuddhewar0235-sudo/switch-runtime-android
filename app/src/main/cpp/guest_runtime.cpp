#include "guest_runtime.hpp"

#include "aarch64_guest_context.hpp"
#include "guest_signal.hpp"

#include <csignal>
#include <pthread.h>

namespace switchruntime {

GuestRunResult run_guest_cooperative(
    GuestAarch64Context& context,
    const GuestSvcDispatcher& dispatcher,
    std::size_t max_traps) noexcept {
#if !defined(__aarch64__)
    (void)context;
    (void)dispatcher;
    (void)max_traps;
    return {GuestRunStatus::NotAarch64, {}, 0};
#else
    if (context.pc == 0 || (context.pc & 3U) != 0 ||
        context.sp == 0 || (context.sp & 15U) != 0 ||
        context.guest_tp == 0 || max_traps == 0)
        return {GuestRunStatus::InvalidInitialContext, context.trap, 0};

    GuestSignalGuard guard;
    if (!guard.install())
        return {GuestRunStatus::SignalSetupFailed, context.trap, 0};

    sigset_t blocked{};
    sigset_t previous{};
    if (::sigfillset(&blocked) != 0 ||
        ::sigdelset(&blocked, SIGTRAP) != 0 ||
        ::sigdelset(&blocked, SIGSEGV) != 0 ||
        ::sigdelset(&blocked, SIGBUS) != 0 ||
        ::sigdelset(&blocked, SIGILL) != 0 ||
        ::sigdelset(&blocked, SIGFPE) != 0 ||
        ::pthread_sigmask(SIG_SETMASK, &blocked, &previous) != 0)
        return {GuestRunStatus::SignalMaskFailed, context.trap, 0};

    GuestRunResult result = [&]() noexcept {
        if (context.x[30] == 0) {
            context.x[30] = reinterpret_cast<std::uintptr_t>(
                &switchruntime_aarch64_guest_signal_return);
        }

        std::size_t traps = 0;
        for (;;) {
            context.trap = {};
            (void)switchruntime_aarch64_guest_context_call(&context);
            if (context.trap.kind == GuestTrapKind::None)
                return GuestRunResult{GuestRunStatus::Returned, {}, traps};

            ++traps;
            if (context.trap.kind == GuestTrapKind::Yield)
                return GuestRunResult{GuestRunStatus::Yielded, context.trap, traps};
            if (context.trap.kind == GuestTrapKind::SynchronousFault)
                return GuestRunResult{GuestRunStatus::Faulted, context.trap, traps};
            if (context.trap.kind == GuestTrapKind::InvalidTrap)
                return GuestRunResult{GuestRunStatus::InvalidTrap, context.trap, traps};
            if (context.trap.kind != GuestTrapKind::ServiceCall)
                return GuestRunResult{GuestRunStatus::InvalidTrap, context.trap, traps};

            (void)dispatcher.dispatch(context);
            if (traps >= max_traps)
                return GuestRunResult{GuestRunStatus::TrapLimitExceeded,
                                      context.trap, traps};
        }
    }();

    const int restore_result =
        ::pthread_sigmask(SIG_SETMASK, &previous, nullptr);
    if (restore_result != 0)
        return {GuestRunStatus::SignalMaskFailed, result.trap, result.trap_count};
    return result;
#endif
}

} // namespace switchruntime
