# Phase 0.15 — Tegra GPU virtual-memory translation foundation

## Scope

This phase models the guest-visible GPU virtual address space used by Switch NV services and the Tegra GPU. It does not attempt to emulate Tegra page-table hardware inside Android.

The initial implementation provides:
- Non-overlapping GPU-VA to GuestMemory-VA range mappings.
- Overflow-safe range validation.
- Immutable, sorted mapping snapshots for readers that do not acquire the writer mutex.
- Serialized copy-on-write mapping updates.
- Monotonic mapping generations so later translation caches can invalidate stale entries.
- Explicit failure for unmapped, zero-length, overflowing, and overlapping ranges.

## Evidence boundary

Switchbrew's GPU documentation describes the guest workflow using nvmap allocation and `NVGPU_AS_IOCTL_MAP_BUFFER_EX`, with GPU virtual addresses returned by the address-space service. The NV services documentation describes `/dev/nvhost-as-gpu`, address-space allocation/free, buffer mapping/unmapping, extended mapping, and mapping modification/remap interfaces.

Atmosphère's `KPageTableBase::LockForMapDeviceAddressSpace` validates the process range and memory state under the page-table lock, checks permission/state constraints, and updates memory blocks through `ShareToDevice`. Its unmap path checks the device-shared/locked attributes before releasing the share. The device-address-space implementation exposes map/unmap operations, while the display path creates, attaches, maps, detaches, and destroys a device address space. This is direct evidence that device mappings have backing-memory ownership/lifetime semantics, not merely a numeric VA translation. It does not establish the Tegra GPU's internal page-table descriptor layout or all `/dev/nvhost-as-gpu` mapping semantics.

References:
- https://switchbrew.org/wiki/GPU
- https://switchbrew.org/wiki/NV_services
- https://github.com/Atmosphere-NX/Atmosphere/blob/3e8915011e1de89f595462d929c1cc3294470896/libraries/libmesosphere/source/kern_k_page_table_base.cpp\n- https://github.com/Atmosphere-NX/Atmosphere/blob/3e8915011e1de89f595462d929c1cc3294470896/libraries/libmesosphere/source/kern_k_device_address_space.cpp\n- https://github.com/Atmosphere-NX/Atmosphere/blob/3e8915011e1de89f595462d929c1cc3294470896/libraries/libstratosphere/source/dd/dd_device_address_space.cpp

## Deliberately unsupported

The implementation does not invent or encode:
- Tegra GPU page-table formats or descriptor bits.
- GPU page sizes or alignment rules.
- GPU read/write/execute permission encodings.
- Sparse mapping or remap semantics.
- Hardware TLB behavior or invalidation commands.
- Cacheability/coherency attributes.
- Physical-address or IOMMU mappings.

These require specific, versioned evidence before implementation. Atmosphère's device-share locking and memory-state checks are also not implemented by this initial index; a later slice must add safe backing-memory pinning/lifetime coordination before GPU submissions can use these mappings.

## Latency design

Translation readers atomically acquire an immutable snapshot and perform a binary search without taking the writer mutex. Mapping changes copy the current range table, modify the copy, increment the generation, and publish it atomically. This avoids taking the writer mutex on each translation. The C++ standard does not guarantee that atomic shared_ptr operations are internally lock-free on every STL implementation, so the target NDK implementation must be benchmarked before describing this path as lock-free.

A second-level address-translation cache is intentionally deferred. The snapshot lookup must first be benchmarked with representative mapping counts and concurrent readers. A cache will be added only if measurements show a benefit and invalidation/lifetime semantics are established.

## Memory and Vulkan boundary

A successful translation returns a GuestMemory guest virtual address, not a host pointer or Vulkan device address. The consumer must obtain a valid GuestMemory host-address lease with the required access and retain that lease for the full CPU access interval. Vulkan resource import, device-address mapping, and synchronization are separate later integrations.

## Validation

`tests/gpu_vm_test.cpp` covers mapping, translation, boundary crossing, overlap rejection, overflow rejection, unmapping, generation behavior, and concurrent snapshot readers while writers publish map/unmap updates. These are software-model tests; they do not claim validation against retail Switch hardware or Atmosphère runtime behavior.
