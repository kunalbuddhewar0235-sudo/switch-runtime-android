# SN (Switch Native) — Switch Compatibility Runtime for Android

SN is an independent Android ARM64 compatibility runtime targeting Vulkan-capable Adreno devices. The initial target is Nothing Phone 3a (Snapdragon 7s Gen 3 / Adreno 810).

## Core policy: native first, translate only when required

- **CPU:** compatible AArch64 guest code may execute natively only after ABI, memory, TLS, signal, and service-boundary validation. Use selective Dynarmic AArch64 JIT fallback for code paths that cannot safely run natively. No ARM-to-x86 translation is required.
- **System compatibility:** implement the Horizon service boundary incrementally from firmware evidence; do not recreate a complete OS without need.
- **Graphics:** translate Switch NVN/Maxwell commands and shaders to Vulkan because Adreno cannot execute NVIDIA Maxwell workloads natively.
- **Driver:** use the Android system Vulkan driver as the safe baseline; use Turnip only after exact Adreno 810 and Android kernel/userspace compatibility is verified.
- **Memory and frame pacing:** avoid unnecessary copies and synchronization; tune from device telemetry rather than assumptions.

## Proton reference

Valve Proton 11.0-3 is an architectural reference for modular compatibility, diagnostics, caching, and synchronization engineering. SN is not a Proton port: Proton targets Windows games through Wine on Linux, while SN needs Switch Horizon and NVN compatibility. No Proton source code is copied or vendored by this project.

## Firmware research

The primary research index is `switch-firmware-complete-reverse-engineering.json`, covering Nintendo Switch firmware 23.5.0 and consolidating 26 source reports. Implementation decisions must distinguish observed evidence, inference, and unknown behavior. See [SN architecture](docs/SN_ARCHITECTURE.md).

Firmware and cryptographic keys are not distributed by this project. Users must provide legally obtained game and firmware content.

## Current implementation status

The repository contains an Android/Kotlin shell, JNI bridge, C++20 native library, guest memory management, ELF64/AArch64 validation and loading foundations, relative relocations, guest thread/stack/TLS data structures, and Vulkan capability discovery.

It is **not yet a game-capable emulator**. General Switch execution, complete Horizon services, tested native/JIT dispatch, NVN decoding, Maxwell shader translation, Vulkan rendering/presentation, and retail-game compatibility remain unfinished.

## App and translation-layer workflow

SN is designed as one Android app with independently versioned runtime bundles. Users install SN, import a translation-layer ZIP in Runtime Manager, add their legally obtained base game content, and can associate their own update and DLC content files with each library entry. These update/DLC references are currently catalogued only; SN does not yet parse, install, merge, or apply them. Runtime bundles are validated and stored in app-private storage; importing a bundle does not execute native code.

See [SN product flow](docs/SN_PRODUCT_FLOW.md) and [runtime package format](docs/SN_RUNTIME_PACKAGE.md). The current increment implements secure package import only. Runtime activation, game loading, and Play remain disabled until the CPU context boundary, Horizon services, NVN/Maxwell translation, and Vulkan presentation are implemented and validated.

## Build

Open in Android Studio or run:

```bash
gradle :app:assembleDebug
```

Requires Android SDK 35 and NDK 27.2.12479018. GitHub Actions builds the debug APK and runs native tests.

## Launcher and settings UX references

SN's Android launcher adapts interaction patterns from independent Nintendo Switch homebrew projects:
- [uLaunch](https://github.com/XorTroll/uLaunch): configurable launcher grid, movable entries, folders, and theme support.
- [Ultrahand Overlay](https://github.com/ppkantorski/Ultrahand-Overlay): edge-invoked quick panel, grouped/nested settings, touch gestures, and configurable shortcuts.
- [Homebrew Menu](https://switchbrew.org/wiki/Homebrew_Menu): controller/touch navigation and configurable themes.
- [sys-clk](https://github.com/retronx-team/sys-clk): per-title profiles and an overlay/front-end split.

These projects are design and research references only. SN's Android UI is independently implemented with Android APIs; no uLaunch, Tesla, Ultrahand, or Switch firmware source code is vendored. Their Switch-only system services and privileged features are not assumed to exist on Android.

Current launcher settings include accent theme, library sorting, compact tiles, session defaults, quick-panel edge gestures, and persistent settings-section ordering. Options that would require a functioning guest runtime or Vulkan renderer remain unavailable until those systems exist and pass tests.
