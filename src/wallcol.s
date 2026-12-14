@ One textured wall column (render.c draw_wall): parapet, storeys and ground floor, the same picture
@ as the C tex_column (kept in render.c for the PC build). Hand-written so the per-run work (row of the
@ storey edge, first texel, which loop) costs a few instructions and the texel loops run inline.
@ void tex_column(WallK *K, u16 *p, int rs, int re): this column's izc, dvt, dvt0, mv, tu are in K
@ WallK: TS 0, H 4, camh 8, seed 12, bay 16, shu 20, kmax 24, Tst 28, gb 32, Tgr 36, rmin 40,
@ izc 44, dvt 48, dvt0 52, mv 56, tu 60 (pinned in render.c)
@ WallTile: w 0, h 1, rw 2, columns 4, shu 8, pixel pointers 12. WallStyle: st[4] 0, gr[8] 16, co 48.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global tex_column

    .equ RE1, 0                         @ locals: re + 1, saved r7
    .equ IZC, 44                        @ WallK fields (from r7 = K)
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
    add     r12, r7, #IZC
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
    ldr     r12, [r7, #DVT0]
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
    ldr     r8, [r7, #TU]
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
    ldr     r8, [r7, #TU]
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
    ldr     r12, [r7, #IZC]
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
    ldr     r12, [r7, #MV]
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

@ void wall_cols(WallX *W): draw_wall's column loop (the C version in render.c is used on the PC build):
@ for c in [c, c1): clip the wall against the rows still open in this column (col_ymax), the nearer
@ ground (oc16) and record what the ground and the sprites need (col_gfl, col_wiz), then draw the
@ textured column with tex_column. Rare paths (texture u every 4 columns, distant solid walls, ground
@ between walls, guard rails) call wc_blk / wc_fog / wc_gap / wc_rail in render.c.
@ r4 c, r5 iz, r6 uz, r7 oc16, r8 W, r9 c1, r10 ym, r11 izc
    .equ W_C, 64                        @ c, iz, uz, oc, c1 (in this order)
    .equ W_IZSTEP, 84                   @ izstep, uzstep, doc
    .equ W_HC, 96
    .equ W_L, 100
    .equ W_LBITS, 104
    .equ W_FOGN, 108
    .equ W_FB, 112
    .equ W_LOW, 116
    .equ W_BLK, 120
    .equ W_CSTART, 124                  @ cstart, ua, ub
    .equ W_DVA, 136                     @ dva, dvb
    .equ W_FOG, 156
    .equ K_CAMH, 8
    .equ K_IZC, 44
    .equ K_DVT, 48
    .equ K_DVT0, 52
    .equ K_MV, 56
    .equ K_TU, 60
    .global wall_cols
wall_cols:
    push    {r4-r11, lr}
    mov     r8, r0
    add     r0, r8, #W_C
    ldmia   r0, {r4, r5, r6, r7, r9}    @ c, iz, uz, oc16, c1
    b       .Lw_test
.Lw_next:
    add     r0, r8, #W_IZSTEP
    ldmia   r0, {r0, r1, r2}            @ izstep, uzstep, doc
    add     r4, r4, #1
    add     r5, r5, r0
    add     r6, r6, r1
    add     r7, r7, r2
.Lw_test:
    cmp     r4, r9
    bge     .Lw_end
    ldr     r1, =col_ymax
    add     r1, r1, r4, lsl #1
    ldrsh   r10, [r1]                   @ ym
    cmp     r10, #0
    blt     .Lw_next
    cmp     r5, #64
    movlt   r11, #64
    movge   r11, r5                     @ izc = max(iz, 64)
    ldr     r0, [r8, #W_HC]
    mul     r2, r0, r11
    mov     r3, #80
    sub     r3, r3, r2, asr #16         @ yt
    cmp     r3, r10
    bgt     .Lw_next                    @ hidden in this column
    ldr     r0, [r8, #K_CAMH]
    mul     r1, r0, r11
    mov     r0, #80
    add     r1, r0, r1, asr #16         @ yb
    mov     r0, r7, asr #16
    cmp     r1, r0
    movgt   r1, r0                      @ nearer ground hides the rest
    bic     r2, r3, r3, asr #31         @ rs = max(yt, 0)
    sub     r12, r1, #1
    cmp     r12, r10
    movgt   r12, r10                    @ re = min(yb - 1, ym)
    ldr     r0, =col_gfl
    add     r0, r0, r4, lsl #1
    ldrsh   lr, [r0]
    cmp     lr, #160
    bicgt   lr, r1, r1, asr #31
    strhgt  lr, [r0]                    @ the nearest wall: ground below it
    bgt     2f
    cmp     r12, r10
    blt     .Lw_gap                     @ ground between this wall and the nearer one
2:  ldr     r0, =col_wiz
    ldr     lr, [r0, r4, lsl #2]
    movs    r1, lr, lsr #9
    bne     3f
    ldr     r1, [r8, #W_LOW]
    cmp     r1, #0
    bne     .Lw_rail
    orr     lr, lr, r11, lsl #9
    orr     lr, lr, r2
    str     lr, [r0, r4, lsl #2]
3:  ldr     r0, =col_ymax
    add     r0, r0, r4, lsl #1
    sub     r1, r3, #1
    strh    r1, [r0]
    cmp     r1, #0
    blt     .Lw_left
4:  cmp     r2, r12
    bgt     .Lw_next
    ldr     r0, [r8, #W_FOGN]
    mov     r1, #0
    cmp     r11, r0
    bge     5f
    ldr     r0, =wall_fog
    mov     r1, r11, lsr #8
    and     lr, r4, #1
    add     r1, lr, r1, lsl #1
    add     r0, r0, r1, lsl #1
    ldrh    r1, [r0]                    @ fog
    tst     r1, #1
    bne     .Lw_fog
5:  ldr     lr, [r8, #W_BLK]
    cmp     lr, r4, lsr #2
    bne     .Lw_blk
6:  add     r0, r8, #W_CSTART
    ldmia   r0, {r0, r3, r10}           @ cstart, ua, ub
    sub     r0, r4, r0                  @ c - cstart
    sub     r10, r10, r3
    mul     lr, r10, r0
    add     r3, r3, lr, asr #2          @ u
    bic     r3, r3, r3, asr #31
    ldr     r10, [r8, #W_L]
    cmp     r3, r10
    movgt   r3, r10                     @ past the wall's end: stay on the wall
    add     r3, r3, r3, lsl #2
    mov     r3, r3, asr #3
    str     r3, [r8, #K_TU]             @ tu = u * 5 / 8
    add     r3, r8, #W_DVA
    ldmia   r3, {r3, r10}               @ dva, dvb
    sub     r10, r10, r3
    mul     lr, r10, r0
    add     r3, r3, lr, asr #2          @ dvt
    str     r3, [r8, #K_DVT0]
    mov     r0, #0                      @ mip
    cmp     r3, #0x10000
    addhi   r0, r0, #1
    ldr     lr, =0x20001
    cmp     r3, lr
    addhi   r0, r0, #1
    ldr     lr, =0x40003
    cmp     r3, lr
    addhi   r0, r0, #1
    mov     r3, r3, lsr r0
    str     r3, [r8, #K_DVT]
    ldr     lr, [r8, #W_LBITS]
    orr     r1, r1, lr
    ldr     lr, =0x1011
    mul     r10, r0, lr
    orr     r1, r1, r10
    str     r1, [r8, #K_MV]             @ variants
    str     r11, [r8, #K_IZC]
    ldr     r1, [r8, #W_FB]
    add     r1, r1, r4, lsl #1
    rsb     r3, r2, r2, lsl #4
    add     r1, r1, r3, lsl #4          @ p = FB + c + rs * 120
    mov     r0, r8
    mov     r3, r12
    bl      tex_column
    b       .Lw_next
.Lw_end:
    pop     {r4-r11, lr}
    bx      lr
.Lw_gap:                                @ wc_gap(c, rs, re, ym)
    push    {r2, r3, r12, lr}
    mov     r0, r4
    mov     r1, r2
    mov     r2, r12
    mov     r3, r10
    bl      wc_gap
    pop     {r2, r3, r12, lr}
    b       2b
.Lw_rail:                               @ wc_rail(c, izc, yt)
    push    {r2, r3, r12, lr}
    mov     r0, r4
    mov     r1, r11
    mov     r2, r3
    bl      wc_rail
    pop     {r2, r3, r12, lr}
    b       3b
.Lw_left:
    ldr     r0, =cols_left
    ldr     r1, [r0]
    sub     r1, r1, #1
    str     r1, [r0]
    b       4b
.Lw_fog:                                @ wc_fog(W, c, rs, re), fog in W
    str     r1, [r8, #W_FOG]
    mov     r0, r8
    mov     r1, r4
    mov     r3, r12
    bl      wc_fog
    b       .Lw_next
.Lw_blk:                                @ wc_blk(W, c, iz, uz)
    push    {r1, r2, r12, lr}
    mov     r0, r8
    mov     r1, r4
    mov     r2, r5
    mov     r3, r6
    bl      wc_blk
    pop     {r1, r2, r12, lr}
    b       6b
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

@ void blit_cols(BlitX *B): blit's column loop (render.c; the C loop stays for the PC build). For each
@ screen column c in [c, ce) (source columns ua, ub of its two pixels, stepped by xst): validity, mirror,
@ clip against the nearest wall and guard rail (col_wiz, col_liz, col_ltop), the packed column entries
@ and the row range, then sprcol1 / sprcol2 / sprcol2c / spr_one, exactly as the C.
@ r4 c, r5 xa, r6 B, r7 ce; per column r8 ua -> sa, r9 ub -> sb, r10 va | vb << 1 (then d or rng), r11 rend
    .equ B_XST, 12                      @ BlitX (pinned in render.c)
    .equ B_XHALF, 16                    @ xhalf, p0, P, w
    .equ B_FLIPW, 32                    @ flipw, izs, re, rs
    .equ B_RS, 44
    .equ B_CENT, 48                     @ cent, pix
    .equ B_PAD, 56
    .equ B_V0, 60                       @ v0, inv, rinv
    .equ B_MT, 72                       @ mt, me
    .equ B_ME, 76
    .equ B_MR0, 80                      @ mr0, mr1
    .equ B_MR1, 84
    .equ B_FB, 88

@ \t = first row k >= 0 whose source row reaches \t (render.c spr_row, without rs); \s1 < \s2 < \s3 scratch
.macro ROW t, s1, s2, s3
    add     \s1, r6, #B_V0
    ldmia   \s1, {\s1, \s2, \s3}        @ v0, inv, rinv
    rsbs    \t, \s1, \t, lsl #16        @ d = (t << 16) - v0
    movle   \t, #0
    ble     .Lrow\@
    umull   \s1, \s3, \t, \s3           @ k = d * rinv >> 32
    mul     \s1, \s3, \s2
    cmp     \s1, \t
    addlt   \s3, \s3, #1
    addlt   \s1, \s1, \s2
    cmp     \s1, \t
    addlt   \s3, \s3, #1
    mov     \t, \s3
.Lrow\@:
.endm
@ r0 row -> r0 p = FB + row * 120 + c (halfwords), r3 v = v0 + (row - rs) * inv, r12 inv (clobbers r2)
.macro SETUP
    ldr     r2, [r6, #B_FB]
    rsb     r12, r0, r0, lsl #4
    add     r2, r2, r12, lsl #4         @ 240 bytes per row
    add     r2, r2, r4, lsl #1
    ldr     r12, [r6, #B_RS]
    sub     r0, r0, r12
    add     r12, r6, #B_V0
    ldmia   r12, {r3, r12}
    mla     r3, r0, r12, r3
    mov     r0, r2
.endm
@ r0 t, r1 e -> r0 first row, r1 row count (flags gt when there is something to draw)
.macro ROWS
    ROW     r0, r2, r3, r12
    ROW     r1, r2, r3, r12
    ldr     r2, [r6, #B_RS]
    add     r0, r0, r2
    add     r1, r1, r2
    cmp     r1, r11
    movgt   r1, r11
    subs    r1, r1, r0
.endm

    .global blit_cols
blit_cols:
    push    {r4-r11, lr}
    sub     sp, sp, #12                 @ outgoing stack arguments
    mov     r6, r0
    ldmia   r0, {r4, r7}                @ c, ce
    ldr     r5, [r0, #8]                @ xa
.Lb_loop:
    cmp     r4, r7
    bge     .Lb_done
    add     r0, r6, #B_XHALF
    ldmia   r0, {r0, r1, r2, r3}        @ xhalf, p0, P, w
    mov     r8, r5, asr #20             @ ua
    add     r0, r5, r0
    mov     r9, r0, asr #20             @ ub
    rsb     r1, r1, r4, lsl #1          @ pa - p0
    mov     r10, #0
    cmp     r1, r2
    cmplo   r8, r3
    movlo   r10, #1                     @ va
    add     r1, r1, #1
    cmp     r1, r2
    cmplo   r9, r3
    orrlo   r10, r10, #2                @ vb
    cmp     r10, #0
    beq     .Lb_next
    add     r0, r6, #B_FLIPW
    ldmia   r0, {r0, r1, r2, r3}        @ flipw, izs, re, rs
    cmp     r0, #0
    rsbge   r8, r8, r0                  @ mirrored: w - 1 - u
    rsbge   r9, r9, r0
    ldr     r12, =col_wiz
    ldr     r12, [r12, r4, lsl #2]
    mov     r11, r2                     @ rend = re
    cmp     r1, r12, lsr #9             @ nearer than the column's wall: stop at its top
    andlt   lr, r12, #255
    cmplt   lr, r11
    movlt   r11, lr
    tst     r12, #256
    bne     .Lb_rail
.Lb_railok:
    cmp     r3, r11
    bge     .Lb_next
    add     r0, r6, #B_CENT
    ldmia   r0, {r0, r1}                @ cent, pix
    tst     r10, #1
    ldrne   r2, [r0, r8, lsl #2]        @ ea
    moveq   r2, #0xFF0000
    tst     r10, #2
    ldrne   r3, [r0, r9, lsl #2]        @ eb
    moveq   r3, #0xFF0000
    sub     lr, r9, r8                  @ d
    mov     r12, r2, lsl #16
    add     r8, r1, r12, lsr #16
    and     r12, r2, #0xFF0000
    sub     r8, r8, r12, lsr #16        @ sa = pix + rel - top
    mov     r12, r3, lsl #16
    add     r9, r1, r12, lsr #16
    and     r12, r3, #0xFF0000
    sub     r9, r9, r12, lsr #16        @ sb
    cmp     r10, #3
    bne     .Lb_one
    ldr     r0, [r6, #B_PAD]
    cmp     lr, r0
    bgt     .Lb_far
    cmn     lr, r0
    blt     .Lb_far
@ one column, or neighbours: rows of both, row bounds cached in mt/me/mr0/mr1
    mov     r10, lr                     @ d
    and     r0, r2, #0xFF0000
    and     r1, r3, #0xFF0000
    cmp     r0, r1
    movlo   r0, r1                      @ t = max(ta, tb) << 16
    mov     r1, r2, lsr #24
    cmp     r1, r3, lsr #24
    movhi   r1, r3, lsr #24             @ e = min(enda, endb)
    cmp     r1, r0, lsr #16
    bls     .Lb_next
    mov     r0, r0, lsr #16
    add     r12, r6, #B_MT
    ldmia   r12, {r2, r3}               @ mt, me
    cmp     r0, r2
    bne     .Lb_newt
.Lb_tok:
    cmp     r1, r3
    bne     .Lb_newe
.Lb_eok:
    add     r12, r6, #B_MR0
    ldmia   r12, {r0, r1}               @ mr0, mr1
    cmp     r1, r11
    movgt   r1, r11
    subs    r1, r1, r0
    ble     .Lb_next
    SETUP
    cmp     r10, #0
    bne     1f
    str     r12, [sp]
    mov     r2, r8
    bl      sprcol1
    b       .Lb_next
1:  str     r3, [sp]
    str     r12, [sp, #4]
    mov     r2, r8
    mov     r3, r9
    bl      sprcol2
.Lb_next:
    ldr     r0, [r6, #B_XST]
    add     r4, r4, #1
    add     r5, r5, r0
    b       .Lb_loop
.Lb_done:
    add     sp, sp, #12
    pop     {r4-r11, lr}
    bx      lr

.Lb_newt:                               @ r0 t, r1 e, r3 me kept
    str     r0, [r6, #B_MT]
    ROW     r0, r2, r12, lr
    ldr     r2, [r6, #B_RS]
    add     r0, r0, r2
    str     r0, [r6, #B_MR0]
    b       .Lb_tok
.Lb_newe:                               @ r1 e
    str     r1, [r6, #B_ME]
    ROW     r1, r2, r3, r12
    ldr     r2, [r6, #B_RS]
    add     r1, r1, r2
    str     r1, [r6, #B_MR1]
    b       .Lb_eok

.Lb_rail:                               @ a guard rail nearer than the sprite: stop at its top too
    ldr     r0, =col_liz
    ldr     r0, [r0, r4, lsl #2]
    cmp     r1, r0
    bge     .Lb_railok
    ldr     r0, =col_ltop
    add     r0, r0, r4, lsl #1
    ldrsh   r0, [r0]
    cmp     r0, r11
    movlt   r11, r0
    b       .Lb_railok

@ both pixels, source columns far apart: each read checked against its own rows (sprcol2c), unless both
@ columns store the whole stretch (sprcol2)
.Lb_far:
    mov     r0, r2, lsr #16
    and     r0, r0, #255                @ ta
    mov     r1, r2, lsr #24             @ enda
    cmp     r0, r1
    movhs   r0, #0
    movhs   r1, #0
    mov     r2, r3, lsr #16
    and     r2, r2, #255                @ tb
    mov     r3, r3, lsr #24             @ endb
    cmp     r2, r3
    movhs   r2, #0
    movhs   r3, #0
    orr     r10, r0, r1, lsl #8
    orr     r10, r10, r2, lsl #16
    orr     r10, r10, r3, lsl #24       @ rng
    cmp     r0, r2                      @ t = ta < tb ? (ta < enda ? ta : tb) : (tb < endb ? tb : ta)
    bge     1f
    cmp     r0, r1
    movlt   r12, r0
    movge   r12, r2
    b       2f
1:  cmp     r2, r3
    movlt   r12, r2
    movge   r12, r0
2:  cmp     r1, r3
    movge   lr, r1
    movlt   lr, r3                      @ e = max(enda, endb)
    cmp     r12, lr
    bge     .Lb_next
    cmp     r0, r12                     @ ta <= t, e <= enda, tb <= t, e <= endb: plain sprcol2
    cmple   lr, r1
    cmple   r2, r12
    cmple   lr, r3
    movle   r10, #0
    mov     r0, r12
    mov     r1, lr
    ROWS
    ble     .Lb_next
    SETUP
    str     r3, [sp]
    str     r12, [sp, #4]
    mov     r2, r8
    mov     r3, r9
    cmp     r10, #0
    bne     1f
    bl      sprcol2
    b       .Lb_next
1:  str     r10, [sp, #8]
    bl      sprcol2c
    b       .Lb_next

@ one pixel of the pair (the sprite's edge)
.Lb_one:
    cmp     r10, #2
    moveq   r2, r3
    moveq   r8, r9
    moveq   r10, #8                     @ sh
    movne   r10, #0
    mov     r0, r2, lsr #16
    and     r0, r0, #255                @ t
    mov     r1, r2, lsr #24             @ e
    cmp     r0, r1
    bge     .Lb_next
    ROWS
    ble     .Lb_next
    SETUP
    str     r12, [sp]
    str     r10, [sp, #4]
    mov     r2, r8
    bl      spr_one
    b       .Lb_next
    .ltorg
