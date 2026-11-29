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
