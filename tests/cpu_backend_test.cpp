#include "../app/src/main/cpp/cpu_backend.hpp"

#include <cassert>

int main() {
    using namespace switchruntime;

    CpuBackendCapabilities caps{};
    assert(select_cpu_backend(caps).backend == CpuExecutionBackend::Disabled);

    caps.module_validated = true;
    assert(select_cpu_backend(caps).backend == CpuExecutionBackend::Disabled);

    // Native path wins when every native safety gate is proven.
    caps.host_aarch64 = true;
    caps.guest_aarch64 = true;
    caps.native_abi_compatible = true;
    caps.native_tls_supported = true;
    caps.native_signal_boundary_supported = true;
    caps.native_service_bridge_supported = true;
    caps.dynarmic_available = true;
    caps.jit_module_supported = true;
    caps.jit_tls_supported = true;
    caps.jit_service_bridge_supported = true;
    assert(select_cpu_backend(caps).backend == CpuExecutionBackend::NativeAarch64);

    // A missing native gate may use JIT only when all JIT gates are proven.
    caps.native_signal_boundary_supported = false;
    assert(select_cpu_backend(caps).backend == CpuExecutionBackend::DynarmicJit);

    caps.jit_service_bridge_supported = false;
    assert(select_cpu_backend(caps).backend == CpuExecutionBackend::Disabled);

    // An unvalidated module must never execute, even if all backends exist.
    caps.module_validated = false;
    caps.jit_service_bridge_supported = true;
    assert(select_cpu_backend(caps).backend == CpuExecutionBackend::Disabled);
    return 0;
}
