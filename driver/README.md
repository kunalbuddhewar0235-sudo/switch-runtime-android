# Peanut Native GPU — standalone driver workstream

This directory is a driver project, not an Android application and not the Switch emulator/runtime.

## Target
- Nothing Phone 3a (A059), Snapdragon 7s Gen 3, Adreno 810, Android 17/API 37, ARM64.
- Vulkan through a loader-compatible driver interface.
- Rust for new control-plane code; Mesa Turnip/Freedreno remains the GPU backend.

## Android deployment constraint
On a normal production Android device, the system Vulkan loader discovers the vendor driver through Android's hardware-module mechanism. A user-installed library cannot simply replace the system/vendor Vulkan driver for every app. Unrooted distribution therefore needs a supported custom loader or integration into the consuming application. System-wide replacement is a separate privileged/vendor-image deployment path.

## Current status
Backend build milestone complete: pinned upstream Mesa 26.3.2 Turnip/Freedreno was cross-built for Android ARM64 with KGSL enabled and its artifact uploaded by CI. The Rust ABI and resource ledger remain control-plane/model code only. This branch is not yet an integrated or device-validated Vulkan driver: it does not currently load the Mesa library, submit GPU work through the A059 KGSL kernel, or claim runtime Adreno 810 compatibility.

## Work sequence
1. Pin upstream Mesa 26.3.2 (commit `959338a325b2ef29977b68cd67fd34df39a97093`) and verify the upstream Adreno 810 device-table entry.
2. Build the unpatched Android ARM64 Turnip/Freedreno KGSL library reproducibly with NDK r30; record the source, toolchain and artifact checksum.
3. Integrate the library through a supported custom loader or consuming-app path and collect device enumeration evidence on the A059.
4. Compare the prior imported Turnip visual glitches/crashes against this clean pinned baseline before adding any downstream patch.
5. Validate KGSL memory mapping, UBWC, cache coherency, queue synchronization, Android native buffers and surface recreation.
6. Add Rust control-plane components only at stable, independently testable boundaries.
7. Tune only after correctness; preserve game-native resolution/FPS and do not force 90/120 FPS.

## Mesa build
The pinned Mesa 26.3.2 Android ARM64 Turnip/KGSL build completed successfully in CI run 50248277413, and the library plus metadata/checksum artifact was uploaded.
See [mesa/README.md](mesa/README.md). Run `bash driver/mesa/build-android-aarch64.sh` with Android NDK r30 installed and `ANDROID_NDK_ROOT` set. CI uploads the Android ARM64 `libvulkan_freedreno.so` and provenance/checksum metadata. This build artifact is not a system-HAL replacement or proof of device compatibility.

## nvdriver assessment and Rust resource ledger

The assessment is in [NVDRIVER_ASSESSMENT.md](NVDRIVER_ASSESSMENT.md). Its transferable lessons are generation-tagged owner-scoped handles, deferred retirement after a completion epoch, conservative memory-budget accounting, explicit lock/callback boundaries, and tiered hardware evidence. NVIDIA-only MMIO, BAR, GSP-RM, RMAPI, UVM, PFIFO, and NVIDIA MMU details are deliberately excluded.

The Rust crate remains a diagnostic ABI bootstrap, not an ICD and not linked to Mesa. Its resource ledger is a host-testable metadata model only: it does not allocate GPU pages, own Vulkan objects, issue KGSL ioctls, or replace Turnip's memory manager. The future adapter must map real queue/fence completion to the ledger's logical epoch and use actual Vulkan/Android memory-budget values.

Run cargo fmt --manifest-path driver/Cargo.toml -- --check, cargo test --manifest-path driver/Cargo.toml --all-targets, and cargo clippy --manifest-path driver/Cargo.toml --all-targets -- -D warnings.