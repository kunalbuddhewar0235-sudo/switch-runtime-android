#pragma once

#include <cstdint>

namespace switchruntime {

enum class CpuExecutionBackend : std::uint8_t {
    Disabled,
    NativeAarch64,
    DynarmicJit
};

// Capability evidence must be supplied by runtime probes and module analysis.
// Defaults intentionally fail closed: an unproven capability never enables
// guest execution.
struct CpuBackendCapabilities final {
    bool host_aarch64 = false;
    bool guest_aarch64 = false;
    bool module_validated = false;
    bool native_abi_compatible = false;
    bool native_tls_supported = false;
    bool native_signal_boundary_supported = false;
    bool native_service_bridge_supported = false;
    bool dynarmic_available = false;
    bool jit_module_supported = false;
    bool jit_tls_supported = false;
    bool jit_service_bridge_supported = false;
};

struct CpuBackendDecision final {
    CpuExecutionBackend backend = CpuExecutionBackend::Disabled;
    const char* reason = "execution disabled: required capabilities are unverified";
};

constexpr CpuBackendDecision select_cpu_backend(
    const CpuBackendCapabilities& caps) noexcept {
    if (!caps.module_validated) {
        return {CpuExecutionBackend::Disabled,
                "execution disabled: guest module validation is incomplete"};
    }

    if (caps.host_aarch64 && caps.guest_aarch64 &&
        caps.native_abi_compatible && caps.native_tls_supported &&
        caps.native_signal_boundary_supported &&
        caps.native_service_bridge_supported) {
        return {CpuExecutionBackend::NativeAarch64,
                "native AArch64 selected: all native safety gates passed"};
    }

    if (caps.dynarmic_available && caps.jit_module_supported &&
        caps.jit_tls_supported && caps.jit_service_bridge_supported) {
        return {CpuExecutionBackend::DynarmicJit,
                "Dynarmic JIT selected: native execution requirements not met"};
    }

    return {CpuExecutionBackend::Disabled,
            "execution disabled: neither native nor JIT safety gates passed"};
}

} // namespace switchruntime
