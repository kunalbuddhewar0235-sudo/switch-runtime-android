# Unified Eden + Switch Research + Adreno 810 Plan

Date: 2026-11-30
Target: Nothing Phone 3a / Snapdragon 7s Gen 3 / Adreno 810 / Android arm64-v8a
Status: engineering plan and repository seam assessment; no upstream code imported and no production runtime behaviour changed.

## 1. Architecture decision

Use the pinned upstream Switch emulator as the source of Horizon-compatible kernel/HLE, loader, filesystem and GPU compatibility. Owner-selected CPU target is direct AArch64 execution without JIT/translation where safely supportable; do not mislabel Dynarmic JIT as native execution. Owner-selected storage policy is strict demand-read with no emulator-managed game, executable, decompression, translated-code, shader or pipeline caches. See `docs/NATIVE_EXECUTION_AND_DEMAND_READ_POLICY.md` for feasibility limits and acceptance gates.

- Upstream core candidate: Eden, pinned for evaluation at ef22d01ad266118edfd67c7e04a07e4f019023a8; dependency/file-level audit and reproducible Android build remain mandatory.
- CPU execution preference: direct AArch64/native guest user-mode execution only after host ABI, SVC, TLS, fault and thread safety are proven. Strict mode has no JIT fallback; unsupported operations fail explicitly.
- Horizon: reuse Eden's Horizon-compatible kernel/HLE and services. The original proprietary Switch kernel cannot simply replace Android's host kernel or run as an ordinary app component.
- Storage: on-demand range/page reads only; no emulator-owned persistent/in-memory game-data, executable, decompression, code, shader or pipeline caches; no speculative prefetch. OS and driver internal caches remain outside app control.
- Switch research: public format/ABI documentation and legally obtained firmware/test artifacts; derive reproducible tests and compatibility fixes.
- Device work: Android Vulkan capability profiling, memory budget telemetry, no-cache shader/pipeline compile-cost measurements (not cache-hit-rate goals), CPU/GPU frame-time profiling and thermal-aware scheduling.
- Existing project: preserve Kotlin UI, JNI diagnostics, memory accounting and experimental context backend until the new core demonstrably replaces a capability.

## 2. Existing integration seam assessment

Repository inspection at baseline `62a32e3978b70a6f4c9a9c2d7d4224d51b95b69a`:

- Native library is one CMake target, `switchruntime`, built as C++20 with `-Wall -Wextra -Werror`.
- Android frontend calls JNI methods directly from `MainActivity.kt`.
- Native bridge currently exposes runtime version, memory accounting, host ABI, Vulkan capabilities, guest execution status and a diagnostic suite.
- Current CMake target compiles custom guest context, ELF/NSO/NRO loader, worker, SVC diagnostic and Vulkan probe into the production shared library.
- Android build uses NDK `27.2.12479018`, CMake `3.22.1`, minSdk 26, targetSdk 35 and arm64-v8a only.
- There is no current separate RuntimeCore abstraction. JNI directly calls project-specific native functions.
- Existing guest execution status explicitly says general module/game execution is disabled. Preserve this safety gate.

## 3. Proposed integration boundary

Before linking an upstream core, add an adapter boundary in a separate migration branch. The frontend must not depend on Eden headers or types.

Conceptual contract (not yet committed as compiled code):

```cpp
struct RuntimeCapabilities {
    bool content_metadata = false;
    bool homebrew_loader = false;
    bool horizon_kernel = false;
    bool service_manager = false;
    bool gpu_renderer = false;
    bool vulkan_presentation = false;
};

class RuntimeCore {
public:
    virtual ~RuntimeCore() = default;
    virtual RuntimeCapabilities capabilities() const = 0;
    virtual Status initialize(const RuntimeConfig&) = 0;
    virtual Result<ContentInfo> inspect(const ContentUri&) = 0;
    virtual Status load(const ContentUri&) = 0;
    virtual Status start() = 0;
    virtual Status pause() = 0;
    virtual Status resume() = 0;
    virtual Status stop() = 0;
    virtual Diagnostics snapshot() const = 0;
};
```

