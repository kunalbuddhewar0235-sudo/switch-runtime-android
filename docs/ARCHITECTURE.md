# Runtime architecture and implementation boundaries

## Memory policy

The initial ledger has two accounting classes: guest allocations (maximum 4 GiB) and runtime allocations (shared remaining capacity under a 5 GiB total ceiling). All reservations and releases are mutex-protected. Every future allocation path must reserve before allocating and release on every failure/free path. The ledger cannot account for allocations made outside the runtime, Vulkan driver-private memory, Android system memory, or other processes; it does not reserve physical RAM.

## Module boundaries

- `core/memory`: guest allocation accounting and later guest virtual address-space manager.
- `core/cpu`: ARM64 instruction execution, ABI, exceptions, and context switching.
- `hle/kernel`: handles, threads, synchronization, IPC, and lifecycle.
- `hle/services`: service interfaces and filesystem/content services.
- `gpu/nvn`: guest command buffers and NVN state.
- `gpu/maxwell`: shader and GPU state translation.
- `gpu/vulkan`: Android Vulkan device, resource mapping, pipelines, fences, and presentation.
- `frontend/android`: Android lifecycle, input, file selection, diagnostics, and thermal telemetry.

No module may claim compatibility until backed by tests and device evidence.


## Current implemented subset

The guest memory layer currently maps page-aligned host-backed regions with read/write/execute permissions, rejects overlaps and out-of-range access, and charges/releases the guest memory ledger. It is a simple region manager, not yet a full Switch page-table, aliasing, shared-memory, or GPU-VA implementation.

The ARM64 core currently executes a small interpreter subset: NOP, MOVZ, ADD/SUB immediate, unconditional B, RET, SVC trap, and BRK trap. SVC exposes its immediate in X8 for a future HLE dispatcher. This is not sufficient to boot Horizon or execute commercial games; full AArch64 coverage, precise exceptions, ABI behavior, SIMD/FP, atomics, and JIT/dynarec are future work.


## Correctness fixes in the current pass

- Guest memory manager now releases all still-mapped guest reservations on destruction; the ledger must outlive the manager.
- ARM64 RET with register 31 reads XZR (zero), not SP.
- ARM64 BL is no longer misdecoded as B; it remains unsupported until link-register (X30) writeback is implemented.
- MOVZ to register 31 is treated as a discarded zero-register write.
- Tests cover these branch/return cases.
