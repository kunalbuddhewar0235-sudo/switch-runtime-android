# Eden upstream pin and build assessment

Date: 2026-11-30

## Immutable candidate

- Repository mirror: https://github.com/eden-emulator/mirror
- Upstream canonical origin: https://git.eden-emu.dev/eden-emu/eden
- Commit: `ef22d01ad266118edfd67c7e04a07e4f019023a8`
- Commit date: 2026-11-29 15:35:14 UTC
- Commit subject: `[cmake] fix: Fix cross-compiling for Android on Windows (#4812)`
- GitHub mirror reports the commit signature as verified.
- Eden README identifies the project as GPLv3-or-later; LICENSE.txt at this commit is the GPLv3 text.

## Verified source evidence at the pin

- Root `CMakeLists.txt` blob: `9a37b0d146421024b04ca0f298a287652153a9c5`; requires CMake 3.31.
- `src/core/CMakeLists.txt` blob: `8b3c016b182077315425508be8a586b48762fde5`; builds a substantial core library including loaders, filesystem, crypto and kernel-facing subsystems.
- `src/video_core/CMakeLists.txt` blob: `27e4181cd0c4db3546441c558900da26b413be53`; includes Maxwell engines and a Vulkan renderer, including `maxwell_to_vk.cpp`, Vulkan scheduler, pipeline cache, swapchain and Vulkan device/surface code.
- `src/shader_recompiler/CMakeLists.txt` blob: `95cb888f939484c161d8a2e4af14eb23958de55e`; contains Maxwell frontend and SPIR-V backend.
- `cpmfile.json` blob: `bfca7dbc083dbb1dfa048c1bf8170ac2148d97d7`; declares numerous pinned third-party dependencies and hashes.
- `LICENSE.txt` blob: `f288702d2fa16d3cdf0035b15a9fcbc552cd88e7`.

## Compatibility findings

1. This repository currently uses CMake 3.22.1 and Android NDK 27.2.12479018. Eden at this pin requires CMake 3.31. A direct source-tree merge into the current target is not viable without a deliberate toolchain upgrade and full dependency/build-system reconciliation.
2. Eden's source tree contains legacy yuzu-origin code with GPL-2.0-or-later SPDX headers as well as Eden GPL-3.0-or-later headers. Preserve each file's original SPDX/copyright notices; do not rewrite provenance to a blanket new notice.
3. The dependency manifest includes components with separate licensing and Android packaging requirements. The owner approved this project's GPLv3-or-later on 2026-11-30, but this does not establish that every dependency or asset is GPL-compatible. A component-by-component audit is still required.
4. Android-specific build integration has not yet been isolated from Eden's Qt/desktop configuration. The root CMake file must be analysed at the pin and a clean upstream Android arm64 build must be reproduced before the runtime is linked.
5. Adreno 810 compatibility is unproven. First integration should use runtime Vulkan capability queries and conservative fallbacks, retaining the stock-driver baseline.

## Licence decision

The project owner explicitly approved GPLv3-or-later on 2026-11-30. The repository added COPYING containing the GPLv3 text and a README licence notice. This is a project-level decision, not a legal determination that all third-party dependencies are compatible. Retain all upstream and dependency notices, produce corresponding source when required, and obtain qualified legal advice for distribution questions.

## Next gate

- Reproduce the pinned Eden Android arm64 build in isolation.
- Generate a complete dependency bill of materials from `cpmfile.json`, `externals/`, `LICENSES/`, `.reuse/` and patches.
- Identify the minimal upstream target set needed for Android core, CPU, loader/HLE, GPU and shader compiler.
- Only then add the pinned upstream source as an isolated build target and connect it through the RuntimeCore adapter.
- Do not replace the existing application entry point until baseline tests and the upstream prototype both build.