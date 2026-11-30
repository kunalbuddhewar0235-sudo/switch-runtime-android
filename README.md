# Switch Translation Runtime for Android

An Android Nintendo Switch emulator project targeting ARM64 devices with Vulkan-capable Adreno GPUs. The selected direction is a hybrid emulator: reuse a proven Switch compatibility core and its CPU/GPU translation backends, while retaining this repository's Android integration and device-specific diagnostics where useful. Not based on Peanuts Native.

## Core policy: compatibility first, low-latency translation second

This project is intended to become a real Switch emulator, not merely a generic compatibility layer. The current repository is still an experimental foundation and does not yet launch Switch games.

- **CPU:** Prefer the selected upstream core's supported AArch64 JIT/recompiler path, with native execution only where the upstream runtime safely supports it. Do not build an independent guest executor unless tests demonstrate a concrete advantage.
- **System:** Reuse the upstream Horizon kernel/HLE, process, thread, memory, loader and service implementations. Android APIs are host facilities, not replacements for Switch system semantics.
- **Graphics:** Reuse the upstream Maxwell/NVN command processing, shader recompiler and Vulkan renderer. Tune the Vulkan path for Adreno 810 only after correctness tests.
- **Latency:** Measure CPU dispatch/JIT cost, shader compilation stalls, Vulkan queue synchronization, frame pacing and input-to-display latency. Optimize measured bottlenecks without disabling correctness checks.
- **Memory:** Treat 4 GiB as a guest accounting ceiling, not a physical RAM reservation. Keep host/runtime allocations and Vulkan heap use separately accounted.
- **Safety:** Preserve the existing experimental backend as diagnostic-only until the upstream core is integrated and regression-tested.

## Target device

- Nothing Phone 3a
- Qualcomm Snapdragon 7s Gen 3 / Adreno 810
- Android ARM64
- Vulkan backend

## Implemented foundation

- Android/Kotlin application shell and JNI bridge.
- C++20 native library.
- 5 GiB application accounting ceiling with 4 GiB guest sub-budget; this is not a kernel RAM reservation.
- Anonymous mmap-backed guest region manager with bounds checks, logical per-page permissions, and kernel-enforced mprotect transitions. Mappings now reserve the exact requested guest virtual address with collision-safe MAP_FIXED_NOREPLACE; occupied addresses fail rather than replacing Android mappings. This preserves guest PC-relative and pointer semantics when reservations succeed. Android process-map collisions and device-specific availability still require on-device validation.
- Host ABI diagnostics (architecture, pointer width, page size).
- Bounded ELF64/AArch64 image validation: header and program-header bounds, load-segment ranges, alignment, entry-point checks, and writable-executable segment rejection.
- Guest PT_LOAD segment mapping into the guest memory manager, with one bulk copy per file-backed segment, zero-filled BSS, merged page mappings for shared PT_LOAD pages, temporary non-executable write access during initialization, unioned per-page permissions with W^X enforcement, and rollback on failure.
- A bounded dynamic RELA parser and AArch64 `R_AARCH64_RELATIVE` relocation application before final memory protection. Unsupported symbol-based, REL, and PLT relocations are rejected rather than guessed.
- PT_TLS metadata validation and zero-filled initialization templates. `GuestTlsAllocator` creates independent aligned staging copies; `GuestTlsMapping` copies each image into a page-aligned guest virtual mapping with read/write and non-execute permissions. The staging block can then be released, leaving GuestMemory as the authoritative TLS storage. Guest TP is set to that guest mapping address in the saved context only; Android TPIDR_EL0 is never read or changed.
- Vulkan instance initialization, physical-device discovery, graphics/compute queue inspection, and a smoke test that creates a logical device and retrieves its graphics queue. The test device is released afterward; persistent rendering resources are not implemented.
- The Vulkan probe does not yet create a rendering device, surface, swapchain, or execute translated shaders.

## Not implemented yet

