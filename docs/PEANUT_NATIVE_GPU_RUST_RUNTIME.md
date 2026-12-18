# Peanut Native GPU: Rust runtime foundation

This is the first isolated Rust graphics-runtime milestone in
switch-runtime-android. It does not touch the separate Atmosphère repository.

## Why Rust

Rust is being introduced as a native ARM64 userspace subsystem, not as a
replacement for Android's Qualcomm KGSL kernel driver, GPU firmware, or Vulkan
loader. The library is built as both an rlib and staticlib, and exposes a
small C ABI so the existing C++20 JNI/native layer can adopt it incrementally.

## Implemented in this milestone

- A stable C ABI version function and a native frame-period query.
- Explicit 30 FPS and 60 FPS targets only. Unsupported values (including 90
  and 120) are rejected; the library never raises a game's requested rate.
- Drift-resistant frame scheduling using caller-supplied monotonic nanoseconds.
  Late frames skip expired slots rather than building a backlog.
- Checked guest GPU virtual-address ranges with overflow rejection.
- A concurrent atomic GPU memory accounting budget with RAII reservations.
  This tracks application allocations; it does not reserve physical RAM or
  allocate Vulkan device memory.
- Adreno/Qualcomm target validation that retains the supplied display extent
  exactly, requires a graphics queue, and rejects unsupported extents rather
  than silently downscaling.
- Host unit tests, formatting/lint checks, and Android ARM64 cross-target type
  checking in GitHub Actions.

## Current boundary and limitations

The existing C++ Vulkan probe remains the active Android Vulkan discovery path.
This Rust milestone is not yet linked into the APK and does not yet create
Vulkan objects, submit command buffers, translate NVN commands, decode Maxwell
packets, compile Switch shaders, or present game frames. Those operations must
be integrated and validated in subsequent commits. In particular, no
undocumented Maxwell packet layout or guest GPU page-table format is guessed.

## Next integration sequence

1. Pass the existing C++ Vulkan physical-device and queue snapshot through the
   versioned C ABI and test the boundary.
2. Build and link the Rust static library for aarch64-linux-android through the
   repository's Android NDK/CMake pipeline; keep a tested C++ fallback
   until the Rust-linked APK passes.
3. Introduce Vulkan instance/device/resource ownership in Rust, preserving
   Android's system Vulkan loader and the Qualcomm kernel driver.
4. Implement evidence-backed Maxwell command decoding and NVN state mapping.
5. Add shader translation, pipeline caching, synchronization and presentation.
6. Validate native-resolution frame pacing and sustained 30/60 FPS behaviour
   on Nothing Phone 3a (A059). Performance targets are goals, not guarantees.

## Build and test locally

Run these commands from the repository root:

    cargo fmt --all -- --check
    cargo clippy --workspace --all-targets --locked -- -D warnings
    cargo test --workspace --locked
    cargo check --workspace --target aarch64-linux-android --locked
