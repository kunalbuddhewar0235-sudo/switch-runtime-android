# AArch64 guest execution backend: architecture decision

## Decision

Use a dedicated Android-created guest worker pthread, with a small AArch64 assembly entry/return boundary. Keep Android/Bionic calls on host-side threads and only enter guest code on the worker while the worker is in a tightly controlled guest phase. Do not change TPIDR_EL0 on the UI thread or on a thread that continues to call Android/Bionic.

The backend remains disabled until the TLS and signal requirements below have executable tests on the target Android device.

## Alternatives considered

### A. Switch TPIDR_EL0 on an ordinary application thread

Rejected. Android Bionic owns a nontrivial thread-pointer layout, including stack-guard and sanitizer/runtime slots. Its own documentation warns that common ELF TLS variants conflict with Bionic's layout. A guest TP value cannot safely replace Bionic's TP while C++, libc, JNI, logging, allocation, or a normal signal handler may execute.

### B. Dedicated guest pthread plus assembly boundary

Selected as the native-first target. Android creates and joins the pthread using public pthread APIs. The worker captures its host TPIDR_EL0 while still in normal Bionic execution. AArch64 assembly saves the host callee-saved register state and stack, loads guest state, and transfers to a guest entry trampoline. Guest return/yield restores the host state before returning to C++.

This does not make arbitrary guest SVC instructions safe. It only solves the CPU entry/return boundary. The worker must not call Bionic, JNI, C++ runtime services, allocators, or logging while guest TPIDR_EL0 is installed.

### C. Translate all guest TLS and system instructions

Rejected as the default. It avoids changing TPIDR_EL0 but requires instruction decoding, rewriting/code-cache support, relocation of PC-relative branches, and register-preserving helper sequences. It is a targeted fallback for instructions that cannot be safely handled natively, not the baseline.

## Register and stack contract

The assembly boundary must have an explicit, versioned layout shared by C++ static assertions and assembly offsets.

- Save host AAPCS64 callee-saved x19-x29, x30, SP, and d8-d15 before leaving the host C++ frame. Host caller-saved registers are allowed to be clobbered by the C function-call ABI.
- Save/restore the guest architectural state required by the guest ABI: x0-x30, SP, PC, NZCV-compatible user PSTATE bits, v0-v31, FPCR, and FPSR. Do not attempt to write privileged PSTATE bits.
- Guest entry uses an explicit return trampoline in LR. A guest RET to that trampoline records the guest return value and restores the host frame.
- Any yield path must enter a defined bridge/trampoline; arbitrary guest control flow cannot be assumed to return.
- Maintain 16-byte SP alignment at every AAPCS64 boundary. Guest stack bounds and guard regions remain owned by GuestStack.
- No C++ exceptions may cross the assembly boundary.

## TLS contract

- Keep the existing GuestMemory TCB/DTV representation as guest memory, not as a host pthread_internal_t.
- The worker captures its Bionic TP before guest entry. Guest TPIDR_EL0 is installed only while the worker is executing guest code.
- No Android/Bionic function may execute while guest TPIDR_EL0 is active.
- Host TP must be restored before any C++/libc callback, cleanup, allocator, logging, or pthread API call.
- A signal trampoline is mandatory before guest TPIDR_EL0 switching can be enabled. It must preserve the interrupted guest state, make host TLS valid before calling any C handler, and return to the interrupted guest with the correct guest TP. Synchronous faults and asynchronous signals both need tests. If this cannot be guaranteed with public Android interfaces, use a no-TP-switch translated TLS fallback and keep native entry disabled for modules that require unsupported TLS instructions.
- Upstream Linux arm64 signal code builds `rt_sigframe` from `siginfo_t` and `ucontext`, restores x0-x30/SP/PC/PSTATE and FP/SVE-related records in `rt_sigreturn`, and separately manages TPIDR_EL0 as per-thread TLS during task context switches. The inspected upstream signal restore path does not restore TPIDR_EL0 from the signal frame. Therefore a user-space guest TPIDR_EL0 value must be treated as live across signal delivery unless the exact device kernel proves otherwise. A normal C signal handler would then see the guest TP, not Bionic's host TP. This makes an assembly-first signal trampoline plus a carefully validated return path a hard requirement, not an optional optimization. The device kernel release/build must be recorded and its matching vendor kernel source checked before relying on upstream behavior. See `https://code.googlesource.com/linux/torvalds/linux/+/69d5e722be949a1e2409c3f2865ba6020c279db6/arch/arm64/kernel/signal.c` and `https://code.googlesource.com/linux/torvalds/linux/+/d2360a398f0b68722641c59aeb2623e79bd03e34/arch/arm64/kernel/process.c`.
- The current TCB/DTV implementation is only a minimal static initial-module model. It is not yet proof of complete Switch/Bionic TLS ABI compatibility.
- The device's reported kernel release/build maps to the Android GKI prebuilt record for build `16467005`, whose source-revision log identifies `4538f521463f9` (`UPSTREAM: Bluetooth: L2CAP: Fix UAF in channel timeout by holding conn ref`). This is a build/revision correlation, not proof that the retail Nothing vendor kernel has no downstream signal-path changes. The Android common `arch/arm64/kernel/signal.c` and `process.c` implementations are reference evidence only; the on-device assembly roundtrip is required to validate actual TPIDR_EL0 behavior.

