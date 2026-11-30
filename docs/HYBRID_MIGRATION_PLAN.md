# Hybrid compatibility migration plan

Status: proposed; no runtime code is replaced by this plan.
Baseline: `guest-context-stage5-cooperative-traps` at `62a32e3978b70a6f4c9a9c2d7d4224d51b95b69a`.
Priority: compatibility on Android/ARM64, with Nothing Phone 3a (Snapdragon 7s Gen 3 / Adreno 810) as the first device target.

## 1. Repository audit

### Existing assets to preserve
- Kotlin Android application shell and JNI bridge.
- C++20 native library and Android ARM64 build pipeline.
- Memory ledger and mmap-backed guest memory with bounds checks, page permissions, W^X enforcement and rollback.
- ELF64/AArch64 validation and partial PT_LOAD/RELA loader.
- NSO/NRO inspection and bounded materialization, including raw-LZ4 NSO blocks and limited relative relocation handling.
- Guest thread, stack, TLS, worker and execution-state models.
- AArch64 assembly entry/return and signal/trap diagnostics.
- Vulkan instance/device/queue smoke-test path.
- Native unit tests and debug APK CI workflow.

These are useful engineering assets and diagnostics, but they are not yet a complete Switch compatibility implementation.

### Current compatibility gaps
- No complete retail title/container loader, NPDM/process creation, KIP support, dynamic import resolution or full relocation coverage.
- The current TLS layout is generic ELF-oriented; Switch TLR/TP conventions need to be implemented from verified ABI references.
- The current cooperative BRK/SVC path is a diagnostic mechanism. It is not a Horizon SVC implementation, HIPC/CMIF stack, or full service manager.
- No complete Horizon kernel/object/thread/memory service layer.
- Vulkan currently performs device/queue discovery and a logical-device smoke test; there is no NVN/Maxwell command decoder, shader translator, persistent renderer, swapchain or game presentation.
- Current tests are primarily synthetic fixtures. A passing CI build does not establish retail title or target-device compatibility.
- Stage 5's own documentation keeps general module execution disabled; retain that gate until compatibility prerequisites pass.
- Repository metadata reports no declared repository license. Resolve this before importing or distributing upstream-derived code.

## 2. Proposed hybrid architecture

Use a mature Switch emulator core as the compatibility authority, with this repository providing the Android product shell and device integration only where there is a real advantage.

1. **Android frontend / device layer (retain):** Kotlin UI, document access, lifecycle, diagnostics, settings, device capability reporting and user-facing logs.
2. **Compatibility core (adopt, do not recreate):** process loading, Horizon kernel/HLE, service manager, IPC/HIPC/CMIF, filesystem, applets and guest-visible OS semantics from a mature upstream implementation.
3. **CPU execution (prefer proven upstream backend):** use the selected core's AArch64 execution/recompiler path. Keep the custom guest-context backend as a separately gated experimental backend until it demonstrates a measurable compatibility advantage and passes equivalent tests.
4. **GPU translation (prefer proven upstream backend):** reuse the upstream Maxwell/NVN-to-Vulkan implementation and shader/cache behavior. Do not bolt the current queue probe into the role of a renderer.
5. **Android/Adreno integration:** adapt Vulkan surface/presentation, driver capability selection, memory budgeting, shader cache storage, thermal/performance hints and controller/input integration without changing guest-visible semantics.
6. **Fallback policy:** unsupported guest operations must fail explicitly and diagnostically; never silently map unknown Switch SVCs to Linux syscalls.

## 3. Upstream candidate and licensing gate

Eden is the first candidate to evaluate because its upstream project describes an actively maintained C++ Switch emulator with Android builds and a GPL-3.0-or-later license. Its lineage includes yuzu; yuzu is also GPLv3-or-later. Ryujinx is a useful architecture/reference candidate but is C#-based and is not the first integration target for this Android-native C++ runtime.

Important: this repository currently declares no license. Do not copy, cherry-pick, statically link, or otherwise combine GPL-covered implementation code into this project until the owner has deliberately selected a compatible project license and the full dependency/file-level notices have been audited. A repository-level license badge alone is not a sufficient audit: inspect vendored dependencies, generated files, patches, shaders, assets and Android-specific code. Preserve copyright and license notices and provide corresponding source when required.

Decision gate:
- If adopting GPLv3-or-later is acceptable, evaluate an upstream Eden-based core/fork as the compatibility engine and retain this repository's Android shell only where technically and legally clean.
- If GPLv3 is not acceptable, do not import GPL implementation code. Keep this repository independent and use public documentation, protocol/format specifications and clean-room tests; assess separately licensed components one by one.
- Obtain qualified legal advice for distribution/compliance questions. This plan is engineering guidance, not legal advice.

