# Adreno 810 validation gates

No release or compatibility claim is allowed until evidence is attached.

## Host gates
- [x] Rust formatting, Clippy and unit tests pass (driver CI run 50247326161).
- [x] C ABI header compiles as C11 and C++17 (driver CI run 50247326161).
- [x] ABI version, null-pointer and undersized-buffer checks pass.
- [x] C ABI getter declares and documents its caller-owned output-buffer safety contract.
- [x] No raw Rust pointer ownership is transferred across the ABI.
- [x] Resource-ledger tests pass for foreign/stale handles, generation reuse, budget limits, and deferred retirement (six tests in Rust CI run 50249279175; format passed, Clippy documentation lints then failed).
- [x] Resource-ledger API documents serialized mutations; backend callbacks/destruction are required to run outside ledger locks.
- [ ] Budget values come from live Vulkan/Android information, not a hard-coded dedicated-VRAM assumption.

## Mesa/backend gates
- [x] Pin upstream Mesa 26.3.2 commit `959338a325b2ef29977b68cd67fd34df39a97093` (Adreno 810 support was added upstream in `f560760b273ecd60c4de344578abcacc04103101`).
- [x] Add a build-time check for the exact Adreno 810 chip-ID and A8XX device-table entry.
- [x] Pin Android NDK r30 (`30.0.16248370`) and Android compile API 34.
- [ ] Build ARM64 Android Turnip/Freedreno reproducibly (current workflow run 50248277413 in progress; earlier run 50247999922 was superseded and cancelled).
- [ ] Confirm the built library's AArch64 ELF header and artifact checksum.
- [ ] Verify KGSL open/query/map/submit/sync against the target kernel.
- [ ] Verify UBWC formats, cache coherency and memory import/export.
- [ ] Enumerate Vulkan physical device and query supported features/extensions.
- [ ] Run available Vulkan conformance and smoke tests.

## Nothing Phone 3a gates
- [ ] Record OS build, kernel, Vulkan vendor driver and GPU revision.
- [ ] Vulkan instance/device creation and teardown through a supported loader integration.
- [ ] Buffer/image allocation, mapping, import and release stress.
- [ ] Queue submit, fence/semaphore and cross-queue synchronization stress.
- [ ] Surface resize/recreation and app background/foreground.
- [ ] Sustained rendering with thermal and memory telemetry.
- [ ] Visual regression captures and corruption checks.
- [ ] Verify game-native resolution/FPS; no forced 90/120 FPS.
- [ ] Repeated cold launches and process-death recovery.

## Release blockers
GPU hangs, memory corruption, visual corruption, synchronization failures, device-loss loops or unbounded memory growth block release. Performance tuning cannot waive correctness failures.