## Syscall and service contract

AArch64 SVC executes a Linux syscall on Android; it does not automatically return to a user-space emulator. Therefore:
- Do not claim that the context switch intercepts guest SVC.
- Identify and validate guest SVC sites and ABI expectations before execution.
- Implement an explicit SVC/service bridge through translated call sites or a validated instruction patch/trampoline mechanism.
- Never forward unknown guest syscall numbers directly to Linux.
- Return values and errno conventions must be translated deliberately.
- Horizon service IPC, handles, events, synchronization and memory operations remain separate compatibility work.

## Implementation order and gates

1. Fix and test TLS image placement using PT_TLS.p_align, including empty PT_TLS. Implemented and covered by native tests.
2. Define the host AAPCS64 callee-saved snapshot layout with C++ compile-time offset/size checks. Implemented in `aarch64_host_boundary.hpp` and compiled by CI.
3. Add an AArch64-only assembly host boundary probe that snapshots x19-x29, x30, SP and d8-d15, calls a `noexcept` callback on the unchanged host stack, then restores the caller state. Implemented in `aarch64_boundary.S` and included only for `arm64-v8a` Android builds. This is an ABI smoke boundary, not a guest context switch; the target-device probe has passed, including exact guest-VA RX execution returning 42.
4. Add per-thread guest TLS allocation and guest-address TCB/DTV mapping, reject missing TLS and cross-GuestMemory stack/TLS ownership, and test empty PT_TLS. Implemented in `GuestTlsAllocator`, `GuestTlsMapping`, and `GuestThread` validation.
5. Add a dedicated host worker pthread with serialized task queue, drain-on-stop, and join lifecycle. Implemented as a host-only worker.
6. Capture the worker host TPIDR_EL0 while it remains in ordinary Bionic execution; verify nonzero on target AArch64 and retain it without writing the register. Implemented as a diagnostic snapshot only; no TP switching or restoration is enabled.
7. Add a host-only SIGUSR2 probe on the dedicated worker using sigaltstack and SA_SIGINFO|SA_ONSTACK; verify handler stack location and unchanged host TPIDR_EL0. Implemented and passed on the target device.
8. Add an assembly-first TPIDR_EL0 signal roundtrip diagnostic: briefly install a non-Bionic marker TP, issue raw `tgkill` without calling Bionic, enter an assembly signal handler, capture the interrupted guest TP, restore host TP before calling a minimal C callback, restore guest TP before returning to the kernel restorer, record TP at the first instruction after `rt_sigreturn`, and immediately restore host TP before returning to C++. Implemented and passed on the target device. This is a controlled signal-boundary test, not guest execution.
9. Extend signal validation to synchronous SIGSEGV/SIGBUS and asynchronous delivery while guest TP is active. The current SIGUSR2 roundtrip does not establish those paths; native guest entry remains blocked.
10. Define and test a versioned AArch64 guest register-context ABI. Implemented as `GuestAarch64Context` ABI v1 with compile-time offset, size, and alignment checks.
11. Add a controlled one-shot AArch64 assembly entry/return diagnostic using a fixed BTI/MOV/RET test stub, a mapped guest stack and TLS block, and the ABI v1 context. The probe saves host callee-saved GPRs, d8-d15, FPCR/FPSR, SP, x18 and TPIDR_EL0; it installs guest SP/TP and SIMD/GPR arguments, returns through a private trampoline, and restores host TLS before C++ resumes. It blocks asynchronous signals during this tiny diagnostic window. The test stub must obey AAPCS64 and leave reserved x18 untouched. This is not general guest execution, does not recover synchronous faults, and does not save a resumable full guest context.
12. Extend signal validation to synchronous SIGSEGV/SIGBUS and asynchronous delivery during guest execution. Current signal probes do not establish these paths; unrestricted native guest entry remains blocked.
13. Implement a resumable full guest context switch, explicit fault/yield exits, and tests for register preservation, guest TP, host TP restoration, FP/SIMD state, nested callbacks prohibited, and repeated thread reuse.
14. Add guest SVC/service interception and safe fault-to-runtime exit handling.
15. Enable guest entry only for modules whose ABI, relocations, TLS, syscall and signal requirements are supported.
12. Add guest SVC/service interception and safe fault-to-runtime exit handling.
13. Enable guest entry only for modules whose ABI, relocations, TLS, syscall and signal requirements are supported.

