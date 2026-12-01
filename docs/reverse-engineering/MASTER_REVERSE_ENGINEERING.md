# Nintendo Switch Firmware Reverse-Engineering Master Record

**Status:** In progress — baseline index, not a completed reverse engineering.
**Firmware target:** Nintendo Switch firmware 23.5.0 (as identified by the repository's existing firmware-derived notes).
**Primary raw source:** `switch-firmware-complete-reverse-engineering.json` (large source file; its full contents have not yet been re-opened in this session).
**Purpose:** Maintain a readable, evidence-traceable record that can later drive Switch Runtime research without mixing firmware facts with Android implementation assumptions.

---

## 1. Reading rules and confidence labels

Every technical claim must be classified:

- **CONFIRMED** — directly supported by inspectable firmware disassembly/data and preferably corroborated by cross-references or independent evidence.
- **SUPPORTED** — directly observed in one source location, but function role or broader meaning is not fully established.
- **INFERRED** — plausible interpretation; evidence and alternatives must be stated.
- **UNKNOWN** — not yet established.
- **HOST-FACT** — Android/Linux/ARM host behavior, not a claim about Horizon.
- **IMPLEMENTED** — present in Switch Runtime source code; implementation does not itself prove firmware semantics.

For every reverse-engineered routine, record: firmware version, image/module, file offset and/or virtual address (never confuse them), instruction bytes/disassembly, callers/callees, inputs, outputs, register/stack effects, memory and hardware interactions, cross-references, confidence, open questions, and runtime implications.

Do not infer an ABI, scheduler policy, SVC meaning, cache policy, or GPU protocol from a symbol name or isolated instruction sequence.

## 2. Scope and subsystem order

Research from boot and architectural foundations upward:

1. Firmware image inventory, module boundaries, address maps, symbols and source provenance.
2. Boot chain and CPU execution state: EL transitions, vector setup, exception entry/return, register preservation.
3. MMU and address spaces: translation regimes, TTBRs, page tables, TLB maintenance, permissions and faults.
4. Memory management: allocators, mappings, physical/virtual memory, IPC/shared memory and process limits.
5. Cache and synchronization: cache hierarchy discovery, maintenance operations, barriers, atomics, CPU/GPU coherency.
6. Horizon kernel: threads, scheduling, priorities, preemption, interrupts, waits, events, mutexes and SVC dispatch.
7. Process and executable loading: Loader, NCM/content metadata, NCA, PFS0, RomFS, code loading and process startup.
8. Services and IPC: service manager, ports/sessions, handles, TLS and service lifecycle.
9. Tegra GPU: device initialization, memory mapping, command submission, syncpoints/fences, channels, NVN-facing behavior.
10. Game lifecycle and end-to-end execution: launch, resource setup, synchronization, teardown and error paths.

For each subsystem, first map evidence, then describe behavior, then consider emulator/runtime implications. Do not reverse that order.

## 3. Evidence already recorded in repository notes

The following are carried forward from `docs/FIRMWARE_DERIVED_OPTIMIZATIONS.md`. The raw report still needs to be re-opened and independently checked before promoting these observations to fully audited findings.

### E-0001 — Zeroing routine uses DC ZVA-sized stepping

- **Status:** SUPPORTED (existing repository note; raw disassembly not yet re-audited in this session)
- **Reported location:** offset `0x6b450` (address-space/module mapping must be verified)
- **Observation:** a zeroing routine uses `DC ZVA` at successive `0x40` offsets; reported stride is 64 bytes.
- **What this establishes:** the observed routine processes memory in 64-byte steps using DC ZVA.
- **What it does not establish:** universal cache-line size for every core, Android host behavior, or permission to issue DC ZVA from app userspace.
- **Runtime note:** Android/Linux anonymous mappings are zero-filled on first read by the OS contract; do not copy privileged Horizon instructions into app code.

### E-0002 — Cache-range alignment and barrier

- **Status:** SUPPORTED (existing repository note; raw disassembly not yet re-audited in this session)
- **Reported locations:** around offsets `0x69270` and `0x69300`
- **Observation:** cache-range handling rounds boundaries to 64-byte alignment and issues `DSB SY` after the operation.
- **Open questions:** exact routine boundaries, operation selector, direction (clean/invalidate/clean+invalidate), handling of zero length/overflow, and all dispatch targets.

### E-0003 — Cache geometry discovery

- **Status:** SUPPORTED (existing repository note; raw disassembly not yet re-audited in this session)
- **Reported registers:** `CLIDR_EL1`, `CSSELR_EL1`, `CCSIDR_EL1`
- **Observation:** routines inspect cache hierarchy/geometry, select cache levels and use barriers.
- **Open questions:** exact loop, level filtering, line/way/set calculations, supported levels, and call sites.

### E-0004 — Android anonymous mapping zero-fill optimization

- **Status:** IMPLEMENTED + HOST-FACT (not a Horizon firmware behavior)
- **Implementation:** `GuestMemory::map` uses private anonymous mappings and no longer eagerly `memset`s the entire range after `mmap`.
- **Reason:** newly created anonymous Linux/Android pages read as zero; leaving them untouched preserves zero-fill semantics while avoiding eagerly touching all pages.
- **Validation limit:** existing tests establish zero-read correctness, not a measured performance gain. Target-device page-fault, mapping-latency and RSS measurements remain necessary.

## 4. Address and module ledger

Do not enter a bare address without its address domain.

| Record | Module/image | File offset | Virtual address | Function/region | Confidence | Notes |
|---|---|---:|---:|---|---|---|
| A-0001 | Unknown | 0x6b450 (reported) | Unknown | Zeroing routine | SUPPORTED | Resolve module and VA |
| A-0002 | Unknown | 0x69270 (reported) | Unknown | Cache range handling | SUPPORTED | Resolve exact routine |
| A-0003 | Unknown | 0x69300 (reported) | Unknown | Cache operation/barrier region | SUPPORTED | Resolve exact routine |

## 5. Investigation queue

### Phase 0 — Source integrity and corpus inventory
- [ ] Obtain the raw firmware research JSON and verify it parses.
- [ ] Record SHA-256, byte size, firmware version, extraction tool/version and source provenance.
- [ ] Inventory top-level keys, report sections, module names, address ranges, disassembly records and references.
- [ ] Preserve original source unchanged; create normalized extracts separately.
- [ ] Build a source index so every finding links to an exact JSON path and/or source page/line.

### Phase 1 — CPU and exception architecture
- [ ] Identify boot CPU entry and execution levels.
- [ ] Map VBAR_EL1 vector table and each exception class.
- [ ] Trace exception prologue/epilogue and register save/restore.
- [ ] Trace ERET paths and EL transitions.
- [ ] Identify SVC dispatch only by tracing the actual dispatch table and handlers.
- [ ] Reconstruct context layout from all save/restore paths, not assumptions.

### Phase 2 — MMU and memory
- [ ] Trace TTBR setup and translation-control registers.
- [ ] Decode page-table format, granule, address sizes and attributes.
- [ ] Trace TLB invalidation scope and barriers.
- [ ] Map page allocation, mapping, unmapping and fault handling.
- [ ] Separate physical memory, kernel VA, process VA and GPU VA.

### Phase 3 — Cache and synchronization
- [ ] Map cache discovery algorithm and dispatch table.
- [ ] Identify clean, invalidate and clean+invalidate paths.
- [ ] Trace DC/IC operations and exact barriers.
- [ ] Identify atomics, locks, wait/wake and CPU/GPU synchronization.
- [ ] Document guest-visible semantics separately from host cache implementation.

### Phase 4 — Kernel and services
- [ ] Trace thread creation, context switch, priority changes and preemption.
- [ ] Identify interrupt and timer paths.
- [ ] Reconstruct waitables, events, mutexes, semaphores and IPC.
- [ ] Map SVC number to handler and behavior with evidence for every entry.

### Phase 5 — Loading and GPU
- [ ] Trace NCM content resolution and Loader process creation.
- [ ] Document NCA/PFS0/RomFS parsing and executable mapping.
- [ ] Trace GPU device/channel setup and command submission.
- [ ] Map GPU virtual memory, fences/syncpoints and cache/coherency rules.
- [ ] Separate Tegra hardware behavior from NVN and emulator translation layers.

## 6. Required final deliverables

1. `MASTER_REVERSE_ENGINEERING.md` — readable narrative, subsystem maps and conclusions.
2. `evidence_ledger.jsonl` — one machine-readable JSON object per finding, with stable IDs and source pointers.
3. `module_inventory.json` — module metadata, address ranges, hashes and source references.
4. `address_map.csv` — module, address domain, file offset, VA, symbol/region, confidence.
5. `open_questions.md` — unresolved items, evidence needed and next action.
6. Optional per-subsystem files for CPU, MMU, cache, kernel, loader, services and GPU.

## 7. Evidence ledger JSONL schema

Each line must be valid standalone JSON. Suggested fields:

```json
{
  "id": "E-0000",
  "title": "Short factual title",
  "status": "confirmed|supported|inferred|unknown|host-fact|implemented",
  "firmware_version": "23.5.0",
  "module": null,
  "address": {
    "file_offset": null,
    "virtual_address": null,
    "address_space": null
  },
  "source": {
    "file": "switch-firmware-complete-reverse-engineering.json",
    "json_path": null,
    "page_or_line": null,
    "disassembly": null
  },
  "observation": "What is directly visible in the source",
  "interpretation": "What the observation likely means",
  "limitations": ["What this evidence does not prove"],
  "cross_references": [],
  "runtime_implications": [],
  "validation_needed": [],
  "confidence": 0.0
}
```

## 8. Current stop conditions

- The complete raw JSON has not been available for direct inspection in this work session. Do not claim a fresh full-corpus analysis.
- The offsets above are carried forward from an existing repository note and are not yet mapped to module-relative offsets versus absolute addresses.
- No scheduler, SVC ABI, full MMU model, GPU command protocol, or retail NSP/XCI launch path is considered reconstructed by this document.
- No firmware-derived optimization should be merged into runtime code until its evidence and host compatibility are separately reviewed.

**Next required input:** make the raw JSON available in the repository workspace or attach it to the conversation. Then populate the inventory and evidence ledger from the actual source, starting at boot/CPU entry and following references subsystem by subsystem.
