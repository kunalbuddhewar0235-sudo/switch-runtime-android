# Switch Translation Runtime for Android

An independent Android runtime targeting ARM64 Android devices with Vulkan-capable Adreno GPUs. Built from scratch; not based on Peanuts Native.

## Core policy: native first, translate only when required

This is a hybrid compatibility/translation runtime, not a console emulator.

- **CPU execution:** Run compatible AArch64 guest code directly on the host CPU whenever its instruction set, calling convention, memory assumptions, and execution context permit. Do not translate code that can safely run natively. Add a narrowly scoped translator or thunk only for genuinely incompatible instructions, ABI transitions, relocations, exception behavior, or privileged/system boundaries. Never use an instruction-by-instruction interpreter as the default execution path.
- **System/API boundary:** Use native Android facilities where semantics match. Provide small compatibility shims only for guest OS calls, services, synchronization, or lifecycle behavior that Android does not provide compatibly. Do not recreate a complete Horizon OS.
- **Graphics:** Translate Switch NVN/Maxwell graphics commands, GPU state, and shaders to Vulkan because the target Adreno GPU does not natively execute NVIDIA Maxwell/NVN workloads. Keep command/resource translation as direct and low-overhead as possible.
- **Memory:** Use host allocations and Vulkan memory directly where layout and semantics are compatible. Add guest address mapping, format conversion, alias handling, or staging only where required. Track ownership and lifetime. The current ledger is application accounting, not a physical RAM reservation.
- **Frame pacing:** Preserve game-requested frame timing. Dynamic resolution scaling is applied only when telemetry demonstrates that it is needed; no arbitrary FPS unlocker.

## Target device

- Nothing Phone 3a
- Qualcomm Snapdragon 7s Gen 3 / Adreno 810
- Android ARM64
- Vulkan backend

## Current status

Early foundation only: Android shell, JNI boundary, native memory ledger, and host-backed guest buffer region manager. No working guest ABI bridge, CPU compatibility translator, NVN/Maxwell-to-Vulkan translator, Vulkan renderer, game loader, or playable title is available yet.

## Build

Open in Android Studio or run:

```bash
gradle :app:assembleDebug
```

Requires Android SDK 35 and NDK 27.2.12479018.

## Roadmap

1. Stabilize Android/JNI and memory accounting.
2. Implement native-first AArch64 guest entry and ABI compatibility; identify exact incompatibilities before writing any translator.
3. Add only required translation thunks/code-cache paths for incompatible boundaries, with native execution as the default.
4. Implement narrow Android-backed compatibility shims for required guest OS/API calls.
5. Implement NVN command decoding and Maxwell GPU-state/shader translation to Vulkan.
6. Map compatible guest buffers directly; implement conversion, aliasing, fences, barriers, and staging only where required.
7. Add telemetry-driven DRS and game-owned frame pacing.
8. Add legally sourced content/container handling only as required by the runtime.
9. Validate on Adreno 810 with reproducible tests before making compatibility claims.

Firmware and cryptographic keys are not distributed by this project. Any content support must respect the user's legal rights.
