# Switch Translation Runtime for Android

An independent Android runtime targeting ARM64 Android devices with Vulkan-capable Adreno GPUs. Built from scratch; not based on Peanuts Native.

## Firmware extraction in GitHub Actions

The `.github/workflows/firmware-extraction.yml` workflow is a separate analysis utility. It builds the upstream MIT-licensed `NSTool` v1.9.2 (with pinned submodules) to inspect NCA headers, report key-generation selection, extract supported NCA filesystems, and parse standalone CNMT files from firmware archives supplied by the repository owner. It does not download Nintendo firmware or keys, and it does not bypass key protection.

### One-time setup

1. Use firmware and key material that you are legally entitled to use.
2. Keep this repository private while working with proprietary firmware.
3. Create a **private GitHub Release** in this repository and upload your own firmware ZIP (or 7z) as a release asset. Do not commit firmware binaries to Git.
4. In **Settings → Secrets and variables → Actions**, add a repository secret named `SWITCH_KEYS_B64`. Its value must be the base64 encoding of your legally obtained `prod.keys` file. Optionally add `SWITCH_TITLE_KEYS_B64` as a separate base64-encoded `title.keys` file if your own firmware dump contains rights-managed NCAs requiring title keys. NSTool accepts the standard keyset format and hactool-compatible key aliases. Never put keys in workflow inputs, source files, logs, or artifacts.
5. Open **Actions → Firmware extraction (user-supplied files) → Run workflow**. Enter the private release tag and the exact firmware archive asset filename.

### Output and limitations

- The workflow builds NSTool v1.9.2 and its submodules, downloads only the named private release asset, validates the ZIP against path traversal/symlink/size limits, and attempts to extract each NCA filesystem into a one-day artifact named `switch-firmware-extracted`. It records NSTool metadata/key-selection diagnostics and parses standalone CNMT files when present.
- It includes per-NCA logs, a success/failure list, and an input SHA-256 manifest. Failed NCAs are reported individually; the job fails if no NCA can be extracted.
- Temporary key material is removed at the end of the job. The decrypted output artifact is still sensitive: download it only to a trusted device and delete it when no longer needed.
- A missing or outdated keyset, rights-managed content without the required title key, unsupported encryption/key generation, corrupt archive, or an unsupported NCA layout can prevent extraction. NSTool does not recover console-unique secrets; supply only keys you are legally entitled to use. This workflow does not derive console secrets or defeat DRM.
- CNMT records embedded inside metadata NCAs may require locating/extracting the relevant PFS0 content before parsing; this workflow only parses standalone .cnmt files if present. Full content-ID/title-version correlation remains a follow-up parser task.
- This is an analysis pipeline, not an Android runtime feature. It does not make commercial games executable in the runtime.

## Core policy: native first, translate only when required

This is a hybrid compatibility/translation runtime, not a console emulator.

- **CPU execution:** Run compatible AArch64 guest code directly on the host CPU whenever its instruction set, calling convention, memory assumptions, and execution context permit. Do not translate code that can safely run natively. Add a narrowly scoped translator or thunk only for genuinely incompatible instructions, ABI transitions, relocations, exception behavior, or privileged/system boundaries.
- **System/API boundary:** Use native Android facilities where semantics match. Provide small compatibility shims only for guest OS calls, services, synchronization, or lifecycle behavior that Android does not provide compatibly. Do not recreate a complete Horizon OS.
- **Graphics:** Translate Switch NVN/Maxwell graphics commands, GPU state, and shaders to Vulkan because Adreno does not natively execute NVIDIA Maxwell/NVN workloads.
- **Memory:** Use host allocations and Vulkan memory directly where layout and semantics are compatible. Add guest address mapping, format conversion, alias handling, or staging only where required.
- **Frame pacing:** Preserve game-requested frame timing. Dynamic resolution scaling is applied only when telemetry demonstrates that it is needed.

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
