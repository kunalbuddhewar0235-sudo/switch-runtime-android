# Peanut Native GPU Rust crate

This crate is the Rust-owned policy and safety foundation for the Switch graphics path.

- device.rs validates Qualcomm Vulkan device and exact native display extent.
- frame_pacer.rs provides drift-resistant native 30/60 FPS deadline planning.
- memory.rs provides checked guest GPU address ranges and thread-safe accounting tokens.
- ffi.rs exposes the versioned C ABI declared by include/peanut_native_gpu.h.

The crate currently builds as rlib and staticlib. It is not linked into the Android APK yet. The C++ Vulkan probe remains the active discovery path until the Android NDK static-library link is proven in CI.

Run the workspace formatting, Clippy and tests from the repository root. See ../../docs/PEANUT_NATIVE_GPU_RUST_RUNTIME.md for the integration sequence.
