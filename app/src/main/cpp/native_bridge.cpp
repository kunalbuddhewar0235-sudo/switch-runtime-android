#include <jni.h>
#include "memory_ledger.hpp"
#include "guest_memory.hpp"
#include "native_abi.hpp"
#include "vulkan_backend.hpp"

#include <string>
#include <cerrno>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <atomic>

namespace {
switchruntime::MemoryLedger ledger;
std::atomic<std::uint64_t> controller_buttons{0};
std::atomic<float> controller_left_x{0.0f};
std::atomic<float> controller_left_y{0.0f};
std::atomic<float> controller_right_x{0.0f};
std::atomic<float> controller_right_y{0.0f};
std::atomic<std::uint64_t> controller_sequence{0};
}


extern "C" JNIEXPORT void JNICALL
Java_dev_switchruntime_MainActivity_nativeSubmitControllerState(
    JNIEnv*, jobject, jlong buttons, jfloat left_x, jfloat left_y,
    jfloat right_x, jfloat right_y) {
    controller_buttons.store(static_cast<std::uint64_t>(buttons), std::memory_order_relaxed);
    controller_left_x.store(left_x, std::memory_order_relaxed);
    controller_left_y.store(left_y, std::memory_order_relaxed);
    controller_right_x.store(right_x, std::memory_order_relaxed);
    controller_right_y.store(right_y, std::memory_order_relaxed);
    controller_sequence.fetch_add(1, std::memory_order_release);
}

extern "C" JNIEXPORT jstring JNICALL
Java_dev_switchruntime_MainActivity_nativeControllerInputStatus(JNIEnv* env, jobject) {
    const auto sequence = controller_sequence.load(std::memory_order_acquire);
    const auto buttons = controller_buttons.load(std::memory_order_relaxed);
    const std::string status =
        "JNI input bridge: active; sequence=" + std::to_string(sequence) +
        "; button_mask=0x" + [&]() {
            char buffer[32]{};
            std::snprintf(buffer, sizeof(buffer), "%llx",
                static_cast<unsigned long long>(buttons));
            return std::string(buffer);
        }() +
        "; left=(" + std::to_string(controller_left_x.load()) + "," +
        std::to_string(controller_left_y.load()) + ")" +
        "; right=(" + std::to_string(controller_right_x.load()) + "," +
        std::to_string(controller_right_y.load()) + "). Guest input consumer is not connected.";
    return env->NewStringUTF(status.c_str());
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
        bool identity = false;
        {
            const auto direct = guest_probe.host_address_lease(
                guest_probe_address, sizeof(std::uint32_t),
                switchruntime::GuestPermission::Write);
            identity = direct && direct.get() == reinterpret_cast<const void*>(
                static_cast<std::uintptr_t>(guest_probe_address));
        } // Release the memory lease before write()/protect() acquire the mutex.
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
