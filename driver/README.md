# Peanut Native GPU — standalone driver workstream

This directory is a driver project, not an Android application and not the Switch emulator/runtime.

## Target
- Nothing Phone 3a (A059), Snapdragon 7s Gen 3, Adreno 810, Android 17/API 37, ARM64.
- Vulkan through a loader-compatible driver interface.
- Rust for new control-plane code; Mesa Turnip/Freedreno remains the GPU backend.

## Android deployment constraint
On a normal production Android device, the system Vulkan loader discovers the vendor driver through Android's hardware-module mechanism. A user-installed library cannot simply replace the system/vendor Vulkan driver for every app. Unrooted distribution therefore needs a supported custom loader or integration into the consuming application. System-wide replacement is a separate privileged/vendor-image deployment path.

## Current status
Architecture/bootstrap only — not a functioning Vulkan driver. This branch does not advertise a Vulkan ICD, submit GPU commands, allocate KGSL memory, or claim Adreno 810 compatibility.

## Work sequence
1. Audit the exact Mesa revision and Adreno 810 device definition, compiler, KGSL, UBWC, cache-coherency and synchronization paths.
2. Establish a reproducible Android ARM64 Mesa/Turnip build and run loader/device enumeration on the A059.
3. Compare the prior imported Turnip build failures against a clean, pinned Mesa baseline.
4. Add Rust control-plane components only at stable, independently testable boundaries.
5. Validate resource lifetime, queue synchronization, memory pressure, surface recreation, device loss and long-duration stability.
6. Tune only after correctness; preserve game-native resolution/FPS and do not force 90/120 FPS.

## Build
The dependency-free Rust crate is an ABI bootstrap, not an ICD and not linked to Mesa. Run cargo test --manifest-path driver/Cargo.toml and cargo clippy --manifest-path driver/Cargo.toml --all-targets -- -D warnings.