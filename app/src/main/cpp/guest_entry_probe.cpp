#include "guest_entry_probe.hpp"
#include "aarch64_guest_context.hpp"
#include "guest_signal.hpp"

#include "guest_memory.hpp"
#include "guest_stack.hpp"
#include "guest_thread.hpp"
#include "guest_tls.hpp"
#include "guest_tls_mapping.hpp"

#include <array>
#include <cstdint>
#include <csignal>
#include <pthread.h>
#include <utility>
#include <vector>
#include <cstring>

namespace switchruntime {
namespace {

#if defined(__aarch64__)
std::uint64_t read_thread_pointer() noexcept {
    std::uint64_t value = 0;
    asm volatile("mrs %0, tpidr_el0" : "=r"(value));
    return value;
}


#endif

} // namespace

const char* guest_entry_probe_status_name(GuestEntryProbeStatus status) noexcept {
    switch (status) {
        case GuestEntryProbeStatus::Pass: return "PASS";
        case GuestEntryProbeStatus::CodeMapFailed: return "code mapping failed";
        case GuestEntryProbeStatus::CodeWriteOrProtectFailed: return "code write or RX protection failed";
        case GuestEntryProbeStatus::TlsAllocationFailed: return "guest TLS allocation failed";
        case GuestEntryProbeStatus::TlsMappingFailed: return "guest TLS mapping failed";
        case GuestEntryProbeStatus::StackMappingFailed: return "guest stack mapping failed";
        case GuestEntryProbeStatus::ThreadInitializationFailed: return "guest thread initialization failed";
        case GuestEntryProbeStatus::SignalMaskFailed: return "worker signal-mask setup failed";
        case GuestEntryProbeStatus::HostThreadPointerZero: return "host TPIDR_EL0 was zero";
        case GuestEntryProbeStatus::HostThreadPointerNotRestored: return "host TPIDR_EL0 was not restored";
        case GuestEntryProbeStatus::GuestReturnValueMismatch: return "guest stub did not return 42";
        case GuestEntryProbeStatus::ContextReturnRegisterMismatch: return "guest x0 return value was not saved";
        case GuestEntryProbeStatus::GuestThreadPointerReadbackMismatch: return "guest TPIDR_EL0 readback mismatch";
        case GuestEntryProbeStatus::SignalMaskRestoreFailed: return "worker signal-mask restore failed";
        case GuestEntryProbeStatus::Exception: return "C++ exception in guest entry probe";
        case GuestEntryProbeStatus::NotAarch64: return "not supported on non-AArch64 host";
        case GuestEntryProbeStatus::HostFpStateNotRestored: return "host FPCR/FPSR not restored";
        case GuestEntryProbeStatus::GuestGeneralRegisterMismatch: return "guest GPR pattern mismatch";
        case GuestEntryProbeStatus::GuestSimdRegisterMismatch: return "guest SIMD pattern mismatch";
        case GuestEntryProbeStatus::GuestFpStateMismatch: return "guest FPCR/FPSR capture mismatch";
        case GuestEntryProbeStatus::GuestStackPointerMismatch: return "guest SP capture mismatch";
        case GuestEntryProbeStatus::GuestSignalHandlerInstallFailed: return "guest signal handler installation failed";
        case GuestEntryProbeStatus::GuestYieldTrapMismatch: return "guest cooperative-yield trap mismatch";
    }
    return "unknown guest entry probe status";
}

GuestEntryProbeStatus run_guest_entry_roundtrip_probe() noexcept {
#if !defined(__aarch64__)
    return GuestEntryProbeStatus::NotAarch64;
#else
    // Keep this diagnostic isolated: block asynchronous signals on the worker
    // during the short guest-TP window. Synchronous faults are not recoverable
    // here, which is why the stub is fixed, tiny, and fully mapped beforehand.
    try {
        MemoryLedger ledger(1U << 20U, 1U << 20U);
        GuestMemory memory(ledger);
        constexpr std::uint64_t code_address = 0x40000000ULL;
        constexpr std::array<std::uint64_t, 8> stack_candidates{
            0x70000000ULL, 0x72000000ULL, 0x73000000ULL, 0x74000000ULL,
            0x75000000ULL, 0x76000000ULL, 0x68000000ULL, 0x69000000ULL
        };
        constexpr std::array<std::uint64_t, 8> tls_candidates{
            0x71000000ULL, 0x72000000ULL, 0x73000000ULL, 0x74000000ULL,
            0x75000000ULL, 0x76000000ULL, 0x60000000ULL, 0x61000000ULL
        };
        constexpr std::size_t page_size = 4096;

        if (!memory.map(code_address, page_size,
                        GuestPermission::Read | GuestPermission::Write))
            return GuestEntryProbeStatus::CodeMapFailed;
        const auto code_begin = reinterpret_cast<std::uintptr_t>(
            switchruntime_guest_register_pattern_start);
        const auto code_end = reinterpret_cast<std::uintptr_t>(
            switchruntime_guest_register_pattern_end);
        if (code_end <= code_begin || code_end - code_begin > page_size)
            return GuestEntryProbeStatus::CodeWriteOrProtectFailed;
        const auto code_size = static_cast<std::size_t>(code_end - code_begin);
        if (!memory.write(code_address, switchruntime_guest_register_pattern_start,
                          code_size) ||
            !memory.protect(code_address,
                            GuestPermission::Read | GuestPermission::Execute))
            return GuestEntryProbeStatus::CodeWriteOrProtectFailed;
        __builtin___clear_cache(
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(code_address)),
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(code_address)) +
                code_size);

