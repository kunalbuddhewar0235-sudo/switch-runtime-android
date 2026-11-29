# Switch Translation Runtime for Android

An independent Android translation runtime targeting ARM64 Android devices with Vulkan-capable Adreno GPUs. This repository is built from scratch and is not based on Peanuts Native.

## Scope: translation, not emulation

The project will not emulate a Nintendo Switch CPU or recreate Horizon OS as a virtual console. Its purpose is to translate guest-facing interfaces and graphics work into native Android/ARM64/Vulkan operations:

- **CPU path:** use the host's ARM64 execution capabilities where compatible, with translation/bridging for guest ABI, relocations, system calls, and unsupported execution boundaries. No instruction-by-instruction CPU interpreter.
- **Graphics path:** translate NVN-style guest graphics commands and Maxwell GPU state/shaders into Vulkan resources, pipelines, synchronization, and presentation.
- **OS/API path:** implement only the compatibility shims and service bridges required to connect translated workloads to Android. No full Horizon OS emulator.
- **Memory path:** map and account guest-visible buffers and GPU resources, including explicit ownership and synchronization. The current ledger is application accounting, not a physical RAM reservation.
- **Frame path:** dynamic resolution scaling will use measured frame/GPU timings; frame pacing follows game-requested timing, without an arbitrary FPS unlocker.

## Target device

- Nothing Phone 3a
- Qualcomm Snapdragon 7s Gen 3 / Adreno 810
- Android ARM64
- Vulkan backend

## Current status

Early foundation only: Android shell, JNI boundary, native memory ledger, and host-backed guest buffer region manager. The previous experimental ARM64 instruction interpreter has been removed from the build because it does not match the translation-only design. No working CPU translation backend, NVN/Maxwell-to-Vulkan translator, game loader, or playable title is currently available.

## Build

Open in Android Studio or run:

```bash
gradle :app:assembleDebug
```

Requires Android SDK 35 and NDK 27.2.12479018.

## Roadmap

1. Stabilize Android/JNI and memory accounting.
2. Define guest ABI and native ARM64 execution/translation boundary.
3. Implement code-cache, relocation, exception, and syscall/compatibility bridges without an instruction interpreter.
4. Implement guest graphics command decoding and NVN-to-Vulkan state/resource translation.
5. Implement Maxwell shader translation to Vulkan shader/pipeline representations.
6. Add guest/host resource aliasing, fences, barriers, and queue ordering.
7. Add telemetry-driven dynamic resolution scaling and game-owned frame pacing.
8. Add legally sourced content/container parsing and user-provided keys/firmware handling only if required by the translation pipeline.
9. Validate on Adreno 810 with targeted translation tests before any compatibility claims.

Firmware and cryptographic keys are not distributed by this project. Any content support must respect the user's legal rights.
