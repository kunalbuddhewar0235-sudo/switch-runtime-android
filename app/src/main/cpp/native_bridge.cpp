#include <jni.h>
#include "memory_ledger.hpp"
#include "native_abi.hpp"
#include "vulkan_backend.hpp"

#include <string>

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
