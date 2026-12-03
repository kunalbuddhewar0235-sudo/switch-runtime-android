// AArch64 host-only ABI probe. Deliberately does not enter guest code.
.text
.p2align 2
.global switchruntime_aarch64_host_boundary_probe
.type switchruntime_aarch64_host_boundary_probe, %function
switchruntime_aarch64_host_boundary_probe:
    // x0 = snapshot, x1 = noexcept callback, x2 = callback argument.
    // The caller provides a 16-byte-aligned frame of at least 176 bytes.
    stp     x19, x20, [x0, #0]
    stp     x21, x22, [x0, #16]
    stp     x23, x24, [x0, #32]
    stp     x25, x26, [x0, #48]
    stp     x27, x28, [x0, #64]
    str     x29,      [x0, #80]
    mov     x9, sp
    stp     x30, x9,  [x0, #88]
    stp     d8, d9,   [x0, #104]
    stp     d10, d11, [x0, #120]
    stp     d12, d13, [x0, #136]
    stp     d14, d15, [x0, #152]

    // x19 is callee-saved, so it safely retains the frame pointer over BLR.
    // Its original value has already been recorded above.
    mov     x19, x0
    mov     x0, x2
    blr     x1

    // Restore SIMD callee-saved low 64-bit lanes and integer callee-saved GPRs.
    ldp     d8, d9,   [x19, #104]
    ldp     d10, d11, [x19, #120]
    ldp     d12, d13, [x19, #136]
    ldp     d14, d15, [x19, #152]
    ldp     x20, x21, [x19, #8]
    ldp     x22, x23, [x19, #24]
    ldp     x24, x25, [x19, #40]
    ldp     x26, x27, [x19, #56]
    ldr     x28,      [x19, #72]
    ldr     x29,      [x19, #80]
    ldr     x30,      [x19, #88]
    ldr     x9,       [x19, #0]
    mov     x19, x9
    ret
.size switchruntime_aarch64_host_boundary_probe, .-switchruntime_aarch64_host_boundary_probe

.section .note.GNU-stack,"",%progbits