        const std::vector<std::uint8_t> empty_tls;
        GuestTlsAllocator tls_allocator(ledger, empty_tls, 16, 0);
        GuestTlsBlock tls_block;
        if (!tls_allocator.allocate(tls_block)) return GuestEntryProbeStatus::TlsAllocationFailed;
        GuestTlsMapping tls_mapping;
        bool tls_mapped = false;
        for (const auto candidate : tls_candidates) {
            if (GuestTlsMapping::map(memory, candidate, tls_block, tls_mapping)) {
                tls_mapped = true;
                break;
            }
        }
        if (!tls_mapped) return GuestEntryProbeStatus::TlsMappingFailed;

        // Use a realistic 16 KiB guest stack and retry collision-safe VAs.
        // Never overlap the already-mapped guest TLS region.
        constexpr std::size_t guest_stack_size = 4 * page_size;
        GuestStack stack;
        bool stack_mapped = false;
        for (const std::uint64_t candidate : stack_candidates) {
            const auto tls_begin = tls_mapping.address();
            const auto tls_end = tls_begin + tls_mapping.region_size();
            const auto stack_end = candidate + guest_stack_size;
            if (candidate < tls_end && tls_begin < stack_end) continue;
            if (GuestStack::map(memory, candidate, guest_stack_size, stack)) {
                stack_mapped = true;
                break;
            }
        }
        if (!stack_mapped) return GuestEntryProbeStatus::StackMappingFailed;
        GuestThread thread;
        if (!thread.initialize(code_address, std::move(stack),
                               std::move(tls_mapping)) ||
            !thread.make_runnable())
            return GuestEntryProbeStatus::ThreadInitializationFailed;

        GuestSignalGuard guest_signal_guard;
        if (!guest_signal_guard.install())
            return GuestEntryProbeStatus::GuestSignalHandlerInstallFailed;

        sigset_t all_signals{};
        sigset_t previous_mask{};
        if (::sigfillset(&all_signals) != 0 ||
            ::sigdelset(&all_signals, SIGSEGV) != 0 ||
            ::sigdelset(&all_signals, SIGBUS) != 0 ||
            ::sigdelset(&all_signals, SIGILL) != 0 ||
            ::sigdelset(&all_signals, SIGFPE) != 0 ||
            ::sigdelset(&all_signals, SIGTRAP) != 0 ||
            ::pthread_sigmask(SIG_SETMASK, &all_signals, &previous_mask) != 0)
            return GuestEntryProbeStatus::SignalMaskFailed;

        auto& guest_context = thread.context_for_runtime();
        guest_context.fpcr = 0;
        guest_context.fpsr = 0;
        guest_context.x[30] = reinterpret_cast<std::uintptr_t>(
            &switchruntime_aarch64_guest_signal_return);
        const GuestAarch64Context initial_context = guest_context;

