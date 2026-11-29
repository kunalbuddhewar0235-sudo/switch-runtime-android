#include <jni.h>
#include "memory_ledger.hpp"

#include <string>

namespace {
switchruntime::MemoryLedger ledger;
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeRuntimeVersion(JNIEnv* env, jobject) {
    constexpr char version[] = "C++20 core / ARM64 Android";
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
        " MiB. This is an application ledger, not a kernel RAM reservation.";
    return env->NewStringUTF(summary.c_str());
}
