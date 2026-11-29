#include <jni.h>
#include "memory_ledger.hpp"
#include "native_abi.hpp"
#include "vulkan_backend.hpp"

#include <string>
#include <cerrno>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdint>
#include <cstring>

namespace {
switchruntime::MemoryLedger ledger;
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
    constexpr char status[] = "ELF64/AArch64 validation, PT_LOAD mapping, and AArch64 RELATIVE RELA relocations and zero-filled TLS template preparation: implemented. Per-thread TLS block allocation, guest TPIDR setup, symbol-based relocations, syscall bridges, and guest entry execution: not yet enabled.";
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
    return env->NewStringUTF(report.c_str());
}
