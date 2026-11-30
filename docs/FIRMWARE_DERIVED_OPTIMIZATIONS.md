# Firmware-derived runtime optimization notes

Primary source: `switch-firmware-complete-reverse-engineering.json` (Nintendo Switch firmware 23.5.0).

## Confirmed observations from the report

- The Horizon kernel disassembly contains a zeroing routine at offset `0x6b450`. Its instructions issue `DC ZVA` at the base address and then at successive offsets of `0x40` bytes. This is evidence of a 64-byte stepping pattern in this routine, not proof that the Android host has the same cache-line or zero-block geometry.
- The memory-range routine beginning at `0x69270` rounds the start down with `& 0xffffffffffffffc0`, rounds the end up to a 64-byte boundary, calls the helper at `0x64630`, and conditionally executes `DSB SY`.
- The cache-maintenance code around `0x69390` reads `CLIDR_EL1`, selects cache levels through `CSSELR_EL1`, reads `CCSIDR_EL1`, and uses `ISB`/`DSB SY` barriers while deriving cache geometry.
- The report contains a cache dispatch/table investigation around `0x645c0–0x649xx`, but indirect targets and all call semantics are not fully resolved. Do not map an Android API or guest syscall to one of these entries based on address proximity alone.
- The priority investigation explicitly labels function-entry candidates as heuristic and says direct-call edges do not resolve indirect calls/jump tables. The vector investigation records two `VBAR_EL1` writes and multiple `ERET` / `ESR_EL1` / `FAR_EL1` references, but does not by itself establish a complete SVC ABI or scheduler implementation.
- These are firmware disassembly observations. They do not establish that Android userspace has the same cache geometry, privilege permissions, memory attributes, or exception context.

## Implemented host-side change

`GuestMemory::map` creates private anonymous mappings. Linux/Android guarantees newly created anonymous pages read as zero. The previous explicit `memset(backing, 0, size)` eagerly touched the entire mapping, defeating demand-zero paging and duplicating the zero initialization already provided by the kernel.

The runtime now leaves the mapping untouched after `mmap`. This preserves the guest-visible zero-initialization contract while allowing pages to be faulted in on demand. The runtime deliberately does **not** issue `DC ZVA` directly: the instruction's availability and semantics are controlled by the host execution level and CPU configuration, and the report does not justify issuing it from an Android userspace process.

## Validation added

The native guest-memory test now maps a three-page region and verifies that the first read from the beginning, middle, and final page returns zero before guest writes. It retains checks for guest permissions, executable fetch, unmapping, and collision-safe address reservation.

This is a correctness regression test for zero-fill semantics. It is **not** a performance benchmark and does not prove lower RSS or faster mapping on the Nothing Phone 3a. Those claims require on-device measurements of mapping latency, minor page faults, and RSS under representative guest allocation patterns.

## Not implemented from this evidence

- No direct `DC CVAC`, `DC ZVA`, `DSB`, or `ISB` inline assembly in the Android app.
- No copying of Horizon cache-maintenance dispatch tables into the host runtime.
- No invented guest scheduler priorities, SVC numbers, exception ABI, or vector table.
- No claim that Horizon's cache policies or exact guest kernel semantics are fully reconstructed.

## Next evidence gates

1. Resolve each cache dispatch entry through its callers, indirect branches, and argument semantics before implementing any guest cache syscall.
2. Add on-device benchmark instrumentation for mapping latency, minor faults, and RSS; compare eager and demand-zero baselines using identical allocation/touch patterns.
3. Resolve priority and exception-vector investigations into verified structures and call paths before implementing scheduler or SVC behavior.
4. Keep firmware-derived guest semantics separate from host Linux/Android optimizations.