## Non-goals for the first backend milestone

- No complete Horizon kernel or service implementation.
- No arbitrary retail-game execution claim.
- No instruction-by-instruction CPU interpreter.
- No changing TPIDR_EL0 on the UI thread.
- No Android/Bionic calls while guest TPIDR_EL0 is active.
- No automatic forwarding of guest SVC to Linux.

## Verification

A successful host C++ test or Android APK build proves compilation and the tested invariants only. The assembly boundary, TPIDR_EL0 behavior, guest-phase signal handling, and actual guest return must be tested on the target Snapdragon 7s Gen 3 Android device before enabling guest execution. The current host SIGUSR2 probe is not evidence of general guest-phase signal safety. The controlled entry diagnostic blocks asynchronous signals and executes only a fixed non-faulting stub; it is not a production execution path.


## Stage 3: explicit guest exit-state protocol

Added `guest_execution_state.hpp` as a deterministic lifecycle model for the
future backend. It distinguishes Idle, Prepared, Running, Suspended, Exited,
and Faulted phases and carries structured exit metadata for yield, guest exit,
service call, synchronous fault, and asynchronous signal events. The
`prepare` transition validates that the associated `GuestThread` is
initialized, runnable, and has aligned PC/SP plus a nonzero guest TP.

The state model is deliberately not an execution backend: it does not enter
assembly, install signal handlers, change TPIDR_EL0, capture registers, or
recover faults. Its native CI test exercises valid and invalid transitions
using real GuestMemory, GuestStack, GuestTlsMapping, and GuestThread objects.

### Remaining backend gates

- Implement an AArch64 entry/exit protocol that captures the complete guest
  architectural register image, including x16-x18 and x30, without borrowing
  a guest-visible register as an untracked host-frame pointer.
- Define the guest yield/exit mechanism and ensure the assembly return path
  can recover host SP and host TLS without depending on guest-controlled
  registers or writable guest memory.
- Add register-pattern tests for x0-x30, v0-v31, FPCR/FPSR, SP/PC and permitted
  PSTATE flags, including repeated entry/return and worker reuse.
- Implement and validate synchronous-fault and asynchronous-signal exits
  before any general guest entry is enabled.
- Keep the production execution gate closed until the above are device-tested.


## Stage 4: controlled GPR/SIMD context roundtrip

Added `aarch64_guest_context.S` and `aarch64_guest_context.hpp` for a
controlled AAPCS64 guest *function-call* diagnostic. The diagnostic loads
guest argument/callee-saved GPR values, loads all 128 bits of v0-v31, installs
the guest TPIDR_EL0/FPCR/FPSR, branches to a fixed trusted function, captures
x0-x17 and x19-x30 plus v0-v31 on its return, records guest SP/TPIDR_EL0/
FPCR/FPSR/NZCV, and restores host x19-x29/x30, SP, x18, host TPIDR_EL0,
FPCR/FPSR and the AAPCS64 callee-saved low lanes d8-d15 before returning to
C++.

The device diagnostic copies a fixed assembly register-pattern function into
GuestMemory, makes it RX, then performs three consecutive call/return
roundtrips. It checks GPR patterns, all 16 bytes of each SIMD register,
guest FPCR/FPSR, guest TPIDR_EL0 readback, guest SP, and host TPIDR_EL0/
FPCR/FPSR restoration. This is materially stronger than the prior x0/x1
return-value stub.

### Explicit limits of Stage 4

- This is still a trusted, non-faulting function-call diagnostic, not a
  resumable guest context switch. It cannot suspend at arbitrary PCs or
  resume arbitrary guest instruction streams.
