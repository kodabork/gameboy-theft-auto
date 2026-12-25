@ The sound mixer's inner loops (v3.3). sound.c has the same in C for the PC build (HOST).
@ acc: 88 words, two samples each, every sample + 0x8000, so that a plain add never borrows from the other half.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2

@ void snd_bed(u32 *o, const u8 *wave, u32 step, u32 bias, u32 ph)   engine wave (bytes + 128), phase in the top byte
    .global snd_bed
    .type snd_bed, %function
snd_bed:
    push    {r4-r8, lr}
    ldr     r12, [sp, #24]
    mov     lr, #22
1:  add     r12, r12, r2
    ldrb    r4, [r1, r12, lsr #24]
    add     r12, r12, r2
    ldrb    r5, [r1, r12, lsr #24]
    add     r12, r12, r2
    ldrb    r6, [r1, r12, lsr #24]
    add     r12, r12, r2
    ldrb    r7, [r1, r12, lsr #24]
    add     r12, r12, r2
    add     r4, r4, r3
    add     r4, r4, r5, lsl #16
    ldrb    r5, [r1, r12, lsr #24]
    add     r12, r12, r2
    add     r6, r6, r3
    add     r6, r6, r7, lsl #16
    ldrb    r7, [r1, r12, lsr #24]
    add     r12, r12, r2
    ldrb    r8, [r1, r12, lsr #24]
    add     r5, r5, r3
    add     r7, r5, r7, lsl #16
    add     r12, r12, r2
    ldrb    r5, [r1, r12, lsr #24]
    add     r8, r8, r3
    add     r8, r8, r5, lsl #16
    stmia   r0!, {r4, r6, r7, r8}
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r8, lr}
    bx      lr
    .size snd_bed, .-snd_bed

@ void snd_skid(u32 *o, const u32 *loop, u32 vol)        four bytes + 128 a word, order 0 2 1 3
    .global snd_skid
    .type snd_skid, %function
snd_skid:
    push    {r4-r9, lr}
    mov     r3, #0xFF
    orr     r3, r3, r3, lsl #16
    mov     r12, #22
1:  ldmia   r1!, {r4, r5}
    ldmia   r0, {r6-r9}
    .macro  SK w, o0, o1
    and     lr, \w, r3
    mul     lr, r2, lr
    and     lr, r3, lr, lsr #8
    add     \o0, \o0, lr
    and     lr, r3, \w, lsr #8
    mul     lr, r2, lr
    and     lr, r3, lr, lsr #8
    add     \o1, \o1, lr
    .endm
    SK      r4, r6, r7
    SK      r5, r8, r9
    stmia   r0!, {r6-r9}
    subs    r12, r12, #1
    bne     1b
    pop     {r4-r9, lr}
    bx      lr
    .size snd_skid, .-snd_skid

@ u32 *snd_sine(u32 *o, int n, int a, int b, int c)      n x 8 samples of a sine from its first two (Q8), c = cos(w) Q14
    .global snd_sine
    .type snd_sine, %function
snd_sine:
    push    {r4-r8}
    ldr     r4, [sp, #20]
1:  ldmia   r0, {r5-r8}
    .macro  SN o
    add     \o, \o, r2, asr #8
    mov     r12, r3, asr #8
    add     \o, \o, r12, lsl #16
    mul     r12, r3, r4
    rsb     r2, r2, r12, asr #13
    mul     r12, r2, r4
    rsb     r3, r3, r12, asr #13
    .endm
    SN      r5
    SN      r6
    SN      r7
    SN      r8
    stmia   r0!, {r5-r8}
    subs    r1, r1, #1
    bne     1b
    pop     {r4-r8}
    bx      lr
    .size snd_sine, .-snd_sine

@ int snd_tail(u32 *o, int n, int et, int *lt, int kt | lpt << 8)     n x 8 samples of a shot's tail: filtered noise.
@ One step of the generator gives four samples; the fade steps every 8 (0.8 ms). Returns et.
    .global snd_tail
    .type snd_tail, %function
snd_tail:
    push    {r3-r11, lr}
    ldr     r5, [sp, #40]
    mov     r6, r5, lsr #8              @ lpt
    and     r5, r5, #255                @ kt
    ldr     r3, [r3]                    @ lt
    ldr     r12, =rng
    ldr     r7, [r12]
1:  mov     r4, r2, lsr #8
    mov     r4, r4, lsl #9              @ D
    .macro  TL sh                       @ next filtered sample x D -> r12
    .if \sh
    mov     r8, r8, lsl #8
    .endif
    rsb     r12, r3, r8, asr #24
    add     r3, r3, r12, asr r6
    mul     r12, r4, r3
    .endm
    .macro  T4
    eor     r7, r7, r7, lsl #13
    eor     r7, r7, r7, lsr #17
    eor     r7, r7, r7, lsl #5
    mov     r8, r7
    ldmia   r0, {r9, r10}
    TL      0
    add     r9, r9, r12, asr #14
    TL      1
    mov     r12, r12, asr #14
    add     r9, r9, r12, lsl #16
    TL      1
    add     r10, r10, r12, asr #14
    TL      1
    mov     r12, r12, asr #14
    add     r10, r10, r12, lsl #16
    stmia   r0!, {r9, r10}
    .endm
    T4
    T4
    mov     r12, r2, asr r5
    sub     r2, r2, r12, lsl #3
    subs    r2, r2, #8
    movmi   r2, #0
    subs    r1, r1, #1
    bne     1b
    ldr     r12, =rng
    str     r7, [r12]
    ldr     r12, [sp]
    str     r3, [r12]
    mov     r0, r2
    pop     {r3-r11, lr}
    bx      lr
    .size snd_tail, .-snd_tail

@ void snd_pack(u32 *out, const u32 *acc)      four samples at a time: -96..95 pass the limiter unchanged and are only packed
    .global snd_pack
    .type snd_pack, %function
snd_pack:
    push    {r4-r11, lr}
    ldr     r4, =0x7F807F80             @ sample + 0x8000 - this = sample + 0x80
    ldr     r5, =0x7FA07FA0
    ldr     r6, =0x7F607F60
    ldr     r7, =0xFF00FF00
    ldr     r8, =0x80808080
    mov     r12, #44
1:  ldmia   r1!, {r2, r3}
    sub     r9, r2, r5                  @ below -96: borrows into the top bits
    sub     r10, r2, r6                 @ above 95: past 255
    orr     r9, r9, r10
    sub     r10, r3, r5
    orr     r9, r9, r10
    sub     r10, r3, r6
    orr     r9, r9, r10
    tst     r9, r7
    bne     3f
    sub     r2, r2, r4
    sub     r3, r3, r4
    orr     r2, r2, r2, lsr #8
    orr     r3, r3, r3, lsr #8
    mov     r2, r2, lsl #16
    mov     r3, r3, lsl #16
    orr     r2, r3, r2, lsr #16
    eor     r2, r2, r8
2:  str     r2, [r0], #4
    subs    r12, r12, #1
    bne     1b
    pop     {r4-r11, lr}
    bx      lr
3:  ldr     r9, =mix_limited
    mov     r10, #0x8000
    orr     r10, r10, r10, lsl #16
    eor     r2, r2, r10
    eor     r3, r3, r10
    mov     r11, r2, lsl #16
    ldrb    r11, [r9, r11, lsr #16]
    ldrb    r2, [r9, r2, lsr #16]
    orr     r11, r11, r2, lsl #8
    mov     r2, r3, lsl #16
    ldrb    r2, [r9, r2, lsr #16]
    ldrb    r3, [r9, r3, lsr #16]
    orr     r2, r11, r2, lsl #16
    orr     r2, r2, r3, lsl #24
    b       2b
    .size snd_pack, .-snd_pack
    .ltorg

@ void snd_sfx(SfxVoice *v)     one effect voice, a frame's worth (v3.8; the C version is mix_sfx in sound.c). The fade and the
@ pitch slide step every 4 samples. r1 the wave's loop, r6 blocks left - 1 << 8 | decay, r11 glide, r7 sine table or filter.
    .global snd_sfx
    .type snd_sfx, %function
snd_sfx:
    push    {r4-r11, lr}
    ldr     r3, [r0, #8]
    push    {r0, r3}                    @ v, f1
    ldrb    r1, [r0, #20]
    ldrb    r6, [r0, #21]
    ldrb    r11, [r0, #22]
    ldmia   r0, {r2, r3}                @ ph, f
    ldr     r4, [r0, #12]               @ env
    ldr     r7, [r0, #16]               @ lp
    orr     r6, r6, #43 << 8
    ldr     r8, =rng
    ldr     r8, [r8]
    ldr     r0, =acc
    adr     r12, .Lx_waves
    ldr     r1, [r12, r1, lsl #2]
    ldmia   r0, {r9, r10}
    mov     r5, r4, asr #8
    bx      r1
.Lx_waves:
    .word   .Lx_sine, .Lx_square, .Lx_low, .Lx_high, .Lx_tri

    .macro  X4 smp, sh                  @ four samples: \smp leaves one x volume in r12
    \smp
    add     r9, r9, r12, asr #\sh
    \smp
    mov     r12, r12, asr #\sh
    add     r9, r9, r12, lsl #16
    \smp
    add     r10, r10, r12, asr #\sh
    \smp
    mov     r12, r12, asr #\sh
    add     r10, r10, r12, lsl #16
    .endm
    .macro  XSINE                       @ the phase moves on before each sample
    add     r2, r2, r3
    mov     r12, r2, lsr #20
    add     r12, r12, r12
    ldrsh   lr, [r7, r12]
    mul     r12, lr, r5
    .endm
    .macro  XTRI
    adds    r2, r2, r3
    mov     r12, r2
    mvnmi   r12, r2
    mov     lr, r12, lsr #23
    sub     lr, lr, #128
    mul     r12, lr, r5
    .endm
    .macro  XRND
    eor     r8, r8, r8, lsl #13
    eor     r8, r8, r8, lsr #17
    eor     r8, r8, r8, lsl #5
    and     lr, r8, #255
    .endm
    .macro  XHIGH
    XRND
    sub     lr, lr, #128
    mul     r12, lr, r5
    .endm
    .macro  XLOW
    XRND
    sub     lr, lr, #128
    sub     lr, lr, r7
    add     r7, r7, lr, asr #2
    mul     r12, r7, r5
    .endm

.Lx_sine:
    ldr     r7, =sin_tab
    adr     r1, 1f
1:  X4      XSINE, 14
    b       .Lx_step
.Lx_tri:
    X4      XTRI, 7
    b       .Lx_step
.Lx_low:
    X4      XLOW, 6
    add     r2, r2, r3, lsl #2
    b       .Lx_step
.Lx_high:
    X4      XHIGH, 7
    add     r2, r2, r3, lsl #2
    b       .Lx_step
.Lx_square:
    mov     r12, #100
    mul     lr, r12, r5
    mov     r5, lr, asr #7
    adds    r2, r2, r3
    addmi   r9, r9, r5
    subpl   r9, r9, r5
    adds    r2, r2, r3
    addmi   r9, r9, r5, lsl #16
    subpl   r9, r9, r5, lsl #16
    adds    r2, r2, r3
    addmi   r10, r10, r5
    subpl   r10, r10, r5
    adds    r2, r2, r3
    addmi   r10, r10, r5, lsl #16
    subpl   r10, r10, r5, lsl #16
.Lx_step:
    stmia   r0!, {r9, r10}
    cmp     r11, #0
    beq     1f
    ldr     r12, [sp, #4]               @ f1
    sub     r12, r12, r3
    mov     r12, r12, asr r11
    add     r3, r3, r12, lsl #2
1:  mov     r12, r4, asr r6
    orr     r12, r12, #1
    sub     r4, r4, r12, lsl #2
    subs    r6, r6, #256
    bmi     2f
    ldmia   r0, {r9, r10}
    movs    r5, r4, asr #8              @ still 256 or more?
    bxgt    r1
    mov     r4, #0
2:  pop     {r0, r1}
    stmia   r0, {r2, r3}
    str     r4, [r0, #12]
    ldrb    r1, [r0, #20]
    cmp     r1, #2                      @ only the low noise has a filter
    streq   r7, [r0, #16]
    ldr     r12, =rng
    str     r8, [r12]
    pop     {r4-r11, lr}
    bx      lr
    .size snd_sfx, .-snd_sfx
    .ltorg
