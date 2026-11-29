# Hybrid native-first translation architecture

## Core rule

**Use native host execution wherever it is compatible. Translate only the parts that cannot run correctly or efficiently as native Android/ARM64/Vulkan operations.** This is not a console emulator. Do not implement a full guest CPU interpreter or recreate a complete Horizon OS virtual machine.

## Execution decision policy

1. **Native pass-through:** use host AArch64 instructions, Android APIs, memory, or Vulkan directly when instruction semantics, ABI, permissions, layouts, synchronization, and lifecycle behavior match.
2. **Thin compatibility bridge:** use a small thunk/wrapper for calling-convention differences, handle conversion, syscall/service boundaries, callbacks, or error-code translation.
3. **Targeted translation:** translate only the incompatible instruction sequence, data format, GPU command, shader operation, or synchronization primitive that has no safe native equivalent.
4. **Reject unsupported behavior clearly:** never silently reinterpret unsupported operations or claim compatibility without tests.

## CPU and ABI

The target is AArch64, as are Switch ARM64 game binaries. Compatible guest code should execute natively on the host CPU. The runtime must validate ELF class/machine/segments, map loadable segments with correct permissions, apply supported relocations, establish register/stack/TLS state, and bridge guest system-call/service boundaries. A translator or code cache is a fallback for proven incompatibilities only, not the default execution engine.

Native execution eligibility must be conservative: matching AArch64 ISA is necessary but not sufficient. Android ABI, dynamic linker expectations, TLS, signal/exception behavior, memory permissions, and syscall contracts must be handled before transferring control. Do not jump into an unvalidated guest entry point.

## OS/API compatibility

Use Android-native threads, synchronization, file descriptors, memory mappings, and lifecycle facilities where semantics are sufficient. Add narrow compatibility shims only where guest expectations differ. Do not reproduce the complete Horizon kernel or service ecosystem unless a concrete required interface cannot be bridged.

## Graphics

Adreno does not natively execute NVIDIA Maxwell/NVN command streams or shader binaries. This is the primary translation-heavy subsystem:
- Decode NVN command buffers and relevant Maxwell state.
- Map compatible resources directly to Vulkan; convert layouts/formats only when necessary.
- Translate Maxwell shader programs to Vulkan-compatible shader/pipeline representations.
- Map fences, barriers, queues, and presentation to Vulkan synchronization.
- Avoid full hardware-device emulation; preserve guest-visible behavior through a translation layer.

## Memory

Use direct host allocations for compatible guest buffers. Add guest virtual-address bookkeeping, aliasing, staging, or format conversion only when required by guest-visible semantics or Vulkan constraints. Every mapping must have explicit ownership, lifetime, synchronization, and failure cleanup. Guest regions are anonymous private `mmap` allocations reserved at the exact requested guest virtual address using collision-safe `MAP_FIXED_NOREPLACE`; an occupied address is rejected and never replaced. Thus the host pointer equals the guest VA for mapped regions, preserving native PC-relative and absolute guest address semantics. Permission changes use `mprotect`, and unmap releases both the host mapping and guest ledger reservation. This exact-address strategy remains subject to Android process-map collisions and requires on-device verification.

The initial ledger has two accounting classes: guest allocations (maximum 4 GiB) and runtime allocations (shared remaining capacity under a 5 GiB total ceiling). This is application-level accounting, not a kernel-enforced physical RAM reservation. Vulkan driver-private allocations and Android system memory are not fully controlled by this ledger.

## Current implementation

