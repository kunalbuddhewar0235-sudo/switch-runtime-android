# Assessment: nvdriver and lessons for Peanut Native GPU

Assessed on 2026-12-18 against the public nvdriver/nvdriver repository, its README, v0.4.0 release notes, memory-accounting notes, lifecycle/event code, replay-testing guide, and validation documentation.

Upstream: https://github.com/nvdriver/nvdriver

## What nvdriver actually is

nvdriver is a Rust no_std Linux kernel-driver project for NVIDIA hardware. Its stated interoperability model is a replacement Linux kernel interface that supports NVIDIA's existing userspace stack; it is not a generic Android Vulkan ICD and not an Adreno driver. Its hardware work includes PCI/BAR access, NVIDIA RMAPI/UVM, GSP-RM, PFIFO, NVIDIA MMU formats, firmware boot, and NVIDIA-specific display/DRM paths.

That distinction is decisive for this project. We must not port NVIDIA register tables, GSP protocols, RM controls, BAR/VRAM policy, PFIFO packet encoders, NVIDIA UVM state, or NVIDIA firmware assumptions into the Adreno 810 backend. Our graphics backend remains upstream Mesa Turnip/Freedreno using Android KGSL and Qualcomm firmware.

The README reports real-silicon results for selected named NVIDIA boards and workloads, while its own support matrix distinguishes targets from partially wired and verified silicon. It also documents gaps: for example, its display stack is explicitly not described as a daily-driver solution across all listed hardware. Treat its hardware claims as per-device/per-workload evidence, not blanket support for every GPU in a family.

## Patterns worth adopting

### 1. Generation-tagged, owner-scoped resource identity

The project has Rust-side owner/slot/generation handles and explicit pins for asynchronous event publication. The key invariant is that an old handle cannot accidentally refer to a newly reused slot, and a handle cannot be used against a different table.

Adopted here: driver/src/resource_ledger.rs adds ledger-local opaque handles containing an owner ID, slot index, and generation. A freed slot increments its generation before reuse. Cross-ledger, stale, and already-retiring handles are rejected.

### 2. Deferred retirement and explicit completion epochs

A resource must remain accounted for while queued GPU work may still reference it. Releasing the metadata as soon as the CPU requests destruction can make memory appear reusable too early.

Adopted here: the ledger separates Live from Retiring. The caller records the latest unified submission epoch, moves an object into retirement only after specifying a safe epoch, and collects it only after the integration layer reports that epoch complete. This is deliberately an abstract logical completion epoch, not an invented Qualcomm fence ABI. A future Turnip integration must map it to the actual queue/fence dependency graph.

### 3. Budget accounting is not physical memory allocation

nvdriver's memory-accounting documentation distinguishes physical capacity, driver-internal reservations, and application-visible capacity, and explains that these numbers can differ by backend path.

Adopted here: the Rust ledger calls its value a soft accounting budget. It separately reports tracked bytes and pending-release bytes. It does not claim that Android unified memory is dedicated VRAM, reserve physical pages, or replace Vulkan's heap/budget reporting. The adapter must set the budget from the capabilities actually exposed by the active Vulkan device and Android memory-pressure policy.

### 4. Explicit lifecycle/lock rules

The reference project documents lifecycle ordering, lock-order models, and a two-phase event-post pattern: pin under the table lock, deliver without the lock, then finish under the lock. That prevents arbitrary callbacks from running while internal state is locked.

Adopted here: the ledger requires serialized mutation and performs metadata-only operations. Backend destruction/callback work must happen outside the ledger lock. We do not hold locks across KGSL ioctls, Vulkan calls, waits, or callbacks.

### 5. Evidence tiers, replay and matched performance runs

The reference project separates offline/model tests, recorded-interface replay, live hardware tests, and paired stock-vs-candidate benchmarks. Its latest release notes also call out state-machine and lock-order testing for managed memory.

Adopt here: keep host model tests, cross-build evidence, A059 inventory, Vulkan enumeration, memory/queue stress, visual checks, and sustained device runs as separate gates. A compiler success must never be promoted into an Adreno compatibility claim. Performance comparisons must be matched on the same device, driver, workload, temperature/power state, resolution, and native frame-rate target.

## Deliberately not adopted

- No NVIDIA no_std kernel module: our current component is an Android userspace control plane. The platform kernel driver is Qualcomm KGSL.
- No direct MMIO/BAR/PCI implementation: Adreno 810 is integrated in the Snapdragon SoC.
- No NVIDIA GSP-RM, RMAPI, UVM, PFIFO, NVKM, PTE formats, or firmware loader.
- No replacement Vulkan frontend: Turnip already supplies the Vulkan implementation; Rust should not recreate Mesa dispatch, NIR, shader compilation, command encoding, or synchronization.
- No NVIDIA-style overclock/clock policy or unsupported tuning. Maintain game-native resolution and FPS and prioritize stability.

## Current implementation boundary

The new resource ledger is a host-testable metadata model only. It does not allocate/destroy Vulkan memory, issue KGSL ioctls, own Vulkan handles, wait on fences, or claim the backend is available. Once the pinned Mesa library is built and integrated through a supported loader path, a narrow adapter can connect real resource creation/use/retirement events to this model. Until then it is intentionally not connected to the bootstrap C ABI.

## Reference material

- Repository and architecture: https://github.com/nvdriver/nvdriver
- Latest release notes: https://github.com/nvdriver/nvdriver/releases
- Memory accounting: https://github.com/nvdriver/nvdriver/blob/master/docs/MEMORY_ACCOUNTING.md
- Replay methodology: https://github.com/nvdriver/nvdriver/blob/master/docs/REPLAY_TESTING.md
- Lifecycle audit: https://github.com/nvdriver/nvdriver/blob/master/docs/ENGINE_LIFECYCLE_AUDIT.md
- Hot-path observability: https://github.com/nvdriver/nvdriver/blob/master/docs/HOTPATH_OBSERVABILITY.md