- x18 is Android's reserved platform register and temporarily carries the
  private host-frame pointer. Guest code must not read or modify x18. This
  constraint is not a security boundary against malicious guest code.
- x16 is IP0 and carries the entry branch target at the call boundary.
  x30 is the return link installed by BLR. Neither is a general initial
  register restore at function entry.
- PSTATE capture is limited to user-readable NZCV; privileged PSTATE bits
  are neither read nor written.
- The assembly path does not recover synchronous SIGSEGV/SIGBUS/SIGILL/SIGFPE,
  and does not implement guest SVC/service dispatch. Asynchronous signals
  are blocked during this small diagnostic window.
- Host caller-saved GPRs and SIMD lanes are caller-clobbered under AAPCS64.
  The boundary restores the host callee-saved contract, including d8-d15,
  but does not promise a full host architectural snapshot.
- Repeated calls of the fixed test function do not prove general worker reuse,
  nested guest entry, arbitrary guest yield, or Switch title compatibility.

The general guest execution gate remains closed. The next backend stage must
provide an explicit resumable yield/exit protocol, synchronous fault landing,
signal-safe host/guest TP transitions, and tests on the target device before
any arbitrary guest PC is admitted.


## Stage 5: cooperative traps, SVC dispatch and synchronous fault exit

The context ABI is now version 2. The register prefix and all Stage 4 assembly
offsets are unchanged; a structured `GuestTrapRecord` is appended after the
versioned context fields.

The controlled entry path now uses a saved guest LR and an indirect branch to
the saved guest PC. The guest LR is initialized to the host return trampoline
for a fresh top-level context and preserved across later cooperative resumes.
The documented AAPCS64 entry scratch is x16/IP0. x18 remains reserved by the
Android platform ABI and temporarily carries the private host-frame pointer.
A guest must not read or modify x18.

An AArch64 signal wrapper is installed only around a controlled run. It uses
an alternate signal stack and handles SIGTRAP, SIGSEGV, SIGBUS, SIGILL and
SIGFPE. On the active guest worker it switches TPIDR_EL0 back to the saved
host value before invoking the bounded dispatcher. It then restores the guest
TP before returning to the kernel, edits the saved signal context to enter the
common assembly return trampoline, and lets the trampoline restore host SP,
callee-saved registers, TLS and FP state. A lock-free active-frame marker
distinguishes guest signals from signals delivered to other host threads;
non-guest signals are passed to the previous action. The guard is process-wide
and serialized; it must not overlap another guest run or a signal-action
reconfiguration by unrelated runtime code.

BRK #0x7fff is the cooperative yield trap. A rewritten SVC instruction uses
BRK #0x8000|imm, preserving the 15-bit SVC immediate as the service number.
The C++ run loop returns on yield, dispatches registered services on the host
side, resumes after the trap, and returns a structured synchronous-fault
record for the handled fault classes. Unknown services currently return
`-ENOSYS`. A bounded handler table prevents unbounded service registration.

The SVC rewriter is intentionally restricted to caller-supplied
instruction-only ranges. It is **not** applied blindly to PT_LOAD segments:
AArch64 executable segments can contain literal pools or embedded data, and
rewriting a word that merely resembles an SVC instruction would corrupt the
module. A production loader needs instruction-boundary-aware translation or
validated executable-section metadata before enabling this automatically.

### Stage 5 validation and limits

The device diagnostic now exercises three repeated register-pattern
yield/resume roundtrips, a rewritten SVC #0x12 dispatched to a test host
handler, and a deliberate null data load to verify synchronous fault return.
The Android CI workflow compiles and links the ARM64 implementation and runs
host-side ABI/SVC/runtime gating tests. CI does not execute AArch64 guest code;
the expanded diagnostic must be run on the actual Android target.

This stage is a cooperative trap backend, **not** a general resumable
arbitrary-PC context switch. x16 is the documented IP0 scratch at each entry;
guest execution must reach an explicit BRK/SVC boundary or return normally.
Asynchronous signals are blocked during the run. It does not yet implement
Nintendo Switch kernel SVC handlers, handle all kernel object/thread APIs,
translate every executable range, or prove compatibility with retail games.
General Switch module execution remains disabled pending target-device tests,
instruction-aware SVC rewriting, a real Switch service implementation, and
a user-supplied legally obtained homebrew test executable.