- Full guest module loading and execution: segment mapping/protection, relocations, TLS, exception and syscall compatibility.
- Bounded NSO0/NRO0 inspection and segment materialization: validates fixed headers and file/memory ranges, copies uncompressed segments or decodes bounded raw-LZ4 NSO blocks, and charges temporary segment buffers to the runtime memory ledger. NSO hash-verification flags and ZBIC compression are rejected until implemented; this avoids accepting images whose requested integrity checks are skipped. NSO dynamic string/symbol extents are checked against rodata bounds. MOD0 header discovery and bounded dynamic-table inspection validate relocation pointer/size pairs, duplicate tags, and RELA/RELR entry sizes, but do not apply Switch module relocations or resolve imports. NRO parsing now accounts for the 0x80-byte start/header structure embedded in the first text segment, accepts the aligned-header flag, rejects the newer compressed-NRO flag, and bounds dynstr/dynsym against rodata. NSO module-name termination and embedded/dynstr/dynsym extents are bounded. Synthetic NSO/NRO MOD0 fixtures cover the start-stub pointer, dynamic table bounds, AArch64 RELA/RELR decoding, unsupported symbol/PLT/text relocation rejection, and metadata-overwrite checks. RELA accepts only symbol-free R_AARCH64_RELATIVE (plus ignored NONE); RELR bitmaps are expanded under a strict relocation-count cap. The module mapper applies these relative relocations transactionally using an explicit page-aligned load bias while mappings are writable, then applies final segment permissions; any failure rolls back the mappings. RELA uses load_bias + addend; RELR adds load_bias to the in-place addend. Targets are restricted to writable data/BSS and may not overwrite MOD0 or dynamic relocation metadata. RELRO LNY0/LNY1 processing and symbol/import resolution remain unsupported. These are format-derived synthetic tests, not validation against a retail module. Module BSS is mapped as zero-initialized memory contiguous after the data segment, with guest-memory accounting and rollback. NSO execute-only text flag is reflected in guest page permissions. KIP, verified relocation application, import resolution, and game launch remain unsupported. Standard ELF validation alone is not a Switch game/package loader.
- Guest AArch64 thread context and lifecycle data model (GPRs, SIMD/FP state, SP, PC, PSTATE, guest TP value, stack bounds, and lifecycle states), owning both stack and TLS guest mappings.
- RAII guest stack and TLS mappings with guest permissions and a guarded execution-entry check. A host/guest boundary preflight validates guest entry, executable permission, mapped stack, and mapped TLS. It deliberately refuses native entry: backing memory is mapped at unrelated host addresses, no AArch64 register/stack context switch exists, and Android TPIDR_EL0 cannot yet be safely virtualized for guest TLS.
- Targeted CPU/ABI translation for demonstrated incompatibilities.
- NVN command decoding and Maxwell shader translation.
- Vulkan logical-device/resource/pipeline execution and presentation.
- DRS based on real GPU/frame-time telemetry.
- Game loading or commercial-title compatibility.

## Build

Open in Android Studio or run:

```bash
gradle :app:assembleDebug
```

Requires Android SDK 35 and NDK 27.2.12479018. GitHub Actions builds the debug APK and runs the native memory tests.

## Next implementation order

1. Validate NSO/NRO parsing and relocation metadata against real, legally obtained module fixtures; current fixtures are synthetic and must not be represented as retail validation.
2. Validate relocation application against legally obtained real module fixtures; implement MOD0 LNY0/LNY1 RELRO handling only after validating extension semantics, then add explicit module lifecycle semantics.
3. Add only required ABI/syscall bridges; retain direct native execution for compatible code.
4. Implement NVN command decoding and Maxwell shader translation to Vulkan.
5. Add Vulkan device, memory, pipeline, synchronization, and presentation paths.
6. Add telemetry-driven DRS and validate on Adreno 810.

Firmware and cryptographic keys are not distributed by this project. Any content support must respect the user's legal rights.

## Licensing

This project is licensed under the GNU General Public License, version 3 or (at your option) any later version. See [COPYING](COPYING).

Third-party components retain their own applicable copyright and licence notices. The project will maintain a component-level dependency and provenance inventory; the top-level licence does not replace those obligations.
