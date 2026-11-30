// Controlled AArch64 guest function-call boundary with full volatile guest
// register/SIMD capture on return. This is a test backend, not resumable
// arbitrary guest execution.
//
// ABI constraints for this diagnostic:
// - x18 is Android's reserved platform register and carries the private host
//   frame pointer while guest code runs. Guest code must not read or modify it.
// - x16 is IP0 scratch and carries the entry PC at the branch boundary.
// - x30 is the guest LR, initialized to the host return trampoline on first entry.
// - Guest code must obey the AAPCS64 x18 platform-reserved rule.
// - The caller blocks asynchronous signals and installs synchronous trap handlers.
.text
.p2align 2
.global switchruntime_aarch64_guest_context_call
.type switchruntime_aarch64_guest_context_call, %function
switchruntime_aarch64_guest_context_call:
    sub     sp, sp, #256
    stp     x19, x20, [sp, #0]
    stp     x21, x22, [sp, #16]
    stp     x23, x24, [sp, #32]
    stp     x25, x26, [sp, #48]
    stp     x27, x28, [sp, #64]
    stp     x29, x30, [sp, #80]
    add     x9, sp, #256
    str     x9, [sp, #96]
    mrs     x9, tpidr_el0
    str     x9, [sp, #104]
    mrs     x9, fpcr
    str     w9, [sp, #112]
    mrs     x9, fpsr
    str     w9, [sp, #116]
    str     d8,  [sp, #128]
    str     d9,  [sp, #136]
    str     d10, [sp, #144]
    str     d11, [sp, #152]
    str     d12, [sp, #160]
    str     d13, [sp, #168]
    str     d14, [sp, #176]
    str     d15, [sp, #184]
    str     x0, [sp, #192]
    str     x18, [sp, #200]
    mov     x18, sp
    adrp    x9, switchruntime_guest_active_frame
    add     x9, x9, :lo12:switchruntime_guest_active_frame
    stlr    x18, [x9]

    // Install guest TP and floating-point control state before guest code.
    ldr     x16, [x18, #192]
    ldr     x9, [x16, #792]
    msr     tpidr_el0, x9
    ldr     w9, [x16, #760]
    msr     fpcr, x9
    ldr     w9, [x16, #764]
    msr     fpsr, x9
    ldr     x9, [x16, #784]
    msr     nzcv, x9

    // Restore the complete SIMD register file.
    add     x17, x16, #248
    ldr     q0,  [x17, #0]
    ldr     q1,  [x17, #16]
    ldr     q2,  [x17, #32]
    ldr     q3,  [x17, #48]
    ldr     q4,  [x17, #64]
    ldr     q5,  [x17, #80]
    ldr     q6,  [x17, #96]
    ldr     q7,  [x17, #112]
    ldr     q8,  [x17, #128]
    ldr     q9,  [x17, #144]
    ldr     q10, [x17, #160]
    ldr     q11, [x17, #176]
    ldr     q12, [x17, #192]
    ldr     q13, [x17, #208]
    ldr     q14, [x17, #224]
    ldr     q15, [x17, #240]
    ldr     q16, [x17, #256]
    ldr     q17, [x17, #272]
    ldr     q18, [x17, #288]
    ldr     q19, [x17, #304]
    ldr     q20, [x17, #320]
    ldr     q21, [x17, #336]
    ldr     q22, [x17, #352]
    ldr     q23, [x17, #368]
    ldr     q24, [x17, #384]
    ldr     q25, [x17, #400]
    ldr     q26, [x17, #416]
    ldr     q27, [x17, #432]
    ldr     q28, [x17, #448]
    ldr     q29, [x17, #464]
    ldr     q30, [x17, #480]
    ldr     q31, [x17, #496]

    // Restore GPRs. x18 is the reserved Android platform register, x16 is
    // the branch target/IP0 scratch, and x30 is the preserved guest LR.
    ldp     x0, x1, [x16, #0]
    ldp     x2, x3, [x16, #16]
    ldp     x4, x5, [x16, #32]
    ldp     x6, x7, [x16, #48]
    ldp     x8, x9, [x16, #64]
    ldp     x10, x11, [x16, #80]
    ldp     x12, x13, [x16, #96]
    ldp     x14, x15, [x16, #112]
    ldr     x17, [x16, #136]
    ldp     x19, x20, [x16, #152]
    ldp     x21, x22, [x16, #168]
    ldp     x23, x24, [x16, #184]
    ldp     x25, x26, [x16, #200]
    ldp     x27, x28, [x16, #216]
    ldr     x29, [x16, #232]

    // x16 is the IP0 scratch register at a function-call boundary.
    // x9 is restored last so it can be used to install guest SP.
    ldr     x30, [x16, #240]       // preserved guest LR / host return on first entry
    ldr     x9, [x16, #768]
    mov     sp, x9
    ldr     x16, [x16, #776]
    ldr     x9, [x18, #192]
    ldr     x9, [x9, #72]
    br      x16                    // x16 is caller-saved IP0 at this ABI boundary

.global switchruntime_aarch64_guest_signal_return
.type switchruntime_aarch64_guest_signal_return, %function
switchruntime_aarch64_guest_signal_return:
.Lguest_context_return:
    bti     c
    // Both normal guest RET and the signal trampoline arrive here. x18 points
    // at the saved host frame; guest x18 is platform-reserved by this ABI.
    // Save scratch registers before using them to recover the host frame.
    str     x9,  [x18, #232]
    str     x16, [x18, #216]
    str     x17, [x18, #224]
    mov     x9, sp
    mov     sp, x18
    str     x9, [sp, #240]           // guest SP at function return
    ldr     x16, [sp, #192]

    // Capture guest GPR state. x18 is reserved; x30 is the return trampoline.
    stp     x0, x1, [x16, #0]
    stp     x2, x3, [x16, #16]
    stp     x4, x5, [x16, #32]
    stp     x6, x7, [x16, #48]
    stp     x8, x9, [x16, #64]
    ldr     x9, [sp, #232]
    str     x9, [x16, #72]
    stp     x10, x11, [x16, #80]
    stp     x12, x13, [x16, #96]
    stp     x14, x15, [x16, #112]
    ldr     x9, [sp, #216]
    str     x9, [x16, #128]
    ldr     x9, [sp, #224]
    str     x9, [x16, #136]
    stp     x19, x20, [x16, #152]
    stp     x21, x22, [x16, #168]
    stp     x23, x24, [x16, #184]
    stp     x25, x26, [x16, #200]
    stp     x27, x28, [x16, #216]
    str     x29, [x16, #232]
    str     x30, [x16, #240]

    // Capture all 128 bits of v0-v31.
    add     x17, x16, #248
    str     q0,  [x17, #0]
    str     q1,  [x17, #16]
    str     q2,  [x17, #32]
    str     q3,  [x17, #48]
    str     q4,  [x17, #64]
    str     q5,  [x17, #80]
    str     q6,  [x17, #96]
    str     q7,  [x17, #112]
    str     q8,  [x17, #128]
    str     q9,  [x17, #144]
    str     q10, [x17, #160]
    str     q11, [x17, #176]
    str     q12, [x17, #192]
    str     q13, [x17, #208]
    str     q14, [x17, #224]
    str     q15, [x17, #240]
    str     q16, [x17, #256]
    str     q17, [x17, #272]
    str     q18, [x17, #288]
    str     q19, [x17, #304]
    str     q20, [x17, #320]
    str     q21, [x17, #336]
    str     q22, [x17, #352]
    str     q23, [x17, #368]
    str     q24, [x17, #384]
    str     q25, [x17, #400]
    str     q26, [x17, #416]
    str     q27, [x17, #432]
    str     q28, [x17, #448]
    str     q29, [x17, #464]
    str     q30, [x17, #480]
    str     q31, [x17, #496]

    // Capture guest control state before restoring the host environment.
    ldr     x9, [sp, #240]
    str     x9, [x16, #768]
    mrs     x9, tpidr_el0
    str     x9, [x16, #792]
    mrs     x9, fpcr
    str     w9, [x16, #760]
    mrs     x9, fpsr
    str     w9, [x16, #764]
    mrs     x9, nzcv
    str     x9, [x16, #784]

    // Restore host TLS and floating-point state before returning to C++.
    ldr     x9, [sp, #104]
    msr     tpidr_el0, x9
    adrp    x10, switchruntime_guest_active_frame
    add     x10, x10, :lo12:switchruntime_guest_active_frame
    stlr    xzr, [x10]
    ldr     w9, [sp, #112]
    msr     fpcr, x9
    ldr     w9, [sp, #116]
    msr     fpsr, x9
    ldr     d8,  [sp, #128]
    ldr     d9,  [sp, #136]
    ldr     d10, [sp, #144]
    ldr     d11, [sp, #152]
    ldr     d12, [sp, #160]
    ldr     d13, [sp, #168]
    ldr     d14, [sp, #176]
    ldr     d15, [sp, #184]
    ldp     x19, x20, [sp, #0]
    ldp     x21, x22, [sp, #16]
    ldp     x23, x24, [sp, #32]
    ldp     x25, x26, [sp, #48]
    ldp     x27, x28, [sp, #64]
    ldp     x29, x30, [sp, #80]
    ldr     x18, [sp, #200]
    ldr     x9, [sp, #96]
    mov     sp, x9
    ret
.size switchruntime_aarch64_guest_context_call, .-switchruntime_aarch64_guest_context_call
.size switchruntime_aarch64_guest_signal_return, .-switchruntime_aarch64_guest_signal_return

// A non-faulting register-pattern guest function copied into GuestMemory by
// the device diagnostic. x18 is intentionally untouched/reserved.
.p2align 2
.global switchruntime_guest_register_pattern_start
.global switchruntime_guest_register_pattern_end
.type switchruntime_guest_register_pattern_start, %function
switchruntime_guest_register_pattern_start:
    bti     c
    mov     x0, #42
    mrs     x1, tpidr_el0
    mov     x2, #0x102
    mov     x3, #0x103
    mov     x4, #0x104
    mov     x5, #0x105
    mov     x6, #0x106
    mov     x7, #0x107
    mov     x8, #0x108
    mov     x9, #0x109
    mov     x10, #0x10a
    mov     x11, #0x10b
    mov     x12, #0x10c
    mov     x13, #0x10d
    mov     x14, #0x10e
    mov     x15, #0x10f
    mov     x16, #0x110
    mov     x17, #0x111
    mov     x19, #0x113
    mov     x20, #0x114
    mov     x21, #0x115
    mov     x22, #0x116
    mov     x23, #0x117
    mov     x24, #0x118
    mov     x25, #0x119
    mov     x26, #0x11a
    mov     x27, #0x11b
    mov     x28, #0x11c
    mov     x29, #0x11d
    mov     x9, #0x00c00000
    msr     fpcr, x9
    mov     x9, #1
    msr     fpsr, x9
    movi    v0.16b, #0x10
    movi    v1.16b, #0x11
    movi    v2.16b, #0x12
    movi    v3.16b, #0x13
    movi    v4.16b, #0x14
    movi    v5.16b, #0x15
    movi    v6.16b, #0x16
    movi    v7.16b, #0x17
    movi    v8.16b, #0x18
    movi    v9.16b, #0x19
    movi    v10.16b, #0x1a
    movi    v11.16b, #0x1b
    movi    v12.16b, #0x1c
    movi    v13.16b, #0x1d
    movi    v14.16b, #0x1e
    movi    v15.16b, #0x1f
    movi    v16.16b, #0x20
    movi    v17.16b, #0x21
    movi    v18.16b, #0x22
    movi    v19.16b, #0x23
    movi    v20.16b, #0x24
    movi    v21.16b, #0x25
    movi    v22.16b, #0x26
    movi    v23.16b, #0x27
    movi    v24.16b, #0x28
    movi    v25.16b, #0x29
    movi    v26.16b, #0x2a
    movi    v27.16b, #0x2b
    movi    v28.16b, #0x2c
    movi    v29.16b, #0x2d
    movi    v30.16b, #0x2e
    movi    v31.16b, #0x2f
    brk     #0x7fff             // cooperative yield trap; resume at RET
    ret
switchruntime_guest_register_pattern_end:
.size switchruntime_guest_register_pattern_start, .-switchruntime_guest_register_pattern_start

// Deliberate synchronous data-abort stub used only to verify host recovery.
.p2align 2
.global switchruntime_guest_fault_pattern_start
.global switchruntime_guest_fault_pattern_end
.type switchruntime_guest_fault_pattern_start, %function
switchruntime_guest_fault_pattern_start:
    bti     c
    mov     x9, #0
    ldr     x0, [x9]
    ret
switchruntime_guest_fault_pattern_end:
.size switchruntime_guest_fault_pattern_start, .-switchruntime_guest_fault_pattern_start

.section .note.GNU-stack,"",%progbits
