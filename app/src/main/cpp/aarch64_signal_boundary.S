// Diagnostic-only AArch64 signal boundary test.
// The test briefly installs a non-Bionic TPIDR_EL0 marker, issues raw tgkill,
// and returns to host TP without executing C/C++ while the marker is active.
.text
.p2align 2
.global switchruntime_aarch64_signal_roundtrip
.type switchruntime_aarch64_signal_roundtrip, %function
switchruntime_aarch64_signal_roundtrip:
    bti     c
    // x0=guest TP marker, x1=host TP, x2=pid, x3=tid, x4=signal.
    stp     x19, x20, [sp, #-16]!
    str     x30, [sp, #-16]!
    mov     x19, x1
    mov     x20, x0

    // No C/Bionic calls are permitted between these instructions.
    msr     tpidr_el0, x20
    mov     x0, x2
    mov     x1, x3
    mov     x2, x4
    mov     x8, #131              // __NR_tgkill on AArch64 Linux
    svc     #0
    // Observe TPIDR_EL0 at the first instruction after rt_sigreturn.
    mrs     x9, tpidr_el0
    adrp    x10, switchruntime_signal_probe_returned_tp
    str     x9, [x10, :lo12:switchruntime_signal_probe_returned_tp]
    // Restore host TP immediately before returning to C++.
    msr     tpidr_el0, x19

    ldr     x30, [sp], #16
    ldp     x19, x20, [sp], #16
    ret
.size switchruntime_aarch64_signal_roundtrip, .-switchruntime_aarch64_signal_roundtrip

.p2align 2
.global switchruntime_aarch64_signal_handler
.type switchruntime_aarch64_signal_handler, %function
switchruntime_aarch64_signal_handler:
    bti     c
    // Kernel signal-handler ABI: x0=signo, x1=siginfo, x2=ucontext.
    // Preserve the restorer LR and callee-saved registers before calling C.
    stp     x29, x30, [sp, #-16]!
    stp     x19, x20, [sp, #-16]!
    stp     x21, x22, [sp, #-16]!
    mov     x19, x0
    mov     x20, x1
    mov     x21, x2

    // Record the interrupted guest TP, then restore host TLS before C.
    mrs     x9, tpidr_el0
    adrp    x10, switchruntime_signal_probe_observed_tp
    str     x9, [x10, :lo12:switchruntime_signal_probe_observed_tp]
    adrp    x10, switchruntime_signal_probe_host_tp
    ldr     x10, [x10, :lo12:switchruntime_signal_probe_host_tp]
    msr     tpidr_el0, x10

    mov     x0, x19
    mov     x1, x20
    mov     x2, x21
    bl      switchruntime_signal_probe_host_callback

    // Restore the guest TP before returning to the kernel restorer. The
    // subsequent rt_sigreturn restores the interrupted GPR/FP state.
    adrp    x10, switchruntime_signal_probe_observed_tp
    ldr     x9, [x10, :lo12:switchruntime_signal_probe_observed_tp]
    msr     tpidr_el0, x9

    ldp     x21, x22, [sp], #16
    ldp     x19, x20, [sp], #16
    ldp     x29, x30, [sp], #16
    ret
.size switchruntime_aarch64_signal_handler, .-switchruntime_aarch64_signal_handler

.section .note.GNU-stack,"",%progbits
