#include "cpu_engine.hpp"

#include <cassert>

int main() {
    using namespace switchruntime;

    CpuEngineCapabilities ready{};
    ready.host_aarch64 = true;
    ready.guest_aarch64 = true;
    ready.native_context_switch = true;
    ready.guest_tls_isolation = true;
    ready.syscall_bridge = true;
    ready.dynarmic_available = true;
    assert(select_cpu_backend(ready).backend == CpuBackend::NativeAarch64);

    ready.native_context_switch = false;
    assert(select_cpu_backend(ready).backend == CpuBackend::Dynarmic);

    ready.dynarmic_available = false;
    assert(select_cpu_backend(ready).backend == CpuBackend::None);

    ready.native_context_switch = true;
    ready.guest_tls_isolation = false;
    assert(select_cpu_backend(ready).backend == CpuBackend::None);

    ready.dynarmic_available = true;
    assert(select_cpu_backend(ready).backend == CpuBackend::Dynarmic);

    ready.guest_aarch64 = false;
    assert(select_cpu_backend(ready).backend == CpuBackend::None);
    return 0;
}
