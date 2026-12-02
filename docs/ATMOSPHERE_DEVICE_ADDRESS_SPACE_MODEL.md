# Atmosphere-derived device address-space lifecycle

## Status and purpose

This document records the verified behavioural model for the Switch process-memory / device-address-space mapping path as implemented by Atmosphère's Mesosphere kernel. It is the design input for the next implementation slice. It is not a claim that Atmosphère is Nintendo's original source code, nor that every implementation detail is confirmed retail-hardware behaviour.

Pinned source revision:
- Atmosphère-NX/Atmosphere: `3e8915011e1de89f595462d929c1cc3294470896`
- `libraries/libmesosphere/source/kern_k_device_address_space.cpp`
- `libraries/libmesosphere/source/kern_k_page_table_base.cpp`
- `libraries/libmesosphere/include/mesosphere/kern_k_page_table_base.hpp`

## Verified map lifecycle

The current source shows the following ordered operations in `KDeviceAddressSpace::Map`:

1. Validate that the requested device virtual-address interval is contained in the configured device address space.
2. Decode the mapping option and validate the supported flag/reserved-field combination.
3. Acquire the device-address-space lock.
4. Acquire the process page table's device-map lock. This serializes device map/unmap operations against each other for that process.
5. Call `LockForMapDeviceAddressSpace` on the process range.
6. That page-table routine validates that the range is contained, takes the page-table general lock, checks the memory-state and permission constraints, checks that the relevant locked/IPC-locked attributes are absent, allocates metadata for block updates, and applies `KMemoryBlock::ShareToDevice`.
7. The routine also reports whether the source memory is I/O memory. The device-address-space path checks that this is compatible with the mapping flags.
8. Call the device page-table implementation to map the process range at the requested device VA.
9. If the device mapping fails, rollback releases the device-share state with `UnlockForDeviceAddressSpace`.
10. After a successful map, call `UnlockForDeviceAddressSpacePartialMap` to finish the temporary lock transition while preserving the device-shared state needed for the active mapping.

Important: the page-table state transition and the device page-table mapping are separate operations. A successful numerical VA lookup alone is not equivalent to a valid device mapping.

## Verified unmap lifecycle

The current source shows this sequence in `KDeviceAddressSpace::Unmap`:

1. Validate that the device VA interval lies within the configured device address space.
2. Acquire the device-address-space lock.
3. Acquire the process page table's device-map lock.
4. Call `LockForUnmapDeviceAddressSpace`. It validates the process range and checks that the memory is eligible for device mapping and is marked `DeviceShared` while not already in the incompatible lock state.
5. Call the underlying device page-table unmap.
6. If unmapping fails, rollback uses `UnlockForDeviceAddressSpacePartialMap` so the source-memory state is not left in the temporary unmap-lock state.
7. After a successful device unmap, call `UnlockForDeviceAddressSpace`, which checks the expected shared/locked state and applies `KMemoryBlock::UnshareToDevice`.

The active device mapping therefore participates in the lifetime and state of the source process-memory range. The mapping table cannot be treated as an independent cache of addresses.

## Source-level constraints that must be preserved

- **Range containment:** device VA ranges must fit within the configured address-space interval.
- **Serialization:** device map and unmap operations are serialized with the device-map lock, in addition to the address-space lock.
- **Eligibility:** map validates process-memory state and requested device permissions before exposing the range to the device.
- **Share state:** map marks source memory as shared to the device; unmap verifies that shared state and reverses it only after the device mapping is removed.
- **Rollback:** failure after source-memory sharing must undo that state; failure during unmap must restore the temporary lock transition rather than falsely release the active share.
- **I/O distinction:** map detects I/O memory and applies option compatibility checks.
- **Contiguous-range handling:** the lower-level map path obtains eligible contiguous memory ranges and can process more than one range. A single host pointer cannot be assumed to represent every guest memory mapping.
- **Permissions are source semantics:** preserve the distinction between requested device permission and process-memory eligibility. Do not invent a new numeric permission encoding.
- **Alignment is parameterized:** the kernel checks either the normal device-map eligibility or aligned-device-map eligibility according to the call's `is_aligned` argument. Do not infer a GPU page size from this flag.

## Translation to Android / Snapdragon

The Android implementation should preserve the observable lifecycle, not copy Horizon's kernel internals literally.

| Switch / Atmosphère responsibility | Android-side responsibility |
|---|---|
| Process range and memory-state validation | Validate the guest range against GuestMemory's region and permission metadata |
| Device-map serialization | Serialize map/unmap transactions per guest device address space |
| ShareToDevice state | Acquire a durable backing-memory pin/reference that prevents unmap or protection changes while GPU work can access it |
| Device page-table map | Create/update the backend GPU resource/address mapping using only verified backend capabilities |
| Partial-unlock rollback | Transactional rollback that preserves the prior pin/share state if backend mapping fails |
| Unmap then UnshareToDevice | Wait for or fence outstanding GPU use, remove backend mapping, then release the backing-memory pin |
| IO-memory distinction | Explicit memory-kind metadata; reject unsupported I/O mappings rather than treating them as ordinary RAM |

### Critical GuestMemory finding

The current `GuestMemory::HostAddressLease` holds the single GuestMemory mutex for the entire lease lifetime. That is safe for short CPU pointer access, but it is not suitable as the durable device-share mechanism for asynchronous Vulkan submissions: holding the global mutex until GPU completion would block unrelated GuestMemory operations.

Therefore, do **not** use `HostAddressLease` as the GPU pin. The next implementation must introduce a distinct range-scoped pin/reference mechanism (or equivalent region-level lifetime object) that:
- validates the complete guest range and requested access;
- prevents unmap/protect of the pinned range while the pin is active;
- permits unrelated guest-memory regions to continue operating;
- can remain alive until a Vulkan fence/timeline value confirms device use has completed;
- releases exactly once on success, rollback, or device-loss teardown.

The pin mechanism must be designed against the existing GuestMemory locking and region model before code is added.

## Recommended implementation sequence

1. Add a range-scoped GuestMemory pin API with tests for pin/unmap/protect races, overlapping pins, release, and failure rollback. Do not yet connect it to Vulkan.
2. Add a per-address-space transaction coordinator that serializes map/unmap and owns the pin plus the GPU-VA mapping record.
3. Add backend mapping callbacks only after the backend's actual import/addressing capabilities are established for Android Vulkan and Adreno.
4. Add failure-injection tests for every transaction boundary, including backend map failure and unmap failure.
5. Add GPU completion ownership so pins outlive submitted work and are released only after the corresponding completion signal.
6. Benchmark and validate on the target Android device before adding any translation cache.

## Explicitly not implemented / unknown

- Tegra hardware page-table descriptors, descriptor bits, page sizes, TLB formats, and invalidation commands.
- Exact retail Switch behaviour for every Atmosphère-specific branch or configuration.
- Whether a given Android Vulkan allocation can be imported or directly addressed by the Adreno driver.
- Cache-coherency and visibility operations between CPU writes and GPU reads/writes.
- Sparse mappings, partial remaps, I/O-register mappings, and device-specific permission edge cases.
- GPU submission completion and resource destruction integration.

These remain separate evidence and implementation tasks. The Phase 0.15 GPU-VA interval index is only a lookup structure; it does not yet satisfy this lifecycle.
