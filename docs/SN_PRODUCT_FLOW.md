# SN Product Flow

## Product model

SN is a single Android application that manages separately versioned translation-layer packages. Users should not need to open a second emulator app or manually launch individual runtime components.

## Screens

- **Library:** imported game entries, cover metadata, runtime assignment, and Play state.
- **Runtime Manager:** installed runtime versions, import, validation status, active version, update, and rollback.
- **Compatibility:** device ABI, Vulkan driver/device, firmware and key presence, required services, and known blockers.
- **Settings:** graphics backend, CPU policy, storage locations, logging, and thermal/frame-time telemetry.

## Launch pipeline

`Library → profile validation → runtime selection → game/module loader → Horizon service host → CPU backend + graphics backend → Android Surface`.

A launch request creates a per-game session with a pinned runtime version. Updating a runtime must not silently change an existing profile. The session owns its guest memory, worker threads, service state, Vulkan resources, audio stream, and logs.

## Safety gates

- Imported packages are inert until explicit activation is implemented and audited.
- Native AArch64 execution stays disabled while the guest/host context and trap boundary is unvalidated.
- Unknown Horizon service calls fail closed.
- Graphics launch remains disabled until NVN command decoding, Maxwell shader translation, Vulkan rendering, and presentation exist.
- Never report a game as playable based only on APK installation or Vulkan capability discovery.

## First implementation slice

The Android app gains a Runtime Manager entry point and a secure ZIP importer. It reports installed bundles and explains that activation/Play are not yet available. The importer is deliberately independent of the native runtime so package management can be developed and tested without enabling unsafe guest execution.
