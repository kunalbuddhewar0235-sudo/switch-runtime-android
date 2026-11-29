# Hybrid native-first translation architecture

## Core rule

**Use native host execution wherever it is compatible. Translate only the parts that cannot run correctly or efficiently as native Android/ARM64/Vulkan operations.** This is not a Nintendo Switch console emulator. Do not implement a full guest CPU interpreter or recreate a complete Horizon OS virtual machine.

## Execution decision policy

For every guest operation, apply this order:

1. **Native pass-through:** use host AArch64 instructions, Android APIs, memory, or Vulkan directly when instruction semantics, ABI, permissions, layouts, synchronization, and lifecycle behavior match.
2. **Thin compatibility bridge:** use a small thunk/wrapper for calling-convention differences, handle conversion, syscall/service boundaries, callbacks, or error-code translation.
3. **Targeted translation:** translate only the incompatible instruction sequence, data format, GPU command, shader operation, or synchronization primitive that has no safe native equivalent.
4. **Reject unsupported behavior clearly:** never silently reinterpret unsupported operations or claim compatibility without tests.

Do not add a translator merely because the guest originated on Switch. Measure and document the incompatibility first.

## Subsystems

### CPU and ABI

The target is AArch64, as are Switch ARM64 game binaries. Compatible guest code should execute natively on the host CPU. The runtime must handle loader/relocation details and establish the required register, stack, TLS, exception, and calling-convention state. Intercept guest system-call/service boundaries and bridge them to host implementations. A code cache or instruction translator is a fallback for proven incompatibilities only, not the default execution engine.

### OS/API compatibility

Use Android-native threads, synchronization, file descriptors, memory mappings, and lifecycle facilities where their semantics are sufficient. Add narrow compatibility shims only where guest expectations differ. Do not reproduce the complete Horizon kernel or service ecosystem unless a concrete required interface cannot be bridged.

### Graphics

Adreno 810 cannot natively execute NVIDIA Maxwell/NVN command streams or shader binaries. This is the primary translation-heavy subsystem:
- Decode NVN command buffers and relevant Maxwell state.
- Map compatible resources directly to Vulkan; convert layouts/formats only when necessary.
- Translate Maxwell shader programs to Vulkan-compatible shader/pipeline representations.
- Map fences, barriers, queues, and presentation to Vulkan synchronization.
- Avoid full hardware-device emulation; preserve guest-visible behavior through a translation layer.

### Memory

Use direct host allocations for compatible guest buffers. Add guest virtual-address bookkeeping, aliasing, staging, or format conversion only when required by guest-visible semantics or Vulkan constraints. Every mapping must have explicit ownership, lifetime, synchronization, and failure cleanup.

The initial ledger has two accounting classes: guest allocations (maximum 4 GiB) and runtime allocations (shared remaining capacity under a 5 GiB total ceiling). This is application-level accounting, not a kernel-enforced physical RAM reservation. Vulkan driver-private allocations and Android system memory are not fully controlled by this ledger.

## Current implementation

- Android/Kotlin shell and JNI bridge.
- C++20 native library.
- Memory ledger and basic host-backed guest buffer region manager with bounds/permission checks.
- No CPU interpreter in the build.
- Native-first guest execution/ABI bridge, targeted CPU translation, Android compatibility shims, NVN/Maxwell translation, and Vulkan renderer are not implemented yet.

## Engineering rules

- Native first; bridge second; translate only when necessary.
- Never build an instruction-by-instruction CPU interpreter as the default.
- Keep ABI/service compatibility separate from CPU execution.
- Graphics command/shader translation is required for Maxwell/NVN-to-Adreno compatibility.
- Avoid unnecessary copies and conversions; use direct host/Vulkan resources when safe.
- Do not claim game compatibility until validated on the target device with reproducible tests.
