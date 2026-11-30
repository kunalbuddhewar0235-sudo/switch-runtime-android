# Upstream audit — 2026-11-30

Status: preliminary source-tree audit; **no upstream code imported**.
Target project: `eden-emu/eden` on the self-hosted Forgejo instance.
Observed master head from the repository landing page: `ef22d01ad266118edfd67c7e04a07e4f019023a8` (2026-11-29).
Pin status: candidate SHA recorded, but not yet approved as the integration pin. The source browser's directory pages were crawled at different revisions, so a clean checkout/build at this exact SHA is still required before treating the tree as reproducible.

## Findings

### License and contribution constraints
- Eden's README states GPLv3-or-later. The repository has a `LICENSE.txt` and a `LICENSES/` directory; its dependency manifest is `cpmfile.json`.
- This project currently has no declared license. Therefore do not copy, cherry-pick, statically link, or combine Eden implementation code until the owner explicitly chooses a compatible license and the full file/dependency inventory is complete.
- Eden's contribution policy says AI assistance is allowed, but PR descriptions, issue bodies and comments must be written by the submitter in their own words, with AI assistance disclosed. Do not submit AI-authored PR prose upstream.
- A top-level GPL notice is not enough for compliance: inspect SPDX/REUSE metadata, `LICENSES/`, CPM dependencies, Android packaging, generated files and patches.

## Component map against switch-runtime-android

| Area | Eden source areas observed | Current project gap / integration implication |
|---|---|---|
| Android frontend | `src/android` | Keep the existing Kotlin shell only if a clean JNI/core seam can be made; compare lifecycle, storage, surface and input responsibilities before deciding what to retain. |
| Runtime orchestration | `src/core` | Eden has a broader system/core layer; compare its lifecycle and ownership model before extending the custom worker-thread runtime. |
| CPU execution | `src/dynarmic`; `src/core/arm` and core NCE-related paths | Eden includes Dynarmic and native-code-execution-related code. Do not assume Dynarmic A64 JIT is the Android default; inspect exact Android NCE selection and signal/fault handling at the pinned SHA. Prefer the upstream-supported CPU path over expanding the custom trampoline unless tests justify otherwise. |
| Loader | `src/core/loader` | Observed NCA, NSP, XCI, NRO, NSO and KIP sources. This is substantially broader than the project's synthetic ELF/NSO/NRO materializer. Verify NPDM/process setup, relocation/import coverage and content handling at the pinned revision. |
| Horizon HLE / kernel | `src/core/hle/kernel`, `src/core/hle/service`, `src/core/hle/ipc.h` | Reuse candidate for kernel objects, threads, SVC and services; map exact coverage and service dependencies before integration. Current BRK/SVC path remains diagnostics, not Horizon semantics. |
| GPU / Maxwell | `src/video_core/engines`, `src/video_core` | Observed Maxwell engine files including Maxwell 3D, DMA, Kepler compute/memory and puller. This is the appropriate candidate to replace the current Vulkan queue probe as the actual guest GPU implementation. |
| Shader translation | `src/shader_recompiler` | Contains backend/frontend and IR optimization areas. Evaluate emitted SPIR-V and Android Vulkan capability paths, especially subgroup/format/derivative fallbacks. |
| Android Vulkan path | `src/video_core` and `src/android` | A Nov 23 upstream change reports an Android 16 arm64 build and a gameplay smoke test on Exynos 2200/RADV. This is useful evidence of Android ARM64 viability, not evidence of Adreno 810 compatibility. |
| Dependencies | `externals/`, `cpmfile.json`, `LICENSES/`, `.reuse/`, `.patch/` | Full bill of materials and per-dependency license audit still outstanding. Do not copy the whole tree blindly. |

## Device-specific risk

The target is Nothing Phone 3a, Snapdragon 7s Gen 3 / Adreno 810. Upstream's Android ARM64 build evidence is not a target-device test. The shader recompiler history includes explicit Qualcomm subgroup capability work and an Adreno 650 derivative workaround; this confirms that Qualcomm feature differences matter, but does not establish Adreno 810 support. The integration prototype must query Vulkan extensions/features at runtime, select conservative fallbacks, and capture device/driver diagnostics. Do not add speculative Turnip/driver patches as a prerequisite for the first core bring-up.

## Immediate engineering decisions

1. **Do not extend the custom guest-context backend as the main CPU path yet.** First inspect upstream Android NCE path at the exact pinned SHA and compare its execution contract to the custom backend.
2. **Prioritize the upstream core/loader/HLE/GPU as one compatibility stack**, rather than importing isolated pieces without their ownership, memory, timing and service contracts.
3. **Keep the existing app shell and diagnostic backend untouched** until a separate integration target builds and passes baseline tests.
4. **Do not set a 4 GiB physical reservation.** Preserve the existing guest-accounting ceiling concept; query Android process headroom and Vulkan heap budgets dynamically.
5. **Do not claim retail title support** until reproducible on-device title tests pass.

## Remaining audit work before implementation

- Fetch a clean, immutable checkout at `ef22d01ad266118edfd67c7e04a07e4f019023a8`; confirm that all inspected paths correspond to that exact SHA.
- Read Android build scripts, CMake target graph, NCE selection, signal handlers and Vulkan renderer/surface creation.
- Enumerate every CPM package, pinned revision/hash, license and Android build inclusion; reconcile with `LICENSES/` and SPDX/REUSE headers.
- Inspect kernel SVC dispatch, thread/TLS/TLR, HIPC/CMIF service registration, NPDM process setup and loader relocations.
- Build Eden Android arm64 at the pinned SHA in a clean CI environment, record APK/native library outputs and dependency versions.
- Compare the resulting ABI and JNI seam with this repository; only then create an isolated prototype branch.

## Source references

- Eden repository and GPL statement: https://git.eden-emu.dev/eden-emu/eden
- Core / loader / HLE / CPU / GPU / shader source trees: https://git.eden-emu.dev/eden-emu/eden/src/branch/master/src
- Dependency manifest: https://git.eden-emu.dev/eden-emu/eden/src/branch/master/cpmfile.json
- Third-party license directory: https://git.eden-emu.dev/eden-emu/eden/src/branch/master/LICENSES
- Contribution policy: https://git.eden-emu.dev/eden-emu/eden/src/branch/master/CONTRIBUTING.md

This document is an engineering audit, not legal advice.