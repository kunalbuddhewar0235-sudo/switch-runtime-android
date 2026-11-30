# Eden dependency and licence audit — pinned revision

- Upstream: `eden-emulator/mirror`
- Revision: `ef22d01ad266118edfd67c7e04a07e4f019023a8`
- Audit date: 2026-11-30
- Scope: source-tree inventory, REUSE metadata, CPM dependency manifest, Android build configuration.
- Status: **inventory complete; legal clearance and redistribution approval are not complete**.

## Findings

### 1. Source-tree scale and licence metadata

The pinned Git tree contains 5,099 entries. It includes a root `LICENSE.txt`, a `LICENSES/` directory, and a REUSE `.reuse/dep5` file. The REUSE metadata is material: it explicitly assigns different licences to different file groups.

Examples recorded in `.reuse/dep5` include:

- GPL-3.0-or-later for Eden-authored files and Android resources.
- GPL-2.0-or-later for identified yuzu-origin UI/resources and other legacy files.
- LGPL-3.0-or-later for `externals/getopt/*`.
- MIT for selected themes, assets, stb and FidelityFX-FSR.
- Apache-2.0, BSD-3-Clause, CC-BY-4.0, CC-BY-SA-3.0, CC0-1.0, Unlicense and other terms for specific assets/components.
- GLAD is recorded as `(WTFPL OR CC0-1.0) AND Apache-2.0` for its generated files.

These are examples, not a complete file-by-file legal opinion. Preserve all upstream SPDX headers, copyright notices, licence texts and REUSE metadata. Do not rewrite all imported files to GPL-3.0-or-later.

### 2. CPM dependency inventory

The pinned `cpmfile.json` has 43 top-level dependency records. It pins source versions/revisions and hashes, but does not provide a uniform per-dependency SPDX licence field. The records include (among others) Boost, Catch2, cubeb, Discord RPC, ENet, FFmpeg, Frozen, GameMode, Hydrocarbon, Jacinth, libadrenotools, libusb, LZ4, Oaknut, OpenSSL, Opus, Qt, QuaZip, ReShade, SDL3, SimpleIni, Sirit, SPIR-V headers, Vulkan headers/utility libraries/VMA/validation layers, zlib and zstd.

The manifest alone is therefore not a licence bill of materials. Each dependency must be checked at its exact pinned revision, including:
- its licence file and SPDX identifiers;
- any bundled subcomponents and generated files;
- local patches in CPM records;
- Android-specific prebuilt binaries and CI artifacts;
- static/dynamic linking and redistribution obligations;
- notices/source-offer requirements and any exceptions or additional terms.

Do not treat the dependency list as cleared merely because its source is fetched by CPM.

### 3. Android frontend and toolchain

The pinned `src/android/app/build.gradle.kts` is a full Android application project. It points externalNativeBuild at the Eden root CMake project and sets:
- NDK `30.0.16248370`;
- CMake `3.31.6`;
- compile SDK `android-36`;
- `arm64-v8a` ABI for the Mainline Android flavour;
- a separate `legacy` flavour and other product flavours;
- Android/Kotlin dependencies that need their own dependency/licence inventory.

The Android build guide directs developers to open `src/android` or run its Gradle wrapper. This is not equivalent to linking the existing runtime's current `switchruntime` shared library. The integration must be tested in an isolated build lane before changing the current app.

The current project baseline uses NDK `27.2.12479018`, CMake `3.22.1` and compile SDK 35. Do not upgrade the existing production lane in-place as part of the first upstream build attempt.

### 4. Device-specific build caveat

Eden's Android Mainline flavour is arm64. The dependency documentation identifies Oaknut as relevant on aarch64. This supports investigating the Android arm64 build path, but it does not establish runtime compatibility with Snapdragon 7s Gen 3 / Adreno 810. GPU correctness and performance still require device testing against the stock driver first.

## Gate decision

**Do not vendor, merge or redistribute the full upstream tree yet.** The pin is immutable and the provenance CI passed, but legal and technical gates remain:

1. Generate a complete REUSE/SPDX file inventory at the pinned revision and review every uncovered or conflicting file.
2. Resolve exact-revision licences for all CPM dependencies, local patches, Android Gradle/Maven dependencies and downloaded Android binaries.
3. Record notices and source-distribution obligations in a third-party notices/SBOM package.
4. Run the pinned upstream Android build in an isolated workflow using the upstream NDK/CMake/SDK versions.
5. Inspect the APK's ABI, native libraries, package configuration, and reproducibility before designing a RuntimeCore adapter.

## Current project impact

No Eden source code has been copied into the production app. The current Stage 5 experimental guest backend remains diagnostic-only. This audit adds no claim of title loading, game execution, renderer integration, or device compatibility.
