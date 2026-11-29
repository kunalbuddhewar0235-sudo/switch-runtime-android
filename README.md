# Switch Runtime Android

An independent Android research runtime targeting ARM64 Android devices with Vulkan-capable Adreno GPUs. This repository is **not based on Peanuts Native** and does not vendor or link its code.

## Current status

This is an early engineering foundation, not a playable Nintendo Switch emulator. The initial milestone establishes an Android app, JNI boundary, native guest-memory accounting, and CI build. CPU execution, Horizon services, NVN translation, shader translation, content decryption, and game compatibility are not implemented yet.

## Target device

- Nothing Phone 3a
- Qualcomm Snapdragon 7s Gen 3 / Adreno 810
- Android ARM64
- Vulkan backend (capability detection first; rendering backend follows)

## Design

- Android/Kotlin shell for library, permissions, diagnostics, and lifecycle.
- C++20 native runtime behind a small JNI boundary.
- Guest-memory ledger with a configurable 5 GiB accounting ceiling and a 4 GiB guest allocation sub-budget. This is an application allocation policy, **not** an Android kernel-enforced physical-RAM reservation.
- Separate modules planned for ARM64 execution, Horizon service emulation, guest address space, NVN command processing, Maxwell shader translation, Vulkan execution, and content management.
- Dynamic resolution scaling will be implemented only after frame-time and render-target telemetry exist.
- Frame pacing will follow game-requested timing; no arbitrary FPS unlocker is planned.

## Build

Open this project in Android Studio or run:

```bash
gradle :app:assembleDebug
```

Requires Android SDK 35 and NDK 27.2.12479018 (Gradle can install the configured NDK).

## Roadmap

1. Android/JNI foundation and tested memory ledger.
2. Initial guest virtual memory regions, permissions, bounds checks, and allocation accounting.
3. Initial ARM64 interpreter subset (MOVZ, ADD/SUB immediate, B, RET, NOP, SVC and BRK); BL is explicitly rejected until link-register behavior is implemented. Not a complete CPU implementation.
4. Expand ARM64 instruction coverage, ABI, exceptions, and context switching.
4. Horizon kernel and service interfaces.
5. NVN command stream and Maxwell GPU state model.
6. Maxwell shader translation and Vulkan resource/pipeline backend.
7. DRS driven by measured GPU/frame timings.
8. NSP/XCI/NCZ parsing, user-supplied keys/firmware, updates, and DLC.
9. Device validation, thermal stability, and per-title compatibility testing.

Firmware and cryptographic keys are not distributed by this project. Users must supply content they are legally entitled to use.
