# Translation runtime architecture

## Non-goal: console emulation

This project is a translation and compatibility layer, not a Nintendo Switch emulator. It will not implement a guest CPU interpreter or recreate a complete Horizon OS virtual machine. The goal is to bridge guest ABI/services and translate guest graphics work into Android-native operations.

## Translation pipeline

1. **Guest entry and ABI bridge:** establish calling conventions, register/context handoff, relocations, exception boundaries, and syscall/service interception.
2. **ARM64 execution:** exploit the fact that the target Android device is also AArch64. Execute compatible guest code natively where safe; translate or bridge only incompatible ABI and privileged/system boundaries. A code cache or instruction translator must be justified by measured incompatibilities, not added as a CPU emulator.
3. **Service compatibility:** implement narrow host-backed shims for only the services actually required by translated workloads. Do not recreate the whole Horizon kernel.
4. **Graphics translation:** decode guest NVN command streams and Maxwell state, then translate resources, shaders, pipelines, barriers, fences, and presentation to Vulkan.
5. **Memory translation:** map guest-visible buffer/resource ranges to host allocations and Vulkan memory with explicit lifetime, aliasing, synchronization, and accounting.

## Memory policy

The initial ledger has two accounting classes: guest allocations (maximum 4 GiB) and runtime allocations (shared remaining capacity under a 5 GiB total ceiling). Reservations and releases are mutex-protected. This is an application-level accounting policy, not a kernel-enforced physical RAM reservation. Vulkan driver-private allocations and Android system memory are not fully controlled by this ledger.

## Current implementation

- Android/Kotlin shell and JNI bridge.
- C++20 native library.
- Memory ledger and basic host-backed guest buffer region manager with bounds/permission checks.
- No CPU interpreter is included in the build.
- No ARM64 translation backend, ABI bridge, NVN decoder, Maxwell shader translator, or Vulkan rendering backend is implemented yet.

## Engineering rules

- Prefer native AArch64 execution for compatible code; do not build an instruction-by-instruction interpreter.
- Keep guest ABI/system-service compatibility separate from CPU execution.
- Translate graphics commands and shader semantics into Vulkan; do not attempt to emulate a complete Switch GPU device.
- Every memory/resource mapping must have explicit ownership, lifetime, synchronization, and failure cleanup.
- Do not claim game compatibility until validated on the target device with reproducible tests.
