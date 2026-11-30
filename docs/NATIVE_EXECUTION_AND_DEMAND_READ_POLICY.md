# Native execution and demand-read policy

Status: approved target architecture; implementation is not yet present.
Target: Nothing Phone 3a, Snapdragon 7s Gen 3 / Adreno 810, Android arm64-v8a.
Base: pinned Eden revision ef22d01ad266118edfd67c7e04a07e4f019023a8.

## Owner requirements

1. Prefer direct host AArch64 execution of compatible guest user-mode instructions, without a JIT or dynamic binary translation.
2. Optimize host-side scheduling, memory mapping and I/O for the target phone without changing guest-visible semantics.
3. Reuse the most accurate available Horizon-compatible kernel/service implementation.
4. Do not add emulator-managed game-data, executable, decompression, shader or pipeline caches. Read requested data when needed and release temporary buffers promptly.
5. Treat 4 GiB as a guest accounting ceiling, never as a physical RAM reservation.

## Important feasibility boundary

"Native execution" is not equivalent to running an arbitrary Switch title as an Android process. The Switch and Android both use AArch64, so compatible unprivileged instructions can potentially execute directly on the host CPU. However, guest and host process ABIs, address-space layout, exception handling, thread-local state, SVC/syscall numbers, memory permissions, signal delivery and privileged/system-register access differ. Direct execution therefore requires a carefully validated execution boundary and trap handling. Android does not grant an ordinary app control of EL1 or the host kernel's exception vectors.

Do not claim full no-translation compatibility until a native-execution prototype passes instruction, ABI, signal, SVC, TLS, multithread, memory-protection and real homebrew tests on arm64. Unsupported instructions or guest operations must fail explicitly; do not silently execute them with altered semantics. If the owner insists on zero translation, unsupported cases remain unsupported rather than silently falling back to a JIT.

## Horizon kernel requirement

The original retail Horizon kernel is Nintendo proprietary software and is not an ordinary Android-compatible kernel binary that can be transplanted into an app. Android already runs its own Linux-derived kernel. The practical architecture is to reuse Eden's Horizon-compatible kernel emulation/HLE and service implementations, preserving their guest-visible semantics. Do not describe this as running Nintendo's original kernel. Do not replace it with the existing Stage 5 diagnostic stubs.

## CPU execution design

- Investigate a direct AArch64/native execution backend first, behind an explicit experimental feature gate.
- Preserve Android/Bionic host state and ABI; never overwrite Android-reserved thread-pointer state or registers.
- Use dedicated worker threads with documented affinity-neutral scheduling, bounded queues, safe cancellation and lifecycle teardown.
- Implement validated guest/host address-space and permission handling, SVC dispatch, exception/fault classification, TLS/TLR conventions and thread lifecycle before enabling title execution.
- Avoid forced CPU clocks and hard-coded core pinning. Use Android scheduling/performance hints only where supported.
- Keep the current custom trampoline diagnostic-only until all safety and compatibility gates pass.
- Do not add a CPU JIT/recompiler cache. If native execution cannot support a required title operation, report it as unsupported under this strict mode.

## Read-on-demand I/O and no emulator cache

- Use Eden's content/container parsing and filesystem semantics; do not eagerly extract or preload the entire game.
- Issue reads only for requested file ranges/pages/blocks. Use bounded, short-lived I/O buffers and release them after the consumer finishes.
- Do not add emulator-managed persistent or in-memory caches for game assets, executable pages, decompressed blocks, translated code, shaders or Vulkan pipelines.
- This prohibition applies to emulator-owned acceleration/storage caches, not guest-visible Horizon filesystem/save-data semantics or CPU cache-coherency operations. Preserve the latter as described below.
- Do not add speculative read-ahead or background prefetch.
- Avoid duplicate concurrent reads by coordinating outstanding requests, but do not retain completed data as a cache.
- Use positional/asynchronous reads where the Android storage provider and file descriptor support them; otherwise use correct synchronous range reads.
- Android/Linux filesystem page cache and GPU-driver internal implementation caches may still exist outside emulator control. The app must not claim to disable those system/driver caches. Likewise, host CPU hardware caches remain enabled for correctness and performance.
- With no shader/pipeline cache, shader compilation and pipeline creation may repeat and cause longer loading or stutter. This is an accepted trade-off under the owner's no-cache requirement; measure it rather than silently re-enabling caches.