Implementation rules:
- `EdenRuntimeCore` is an adapter around upstream-owned lifecycle and content APIs, not a forked duplicate of those subsystems.
- `ExperimentalRuntimeCore` wraps the existing diagnostic/custom backend; it must not claim game execution.
- Only one backend owns guest memory, threads, services and GPU state for a running title. Never mix an Eden kernel with custom guest-thread objects.
- JNI forwards typed requests to a backend manager; it does not expose upstream C++ types to Kotlin.
- Backend selection is explicit and logged. Unsupported features fail closed with structured error codes.
- Runtime switching while a title is active is forbidden.
- The current guest execution diagnostic stays separate from production game-launch capability.

## 4. Switch research workstream

Research must produce executable tests, not only notes.

| Topic | Research output | Acceptance test |
|---|---|---|
| SVC and exceptions | SVC table and ABI notes with source/provenance | Known SVC fixtures return expected result/error and unknown IDs fail explicitly |
| Thread/TLS/TLR | Register, TLS, thread lifecycle and scheduling notes | Multi-thread homebrew test validates TLS isolation, yield and teardown |
| Process/module loading | NPDM, module metadata, relocation/import and memory-layout matrix | Legal homebrew fixture loads with validated mappings; malformed inputs fail safely |
| HIPC/CMIF | IPC message layout, handle/object ownership and service coverage | Test service round-trips requests, handles and errors |
| GPU command path | Maxwell/NVN method and synchronization coverage | Deterministic command fixtures produce expected state transitions |
| Firmware dependency | Service/firmware version requirements | Missing/unsupported firmware dependency produces actionable diagnostic |

Do not patch guest-visible behaviour based on guesses. Record the public/authorized source, firmware version where relevant, test fixture hash, expected output and observed output.

## 5. Adreno 810 profiling plan

### Baseline capture
Record device model, Android build, GPU vendor/device IDs, Vulkan API version, driver version, supported extensions, features, queue families, formats, memory heaps and budgets, timestamp support and present modes.

### Graphics correctness gates
1. Vulkan instance/device and surface creation.
2. Swapchain creation, acquire/present and resize/lifecycle.
3. Render-target formats and layouts.
4. Barriers, fences, semaphores and queue synchronization.
5. Shader compilation and pipeline creation.
6. Maxwell/NVN command fixtures.
7. Long-running render loop with device-loss and validation diagnostics.

### Performance measurements
- CPU guest execution time, host translation/dispatch time and scheduler wait time.
- GPU execution time where timestamp queries are supported.
- Shader compile time and pipeline creation time under the required no-emulator-cache policy; report repeated compilation cost and stutter without introducing a cache.
- Frame-time p50/p95/p99, missed frame deadlines and frame pacing.
- Peak process PSS, native heap, mapped guest memory and Vulkan heap usage.
- Thermal status and performance-hint state during a sustained run.

Do not assume Turnip is faster or more compatible on Adreno 810. Compare only driver paths that are legitimately installable and supported on the device; retain stock driver baseline. Never force clocks or CPU affinity.

## 6. Memory policy

### Snapdragon 7s Gen 3 / Adreno 810 tuning constraints

