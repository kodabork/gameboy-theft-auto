@ Integer division helpers + VBlank interrupt handler. ARM code in IWRAM.
    .section .iwram, "ax"
    .arm
    .align 2
    .global __aeabi_idiv, __aeabi_idivmod, __aeabi_uidiv, __aeabi_uidivmod

@ Unsigned long division in groups of four bits. Keep the residual in r0.
@ Compare d with n >> k before subtracting d << k so the high group
@ is safe even for numerators and denominators with bit 31 set.
@ Projected distances and texture coordinates are usually positive.
@ In that case both the quotient and remainder are already unsigned.
__aeabi_idiv:
__aeabi_idivmod:
    orrs    r2, r0, r1
    bmi     .Lsigned
__aeabi_uidiv:
__aeabi_uidivmod:
    cmp     r1, #1
    bls     .Lunit
    cmp     r1, #32768
    bhs     .Llong
    @ floor((2^32-1)/d) underestimates the reciprocal by at most 2^-32.
    @ The high word therefore needs at most one correction, even for d=1.
    ldr     r2, =.Lrecip
    ldr     r2, [r2, r1, lsl #2]
    umull   r12, r3, r2, r0
    mul     r2, r3, r1
    sub     r0, r0, r2
    cmp     r0, r1
    subhs   r0, r0, r1
    mov     r1, r0
    adc     r0, r3, #0              @ carry adds the quotient correction
    bx      lr
.Lunit:
    movlo   r0, #0                  @ preserve the game's zero-divisor result
    mov     r1, #0
    bx      lr
.Llong:
    cmp     r0, r1
    movlo   r1, r0
    movlo   r0, #0
    bxlo    lr
    @ Close walls often divide a large texture numerator by a 16-21 bit
    @ denominator. Use the same reciprocal table scaled down by 64, then
    @ divide the signed residual with it. For d >= 32768, truncating d
    @ to a multiple of 64 changes it by under 1/512. The first residual
    @ fits in a signed word. After refinement at most one unit remains.
    cmp     r1, #0x200000
    bhs     .Lbinary
    push    {r4, lr}
    mov     r2, r1, lsr #6
    ldr     r3, =.Lrecip
    ldr     r3, [r3, r2, lsl #2]
    umull   r12, lr, r0, r3
    mov     lr, lr, lsr #6
    mul     r2, r1, lr
    sub     r2, r0, r2
    smull   r12, r4, r2, r3
    add     lr, lr, r4, asr #6
    mul     r2, r1, lr
    subs    r2, r0, r2
    submi   lr, lr, #1
    addmi   r2, r2, r1
    cmp     r2, r1
    addhs   r0, lr, #1
    movlo   r0, lr
    subhs   r2, r2, r1
    mov     r1, r2
    pop     {r4, lr}
    bx      lr
.Lbinary:
    mov     r2, #1
    mov     r3, #0
1:  cmp     r1, r0, lsr #4
    movls   r1, r1, lsl #4
    movls   r2, r2, lsl #4
    bls     1b
2:  cmp     r1, r0, lsr #3
    subls   r0, r0, r1, lsl #3
    orrls   r3, r3, r2, lsl #3
    cmp     r1, r0, lsr #2
    subls   r0, r0, r1, lsl #2
    orrls   r3, r3, r2, lsl #2
    cmp     r1, r0, lsr #1
    subls   r0, r0, r1, lsl #1
    orrls   r3, r3, r2, lsl #1
    cmp     r1, r0
    subls   r0, r0, r1
    orrls   r3, r3, r2
    movs    r2, r2, lsr #4
    movne   r1, r1, lsr #4
    bne     2b
    mov     r1, r0
    mov     r0, r3
    bx      lr

.Lsigned:
    stmfd   sp!, {r4, lr}
    eor     r4, r0, r1              @ sign of quotient in bit 31
    and     r4, r4, #0x80000000
    orr     r4, r4, r0, lsr #31     @ sign of remainder (= sign of dividend) in bit 0
    cmp     r0, #0
    rsblt   r0, r0, #0
    cmp     r1, #0
    rsblt   r1, r1, #0
    bl      __aeabi_uidivmod
    tst     r4, #0x80000000
    rsbne   r0, r0, #0
    tst     r4, #1
    rsbne   r1, r1, #0
    ldmfd   sp!, {r4, lr}
    bx      lr

@ VBlank interrupt handler (installed at 0x03007FFC). BIOS enters in IRQ mode.
    .global irq_handler
    .align 2
irq_handler:
    mov     r0, #0x04000000
    ldr     r1, [r0, #0x200]        @ IE | IF<<16
    and     r1, r1, r1, lsr #16
    add     r2, r0, #0x200
    strh    r1, [r2, #2]            @ acknowledge IF
    ldr     r3, =0x03007FF8         @ BIOS IntrWait flags
    ldrh    r2, [r3]
    orr     r2, r2, r1
    strh    r2, [r3]
    tst     r1, #1
    bxeq    lr
    stmfd   sp!, {r0, lr}
    ldr     r3, =vbl_decide         @ C: count this VBlank; 1 = show the queued frame now (frame pacing)
    mov     lr, pc
    bx      r3
    ldr     r3, =flip_now
    strb    r0, [r3]
    mov     r1, r0
    mov     r0, #0x04000000
    ldrh    r2, [r0]
    mov     r0, r2, lsr #4          @ headlight windows for the page shown from now (restarted every VBlank)
    and     r0, r0, #1
    eor     r0, r0, r1
    ldr     r3, =beam_vblank
    mov     lr, pc
    bx      r3
    ldmfd   sp!, {r0, lr}
    ldr     r3, =flip_now
    ldrb    r2, [r3]
    cmp     r2, #0
    beq     1f
    ldr     r3, =flip_req
    mov     r2, #0
    strb    r2, [r3]
    ldrh    r2, [r0]                @ DISPCNT ^= frame select
    eor     r2, r2, #0x10
    strh    r2, [r0]
1:
    stmfd   sp!, {lr}
    ldr     r3, =sound_vblank
    mov     lr, pc
    bx      r3
    ldr     r3, =key_latch          @ remember every button seen this frame
    mov     lr, pc
    bx      r3
    ldmfd   sp!, {lr}
    bx      lr
    .pool

    .section .romcode, "ax"
    .align 2
    .global div_recip
div_recip:
.Lrecip:
    .word 0
    .set divisor, 1
    .rept 32767
    .word 4294967295 / divisor
    .set divisor, divisor + 1
    .endr
