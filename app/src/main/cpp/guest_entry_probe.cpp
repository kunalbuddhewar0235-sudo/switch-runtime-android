#include "guest_entry_probe.hpp"
#include "aarch64_guest_context.hpp"
#include "guest_runtime.hpp"
#include "guest_svc.hpp"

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
std::int64_t guest_probe_service_handler(GuestAarch64Context&, void*) noexcept {
    return 42;
}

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
        case GuestEntryProbeStatus::GuestYieldRunStatusMismatch: return "guest yield run status was not Yielded";
        case GuestEntryProbeStatus::GuestYieldTrapKindMismatch: return "guest yield signal was not classified as a Yield trap";
        case GuestEntryProbeStatus::GuestYieldPcMismatch: return "guest yield resume PC did not advance past BRK";
    }
    return "unknown guest entry probe status";
}

GuestEntryProbeStatus run_guest_entry_roundtrip_probe(
    GuestEntryProbeDiagnostics* diagnostics) noexcept {
#if !defined(__aarch64__)
    (void)diagnostics;
    return GuestEntryProbeStatus::NotAarch64;
#else
    // Keep this diagnostic isolated on the dedicated worker. The cooperative
    // runtime blocks asynchronous signals and routes synchronous faults
    // through the alternate-stack host-return trampoline.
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

        auto& guest_context = thread.context_for_runtime();
        guest_context.fpcr = 0;
        guest_context.fpsr = 0;
        const GuestAarch64Context initial_context = guest_context;

        const auto run_one_roundtrip = [&]() noexcept -> GuestEntryProbeStatus {
            guest_context = initial_context;
            const std::uint64_t host_tp_before = read_thread_pointer();
            std::uint64_t host_fpcr_before = 0;
            std::uint64_t host_fpsr_before = 0;
            asm volatile("mrs %0, fpcr" : "=r"(host_fpcr_before));
            asm volatile("mrs %0, fpsr" : "=r"(host_fpsr_before));

            const GuestSvcDispatcher no_services;
            const GuestRunResult yielded =
                run_guest_cooperative(guest_context, no_services);
            if (diagnostics != nullptr) {
                diagnostics->run_status = static_cast<std::uint32_t>(yielded.status);
                diagnostics->trap_kind = static_cast<std::uint32_t>(yielded.trap.kind);
                diagnostics->signal_number = yielded.trap.signal_number;
                diagnostics->signal_code = yielded.trap.signal_code;
                diagnostics->trap_pc = yielded.trap.pc;
                diagnostics->fault_address = yielded.trap.fault_address;
                diagnostics->guest_pc = guest_context.pc;
                diagnostics->guest_lr = guest_context.x[30];
                diagnostics->guest_sp = guest_context.sp;
                diagnostics->trap_count = static_cast<std::uint32_t>(yielded.trap_count);
            }
            if (yielded.status == GuestRunStatus::SignalSetupFailed)
                return GuestEntryProbeStatus::GuestSignalHandlerInstallFailed;
            if (yielded.status == GuestRunStatus::SignalMaskFailed)
                return GuestEntryProbeStatus::SignalMaskFailed;
            if (yielded.status != GuestRunStatus::Yielded)
                return GuestEntryProbeStatus::GuestYieldRunStatusMismatch;
            if (yielded.trap.kind != GuestTrapKind::Yield)
                return GuestEntryProbeStatus::GuestYieldTrapKindMismatch;
            if (guest_context.pc != code_address + (code_size - 4U))
                return GuestEntryProbeStatus::GuestYieldPcMismatch;

            const GuestRunResult resumed =
                run_guest_cooperative(guest_context, no_services);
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
            if (resumed.status != GuestRunStatus::Returned)
                return GuestEntryProbeStatus::GuestReturnValueMismatch;
            if (guest_context.x[0] != 42)
                return GuestEntryProbeStatus::ContextReturnRegisterMismatch;
            if (guest_context.x[1] != guest_context.guest_tp)
                return GuestEntryProbeStatus::GuestThreadPointerReadbackMismatch;
            if (guest_context.sp != thread.context().stack_base + thread.context().stack_size)
                return GuestEntryProbeStatus::GuestStackPointerMismatch;
            for (std::size_t reg = 2; reg <= 17; ++reg) {
                if (reg == 16) continue; // IP0 is the documented branch scratch.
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
        if (roundtrip_status != GuestEntryProbeStatus::Pass) return roundtrip_status;

        // Exercise SVC-to-BRK translation and host-side dispatch. The supplied
        // range is instruction-only and contains no embedded literal data.
        constexpr std::uint64_t svc_address = code_address + page_size;
        if (!memory.map(svc_address, page_size,
                        GuestPermission::Read | GuestPermission::Write))
            return GuestEntryProbeStatus::CodeMapFailed;
        std::array<std::uint32_t, 4> svc_code{
            0xD2800000U,                    // mov x0, #0
            0xD4000241U,                    // svc #0x12
            0xD42FFFE0U,                    // brk #0x7fff (yield)
            0xD65F03C0U                     // ret
        };
        if (!memory.write(svc_address, svc_code.data(), sizeof(svc_code)))
            return GuestEntryProbeStatus::CodeWriteOrProtectFailed;
        auto* svc_words = const_cast<std::uint32_t*>(
            static_cast<const std::uint32_t*>(memory.host_address(
                svc_address, sizeof(svc_code), GuestPermission::Write)));
        if (svc_words == nullptr)
            return GuestEntryProbeStatus::CodeWriteOrProtectFailed;
        std::size_t rewritten_count = 0;
        if (rewrite_aarch64_svc_instructions(
                svc_words, svc_code.size(), rewritten_count) !=
                GuestSvcRewriteStatus::Ok ||
            rewritten_count != 1 ||
            !memory.protect(svc_address,
                            GuestPermission::Read | GuestPermission::Execute))
            return GuestEntryProbeStatus::CodeWriteOrProtectFailed;
        __builtin___clear_cache(
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(svc_address)),
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(svc_address)) +
                sizeof(svc_code));

        GuestAarch64Context service_context{};
        service_context.pc = svc_address;
        service_context.sp = thread.context().sp;
        service_context.guest_tp = thread.context().guest_tp;
        service_context.stack_base = thread.context().stack_base;
        service_context.stack_size = thread.context().stack_size;
        service_context.state = GuestThreadState::Runnable;
        GuestSvcDispatcher dispatcher;
        if (!dispatcher.register_handler(0x12, guest_probe_service_handler))
            return GuestEntryProbeStatus::GuestYieldTrapMismatch;
        const GuestRunResult service_yield =
            run_guest_cooperative(service_context, dispatcher);
        if (service_yield.status == GuestRunStatus::SignalSetupFailed)
            return GuestEntryProbeStatus::GuestSignalHandlerInstallFailed;
        if (service_yield.status == GuestRunStatus::SignalMaskFailed)
            return GuestEntryProbeStatus::SignalMaskFailed;
        if (service_yield.status != GuestRunStatus::Yielded ||
            service_yield.trap.kind != GuestTrapKind::Yield ||
            service_yield.trap_count != 2 || service_context.x[0] != 42)
            return GuestEntryProbeStatus::GuestYieldTrapMismatch;
        const GuestRunResult service_return =
            run_guest_cooperative(service_context, dispatcher);
        if (service_return.status != GuestRunStatus::Returned ||
            service_context.x[0] != 42)
            return GuestEntryProbeStatus::GuestReturnValueMismatch;

        // Verify a real synchronous data abort returns to the host boundary
        // with the fault PC/address recorded rather than re-executing forever.
        constexpr std::uint64_t fault_address = code_address + 2U * page_size;
        const auto fault_begin = reinterpret_cast<std::uintptr_t>(
            switchruntime_guest_fault_pattern_start);
        const auto fault_end = reinterpret_cast<std::uintptr_t>(
            switchruntime_guest_fault_pattern_end);
        if (fault_end <= fault_begin || fault_end - fault_begin > page_size ||
            !memory.map(fault_address, page_size,
                        GuestPermission::Read | GuestPermission::Write))
            return GuestEntryProbeStatus::CodeMapFailed;
        const auto fault_size = static_cast<std::size_t>(fault_end - fault_begin);
        if (!memory.write(fault_address, switchruntime_guest_fault_pattern_start,
                          fault_size) ||
            !memory.protect(fault_address,
                            GuestPermission::Read | GuestPermission::Execute))
            return GuestEntryProbeStatus::CodeWriteOrProtectFailed;
        __builtin___clear_cache(
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(fault_address)),
            reinterpret_cast<char*>(static_cast<std::uintptr_t>(fault_address)) +
                fault_size);
        GuestAarch64Context fault_context{};
        fault_context.pc = fault_address;
        fault_context.sp = thread.context().sp;
        fault_context.guest_tp = thread.context().guest_tp;
        fault_context.stack_base = thread.context().stack_base;
        fault_context.stack_size = thread.context().stack_size;
        fault_context.state = GuestThreadState::Runnable;
        const std::uint64_t host_tp_before_fault = read_thread_pointer();
        const GuestRunResult fault_result =
            run_guest_cooperative(fault_context, dispatcher);
        if (fault_result.status == GuestRunStatus::SignalSetupFailed)
            return GuestEntryProbeStatus::GuestSignalHandlerInstallFailed;
        if (fault_result.status == GuestRunStatus::SignalMaskFailed)
            return GuestEntryProbeStatus::SignalMaskFailed;
        if (read_thread_pointer() != host_tp_before_fault)
            return GuestEntryProbeStatus::HostThreadPointerNotRestored;
        if (fault_result.status != GuestRunStatus::Faulted ||
            fault_context.trap.kind != GuestTrapKind::SynchronousFault ||
            fault_context.trap.fault_address != 0 ||
            fault_context.pc != fault_context.trap.pc)
            return GuestEntryProbeStatus::GuestYieldTrapMismatch;

        return GuestEntryProbeStatus::Pass;
    } catch (...) {
        return GuestEntryProbeStatus::Exception;
    }
#endif
}

} // namespace switchruntime