## 4. Migration sequence and acceptance gates

### Phase 0 — Freeze and reproduce the baseline
- Keep this branch and the current Stage 5 PR/branch intact.
- Record the baseline commit, CI result, APK artifact hash, device diagnostics and known failures.
- Add a compatibility capability matrix so implemented, experimental and unsupported features are never conflated.
- Acceptance: baseline can still be built and the same diagnostics reproduced.

### Phase 1 — Upstream technical and license audit
- Pin an exact upstream commit; do not integrate a moving branch.
- Map loader, kernel/HLE, IPC, CPU, GPU, shader cache, Android frontend, Vulkan surface and build-system components.
- Build a file-level provenance and license inventory, including submodules and third-party dependencies.
- Compare Android ABI, NDK, CMake, Vulkan requirements and Adreno 810 driver assumptions.
- Acceptance: written component map, license decision, dependency bill of materials and reproducible upstream build.

### Phase 2 — Integration seam and non-destructive prototype
- Create a narrow RuntimeCore interface for initialize, enumerate/load content, start/stop, pause/resume, query capabilities and emit structured diagnostics.
- Keep Android UI independent of the selected core.
- Put the current custom loader/context/graphics probes behind an ExperimentalBackend interface; do not make them the production default.
- Prototype the selected upstream core in a separate branch or isolated build target. No replacement of the current app entry point yet.
- Acceptance: both the baseline and prototype build; no regression to existing diagnostics.

### Phase 3 — Compatibility core integration
- Bring up title metadata and legal homebrew loading first.
- Validate process creation, memory layout, Switch TLR, thread lifecycle and exception behavior.
- Integrate HIPC/CMIF and required services incrementally with traceable service coverage.
- Validate filesystem, save data, applets, input and audio paths as separate milestones.
- Acceptance: a documented homebrew test suite passes on Android; unsupported services produce explicit diagnostics.

### Phase 4 — GPU and presentation
- Bring up Vulkan surface/swapchain and resource lifetime first.
- Integrate Maxwell/NVN command processing and shader translation from the chosen core.
- Test shader cache persistence, synchronization, formats, render targets and presentation on Adreno 810.
- Keep conservative compatibility settings by default; tune performance only after correctness.
- Acceptance: deterministic graphics tests and selected homebrew 3D tests render without validation errors or device loss.

### Phase 5 — Device compatibility and regression
- Build a legally obtained test corpus with hashes and per-title test instructions; do not store copyrighted game content in the repository.
- Record launch, scene, rendering, audio, input, suspend/resume, memory peak, crash and thermal results.
- Maintain separate compatibility and performance scores. Compatibility is the release gate; performance tuning must not regress it.
- Acceptance: reproducible per-title results on the target phone and at least one reference Android device.

### Phase 6 — Retire or retain custom backend
- Compare custom guest context/loader against upstream behavior using the same tests.
- Retain only components that are demonstrably useful and maintainable; otherwise keep them in a clearly marked experimental branch.
- Do not delete the existing code until the upstream path is integrated, tested and recoverable from version control.

## 5. Device-specific constraints

- Do not reserve 4 GiB of physical RAM up front. Treat 4 GiB as a guest accounting ceiling only; query Android memory availability and Vulkan heap budgets dynamically.
- Keep shader/pipeline caches bounded and persistent; avoid unbounded in-memory caches.
- Prefer compatibility-safe GPU paths over speculative driver patches.
- Use Android thermal/performance hints only as scheduling guidance; do not force CPU/GPU clocks or hard-code affinity.
- Start with correctness and stable frame pacing; only tune resolution, async compilation and cache policy after profiling.

## 6. Immediate next actions

1. Confirm the project license decision before any upstream code import.
2. Pin and audit the current Eden upstream revision and its Android build/dependency graph.
3. Produce a component-by-component mapping against this repository.
4. Implement the RuntimeCore/ExperimentalBackend seam in a separate migration branch only after the mapping is reviewed.
5. Keep Stage 5 general guest execution disabled until the production compatibility core is selected and the relevant ABI/service paths are validated.

## 7. Explicit non-claims

This plan does not claim that the current runtime can launch commercial Switch games, that the BRK/SVC diagnostic is Horizon-compatible, that Vulkan queue discovery is graphics translation, or that a successful APK build proves device compatibility.
