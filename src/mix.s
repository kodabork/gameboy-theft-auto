@ The sound mixer's inner loops (v3.15). sound.c has the same in C for the PC build.
@ acc: 132 words, two samples each, offset so that no half ever goes below 0 or over 2047.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2

@ void snd_fill(u32 *o, u32 w)
    .global snd_fill
    .type snd_fill, %function
snd_fill:
    push    {r4-r10, lr}
    mov     r2, r1
    mov     r3, r1
    mov     r4, r1
    mov     r5, r1
    mov     r6, r1
    mov     r7, r1
    mov     r8, r1
    mov     r9, r1
    mov     r10, r1
    mov     r12, r1
    mov     lr, #11
1:  stmia   r0!, {r1-r10, r12}          @ 11 words + 1
    str     r1, [r0], #4
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r10, lr}
    bx      lr

@ void snd_layer(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol)   nearest sample, 16.16; src + 128
    .global snd_layer
    .type snd_layer, %function
snd_layer:
    push    {r4-r9, lr}
    ldr     r4, [sp, #28]
    ldr     r5, =0x00FF00FF
    mov     lr, #66
1:  .rept 2
    ldrb    r7, [r1, r2, lsr #16]
    add     r2, r2, r3
    ldrb    r8, [r1, r2, lsr #16]
    add     r2, r2, r3
    orr     r7, r7, r8, lsl #16
    mul     r8, r7, r4
    ldr     r9, [r0]
    and     r7, r5, r8, lsr #8
    add     r9, r9, r7
    str     r9, [r0], #4
    .endr
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r9, lr}
    bx      lr

@ void snd_voice(u32 *o, const u32 *src, u32 vol)    264 samples + 128 in the order 0 2 1 3
    .global snd_voice
    .type snd_voice, %function
snd_voice:
    push    {r4-r11, lr}
    ldr     lr, =0x00FF00FF
    mov     r12, #33
1:  ldmia   r1!, {r3, r4}
    ldmia   r0, {r6-r9}
    and     r10, lr, r3
    mul     r11, r10, r2
    and     r11, lr, r11, lsr #8
    add     r6, r6, r11
    and     r10, lr, r3, lsr #8
    mul     r11, r10, r2
    and     r11, lr, r11, lsr #8
    add     r7, r7, r11
    and     r10, lr, r4
    mul     r11, r10, r2
    and     r11, lr, r11, lsr #8
    add     r8, r8, r11
    and     r10, lr, r4, lsr #8
    mul     r11, r10, r2
    and     r11, lr, r11, lsr #8
    add     r9, r9, r11
    stmia   r0!, {r6-r9}
    subs    r12, r12, #1
    bne     1b
    pop     {r4-r11, lr}
    bx      lr
    .pool

@ void snd_pack(u32 *out, const u32 *acc, const s8 *limit)
    .global snd_pack
    .type snd_pack, %function
snd_pack:
    push    {r4-r8, lr}
    mov     lr, #66
1:  ldmia   r1!, {r3, r4}
    ldrb    r6, [r2, r3, lsr #16]
    mov     r3, r3, lsl #16
    ldrb    r5, [r2, r3, lsr #16]
    ldrb    r8, [r2, r4, lsr #16]
    mov     r4, r4, lsl #16
    ldrb    r7, [r2, r4, lsr #16]
    orr     r5, r5, r6, lsl #8
    orr     r5, r5, r7, lsl #16
    orr     r5, r5, r8, lsl #24
    str     r5, [r0], #4
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r8, lr}
    bx      lr

@ void snd_first(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol, u32 w)    snd_fill and snd_layer in one
    .global snd_first
    .type snd_first, %function
snd_first:
    push    {r4-r10, lr}
    add     r4, sp, #32
    ldmia   r4, {r4, r10}
    ldr     r5, =0x00FF00FF
    mov     lr, #33
1:  .irp    d, r6, r9
    ldrb    \d, [r1, r2, lsr #16]
    add     r2, r2, r3
    ldrb    r8, [r1, r2, lsr #16]
    add     r2, r2, r3
    orr     \d, \d, r8, lsl #16
    mul     r8, \d, r4
    and     \d, r5, r8, lsr #8
    add     \d, \d, r10
    .endr
    stmia   r0!, {r6, r9}
    .irp    d, r6, r9
    ldrb    \d, [r1, r2, lsr #16]
    add     r2, r2, r3
    ldrb    r8, [r1, r2, lsr #16]
    add     r2, r2, r3
    orr     \d, \d, r8, lsl #16
    mul     r8, \d, r4
    and     \d, r5, r8, lsr #8
    add     \d, \d, r10
    .endr
    stmia   r0!, {r6, r9}
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r10, lr}
    bx      lr

@ void snd_pack_low(u32 *out, const u32 *acc)    nothing that could be too loud: the low byte is the sample
    .global snd_pack_low
    .type snd_pack_low, %function
snd_pack_low:
    push    {r4-r8, lr}
    ldr     lr, =0x00FF00FF
    mov     r2, #33
1:  ldmia   r1!, {r3, r4, r5, r6}
    and     r3, r3, lr              @ s0 . s1 .
    and     r4, r4, lr              @ s2 . s3 .
    orr     r3, r3, r3, lsr #8      @ s0 s1 s1 .
    orr     r4, r4, r4, lsr #8
    mov     r3, r3, lsl #16
    mov     r4, r4, lsl #16
    orr     r3, r4, r3, lsr #16
    and     r5, r5, lr
    and     r6, r6, lr
    orr     r5, r5, r5, lsr #8
    orr     r6, r6, r6, lsr #8
    mov     r5, r5, lsl #16
    mov     r6, r6, lsl #16
    orr     r4, r6, r5, lsr #16
    stmia   r0!, {r3, r4}
    subs    r2, r2, #1
    bne     1b
    pop     {r4-r8, lr}
    bx      lr
    .pool

@ const u8 *mus_frame(const u8 *src, s8 *out, MusState *m)    one frame of packed music (tools/mus_pack.c): 264 samples
@ r0 src  r1 out  r2 groups left  r3 pairs left  r4 r5 the last two samples  r6 c1  r7 c2  r8 bits  r9 shift  r10 rounding carried on
    .global mus_frame
    .type mus_frame, %function
mus_frame:
    push    {r4-r11, lr}
    sub     sp, sp, #16
    str     r2, [sp, #12]
    ldmia   r2, {r4, r5, r10, r11}          @ r11: coefficients
    ldrb    r3, [r0]
    ldrb    r12, [r0, #1]
    orr     r3, r3, r12, lsl #8
    ldrb    r12, [r0, #2]
    orr     r3, r3, r12, lsl #16
    str     r3, [sp]
    add     r12, r0, #3
    str     r12, [sp, #4]
    add     r0, r0, #14
    mov     r12, #11
    str     r12, [sp, #8]
.Lblock:
    ldr     r8, [sp]
    ldr     r14, [sp, #4]
    and     r3, r8, #3
    mov     r8, r8, lsr #2
    str     r8, [sp]
    ldrb    r12, [r14], #1
    str     r14, [sp, #4]
    and     r9, r12, #15
    mov     r12, r12, lsr #4
    add     r14, r11, r12, lsl #2
    ldrsh   r6, [r14]
    ldrsh   r7, [r14, #2]
    mov     r2, #3
    add     pc, pc, r3, lsl #2
    nop
    b       .Lbits1
    b       .Lbits2
    b       .Lbits3
    b       .Lbits4
    .macro SAMPLE n, a, b                   @ \a the last sample, \b the one before it and then the new one
    .if \n < 4
    mov     r14, r8, asr #(31 - \n)         @ 2q + the next bit
    orr     r14, r14, #1
    .else
    mov     r14, r8, asr #28
    .endif
    mov     r8, r8, lsl #\n
    mul     r12, \b, r7
    mla     r12, \a, r6, r12
    mov     r14, r14, lsl r9
    add     \b, r14, r12, asr #6
    add     r12, \b, r10
    mov     r14, r12, asr #8
    strb    r14, [r1], #1
    and     r10, r12, #255
    .endm
    .macro GROUPS n
.Lbits\n:
    ldrb    r8, [r0], #1
    mov     r8, r8, lsl #24
    .if \n > 1
    ldrb    r12, [r0], #1
    orr     r8, r8, r12, lsl #16
    .endif
    .if \n > 2
    ldrb    r12, [r0], #1
    orr     r8, r8, r12, lsl #8
    .endif
    .if \n > 3
    ldrb    r12, [r0], #1
    orr     r8, r8, r12
    .endif
    mov     r3, #4
.Lpair\n:
    SAMPLE  \n, r4, r5
    SAMPLE  \n, r5, r4
    subs    r3, r3, #1
    bne     .Lpair\n
    subs    r2, r2, #1
    bne     .Lbits\n
    b       .Lnext
    .endm
    GROUPS 1
    GROUPS 2
    GROUPS 3
    GROUPS 4
.Lnext:
    ldr     r12, [sp, #8]
    subs    r12, r12, #1
    str     r12, [sp, #8]
    bne     .Lblock
    ldr     r2, [sp, #12]
    stmia   r2, {r4, r5, r10}
    add     sp, sp, #16
    pop     {r4-r11, lr}
    bx      lr