        const auto run_one_roundtrip = [&]() noexcept -> GuestEntryProbeStatus {
            guest_context = initial_context;
            const std::uint64_t host_tp_before = read_thread_pointer();
            std::uint64_t host_fpcr_before = 0;
            std::uint64_t host_fpsr_before = 0;
            asm volatile("mrs %0, fpcr" : "=r"(host_fpcr_before));
            asm volatile("mrs %0, fpsr" : "=r"(host_fpsr_before));

            const std::uint64_t yield_result =
                switchruntime_aarch64_guest_context_call(&guest_context);
            if (yield_result != 42 ||
                guest_context.trap.kind != GuestTrapKind::Yield ||
                guest_context.pc != code_address + (code_size - 4U))
                return GuestEntryProbeStatus::GuestYieldTrapMismatch;
            // Resume at the instruction after BRK. The guest LR remains the
            // original host return trampoline, so RET exits the same call.
            const std::uint64_t result =
                switchruntime_aarch64_guest_context_call(&guest_context);

            const std::uint64_t host_tp_after = read_thread_pointer();
            std::uint64_t host_fpcr_after = 0;
            std::uint64_t host_fpsr_after = 0;
            asm volatile("mrs %0, fpcr" : "=r"(host_fpcr_after));
            asm volatile("mrs %0, fpsr" : "=r"(host_fpsr_after));

            if (host_tp_before == 0) return GuestEntryProbeStatus::HostThreadPointerZero;
            if (host_tp_before != host_tp_after)
                return GuestEntryProbeStatus::HostThreadPointerNotRestored;
            if (host_fpcr_before != host_fpcr_after ||
                host_fpsr_before != host_fpsr_after)
                return GuestEntryProbeStatus::HostFpStateNotRestored;
            if (result != 42) return GuestEntryProbeStatus::GuestReturnValueMismatch;
            if (guest_context.x[0] != 42)
                return GuestEntryProbeStatus::ContextReturnRegisterMismatch;
            if (guest_context.x[1] != guest_context.guest_tp)
                return GuestEntryProbeStatus::GuestThreadPointerReadbackMismatch;
            if (guest_context.sp != thread.context().stack_base + thread.context().stack_size)
                return GuestEntryProbeStatus::GuestStackPointerMismatch;
            for (std::size_t reg = 2; reg <= 17; ++reg) {
                if (guest_context.x[reg] != 0x100U + reg)
                    return GuestEntryProbeStatus::GuestGeneralRegisterMismatch;
            }
            for (std::size_t reg = 19; reg <= 29; ++reg) {
                if (guest_context.x[reg] != 0x100U + reg)
                    return GuestEntryProbeStatus::GuestGeneralRegisterMismatch;
            }
            for (std::size_t reg = 0; reg < guest_context.v.size(); ++reg) {
                const auto* bytes = reinterpret_cast<const std::uint8_t*>(
                    guest_context.v[reg].data());
                for (std::size_t lane = 0; lane < 16; ++lane) {
                    if (bytes[lane] != static_cast<std::uint8_t>(0x10U + reg))
                        return GuestEntryProbeStatus::GuestSimdRegisterMismatch;
                }
            }
            if (guest_context.fpcr != 0x00C00000U || guest_context.fpsr != 1U)
                return GuestEntryProbeStatus::GuestFpStateMismatch;
            return GuestEntryProbeStatus::Pass;
        };

        GuestEntryProbeStatus roundtrip_status = GuestEntryProbeStatus::Pass;
        for (unsigned iteration = 0; iteration < 3; ++iteration) {
            roundtrip_status = run_one_roundtrip();
            if (roundtrip_status != GuestEntryProbeStatus::Pass) break;
        }
        const int restore_result =
            ::pthread_sigmask(SIG_SETMASK, &previous_mask, nullptr);
        if (restore_result != 0) return GuestEntryProbeStatus::SignalMaskRestoreFailed;
        return roundtrip_status;
    } catch (...) {
        return GuestEntryProbeStatus::Exception;
    }
#endif
}

} // namespace switchruntime
