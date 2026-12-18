# Driver architecture and trust boundaries

## Layers
Vulkan application / Switch runtime
→ Vulkan loader boundary
→ Mesa Turnip Vulkan ICD (C)
→ Freedreno compiler + winsys
→ Android KGSL ioctls
→ Qualcomm kernel driver + firmware
→ Adreno 810

Switch-specific NVN/Maxwell-to-Vulkan translation belongs in the Switch runtime, not this generic GPU driver. This driver must not parse NSP/XCI, implement Horizon services, or own guest CPU execution.

## Rust's role
Rust is suitable for independently testable control-plane code: configuration validation, capability policy, structured diagnostics, lifetime-safe handles around an existing backend, and test harnesses. It must not duplicate Mesa's Vulkan dispatch, NIR shader compiler, Freedreno command-stream encoding, or undocumented KGSL ABI.

The Rust crate exposes a narrow, versioned C ABI with no Rust-owned pointers crossing the boundary. The current ABI is diagnostic/bootstrap only.

## Backend requirements
- Pin Mesa and all downstream patches.
- Confirm an explicit Adreno 810 device definition and compiler path.
- Verify firmware compatibility, KGSL ioctl ABI, memory heaps, UBWC, cache maintenance and queue synchronization.
- Disable unsupported Vulkan features/extensions rather than claiming optimistic capabilities.
- Preserve Vulkan object lifetime and synchronization semantics.

## Android distribution
The Android platform loader ordinarily loads the system/vendor Vulkan HAL. A normal user app cannot globally install an arbitrary ICD on a locked production device. For unrooted use, evaluate a supported custom loader or the consuming app's driver-loading integration.

## Performance policy
The driver reports actual capabilities; it does not rewrite a game's target resolution or force an FPS mode. Preserve application-requested swapchain behavior. Any optional policy must be opt-in, measurable and correctness-neutral.