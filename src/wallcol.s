@ One textured wall column (render.c draw_wall): parapet, storeys and ground floor, the same picture
@ as the C tex_column (kept in render.c for the PC build). Hand-written so the per-run work (row of the
@ storey edge, first texel, which loop) costs a few instructions and the texel loops run inline.
@ void tex_column(WallK *K, u16 *p, int rs, int re, int izc, u32 dvt, u32 dvt0, int mv, int tu)
@ WallK: TS 0, H 4, camh 8, seed 12, bay 16, shu 20, kmax 24, Tst 28, gb 32, Tgr 36 (pinned in render.c)
@ WallTile: w 0, h 1, rw 2, columns 4, shu 8, pixel pointers 12. WallStyle: st[4] 0, gr[8] 16, co 48.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global tex_column

    .equ RE1, 0                         @ locals: re + 1, saved r7
    .equ IZC, 44                        @ stack arguments (9 pushed registers + 8 bytes of locals)
    .equ DVT0, 52
    .equ MV, 56
    .equ TU, 60

tex_column:
    push    {r4-r11, lr}
    sub     sp, sp, #8
    mov     r7, r0                      @ r7 K
    mov     r11, r1                     @ r11 p
    mov     r10, r2                     @ r10 cr
    ldr     r12, [r0, #40]              @ K->rmin: rows above it are never shown (on foot): start there
    cmp     r2, r12
    blt     .Lrmin
.Lrminok:
    add     r3, r3, #1
    str     r3, [sp, #RE1]
    add     r12, sp, #IZC
    ldmia   r12, {r5,r6,r8,r9,r12}      @ izc, dvt, dvt0, variants, tu
    mov     r8, r12
@ ---- parapet: the top metre
    ldmia   r7, {r0, r1, r2}
    sub     r1, r1, r2
    mul     r9, r5, r1                  @ reuse the roof product for both edges
    sub     r1, r9, r5, lsl #4
    mov     r4, #80
    sub     r4, r4, r1, asr #16
    cmp     r4, r3
    movgt   r4, r3
    cmp     r4, r10
    ble     .Lbay
    ldr     r0, [r0, #48]               @ TS->co
    @ All parapets repeat at 20 texels.
    ldr     r1, =52429
    mul     r1, r8, r1
    mov     r1, r1, lsr #20
    add     r1, r1, r1, lsl #2
    sub     r1, r8, r1, lsl #2
    bl      .Ltile
    rsb     r12, r9, #0x500000          @ y16 = HORIZON << 16 - (H - camh) * izc
    mov     r0, r4
    bl      .Lrun
@ ---- storeys from 4 m up, one tile per bay
.Lstoreys:
    ldr     r3, [sp, #RE1]
    cmp     r10, r3
    bge     .Ldone
.Lbay:
    ldr     r1, =26215
    mul     r2, r8, r1
    mov     r1, r2, asr #20             @ bay = tu / 40
    ldr     r2, [r7, #16]
    cmp     r1, r2
    beq     .Lbayok
    str     r1, [r7, #16]
    ldr     r2, [r7, #12]               @ seed
    add     r1, r1, r2
    ldr     r2, =2654435761
    mul     r3, r2, r1
    ldr     r0, [r7]
    mov     r3, r3, lsr #30
    ldr     r0, [r0, r3, lsl #2]        @ TS->st
    str     r0, [r7, #28]
    ldr     r1, [r0, #8]                @ shu
    str     r1, [r7, #20]
    ldr     r2, [r7, #4]
    sub     r2, r2, #80
    cmp     r1, #56
    movne   r2, r2, asr #1
    ldr     r3, =1171
    mul     r12, r2, r3
    mov     r2, r12, asr #16
    str     r2, [r7, #24]               @ kmax
.Lbayok:
    add     r3, r7, #20
    ldmia   r3, {r1,r2,r4}             @ shu, kmax, tile
    mov     r0, r4
    cmp     r2, #1                      @ clipping can only reduce k to >= 1
    ble     1f
    rsb     r3, r10, #80                @ height at row cr: camh + ((80 - cr) * dvt0 * 26215) >> 30
    ldr     r12, =26215
    mul     r4, r3, r12
    ldr     r12, [sp, #DVT0]
    smull   r3, lr, r4, r12
    mov     r3, r3, lsr #30
    orr     r3, r3, lr, lsl #2
    ldr     r12, [r7, #8]
    add     r3, r3, r12                 @ hcr
    subs    r3, r3, #64
    blt     1f
    cmp     r1, #56
    movne   r3, r3, asr #1
    ldr     r12, =1171
    mul     lr, r3, r12
    mov     r3, lr, asr #16
    add     r3, r3, #1                  @ k1 + 1
    cmp     r3, r2
    movlt   r2, r3
1:  cmp     r2, #0
    blt     .Lground
    mov     r4, r2                      @ r4 k
    mul     r9, r5, r1                  @ r9 step = shu * izc
    mul     r3, r2, r1
    add     r3, r3, #64
    ldr     r12, [r7, #8]
    sub     r3, r3, r12
    mul     r12, r5, r3
    mov     r5, r12                     @ r5 pb = (64 + k * shu - camh) * izc
    @ A 40-texel storey spans one bay, an 80-texel tower two.
    cmp     r1, #56
    ldr     r1, [r7, #16]
    bicne   r1, r1, #1
    add     r1, r1, r1, lsl #2
    sub     r1, r8, r1, lsl #3
    bl      .Ltile
    @ A single fog variant and a step below one texel are common on
    @ nearby buildings. Keep the column and clip limit across storeys.
    cmp     r6, #0x10000
    bhs     .Lgeneral
    cmp     r2, r3
    bne     .Lgeneral
    str     r7, [sp, #4]
    @ Same index in the paired bank. One halfword transfer per pair.
    ldr     r7, =tex_pair_bias
    add     r7, r7, r2, lsl #1
    ldr     r8, [sp, #RE1]
.Lnear:
    mov     r0, #80
    sub     r0, r0, r5, asr #16
    cmp     r0, r10
    ble     .Lnextnear
    cmp     r0, r8
    movgt   r0, r8
    @ Product high word is the first texel, low word holds the
    @ fractional phase. Starting before the top clamps both to zero.
    add     r2, r5, r9
    sub     r2, r2, #0x500000
    add     r2, r2, #32768
    adds    r2, r2, r10, lsl #16
    movmi   r2, #0
    umull   r1, r3, r2, r6
    add     r2, r7, r3, lsl #1
    sub     r3, r0, r10
    mov     r10, r0
    ldrh    r12, [r2]
    rsb     lr, r3, #0
    and     lr, lr, #7
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 8
    strh    r12, [r11], #240
    adds    r1, r1, r6, lsl #16
    ldrhcs  r12, [r2, #2]!
    .endr
    subs    r3, r3, #8
    bgt     1b
    cmp     r10, r8
    bge     .Ldone
.Lnextnear:
    sub     r5, r5, r9
    subs    r4, r4, #1
    bge     .Lnear
    ldr     r7, [sp, #4]
    ldr     r8, [sp, #TU]
    b       .Lground
.Lgeneral:
    @ Keep both fog columns across storeys. The loop ends on an odd
    @ row if the exclusive end is even, just as in .Lrunm below.
    str     r7, [sp, #4]
    mov     r7, r2
    mov     r8, r3
.Lsloop:
    mov     r0, #80
    sub     r0, r0, r5, asr #16
    cmp     r0, r10
    ble     .Lsnext
    ldr     lr, [sp, #RE1]
    cmp     r0, lr
    movgt   r0, lr
    add     r2, r5, r9
    sub     r2, r2, #0x500000
    add     r2, r2, #32768
    add     r2, r2, r10, lsl #16
    smull   r1, r3, r2, r6
    mov     r1, r1, lsr #16
    orrs    r1, r1, r3, lsl #16
    movmi   r1, #0
    sub     r12, r0, r10
    mov     r10, r0
    tst     r0, #1
    moveq   r2, r7
    movne   r2, r8
    moveq   r3, r8
    movne   r3, r7
    rsb     r0, r12, #0
    and     r0, r0, #7
    add     r0, r0, r0, lsl #1
    add     pc, pc, r0, lsl #2
    nop
1:
    .rept 4
    ldrb    r0, [r2, r1, lsr #16]
    add     r1, r1, r6
    strb    r0, [r11], #240
    ldrb    r0, [r3, r1, lsr #16]
    add     r1, r1, r6
    strb    r0, [r11], #240
    .endr
    subs    r12, r12, #8
    bgt     1b
    cmp     r10, lr
    bge     .Ldone
.Lsnext:
    sub     r5, r5, r9
    subs    r4, r4, #1
    bge     .Lsloop
    ldr     r7, [sp, #4]
    ldr     r8, [sp, #TU]
@ ---- ground floor, one tile per 60 units
.Lground:
    ldr     r1, [sp, #RE1]
    cmp     r10, r1
    bge     .Ldone
    ldr     r1, =17477
    mul     r2, r8, r1
    mov     r1, r2, asr #20             @ gb = tu / 60
    ldr     r2, [r7, #32]
    cmp     r1, r2
    ldreq   r0, [r7, #36]
    beq     2f
    str     r1, [r7, #32]
    ldr     r12, [r7, #12]
    ldr     lr, =40503
    mul     r3, r12, lr
    ldr     r2, =2654435761
    mla     r12, r2, r1, r3
    ldr     r0, [r7]
    add     r0, r0, #16
    mov     r12, r12, lsr #29
    ldr     r0, [r0, r12, lsl #2]       @ TS->gr
    str     r0, [r7, #36]               @ Tgr
2:  ldr     r2, [r7, #8]
    @ The caller clips re+1 to floor(base), already <= ceil(base).
    ldr     r12, [sp, #IZC]
    ldr     r4, [sp, #RE1]
    rsb     r9, r2, #64
    mul     lr, r9, r12
    rsb     r9, lr, #0x500000           @ y16 = HORIZON << 16 - (64 - camh) * izc
    rsb     r2, r1, r1, lsl #4
    sub     r1, r8, r2, lsl #2                  @ x = tu - gb * 60
    bl      .Ltile
    mov     r12, r9
    mov     r0, r4
    bl      .Lrun
.Ldone:
    add     sp, sp, #8
    pop     {r4-r11, lr}
    bx      lr
@ start at row rmin (r12) instead of cr (r2): skip the rows between, or return when none is left
.Lrmin:
    cmp     r12, r3
    bgt     .Ldone
    sub     r2, r12, r2
    rsb     r2, r2, r2, lsl #4
    add     r11, r11, r2, lsl #4        @ p += (rmin - cr) * 240
    mov     r10, r12
    b       .Lrminok

@ ---- texel column x of tile r0 at this mip, both fog variants: r1 x -> r2 ce, r3 co (clobbers r0, r1, r12)
.Ltile:
    ldr     r12, [sp, #MV]
    and     r3, r12, #15               @ mip
    ldr     r2, [r0, #4]
    add     r2, r2, r3, lsl #8
    cmp     r1, #0
    movlt   r1, #0
    add     r2, r2, r1, lsl #1
    ldrh    r3, [r2]
    mov     r1, r12, lsr #12
    and     r12, r12, #0xff0
    add     r0, r0, #12
    ldr     r2, [r0, r12, lsr #2]
    add     r2, r2, r3
    cmp     r12, r1, lsl #4
    ldrne   r1, [r0, r1, lsl #2]
    addne   r3, r3, r1
    moveq   r3, r2
    bx      lr

@ ---- rows cr..r0-1 of a section whose top edge is at row y16 (16.16, r12): texel (y - y16) * dvt,
@ from columns r2 (even rows) / r3 (odd rows). Advances r11 p and sets r10 cr = r0. Clobbers r0-r3, r12.
.Lrun:
    str     lr, [sp, #-4]!
    mov     r1, r10, lsl #16
    add     r1, r1, #32768
    sub     r1, r1, r12
    smull   r12, lr, r1, r6
    mov     r1, r12, lsr #16
    orrs    r1, r1, lr, lsl #16         @ t
    movmi   r1, #0
    sub     r12, r0, r10                @ n
    mov     r10, r0
    mov     r0, r12
    cmp     r2, r3
    bne     .Lrunm
    cmp     r6, #0x10000
    bhs     .Lrunm
@ one variant, dvt < 1 texel: reload only when the fraction carries (texcol1)
    add     r2, r2, r1, lsr #16
    ldr     r12, =tex_pair_bias
    add     r2, r12, r2, lsl #1
    mov     r1, r1, lsl #16
    mov     r3, r6, lsl #16
    ldrh    r12, [r2]
@ Enter an eight-row loop partway through for the short first group.
@ All callers pass n > 0. Each row occupies exactly three instructions.
    rsb     lr, r0, #0
    and     lr, lr, #7
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 8
    strh    r12, [r11], #240
    adds    r1, r1, r3
    ldrhcs  r12, [r2, #2]!
    .endr
    subs    r0, r0, #8
    bgt     1b
    ldr     pc, [sp], #4

@ Mixed fog variants. The last row is always from r3 when the
@ exclusive end is even. This also aligns odd-length first groups.
.Lrunm:
    tst     r10, #1
    movne   r12, r2
    movne   r2, r3
    movne   r3, r12
    rsb     lr, r0, #0
    and     lr, lr, #7
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 4
    ldrb    r12, [r2, r1, lsr #16]
    add     r1, r1, r6
    strb    r12, [r11], #240
    ldrb    r12, [r3, r1, lsr #16]
    add     r1, r1, r6
    strb    r12, [r11], #240
    .endr
    subs    r0, r0, #8
    bgt     1b
    ldr     pc, [sp], #4
    .ltorg

@ Inside-map row, 16.16 texels. Each 1536-pixel scanline is 768
@ bytes. Offset = 3*y*256 + x/2, with bit 16 of u selecting the nibble.
    .global radar_px_row
radar_px_row:
    push    {r4-r9, lr}
    add     lr, sp, #28
    ldmia   lr, {r4-r6}
    rsb     r8, r1, #32                 @ first pixel
    bic     r7, r8, #7
    add     r0, r0, r7, lsl #2          @ first tile word
    add     r1, r1, #32                 @ last pixel
    sub     r1, r1, r7
    and     r8, r8, #7
    ldr     r7, [r0]                    @ preserve the left rim
    cmp     r1, #7
    blo     3f
    @ Ten instructions per sample, jump past the initial rim.
    add     r8, r8, r8, lsl #2
    add     pc, pc, r8, lsl #3
    nop
1:
    .irp shift,0,4,8,12,16,20,24,28
    mov     r12, r3, lsr #16
    add     r12, r12, r12, lsl #1
    add     r12, r6, r12, lsl #8
    ldrb    r12, [r12, r2, lsr #17]
    tst     r2, #0x10000
    movne   r12, r12, lsr #4
    andeq   r12, r12, #15
    orr     r7, r7, r12, lsl #\shift
    add     r2, r2, r4
    add     r3, r3, r5
    .endr
    str     r7, [r0], #32
    subs    r1, r1, #8
    bmi     5f
    mov     r7, #0
    cmp     r1, #7
    bhs     1b
    ldr     r7, [r0]
    mov     r8, #0
3:  mov     r8, r8, lsl #2
    mov     r1, r1, lsl #2
4:  mov     r12, r3, lsr #16
    add     r12, r12, r12, lsl #1
    add     r12, r6, r12, lsl #8
    ldrb    r12, [r12, r2, lsr #17]
    tst     r2, #0x10000
    movne   r12, r12, lsr #4
    andeq   r12, r12, #15
    orr     r7, r7, r12, lsl r8
    add     r2, r2, r4
    add     r3, r3, r5
    add     r8, r8, #4
    cmp     r8, r1
    bls     4b
    str     r7, [r0]
5:  pop     {r4-r9, lr}
    bx      lr