- Android/Kotlin shell and JNI bridge.
- C++20 native library.
- Memory ledger and mmap-backed guest region manager with bounds checks, per-4-KiB-page logical permissions, and kernel-enforced `mprotect` transitions for read/write/execute regions. The current implementation requires a 4-KiB host page size; execute-only guest pages retain host read permission for the host-side instruction inspection helper while guest API reads remain denied.
- Host ABI diagnostics.
- Vulkan instance creation, physical-device/queue capability enumeration, and logical-device/graphics-queue smoke test (device is destroyed after validation).
- Bounded ELF64/AArch64 validation is implemented, including segment bounds, alignment, W^X rejection, and executable entry-point checks.
- PT_LOAD segments can share mapped pages: the loader merges contiguous page runs, copies file-backed bytes in bulk, relies on zero-filled backing for BSS, and applies the union of each page's PT_LOAD permissions. Shared-page permission unions that would create RWX mappings are rejected. Mapping failures roll back guest accounting.
- The loader parses bounded dynamic RELA metadata and applies `R_AARCH64_RELATIVE` relocations before final permissions. Symbol-based, REL, and PLT relocations are rejected pending a real symbol resolver.
- PT_TLS metadata is validated and converted into a reusable zero-filled initialization template with alignment metadata. `GuestTlsAllocator` creates independent, correctly aligned per-thread TLS images, carries PT_TLS.p_vaddr and p_align into mapping, charges temporary storage to the guest memory budget, and supports move-only RAII ownership. `GuestTlsMapping` builds the AArch64 System V Variant I static layout: TP points to a 16-byte TCB, ABI padding is calculated from PT_TLS.p_vaddr and p_align, the initial module TLS image follows, and a minimal DTV contains generation 1 and module-ID-1's TLS pointer. Guest TP is the TCB address, not the TLS image address. This is a static initial-module layout only: dynamic TLS allocation, TLSDESC resolvers, Switch-specific TCB conventions, and safe TPIDR_EL0 installation during an isolated guest context remain unimplemented. Android's Bionic TPIDR_EL0 is never read or modified by the current code.
- Generic ELF PT_LOAD mapping, page-permission finalization, the limited AArch64 RELATIVE RELA subset, and TLS template preparation exist. They are not a Switch NSO/NRO loader and do not provide symbol resolution, Switch import resolution, a host context switch, exception/syscall bridges, or native guest entry.
- Bounded NSO0/NRO0 header inspection and segment materialization are implemented, including raw-LZ4 NSO decompression, segment bounds/overlap checks, NRO's embedded 0x80-byte start/header in text, supported aligned-header flag, NRO dynstr/dynsym bounds, NSO module-name/embedded extents, declared file size, and build ID. NSO hash-verification flags and ZBIC compression, and compressed NRO content, are rejected until supported. MOD0 discovery and bounded dynamic metadata inspection validate duplicate relocation tags, pointer/size pairs, RELA/RELR entry sizes, writable relocation targets, symbol-free AArch64 RELATIVE RELA entries, and RELR bitmap decoding under a hard expanded-count cap. The mapper applies only these validated relative relocations transactionally with an explicit page-aligned load bias while mappings are writable, then finalizes permissions; failure unmaps the partially built module. RELA computes load_bias + addend; RELR adds load_bias to the in-place addend. Targets cannot overlap MOD0, the dynamic table, or relocation tables. REL, PLT, text relocations, and symbol imports remain unsupported. Paired libnx LNY0/LNY1 extensions are parsed; GOT and RELRO ranges are validated against writable data, and page-aligned RELRO pages become read-only after relocation. Partial extension pairs, out-of-range metadata, and non-page-aligned RELRO ranges are rejected. LNY2 version metadata is not yet interpreted. Current tests use format-derived synthetic fixtures and do not establish retail-module compatibility. KIP parsing and actual title loading remain unimplemented; ELF validation alone cannot load a retail Switch title.
- An explicit AArch64 guest thread context/lifecycle model stores x0-x30, 128-bit vector registers, FPCR/FPSR, SP, PC, PSTATE, guest TP value, stack bounds, and Created/Runnable/Running/Blocked/Exited states. It owns RAII guest stack and guest TLS mappings, releasing both on exit. The execution preflight verifies Runnable state, PC alignment and executable-page permission, a writable mapped 16-byte stack window below SP, and a mapped readable/writable TLS block whose guest address matches the thread's guest TP. It returns a precise rejection reason and deliberately stops at `NativeContextBackendUnavailable`: a real context switch, Android ABI preservation, guest TCB/TLS variant setup, syscall/service bridges, and exception/signal recovery are still absent. A data-only `GuestHostBoundary` carries validated guest SP/PC/TP/PSTATE; it does not capture host registers, alter Android TPIDR_EL0, or transfer control.
- No targeted CPU translator, NVN decoder, Maxwell shader translator, Vulkan rendering pipeline, or renderer yet.

## Engineering rules

- Native first; bridge second; translate only when necessary.
- Never build an instruction-by-instruction CPU interpreter as the default.
- Do not execute guest entry points until loader, ABI, TLS, memory, and syscall requirements are validated.
- Keep ABI/service compatibility separate from CPU execution.
- Graphics command/shader translation is required for Maxwell/NVN-to-Adreno compatibility.
- Avoid unnecessary copies and conversions; use direct host/Vulkan resources when safe.
- Do not claim game compatibility until validated on the target device with reproducible tests.
