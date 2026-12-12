@ Integer division helpers + VBlank interrupt handler. ARM code in IWRAM.
    .section .iwram, "ax"
    .arm
    .align 2
    .global __aeabi_idiv, __aeabi_idivmod, __aeabi_uidiv, __aeabi_uidivmod

@ Unrolled restoring division. r0 = numerator, r1 = denominator  ->  r0 = quotient, r1 = remainder
@ The shift s of the quotient's top bit (the largest s with d << s <= n) is found by a binary search
@ on n >> 16, 8, 4, 2, 1; then the chain below is entered at bit s and does one quotient bit per three
@ instructions (cmp, subcs, adc), leaving the remainder in r0. d << s never overflows (it is <= n).
__aeabi_uidiv:
__aeabi_uidivmod:
    cmp     r1, #0
    moveq   r0, #0
    bxeq    lr
    mov     r12, r0                     @ n >> s so far
    mov     r3, #0                      @ s
    cmp     r1, r12, lsr #16
    movls   r12, r12, lsr #16
    addls   r3, r3, #16
    cmp     r1, r12, lsr #8
    movls   r12, r12, lsr #8
    addls   r3, r3, #8
    cmp     r1, r12, lsr #4
    movls   r12, r12, lsr #4
    addls   r3, r3, #4
    cmp     r1, r12, lsr #2
    movls   r12, r12, lsr #2
    addls   r3, r3, #2
    cmp     r1, r12, lsr #1
    addls   r3, r3, #1
    rsb     r3, r3, #31
    add     r3, r3, r3, lsl #1          @ (31 - s) * 3 instructions to skip
    mov     r2, #0
    add     pc, pc, r3, lsl #2
    nop
    .irp    b, 31,30,29,28,27,26,25,24,23,22,21,20,19,18,17,16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0
    cmp     r0, r1, lsl #\b
    subcs   r0, r0, r1, lsl #\b
    adc     r2, r2, r2
    .endr
    mov     r1, r0
    mov     r0, r2
    bx      lr

__aeabi_idiv:
__aeabi_idivmod:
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
    ldr     r3, =flip_req           @ page flip requested by the main loop?
    ldrb    r1, [r3]
    ldrh    r2, [r0]
    mov     r0, r2, lsr #4          @ headlight windows for the page shown from now (restarted every VBlank)
    and     r0, r0, #1
    eor     r0, r0, r1
    ldr     r3, =beam_vblank
    mov     lr, pc
    bx      r3
    ldmfd   sp!, {r0, lr}
    ldr     r3, =flip_req
    ldrb    r2, [r3]
    cmp     r2, #0
    beq     1f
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