The target SoC has a heterogeneous 1+3+4 CPU arrangement (Cortex-A720-class prime/performance cores and Cortex-A520-class efficiency cores), Adreno 810 graphics, and Vulkan 1.3 capability. The Android scheduler remains the authority for placement; do not hard-code core IDs or force frequencies. Keep the latency-sensitive guest worker runnable and avoid oversubscribing the four high-performance cores with background decompression/prefetch (prefetch is disabled by policy). Use Android performance hints only when available and measure their effect. [Qualcomm platform brief](https://docs.qualcomm.com/doc/87-78936-1/87-78936-1_REV_A_Snapdragon_7s_Gen_3_Mobile_Platform_Product_Brief.pdf)

Device-specific acceptance profile:
- Query actual device RAM, process memory class, memory pressure, Vulkan heap sizes/budgets and driver/API extensions at runtime; do not infer usable RAM from the SoC's theoretical maximum.
- Keep the 4 GiB guest ceiling as accounting only. Commit guest pages lazily and enforce a configurable host-pressure guard well below Android low-memory kill thresholds.
- Use bounded worker counts and back-pressure. Keep the guest execution worker separate from storage/UI/renderer work; avoid busy-wait loops.
- Use positional range reads and short-lived buffers. Do not prefetch or retain completed reads.
- Keep the stock Nothing OS Adreno driver as the correctness baseline. Do not bundle or select a custom Turnip driver automatically.
- Prefer Vulkan only after querying required features/extensions and passing correctness tests; do not assume a Vulkan version number guarantees all renderer features.
- Profile sustained frame-time and thermal behaviour (p50/p95/p99, missed deadlines, temperature/thermal status where Android exposes it), not only short peak FPS. Never force clocks or bypass thermal controls.
- Because shader/pipeline caches are prohibited, measure cold and repeated compile/creation stalls and report them as an intentional policy cost. Do not quietly re-enable caching to improve benchmark results.


The 4 GiB figure is a guest accounting ceiling, not a physical RAM reservation.
- Allocate guest regions lazily and account committed/resident bytes separately from address-space size.
- Query Android process memory headroom and Vulkan heap budgets before large allocations.
- Do not allocate emulator-owned shader/pipeline caches. Track transient compiler/pipeline memory and release it after use where the graphics API permits; driver-internal allocations remain outside app control.
- Apply back-pressure and deterministic allocation failures before host OOM.
- Keep guest, host, and Vulkan allocation telemetry distinct to prevent double counting.
- Test allocation pressure, fragmentation, transient-resource cleanup and cleanup after crash/relaunch.

## 7. Staged implementation and gates

### Stage A — freeze and evidence
- Keep Stage 5 and the existing migration branch recoverable.
- Save baseline CI result and device diagnostic report.
- Add capability matrix: implemented / experimental / unsupported.

### Stage B — upstream audit and licence decision
- Checkout one exact immutable Eden commit.
- Confirm every inspected path belongs to that SHA.
- Complete dependency, submodule, patch, asset and generated-code licence inventory.
- Build upstream Android arm64 without integrating it.
- Owner approved GPLv3-or-later on 2026-11-30; COPYING and README licence notice are committed. Complete dependency/file-level compatibility audit before importing or linking any component.

### Stage C — adapter seam
- Introduce RuntimeCore and ExperimentalRuntimeCore in a new branch.
- Keep JNI/Kotlin independent from upstream headers.
- Test lifecycle, errors, cancellation, thread ownership and diagnostics with a fake backend.
- No upstream code yet unless Stage B is approved.

### Stage D — isolated upstream prototype
- Integrate upstream in a separate build target or submodule at a pinned SHA.
- Build and run upstream's own tests.
- Confirm Android ABI, CMake/NDK and Vulkan integration.
- Do not replace the existing app path until the prototype passes.

### Stage E — device bring-up
- First run Vulkan surface and homebrew graphics tests on Adreno 810.
- Capture failures with device/driver metadata.
- Fix capability fallbacks in the Android adapter, not by weakening guest correctness.

### Stage F — game-level validation
- Use legally obtained user-owned content; do not commit copyrighted content to the repository.
- Maintain per-title reproducible steps and results: launch, scene, rendering, audio, input, suspend/resume, memory peak, crash and thermal behaviour.
- Compatibility is the release gate; performance optimisations cannot regress it.

## 8. Explicitly deferred

- No speculative Adreno 810 driver/firmware patch.
- No custom reimplementation of Eden's loader, Horizon HLE or Maxwell renderer while an upstream implementation is viable.
- No blind SVC rewriting or Linux-syscall substitution.
- No general guest execution enablement in the current custom backend.
- No physical 4 GiB reservation.
- No claim of commercial game compatibility until repeatable on-device tests pass.

## 9. Blocking owner decision

The owner explicitly approved GPLv3-or-later on 2026-11-30. The repository now includes the GPLv3 text in COPYING and a README licence notice. This approval does not override third-party dependency licences, file-level notices, source-offer requirements or other GPL compliance duties.

This document is an engineering plan, not legal advice.