## Preserve documented Horizon cache semantics

The owner's no-emulator-cache requirement must not break guest-visible Horizon behaviour. Preserve these distinct mechanisms when the corresponding Horizon services/SVCs are implemented:

- **NCM metadata database:** documented system-save metadata such as `meta/imkvdb.arc` stores CNMT-derived content metadata. This is Horizon content-management state, not an emulator asset cache; preserve the service's expected read/update semantics.
- **BIS partition metadata invalidation:** BIS cache invalidation (including the documented MBR/GPT invalidation path) is part of filesystem correctness after relevant partition metadata changes. Preserve the guest-facing operation; do not replace it with a general game-data cache.
- **SaveDataType::Cache:** this is a guest-visible persistent save-data category for applications. Preserve the Horizon filesystem/save-data API semantics where implemented. Do not silently repurpose it as an emulator-managed RAM cache or remove it because of the no-cache setting.
- **CPU data-cache maintenance:** preserve the guest SVC/cache-maintenance semantics (flush/store/invalidate operations) and the host's required memory-coherency barriers. Do not attempt to disable the CPU's hardware data cache. Host implementation must translate the guest operation safely into supported host coherency operations; privileged guest operations must not execute directly in the Android app.
- **NCA integrity metadata:** IVFC/hierarchical hash trees and compression metadata are integrity/storage-format structures, not proof of a decompressed-data cache. Verify content as required by the format without retaining a completed decompression cache.
- **GPU shader/pipeline cache policy:** no precise Horizon policy is asserted here. Do not invent one; follow evidence from the pinned implementation and legal firmware research.

The evidence currently available is public Switchbrew/libnx reverse-engineering documentation, not a complete independent disassembly of every retail Horizon firmware component. Treat the list as documented semantics to preserve, not a claim that every service is already implemented in this repository.

## Horizon and device integration

- Eden remains the compatibility source for Horizon kernel objects, process/thread semantics, SVCs, IPC/HIPC/CMIF, filesystem and services.
- The Android layer owns only host integration: lifecycle, storage descriptors, surface, controller input, diagnostics, memory pressure and thermal-aware scheduling.
- Guest memory remains lazy and separately accounted. Query actual Android memory headroom and Vulkan heap budgets; never reserve 4 GiB at startup.
- Keep stock Adreno driver as the baseline. Do not assume custom Turnip is faster or more compatible on Adreno 810.

## Required implementation gates

1. Source-audit pinned Eden for native/direct execution support and verify exact Dynarmic/JIT call paths. Do not label a JIT path "native execution".
2. Identify any upstream NCE/native mode only if it exists at the pinned revision; verify licensing and build flags.
3. Prototype direct AArch64 execution on harmless synthetic fixtures, with host ABI preservation and fault isolation.
4. Add SVC/TLS/TLR and multi-thread conformance tests.
5. Add a demand-read storage abstraction with tests proving no prefetch and no completed-read cache retention.
6. Disable emulator-owned cache creation/use in the selected core where supported; document any unavoidable upstream or driver cache and ensure the user-facing setting is truthful.
7. Run legal homebrew loading and execution tests on the target phone.
8. Only then promote the backend. Until then, general game execution remains disabled or uses an explicitly labelled compatibility mode; never imply strict native/no-cache mode is already working.

## Explicit non-claims

- This policy does not mean the original proprietary Horizon kernel runs on Android.
- AArch64 host architecture matching does not prove every Switch instruction or ABI operation is safe to execute directly.
- No-cache mode does not disable Android filesystem or GPU-driver caches.
- No title compatibility or performance target is claimed before device tests.
