# Reproducible Mesa Turnip build (Android ARM64)

This workstream builds the upstream Mesa Turnip/Freedreno Vulkan ICD for Android ARM64 with the KGSL kernel backend. It does **not** replace Android's system Vulkan HAL and is not an APK.

## Immutable source/toolchain pins

| Input | Pin |
|---|---|
| Mesa release | 26.3.2 |
| Mesa source commit | `959338a325b2ef29977b68cd67fd34df39a97093` |
| Adreno 810 device-table support commit | `f560760b273ecd60c4de344578abcacc04103101` |
| Android NDK | r30 / `30.0.16248370` |
| Android compile API | 34 |
| Target | `aarch64-linux-android` |
| Mesa Vulkan driver | `freedreno` (Turnip) |
| Kernel interface | `kgsl` |

The upstream device table entry identifies Adreno 810 with chip ID `0xffff44010000` and classifies it as `CHIP.A8XX`. The build script checks for that exact entry before configuring Meson. The selected Mesa release is later than the upstream support change and includes later device-ID handling fixes.

## Run locally

Install a Linux x86_64 host toolchain, Python 3, Git, Meson, Ninja, Flex, Bison, pkg-config, glslang tools, and Python modules `Mako`, `packaging`, and `PyYAML`. Install Android NDK r30 (revision `30.0.16248370`) and Android platform 34.

Then run:

```sh
export ANDROID_NDK_ROOT="$ANDROID_HOME/ndk/30.0.16248370"
export ANDROID_API_LEVEL=34
bash driver/mesa/build-android-aarch64.sh
```

The output is written to `driver/mesa/out/`:
- `libvulkan_freedreno.so` — stripped Android ARM64 Turnip ICD
- `mesa-build-info.txt` — pinned source/toolchain/build metadata
- `sha256sum.txt` — artifact checksum

The script fetches the immutable Mesa commit, checks its version and Adreno 810 device-table entry, configures the official Android/KGSL Meson target, compiles, installs to a private staging directory, and verifies the resulting ELF machine type is AArch64. No downstream Mesa patches are applied in this baseline build.

## CI

The `Mesa Turnip Android ARM64 build` workflow runs on relevant pull requests, pushes to the driver branch, or manual dispatch. It uploads the shared-library artifact and metadata. The build is intentionally separate from the lightweight Rust ABI workflow.

## Collect the Nothing Phone 3a baseline

With USB debugging enabled and the phone authorized in ADB, run:

```sh
bash driver/mesa/collect-device-info.sh
```

The script writes a read-only inventory to `/tmp/peanut-adreno810-device-info.txt` (override with `OUTPUT_FILE=...`). It records Android build/API properties, readable KGSL sysfs identifiers, the KGSL device node, visible vendor Vulkan HAL entries, and a filtered SurfaceFlinger graphics summary. It redacts the ADB serial and does not change device settings or replace any driver. Some vendor sysfs nodes may be unreadable on a production build; those fields are marked unavailable.

This report identifies the currently installed system graphics stack; it does not prove that Mesa Turnip loaded.

## What a successful build proves — and does not prove

A green build proves that the pinned Mesa source compiles into an Android ARM64 Turnip library with the KGSL backend selected. The source-table check proves that the upstream Adreno 810 entry is present.

It does **not** prove that the Nothing Phone 3a's proprietary KGSL kernel/firmware, memory allocator, cache maintenance, synchronization, Android native-buffer integration, or surface path work with this library. Device enumeration and rendering must be tested through a supported custom loader or app integration. Do not copy this library over `/vendor` on a locked production device; this CI artifact is not a system-HAL replacement package.

The earlier visual-glitch/crash report must be compared against this clean, unpatched baseline before introducing any downstream patch or performance change.
