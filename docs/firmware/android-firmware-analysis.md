# Android firmware analysis pipeline

Status: design and integration contract. This document does not claim that decryption or extraction is implemented.

## Goals

Process firmware files selected by the user from Android Storage Access Framework (SAF), using only firmware and cryptographic keys the user is legally entitled to use. Keep this subsystem isolated from the game execution/runtime path.

## Engine choice

Use NSTool as the first native format engine candidate because its documented format coverage includes NCA, PFS0/HFS0, RomFS, CNMT, INI1, KIP1, NSO0, NRO0 and XCI. Build and validate an ARM64 Android/Termux-compatible executable from its source; do not download opaque prebuilt binaries or bundle copyrighted firmware/keys. Keep hactool 1.4 as a secondary compatibility/reference backend for formats it documents (including Package1/Package2). Do not assume LibHac/hactoolnet is a maintained Android-ready dependency without a fresh build and license audit.

References:
- https://github.com/Pipetto-crypto/nstool-termux
- https://github.com/SciresM/hactool
- https://github.com/jakcron/nstool/releases

## Android architecture

1. SAF import: use ACTION_OPEN_DOCUMENT / ACTION_OPEN_DOCUMENT_TREE and persist read permission. Do not request broad storage permission.
2. Input staging: stream selected files into app-private cache with bounded buffers; never load an entire NCA/ZIP into RAM. Preserve original names and record SHA-256, size and source URI metadata.
3. ZIP handling: inspect central directory, reject path traversal/absolute paths/symlinks, enforce per-entry and total expanded-size limits, and extract only into an app-private job directory.
4. Key import: user explicitly selects their own prod.keys (and title.keys if needed). Parse locally, validate key names/lengths, keep key material out of logs, crash reports, analytics, Git, exported reports and command-line arguments. Store only in app-private no-backup storage; provide an explicit delete action. Never download, generate, derive or distribute console keys.
5. Native engine: run a pinned, source-built ARM64 NSTool backend through a narrow JNI/NDK bridge or app-private executable. Pass file descriptors/paths and structured arguments; do not build shell command strings from filenames. Capture bounded stdout/stderr and cancellation.
6. Extraction: first inventory PFS0/HFS0 and CNMT; map content IDs to NCA files; extract only supported content types into a per-job directory. For patch NCAs, require the matching base NCA where the engine requires it. Never silently treat a patch as a standalone full filesystem.
7. Validation: verify NCA section integrity/hashes where supported, check output paths remain under the job root, reject symlinks/path escapes, compare extracted byte counts, and mark unsupported/failed files explicitly.
8. Analysis handoff: emit a manifest containing firmware metadata, CNMT records, NCA content type/key generation/rights ID (metadata only), extracted module paths, hashes, engine version, warnings and failure reasons. Feed validated KIP/INI1/NSO/NPDM/module artifacts into a separate static-analysis stage; do not execute firmware modules.
9. Resource controls: one extraction job at a time initially; bounded I/O buffers, cancellation, free-space preflight, low-storage handling and progress callbacks. Never reserve the phone's RAM or claim a fixed 4 GiB allocation.

## Suggested app-private layout

`files/firmware/jobs/<job-id>/input/`
`files/firmware/jobs/<job-id>/inventory/`
`files/firmware/jobs/<job-id>/extracted/`
`files/firmware/jobs/<job-id>/manifest.json`

Keys must remain separate from job output and must never be copied into this tree.

## Required implementation sequence

- [ ] Add SAF picker and persisted URI permission.
- [ ] Add bounded ZIP inspection/extraction and hostile-archive tests.
- [ ] Build NSTool for Android arm64-v8a; record source commit, license and compiler flags.
- [ ] Add native engine adapter with cancellation and bounded logs.
- [ ] Add key-file picker/parser and redaction tests.
- [ ] Add CNMT/NCA inventory and content-to-CNMT association.
- [ ] Add safe extraction, integrity verification and patch/base handling.
- [ ] Add manifest export and analysis handoff.
- [ ] Test on Android 13+ and the target Nothing Phone 3a; measure peak RSS, storage and thermal behavior.

## Acceptance criteria

- No key or firmware payload is bundled in the APK or repository.
- No key material appears in logs, exported manifests, crash reports or command-line arguments.
- ZIP traversal, absolute paths, symlinks, malformed CNMT, truncated NCA, wrong keys, missing title keys, missing patch base, low storage and cancellation are tested.
- Unsupported formats produce explicit per-file errors rather than partial-success claims.
- A complete job reports input hashes, engine version, extracted hashes, validation results and failures.
- Firmware analysis is read-only; it does not flash, modify, boot or execute console firmware.

## Important limitations

NCA decryption needs appropriate user-supplied keys. Rights-managed content may also need a corresponding title key/ticket. A CNMT file is metadata and does not itself contain the decryption keys. Some patch content requires its base content. Successful file extraction is not equivalent to complete reverse engineering of Horizon OS.
