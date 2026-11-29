#include <jni.h>
#include "memory_ledger.hpp"
#include "native_abi.hpp"
#include "vulkan_backend.hpp"

#include <string>
#include <cerrno>
#include <sys/mman.h>
#include <unistd.h>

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

    if (::mprotect(mapping, static_cast<std::size_t>(page_size),
                   PROT_READ | PROT_WRITE) == 0) {
        report += "mprotect RW restore: OK; ";
    } else {
        report += "mprotect RW restore: FAILED (errno " + std::to_string(errno) + "); ";
    }

    if (::mprotect(mapping, static_cast<std::size_t>(page_size),
                   PROT_READ | PROT_EXEC) == 0) {
        report += "mprotect RX: OK (permission transition only; code was not executed).";
    } else {
        report += "mprotect RX: FAILED (errno " + std::to_string(errno) + ").";
    }

    if (::munmap(mapping, static_cast<std::size_t>(page_size)) == 0) {
        report += " Probe mapping released.";
    } else {
        report += " WARNING: probe munmap failed (errno " + std::to_string(errno) + ").";
    }
    return env->NewStringUTF(report.c_str());
}
