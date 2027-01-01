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

@ vol x the sample at r2 (16.16), between two of the recording's own, into \d; \t and r7 free
    .macro  SAMPLE d, t
    add     \d, r1, r2, lsr #16
    ldrb    r7, [\d]
    ldrb    \d, [\d, #1]
    sub     \d, \d, r7
    mov     \t, r2, lsl #16
    mov     \t, \t, lsr #24
    mul     \t, \d, \t
    add     \t, \t, r7, lsl #8
    mul     \d, \t, r4
    mov     \d, \d, lsr #16
    .endm
    .macro  LAYER2 a, b                     @ r5 the sample before (scaled), r6 r7 r12 free
    add     r2, r2, r3
    add     \a, \a, r5
    SAMPLE  r6, r12
    add     r5, r5, r6
    mov     r5, r5, lsr #1
    add     \a, \a, r5, lsl #16
    add     r2, r2, r3
    add     \b, \b, r6
    SAMPLE  r5, r12
    add     r6, r6, r5
    mov     r6, r6, lsr #1
    add     \b, \b, r6, lsl #16
    .endm
@ void snd_layer(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol)   every second sample from src (+ 128; 16.16), the others half way between
    .global snd_layer
    .type snd_layer, %function
snd_layer:
    push    {r4-r9, lr}
    ldr     r4, [sp, #28]
    SAMPLE  r5, r12
    mov     lr, #66
1:  ldmia   r0, {r8, r9}
    LAYER2  r8, r9
    stmia   r0!, {r8, r9}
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

@ void snd_pack(u32 *out, const u32 *acc, const s8 *limit)    eight samples at a time; the table only where one of them is over half loud
    .global snd_pack
    .type snd_pack, %function
snd_pack:
    push    {r4-r11, lr}
    ldr     r9, =0x03C003C0                 @ 1024 - 64
    ldr     r10, =0xFF80FF80
    ldr     r11, =0x00FF00FF
    mov     lr, #33
1:  ldmia   r1!, {r3, r4, r5, r6}
    sub     r7, r3, r9
    sub     r8, r4, r9
    orr     r7, r7, r8
    sub     r8, r5, r9
    orr     r7, r7, r8
    sub     r8, r6, r9
    orr     r7, r7, r8
    tst     r7, r10
    bne     3f
    .irp    d, r3, r4, r5, r6
    and     \d, \d, r11                     @ s0 . s1 .
    orr     \d, \d, \d, lsr #8              @ s0 s1 s1 .
    mov     \d, \d, lsl #16
    .endr
    orr     r3, r4, r3, lsr #16
    orr     r4, r6, r5, lsr #16
2:  stmia   r0!, {r3, r4}
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r11, lr}
    bx      lr
3:  .irp    d, r3, r4, r5, r6
    ldrb    r8, [r2, \d, lsr #16]
    mov     \d, \d, lsl #16
    ldrb    r7, [r2, \d, lsr #16]
    orr     \d, r7, r8, lsl #8
    .endr
    orr     r3, r3, r4, lsl #16
    orr     r4, r5, r6, lsl #16
    b       2b

@ void snd_first(u32 *o, const u8 *src, u32 ph, u32 step, u32 vol, u32 w)    snd_fill and snd_layer in one
    .global snd_first
    .type snd_first, %function
snd_first:
    push    {r4-r10, lr}
    add     r4, sp, #32
    ldmia   r4, {r4, r10}
    SAMPLE  r5, r12
    mov     lr, #66
1:  mov     r8, r10
    mov     r9, r10
    LAYER2  r8, r9
    stmia   r0!, {r8, r9}
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r10, lr}
    bx      lr
    .pool

@ const u8 *mus_frame(const u8 *src, s8 *out, MusState *m)    one frame of packed music (tools/mus_pack.c): 264 samples
@ r0 src  r1 out  r2 half groups left  r3 four samples  r4 r5 the last two samples  r6 c1  r7 c2  r8 bits  r9 shift  r10 rounding carried on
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
    mov     r2, #6
    add     pc, pc, r3, lsl #2
    nop
    b       .Lbits1
    b       .Lbits2
    b       .Lbits3
    b       .Lbits4
    .macro UNPACK n, a, b, at               @ \a the last sample, \b the one before it and then the new one; byte \at of the word in r3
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
    and     r14, r12, #0xFF00
    .if \at == 0
    mov     r3, r14, lsr #8
    .elseif \at == 1
    orr     r3, r3, r14
    .elseif \at == 2
    orr     r3, r3, r14, lsl #8
    .else
    orr     r3, r3, r14, lsl #16
    .endif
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
.Lfour\n:
    UNPACK  \n, r4, r5, 0
    UNPACK  \n, r5, r4, 1
    UNPACK  \n, r4, r5, 2
    UNPACK  \n, r5, r4, 3
    str     r3, [r1], #4
    sub     r2, r2, #1
    tst     r2, #1                          
    bne     .Lfour\n
    cmp     r2, #0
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
