// Controlled AArch64 guest function-entry diagnostic.
// This is NOT the production guest context switch. It only calls a validated,
// ABI-conforming test stub. x18 is reserved as the host-frame pointer while
// guest code runs, per the AAPCS64 platform-register contract.
.text
.p2align 2
.global switchruntime_aarch64_guest_entry_probe
.type switchruntime_aarch64_guest_entry_probe, %function
switchruntime_aarch64_guest_entry_probe:
    // x0 = GuestAarch64Context*. The guest code must obey AAPCS64 and return.
    // 256-byte host frame; SP remains 16-byte aligned.
    sub     sp, sp, #256
    stp     x19, x20, [sp, #0]
    stp     x21, x22, [sp, #16]
    stp     x23, x24, [sp, #32]
    stp     x25, x26, [sp, #48]
    stp     x27, x28, [sp, #64]
    stp     x29, x30, [sp, #80]
    add     x9, sp, #256
    str     x9, [sp, #96]             // original host SP
    mrs     x9, tpidr_el0
    str     x9, [sp, #104]            // host Bionic TP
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
    str     x0, [sp, #192]            // context pointer
    str     x18, [sp, #208]           // host platform register
    mov     x18, sp                  // reserved guest x18 holds host frame

    // Install guest architectural state. No host calls occur after TP switch.
    mov     x16, x0
    ldr     x9, [x16, #784]
    msr     nzcv, x9
    ldr     x9, [x16, #792]
    msr     tpidr_el0, x9
    ldr     w9, [x16, #760]
    msr     fpcr, x9
    ldr     w9, [x16, #764]
    msr     fpsr, x9

    // The SIMD array begins at byte offset 248 (8 mod 16), so use a
    // separately aligned base before scaled LDP Q accesses.
    add     x17, x16, #248
    ldp     q0, q1, [x17, #0]
    ldp     q2, q3, [x17, #32]
    ldp     q4, q5, [x17, #64]
    ldp     q6, q7, [x17, #96]
    ldp     q8, q9, [x17, #128]
    ldp     q10, q11, [x17, #160]
    ldp     q12, q13, [x17, #192]
    ldp     q14, q15, [x17, #224]
    ldp     q16, q17, [x17, #256]
    ldp     q18, q19, [x17, #288]
    ldp     q20, q21, [x17, #320]
    ldp     q22, q23, [x17, #352]
    ldp     q24, q25, [x17, #384]
    ldp     q26, q27, [x17, #416]
    ldp     q28, q29, [x17, #448]
    ldp     q30, q31, [x17, #480]

    ldp     x0, x1, [x16, #0]
    ldp     x2, x3, [x16, #16]
    ldp     x4, x5, [x16, #32]
    ldp     x6, x7, [x16, #48]
    ldp     x8, x9, [x16, #64]
    ldp     x10, x11, [x16, #80]
    ldp     x12, x13, [x16, #96]
    ldp     x14, x15, [x16, #112]
    ldp     x19, x20, [x16, #152]
    ldp     x21, x22, [x16, #168]
    ldp     x23, x24, [x16, #184]
    ldp     x25, x26, [x16, #200]
    ldp     x27, x28, [x16, #216]
    ldr     x29, [x16, #232]

    // AAPCS64 reserves x18 for the platform. The test stub must not modify it.
    // x16/x17 are IP0/IP1 scratch registers and are intentionally not restored.
    ldr     x16, [x18, #192]
    ldr     x17, [x16, #768]
    mov     sp, x17
    ldr     x16, [x18, #192]
    ldr     x17, [x16, #776]
    adr     x30, .Lguest_return
    br      x17

.Lguest_return:
    // A conforming guest function returns with its entry SP and x18 intact.
    mov     sp, x18
    ldr     x9, [sp, #192]
    str     x0, [x9, #0]              // retain guest return value in context.x0
    str     x1, [x9, #8]              // test-only capture of guest TP readback
    str     x0, [sp, #200]

    // Restore host TLS before any C/C++ instruction can execute.
    ldr     x9, [sp, #104]
    msr     tpidr_el0, x9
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
    ldr     x0, [sp, #200]
    ldp     x19, x20, [sp, #0]
    ldp     x21, x22, [sp, #16]
    ldp     x23, x24, [sp, #32]
    ldp     x25, x26, [sp, #48]
    ldp     x27, x28, [sp, #64]
    ldp     x29, x30, [sp, #80]
    ldr     x18, [sp, #208]
    ldr     x9, [sp, #96]
    mov     sp, x9
    ret
.size switchruntime_aarch64_guest_entry_probe, .-switchruntime_aarch64_guest_entry_probe

.section .note.GNU-stack,"",%progbits
