# Firmware-derived runtime optimization notes

Primary source: `switch-firmware-complete-reverse-engineering.json` (Nintendo Switch firmware 23.5.0).

## Confirmed observations from the report

- The Horizon kernel disassembly contains a zeroing routine at offset `0x6b450` using `DC ZVA` at successive 0x40-byte offsets. The observed stride is 64 bytes.
- The report also shows cache-range handling that rounds the start/end to 64-byte boundaries and issues `DSB SY` after the operation (around offsets `0x69270` and `0x69300`).
- Cache-maintenance routines inspect cache geometry through `CLIDR_EL1` / `CCSIDR_EL1`, select cache levels, and use barriers. These are privileged/kernel implementation details, not safe instructions to copy into Android app code.
- The report's disassembly is evidence of firmware implementation patterns; it does not establish that the Android host has identical cache geometry, privilege permissions, or memory attributes.

## Implemented host-side change

`GuestMemory::map` creates private anonymous mappings. Linux/Android guarantees newly created anonymous pages read as zero. The previous explicit `memset(backing, 0, size)` eagerly touched the entire mapping, defeating demand-zero paging and duplicating the kernel's zero initialization.

The runtime now leaves the mapping untouched after `mmap`. This preserves the guest-visible zero-initialization contract while allowing pages to be faulted in on demand. The runtime deliberately does **not** issue `DC ZVA` directly: the instruction's availability/semantics are controlled by the host execution level and CPU configuration, and the report does not justify issuing it from an Android userspace process.

## Not implemented from this evidence

- No direct `DC CVAC`, `DC ZVA`, `DSB`, or `ISB` inline assembly in the Android app.
- No copying of Horizon cache-maintenance dispatch tables into the host runtime.
- No invented guest scheduler priorities or exception ABI from partial disassembly.
- No claim that Horizon's cache policies or exact guest kernel semantics are fully reconstructed.

## Validation

The guest-memory test now checks that a newly mapped range reads as zero before any guest write. This is a correctness test for lazy zero-fill, not a benchmark. Measure page-fault counts, mapping latency, and RSS on the target Nothing Phone 3a before claiming a performance gain.

## Next evidence gates

1. Complete the report's cache dispatch target mapping and classify each operation before implementing guest cache syscalls.
2. Resolve the priority and exception-vector investigations into verified structures/call paths before implementing scheduler or SVC behaviour.
3. Keep firmware-derived guest semantics separate from host Linux/Android optimizations.
