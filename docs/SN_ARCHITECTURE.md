# SN (Switch Native) — Architecture and Implementation Plan

**Status:** early development; not a game-capable emulator yet  
**Target:** Nothing Phone 3a, Snapdragon 7s Gen 3, Adreno 810, Android ARM64  
**Firmware research baseline:** Nintendo Switch firmware 23.5.0 master reverse-engineering report  
**License direction:** GPL-3.0-or-later, subject to dependency/license audit

## Product identity

The Android application is named **SN** (Switch Native). The existing GitHub repository remains `switch-runtime-android` for continuity. Do not use the previous product name in the application UI, package identity, documentation, or future release artifacts.

## Design objective

Build a low-overhead Nintendo Switch 1 compatibility runtime for Android. Use native AArch64 execution when guest code and execution context are demonstrably compatible; use a selective AArch64 dynamic recompiler for incompatible code paths; implement the required Horizon service boundary; translate NVIDIA NVN/Maxwell graphics to Vulkan for the Adreno GPU.

Valve Proton 11.0-3 is an architectural reference for modular compatibility components, explicit runtime configuration, diagnostics, caching, and synchronization engineering. SN is not a Proton port: Proton targets Windows games through Wine on Linux, whereas SN must implement Switch-specific executable, Horizon, NVN, and Tegra/Maxwell compatibility. No Proton source code is copied or vendored by this design.

## Device facts already observed

The user's on-device diagnostic report records:
- Android ARM64 / AArch64 host ABI.
- 4096-byte host page size.
- Qualcomm Adreno 810 exposed through Vulkan 1.3.284.
- Graphics and compute queues available.
- Vulkan logical-device creation and graphics-queue retrieval passed.
- Host executable-memory smoke test returned 42.
- Exact guest-VA mapping and RX execution probes passed.
- The controlled guest trap/yield test did not pass; general Switch execution remains disabled.

These are capability probes, not proof of Switch game compatibility or sustained performance.

## App and runtime packaging

The Android app is the product shell and owns the game library, runtime manager, compatibility checks, and launch sessions. Translation layers are separately versioned, manifest-driven ZIP bundles stored in app-private storage. Import validates archive paths, package metadata, ARM64 ABI, file presence, and SHA-256 digests. Imported libraries remain inert: no native code is loaded until an explicit, audited activation path exists. See [runtime package format](SN_RUNTIME_PACKAGE.md).

A game session pins a specific runtime version so updates cannot silently change an existing profile. The active runtime pointer and rollback flow are future work; Play remains disabled until execution and rendering gates pass.

## CPU execution architecture

### Primary path: guarded native AArch64 execution

The Switch CPU and target phone both use AArch64, so do not add ARM-to-x86 translation. Direct execution is possible only after validating the guest instruction subset, memory layout, ABI, TLS, exception behavior, signal handling, and service-call boundary.

Use a dedicated guest worker pthread and an audited AArch64 assembly entry/return boundary. Never install guest TPIDR_EL0 on the Android UI thread or call Bionic/JNI/C++ runtime services while guest TLS is active. Preserve Android host TLS and restore it before any host callback.

Do not forward guest SVC instructions to Linux. Decode and route known Switch service calls through explicit Horizon service handlers. Unknown calls fail closed.

### Fallback: Dynarmic AArch64 JIT

Integrate Dynarmic behind a narrow CPU backend interface after dependency, license, API, and Android build validation. Use it only for code that cannot safely execute natively, such as instructions or execution patterns requiring instrumentation, SVC/service interception, unsupported system-register behavior, or controlled code rewriting.

The policy is **native first, JIT only where required**. Do not assume that JIT fallback can transparently catch every native fault: executable-region classification, safe transition points, register-state capture, and cache invalidation must be designed explicitly. No instruction interpreter is in the hot path unless a later correctness fallback proves necessary.

### CPU acceptance gates

1. Versioned C++/assembly context layout with compile-time offset assertions.
2. Dedicated worker lifecycle and host TP restoration.
3. Guest register, SIMD/FP, PC, SP, NZCV, and guest TLS preservation.
4. Synchronous and asynchronous signal tests on the target device.
5. Instruction-aware SVC/service bridge; unknown services rejected.
6. Native/JIT transition and code-cache invalidation tests.
7. Only enable native execution for modules whose ABI and service requirements are supported.

## Firmware-derived research inputs

Use the 50,996,885-byte `switch-firmware-complete-reverse-engineering.json` report as a primary research index. It consolidates 26 source reports and includes material on:
- Horizon kernel exception vectors and exception handling.
- Kernel thread priorities and scheduling analysis.
- Cache-function context and cache topology / zeroing investigation.
- Memory mapping, guest address-space assumptions, and TLB/cache behavior.
- Firmware module inventory, boot, SM, SPL, FS, Loader, NCM, and Process Manager material.
- Existing runtime diagnostics and target-device probes.

