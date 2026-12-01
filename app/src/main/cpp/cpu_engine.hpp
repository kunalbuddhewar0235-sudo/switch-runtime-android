#pragma once

#include <string>

namespace switchruntime {

enum class CpuBackend {
    None,
    NativeAarch64,
    Dynarmic
};

struct CpuEngineCapabilities {
    bool host_aarch64 = false;
    bool guest_aarch64 = true;
    bool native_context_switch = false;
    bool guest_tls_isolation = false;
    bool syscall_bridge = false;
    bool dynarmic_available = false;
};

struct CpuEngineDecision {
    CpuBackend backend = CpuBackend::None;
    std::string reason;
};

// Pure policy function: safe to test without executing guest instructions.
CpuEngineDecision select_cpu_backend(const CpuEngineCapabilities& capabilities);

// Reports compile-time/runtime capabilities. This function never executes guest code.
CpuEngineCapabilities probe_cpu_engine_capabilities();
std::string cpu_engine_status();

} // namespace switchruntime
