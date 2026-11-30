#include <jni.h>
#include "memory_ledger.hpp"
#include "guest_memory.hpp"
#include "native_abi.hpp"
#include "vulkan_backend.hpp"
#include "aarch64_host_boundary.hpp"
#include "guest_worker.hpp"
#include "signal_probe.hpp"
#include "guest_entry_probe.hpp"
#include <atomic>

#include <string>
#include <cerrno>
#include <sys/mman.h>
#include <unistd.h>
#include <sys/utsname.h>
#include <cstdint>
#include <cstring>
#include <cstdio>

namespace {
switchruntime::MemoryLedger ledger;
#if defined(__aarch64__)
std::uint64_t boundary_probe_callback(void* opaque) noexcept {
    const auto* value = static_cast<const std::uint64_t*>(opaque);
    return value == nullptr ? 0 : *value + 1;
}
#endif
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeRuntimeVersion(JNIEnv* env, jobject) {
    constexpr char version[] = "C++20 / Android ARM64 native-first runtime";
    return env->NewStringUTF(version);
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeMemoryBudgetSummary(JNIEnv* env, jobject) {
    const auto state = ledger.snapshot();
    const auto mib = [](std::uint64_t bytes) { return bytes / (1024ULL * 1024ULL); };
    const std::string summary =
        "Accounting ceiling: " + std::to_string(mib(state.total_limit_bytes)) +
        " MiB; guest sub-budget: " + std::to_string(mib(state.guest_limit_bytes)) +
        " MiB. Current accounted: " + std::to_string(mib(state.total_used_bytes)) +
        " MiB. Application accounting only; not a kernel RAM reservation.";
    return env->NewStringUTF(summary.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeHostAbi(JNIEnv* env, jobject) {
    const auto value = switchruntime::query_native_abi();
    return env->NewStringUTF(value.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeVulkanCapabilities(JNIEnv* env, jobject) {
    const auto value = switchruntime::query_vulkan_capabilities();
    return env->NewStringUTF(value.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeGuestExecutionStatus(JNIEnv* env, jobject) {
    constexpr char status[] = "ELF64/AArch64 validation, PT_LOAD mapping, AArch64 RELATIVE RELA relocations, zero-filled TLS template preparation, per-thread TLS allocation/mapping, and dedicated host worker pthread: implemented. Controlled AArch64 cooperative entry supports saved-PC re-entry at explicit BRK/SVC trap boundaries, GPR/SIMD/FP/TLS capture, host-state restoration, synchronous SIGSEGV/SIGBUS/SIGILL/SIGFPE exit, and host-side dispatch for registered rewritten SVC immediates. BRK #0x7fff yields; rewritten SVC #imm becomes BRK #0x8000|imm. Unknown services return -ENOSYS. The SVC rewriter accepts instruction-only ranges and is not applied blindly to PT_LOAD segments. x18 remains Android-reserved for the private host frame and x16 is IP0 scratch at entry. This is not a general arbitrary-PC Switch context switch or a complete Switch kernel ABI. General module execution remains disabled pending instruction-aware executable translation, real Switch service handlers, target-device diagnostics, and homebrew executable testing.";
    return env->NewStringUTF(status);
}


extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeMemoryPlatformDiagnostics(JNIEnv* env, jobject) {
    const long page_size = ::sysconf(_SC_PAGESIZE);
    std::string report = "Host page size: ";
    if (page_size <= 0) {
        report += "unavailable (sysconf errno " + std::to_string(errno) + ").";
        return env->NewStringUTF(report.c_str());
    }
    report += std::to_string(page_size) + " bytes. ";
    struct utsname kernel_info{};
    if (::uname(&kernel_info) == 0) {
        report += "Kernel: " + std::string(kernel_info.release) + "; ";
        report += "Kernel build: " + std::string(kernel_info.version) + ". ";
    } else {
        report += "Kernel version: unavailable (uname errno " +
                  std::to_string(errno) + "). ";
    }
    report += (page_size == 4096)
        ? "GuestMemory page compatibility: supported. "
        : "GuestMemory page compatibility: UNSUPPORTED (currently requires 4096 bytes). ";

    void* mapping = ::mmap(nullptr, static_cast<std::size_t>(page_size),
                           PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapping == MAP_FAILED) {
        report += "Anonymous RW mmap: FAILED (errno " + std::to_string(errno) + ").";
        return env->NewStringUTF(report.c_str());
    }

    *static_cast<volatile unsigned char*>(mapping) = 0x5a;
    report += "Anonymous RW mmap/write: OK. ";

    if (::mprotect(mapping, static_cast<std::size_t>(page_size), PROT_READ) == 0) {
        report += "mprotect R: OK; ";
    } else {
        report += "mprotect R: FAILED (errno " + std::to_string(errno) + "); ";
    }

    const bool rw_ready = ::mprotect(mapping, static_cast<std::size_t>(page_size),
                                     PROT_READ | PROT_WRITE) == 0;
    if (rw_ready) {
        report += "mprotect RW restore: OK; ";
    } else {
        report += "mprotect RW restore: FAILED (errno " + std::to_string(errno) + "); ";
    }

#if defined(__aarch64__)
    // Exercise the assembly host ABI boundary with Bionic TLS untouched.
    switchruntime::Aarch64HostCalleeSaved boundary_snapshot{};
    std::uint64_t boundary_input = 41;
    const auto boundary_result =
        switchruntime::switchruntime_aarch64_host_boundary_probe(
            &boundary_snapshot, boundary_probe_callback, &boundary_input);
    report += (boundary_result == 42 && boundary_snapshot.sp != 0 &&
               (boundary_snapshot.sp & 15U) == 0)
        ? "AArch64 host ABI leaf-boundary probe: PASS. "
        : "AArch64 host ABI leaf-boundary probe: FAIL. ";

    // Populate the fixed host-side test stub only after RW was confirmed.
    constexpr std::uint32_t code[] = {0xD503245FU, 0x52800540U, 0xD65F03C0U};
    if (rw_ready) std::memcpy(mapping, code, sizeof(code));
#endif

    bool rx_ready = false;
    if (rw_ready && ::mprotect(mapping, static_cast<std::size_t>(page_size),
                               PROT_READ | PROT_EXEC) == 0) {
        rx_ready = true;
        report += "mprotect RX: OK. ";
    } else if (!rw_ready) {
        report += "mprotect RX: SKIPPED (RW restore failed). ";
    } else {
        report += "mprotect RX: FAILED (errno " + std::to_string(errno) + "). ";
    }

#if defined(__aarch64__)
    if (rx_ready && rw_ready) {
        // BTI c (hint on older cores), MOVZ W0,#42, RET.
        // This is a fixed host-side smoke-test stub, not guest code.
        __builtin___clear_cache(static_cast<char*>(mapping),
                                static_cast<char*>(mapping) + sizeof(code));
        using ProbeFunction = std::uint32_t (*)();
        const auto probe = reinterpret_cast<ProbeFunction>(mapping);
        const std::uint32_t result = probe();
        report += (result == 42U)
            ? "Host RX execution smoke test: PASS (returned 42). "
            : "Host RX execution smoke test: FAIL (unexpected return value). ";
    } else {
        report += "Host RX execution smoke test: SKIPPED (RX unavailable). ";
    }
#else
    report += "Host RX execution smoke test: SKIPPED (non-AArch64 build). ";
#endif

    if (::munmap(mapping, static_cast<std::size_t>(page_size)) == 0) {
        report += " Probe mapping released.";
    } else {
        report += " WARNING: probe munmap failed (errno " + std::to_string(errno) + ").";
    }

    // Capture host TPIDR_EL0 on the dedicated worker while it remains in
    // ordinary Bionic execution. This diagnostic never switches the register.
    switchruntime::GuestWorker worker;
    if (worker.start()) {
#if defined(__aarch64__)
        report += worker.host_thread_pointer() != 0
            ? "Dedicated worker host TPIDR_EL0 capture: PASS. "
            : "Dedicated worker host TPIDR_EL0 capture: FAIL (zero value). ";
#else
        report += "Dedicated worker host TPIDR_EL0 capture: SKIPPED (non-AArch64). ";
#endif
        std::atomic<bool> signal_probe_ok{false};
        std::atomic<bool> guest_tp_signal_probe_ok{false};
        std::atomic<unsigned> guest_entry_probe_status{static_cast<unsigned>(switchruntime::GuestEntryProbeStatus::Exception)};
        switchruntime::GuestEntryProbeDiagnostics guest_entry_diagnostics{};
        const bool signal_task_posted = worker.post([&signal_probe_ok, &guest_tp_signal_probe_ok, &guest_entry_probe_status, &guest_entry_diagnostics] {
            signal_probe_ok.store(switchruntime::run_host_signal_probe(),
                                  std::memory_order_release);
            guest_tp_signal_probe_ok.store(
                switchruntime::run_guest_tp_signal_probe(),
                std::memory_order_release);
            guest_entry_probe_status.store(
                static_cast<unsigned>(switchruntime::run_guest_entry_roundtrip_probe(
                    &guest_entry_diagnostics)),
                std::memory_order_release);
        });
        if (signal_task_posted) {
            worker.wait_idle();
            report += signal_probe_ok.load(std::memory_order_acquire)
                ? "Host SIGUSR2 alternate-stack/host-TLS probe: PASS. "
                : "Host SIGUSR2 alternate-stack/host-TLS probe: FAIL. ";
#if defined(__aarch64__)
            report += guest_tp_signal_probe_ok.load(std::memory_order_acquire)
                ? "AArch64 guest-TP signal trampoline roundtrip: PASS. "
                : "AArch64 guest-TP signal trampoline roundtrip: FAIL. ";
            const auto entry_status = static_cast<switchruntime::GuestEntryProbeStatus>(
                guest_entry_probe_status.load(std::memory_order_acquire));
            report += std::string("Controlled AArch64 guest trap/SVC/fault probe: ") +
                switchruntime::guest_entry_probe_status_name(entry_status) +
                " (general guest execution remains disabled). ";
            if (entry_status != switchruntime::GuestEntryProbeStatus::Pass) {
                report += "Guest-yield details: run_status=" +
                    std::to_string(guest_entry_diagnostics.run_status) +
                    " (0=Returned,1=Yielded,2=Faulted,3=InvalidTrap,4=SignalSetupFailed,5=SignalMaskFailed,6=InvalidInitialContext,7=TrapLimitExceeded,8=NotAarch64)" +
                    "; trap_kind=" + std::to_string(guest_entry_diagnostics.trap_kind) +
                    " (0=None,1=Yield,2=ServiceCall,3=SynchronousFault,4=InvalidTrap)" +
                    "; signal=" + std::to_string(guest_entry_diagnostics.signal_number) +
                    "; si_code=" + std::to_string(guest_entry_diagnostics.signal_code) +
                    "; trap_pc=0x" + [] (std::uint64_t v) { char b[17]{}; std::snprintf(b, sizeof(b), "%llx", static_cast<unsigned long long>(v)); return std::string(b); }(guest_entry_diagnostics.trap_pc) +
                    "; fault_address=0x" + [] (std::uint64_t v) { char b[17]{}; std::snprintf(b, sizeof(b), "%llx", static_cast<unsigned long long>(v)); return std::string(b); }(guest_entry_diagnostics.fault_address) +
                    "; guest_pc=0x" + [] (std::uint64_t v) { char b[17]{}; std::snprintf(b, sizeof(b), "%llx", static_cast<unsigned long long>(v)); return std::string(b); }(guest_entry_diagnostics.guest_pc) +
                    "; guest_lr=0x" + [] (std::uint64_t v) { char b[17]{}; std::snprintf(b, sizeof(b), "%llx", static_cast<unsigned long long>(v)); return std::string(b); }(guest_entry_diagnostics.guest_lr) +
                    "; guest_sp=0x" + [] (std::uint64_t v) { char b[17]{}; std::snprintf(b, sizeof(b), "%llx", static_cast<unsigned long long>(v)); return std::string(b); }(guest_entry_diagnostics.guest_sp) +
                    "; trap_count=" + std::to_string(guest_entry_diagnostics.trap_count) + ". ";
            }
#else
            report += "AArch64 guest-TP signal trampoline roundtrip: SKIPPED (non-AArch64). ";
            report += "Controlled AArch64 guest entry/return probe: SKIPPED (non-AArch64). ";
#endif
        } else {
            report += "Host SIGUSR2 alternate-stack/host-TLS probe: SKIPPED (worker queue). ";
            report += "AArch64 guest-TP signal trampoline roundtrip: SKIPPED (worker queue). ";
            report += "Controlled AArch64 guest entry/return probe: SKIPPED (worker queue). ";
        }
        worker.stop();
    } else {
        report += "Dedicated worker host TPIDR_EL0 capture: FAIL (worker startup). ";
    }

    // Verify the actual GuestMemory mapping strategy at the normal ET_DYN
    // base. This is a disposable host-side stub, never a Switch guest module.
    switchruntime::MemoryLedger guest_probe_ledger(
        static_cast<std::uint64_t>(page_size) * 2,
        static_cast<std::uint64_t>(page_size) * 2);
    switchruntime::GuestMemory guest_probe(guest_probe_ledger);
    constexpr std::uint64_t guest_probe_address = 0x40000000ULL;
    if (guest_probe.map(guest_probe_address, static_cast<std::size_t>(page_size),
                       switchruntime::GuestPermission::Read |
                       switchruntime::GuestPermission::Write)) {
        const auto* direct = guest_probe.host_address(
            guest_probe_address, sizeof(std::uint32_t),
            switchruntime::GuestPermission::Write);
        const bool identity = direct == reinterpret_cast<const void*>(
            static_cast<std::uintptr_t>(guest_probe_address));
        report += identity ? " Exact guest VA mapping: OK. "
                           : " Exact guest VA mapping: identity mismatch. ";
#if defined(__aarch64__)
        constexpr std::uint32_t guest_stub[] = {
            0xD503245FU, 0x52800540U, 0xD65F03C0U
        };
        if (identity &&
            guest_probe.write(guest_probe_address, guest_stub, sizeof(guest_stub)) &&
            guest_probe.protect(guest_probe_address,
                switchruntime::GuestPermission::Read |
                switchruntime::GuestPermission::Execute)) {
            __builtin___clear_cache(
                reinterpret_cast<char*>(static_cast<std::uintptr_t>(guest_probe_address)),
                reinterpret_cast<char*>(static_cast<std::uintptr_t>(guest_probe_address)) +
                    sizeof(guest_stub));
            using GuestAddressProbe = std::uint32_t (*)();
            const auto probe = reinterpret_cast<GuestAddressProbe>(
                static_cast<std::uintptr_t>(guest_probe_address));
            report += probe() == 42U
                ? "Exact guest-VA RX execution: PASS (returned 42). "
                : "Exact guest-VA RX execution: FAIL. ";
        } else {
            report += "Exact guest-VA RX execution: SKIPPED (write/protection failed). ";
        }
#else
        report += "Exact guest-VA RX execution: SKIPPED (non-AArch64 build). ";
#endif
    } else {
        report += "Exact guest VA mapping: UNAVAILABLE (address occupied or kernel rejected safe reservation). ";
    }
    return env->NewStringUTF(report.c_str());
}