Every implementation decision must cite the exact report section, source file, address/symbol (where available), and confidence. Keep three labels separate:
- **Observed:** directly present in firmware disassembly, metadata, or reproducible device test.
- **Inferred:** interpretation supported by multiple observations.
- **Unknown:** not yet established; do not implement guessed semantics.

Do not treat Tegra Linux R28.5.0 material as proof of Horizon behavior. Use it only as corroborating hardware/context evidence, clearly labelled.

## Graphics architecture

Adreno 810 cannot execute NVIDIA NVN/Maxwell commands or Maxwell shader binaries natively. The GPU path therefore remains translated:

1. Bounded NVN command-stream decoder and state tracker.
2. Maxwell shader instruction decoder and semantic validation.
3. Typed graphics IR for analysis and optimization.
4. SPIR-V generation / Vulkan shader modules.
5. Vulkan resource, descriptor, pipeline, synchronization, and presentation backend.
6. Qualcomm Adreno Vulkan driver (Turnip only when the exact Android kernel/userspace ABI and A810 support are verified; otherwise use the system Vulkan driver).

Do not add a second Adreno backend below Turnip. Turnip is itself a Vulkan driver, not an extra translation stage. Keep a system-driver fallback until custom-driver compatibility is proven.

The IR is retained as a correctness and optimization boundary; remove redundant conversions and copies, not useful semantic validation. Use asynchronous pipeline compilation, persistent cache keys tied to shader/compiler/driver versions, bounded queues, and measured synchronization. Never claim a direct NVN-to-Adreno path.

## Memory and scheduling policy

Use firmware evidence to model guest virtual memory, mapping permissions, aliasing, cache maintenance, thread priorities, waits, events, and synchronization. Reuse Android primitives only where semantics match. Do not mirror privileged Horizon operations by issuing arbitrary Linux syscalls.

Retain the existing 4 GiB guest accounting sub-budget as an application policy ceiling, not a RAM reservation. Add pressure-aware allocation failure, accounting for temporary decompression/translation buffers, and telemetry before tuning.

Avoid busy-waiting as a default. Use bounded waits and explicit wakeups; benchmark wake latency and frame pacing on the target device. Do not copy Proton's Linux futex/fsync/ntsync implementation into Android without a semantics and kernel-support audit.

## Current repository foundation

Already present in the repository:
- Android/Kotlin shell and JNI bridge.
- C++20 native library.
- Guest memory manager with bounds and permission tracking.
- ELF64/AArch64 validation and PT_LOAD mapping.
- AArch64 relative relocation support.
- Guest thread, stack, and TLS data structures.
- Vulkan instance/device capability probe.

Not yet implemented or not validated as complete:
- General Switch NSO/KIP/module loading and import resolution.
- Complete Horizon service compatibility.
- Production-safe arbitrary guest context switching and service interception.
- Dynarmic integration and tested native/JIT dispatch.
- NVN command decoding.
- Maxwell shader translation.
- Vulkan rendering resources, pipelines, synchronization, and presentation.
- Retail-game execution and sustained frame-time/thermal validation.

## Milestones

### SN-0 — Identity and architecture baseline
Rename the Android display name to SN; document device facts, firmware evidence, Proton reference boundaries, CPU backend policy, graphics design, and acceptance gates.

### SN-1 — Evidence map and test matrix
Build a searchable mapping from firmware report sections to kernel, memory, scheduler, service, and GPU requirements. Add confidence/unknown tracking and tests before implementing guessed behavior.

### SN-2 — CPU execution safety
Complete and test the dedicated worker/assembly boundary, TLS and signal restoration, service-call bridge, and safe native/JIT transitions. Keep retail execution disabled until every gate passes.

### SN-3 — Native-first CPU with selective JIT
Integrate Dynarmic behind a backend interface; add differential tests for native and JIT paths, invalidation, exceptions, and service transitions.

### SN-4 — Graphics translation prototype
Implement bounded NVN command decoding, Maxwell shader parsing, IR validation, SPIR-V output, and synthetic tests before connecting a live Vulkan renderer.

### SN-5 — Vulkan renderer
Add Adreno device selection, resources, descriptors, pipelines, synchronization, swapchain/presentation, cache persistence, and driver fallback.

### SN-6 — End-to-end compatibility
Add only evidenced Horizon services required by test applications, then legally obtained homebrew test fixtures. Retail game support is a later milestone, not a current capability.

## Performance acceptance criteria

Measure rather than assume:
- CPU time per guest frame and native/JIT transition count.
- Service-call and wake latency.
- GPU queue submission and synchronization stalls.
- Shader compilation hitch rate and cache hit rate.
- Frame-time percentiles, dropped frames, and pacing variance.
- Peak and sustained memory, thermal state, and clock behavior.

Do not promise 30 FPS or low latency before repeatable target-device measurements.
