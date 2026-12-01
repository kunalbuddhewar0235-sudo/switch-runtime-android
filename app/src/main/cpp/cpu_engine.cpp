#include "cpu_engine.hpp"

#include <sstream>

namespace switchruntime {

CpuEngineDecision select_cpu_backend(const CpuEngineCapabilities& c) {
    if (!c.guest_aarch64) {
        return {CpuBackend::None, "Only AArch64 guest code is supported."};
    }

    if (c.host_aarch64 && c.native_context_switch &&
        c.guest_tls_isolation && c.syscall_bridge) {
        return {CpuBackend::NativeAarch64,
                "Native AArch64 execution prerequisites are satisfied."};
    }

    if (c.dynarmic_available) {
        return {CpuBackend::Dynarmic,
                "Native execution is not safe; use the Dynarmic fallback."};
    }

    if (!c.host_aarch64) {
        return {CpuBackend::None,
                "Host CPU is not AArch64 and Dynarmic is not available."};
    }
    if (!c.native_context_switch) {
        return {CpuBackend::None,
                "Native guest register/stack context switching is not implemented."};
    }
    if (!c.guest_tls_isolation) {
        return {CpuBackend::None,
                "Guest TLS isolation is not implemented; Android thread-local state must not be modified."};
    }
    return {CpuBackend::None,
            "Required guest syscall/exception bridges are not ready."};
}

CpuEngineCapabilities probe_cpu_engine_capabilities() {
    CpuEngineCapabilities c{};
#if defined(__aarch64__)
    c.host_aarch64 = true;
#endif
    c.guest_aarch64 = true;

    // Deliberately remain false until a reviewed context-switch trampoline,
    // guest TLS virtualization, and syscall/exception boundary exist.
    c.native_context_switch = false;
    c.guest_tls_isolation = false;
    c.syscall_bridge = false;

#if defined(SWITCHRUNTIME_DYNARMIC_ENABLED) && SWITCHRUNTIME_DYNARMIC_ENABLED
    c.dynarmic_available = true;
#endif
    return c;
}

std::string cpu_engine_status() {
    const auto c = probe_cpu_engine_capabilities();
    const auto decision = select_cpu_backend(c);
    std::ostringstream out;
    out << "CPU backend: ";
    switch (decision.backend) {
        case CpuBackend::NativeAarch64: out << "Native AArch64"; break;
        case CpuBackend::Dynarmic: out << "Dynarmic"; break;
        case CpuBackend::None: out << "none (guest entry disabled)"; break;
    }
    out << ". " << decision.reason;
    out << " Dynarmic integration: "
        << (c.dynarmic_available ? "compiled in." : "not linked yet.");
    return out.str();
}

} // namespace switchruntime
