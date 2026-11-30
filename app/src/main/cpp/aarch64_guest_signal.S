// AArch64 guest synchronous-signal bridge.
// The kernel enters with x0=signo, x1=siginfo_t*, x2=ucontext_t*.
// x18 is reserved by the guest ABI for the private host-frame pointer.
// We switch TPIDR_EL0 to the worker's saved host TP before calling C++.
// The C dispatcher edits ucontext so rt_sigreturn enters the guest-return
// trampoline. We restore guest TP before returning to the kernel restorer.
.text
.p2align 2
.global switchruntime_aarch64_guest_signal_handler
.type switchruntime_aarch64_guest_signal_handler, %function
switchruntime_aarch64_guest_signal_handler:
    bti     c
    // sigaction is process-wide. Only treat this as a guest signal when x18
    // matches the single active guest frame; otherwise chain the prior host
    // handler without touching the host TPIDR_EL0.
    adrp    x9, switchruntime_guest_active_frame
    add     x9, x9, :lo12:switchruntime_guest_active_frame
    ldar    x9, [x9]
    cbz     x9, .Lhost_passthrough
    cmp     x9, x18
    b.ne    .Lhost_passthrough
    // The entry/return trampoline has tiny TP transition windows while x18
    // still equals the frame. If current TP already equals saved host TP, this
    // is host execution and must be chained rather than treated as guest.
    ldr     x10, [x18, #104]
    mrs     x11, tpidr_el0
    cmp     x11, x10
    b.eq    .Lhost_passthrough

    stp     x29, x30, [sp, #-16]!
    stp     x19, x20, [sp, #-16]!
    stp     x21, x22, [sp, #-16]!
    stp     x23, x24, [sp, #-16]!

    mov     x19, x0
    mov     x20, x1
    mov     x21, x2
    mov     x22, x18               // host frame pointer carried in reserved x18
    mrs     x23, tpidr_el0         // guest TP must be restored before rt_sigreturn

    ldr     x9, [x22, #104]        // saved host TPIDR_EL0
    msr     tpidr_el0, x9
    ldr     x18, [x22, #200]       // restore host platform register for C++

    mov     x0, x19
    mov     x1, x20
    mov     x2, x21
    mov     x3, x23
    mov     x4, x22
    bl      switchruntime_guest_signal_dispatch

    msr     tpidr_el0, x23
    mov     x18, x22               // restore private frame for rt_sigreturn context

    ldp     x23, x24, [sp], #16
    ldp     x21, x22, [sp], #16
    ldp     x19, x20, [sp], #16
    ldp     x29, x30, [sp], #16
    ret

.Lhost_passthrough:
    stp     x29, x30, [sp, #-16]!
    stp     x19, x20, [sp, #-16]!
    stp     x21, x22, [sp, #-16]!
    mov     x19, x0
    mov     x20, x1
    mov     x21, x2
    mov     x0, x19
    mov     x1, x20
    mov     x2, x21
    bl      switchruntime_guest_signal_passthrough
    ldp     x21, x22, [sp], #16
    ldp     x19, x20, [sp], #16
    ldp     x29, x30, [sp], #16
    ret
.size switchruntime_aarch64_guest_signal_handler, .-switchruntime_aarch64_guest_signal_handler

.section .note.GNU-stack,"",%progbits
