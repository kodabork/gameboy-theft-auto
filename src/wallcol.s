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
    add     r3, r3, #1
    str     r3, [sp, #RE1]
    ldr     r6, [sp, #48]               @ r6 dvt
    ldr     r8, [sp, #TU]               @ r8 tu
    ldr     r5, [sp, #IZC]
@ ---- parapet: the top metre
    ldmia   r7, {r0, r1, r2}            @ TS, H, camh
    sub     r1, r1, r2                  @ H - camh
    sub     r3, r1, #16
    mul     r3, r5, r3
    mov     r4, #80
    sub     r4, r4, r3, asr #16         @ last row + 1
    ldr     r3, [sp, #RE1]
    cmp     r4, r3
    movgt   r4, r3
    cmp     r4, r10
    ble     .Lstoreys
    mul     r9, r5, r1                  @ (H - camh) * izc
    ldr     r0, [r0, #48]               @ TS->co
    ldrh    r1, [r0, #2]                @ x = tu mod w (MODW)
    mul     r1, r8, r1
    mov     r1, r1, lsr #20
    ldrb    r2, [r0, #0]
    mul     r3, r1, r2
    sub     r1, r8, r3
    bl      .Ltile
    rsb     r12, r9, #0x500000          @ y16 = HORIZON << 16 - (H - camh) * izc
    mov     r0, r4
    bl      .Lrun
@ ---- storeys from 4 m up, one tile per bay
.Lstoreys:
    ldr     r3, [sp, #RE1]
    cmp     r10, r3
    bge     .Ldone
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
    mul     r3, r1, r2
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
    ldr     r0, [r7, #28]               @ T
    ldr     r1, [r7, #20]               @ shu
    ldr     r2, [r7, #24]               @ k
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
    ldrh    r1, [r0, #2]
    mul     r1, r8, r1
    mov     r1, r1, lsr #20
    ldrb    r2, [r0, #0]
    mul     r3, r1, r2
    sub     r1, r8, r3
    bl      .Ltile
    @ A single fog variant and a step below one texel are common on
    @ nearby buildings. Keep the column and clip limit across storeys.
    cmp     r2, r3
    bne     .Lgeneral
    cmp     r6, #0x10000
    bhs     .Lgeneral
    str     r7, [sp, #4]
    mov     r7, r2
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
    add     r2, r7, r3
    sub     r3, r0, r10
    mov     r10, r0
    ldrb    r12, [r2]
    rsb     lr, r3, #0
    and     lr, lr, #7
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 8
    strb    r12, [r11], #240
    adds    r1, r1, r6, lsl #16
    ldrbcs  r12, [r2, #1]!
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
    mla     r12, r1, r2, r3
    ldr     r0, [r7]
    add     r0, r0, #16
    mov     r12, r12, lsr #29
    ldr     r0, [r0, r12, lsl #2]       @ TS->gr
    str     r0, [r7, #36]               @ Tgr
2:  ldr     r2, [r7, #8]
    rsb     r3, r2, #0
    ldr     r12, [sp, #IZC]
    mul     lr, r3, r12
    mov     r4, #80
    sub     r4, r4, lr, asr #16
    ldr     r3, [sp, #RE1]
    cmp     r4, r3
    movgt   r4, r3
    cmp     r4, r10
    ble     .Ldone
    rsb     r9, r2, #64
    mul     lr, r9, r12
    rsb     r9, lr, #0x500000           @ y16 = HORIZON << 16 - (64 - camh) * izc
    mov     r3, #60
    mul     r2, r1, r3
    sub     r1, r8, r2                  @ x = tu - gb * 60
    bl      .Ltile
    mov     r12, r9
    mov     r0, r4
    bl      .Lrun
.Ldone:
    add     sp, sp, #8
    pop     {r4-r11, lr}
    bx      lr

@ ---- texel column x of tile r0 at this mip, both fog variants: r1 x -> r2 ce, r3 co (clobbers r0, r1, r12)
.Ltile:
    ldr     r12, [sp, #MV]
    and     r3, r12, #15               @ mip
    ldr     r2, [r0, #4]
    add     r2, r2, r3, lsl #8
    cmp     r1, #0
    movlt   r1, #0
    cmp     r1, #127
    movgt   r1, #127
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
    mov     r1, r1, lsl #16
    mov     r3, r6, lsl #16
    ldrb    r12, [r2]
@ Enter an eight-row loop partway through for the short first group.
@ All callers pass n > 0. Each row occupies exactly three instructions.
    rsb     lr, r0, #0
    and     lr, lr, #7
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 8
    strb    r12, [r11], #240
    adds    r1, r1, r3
    ldrbcs  r12, [r2, #1]!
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

@ void radar_px_row(u8 *row, int n, u32 u, u32 v, int sxx, int sxy, const u16 *rtab, const u8 *rchunk)
@ (hud.c, new map): n >= 1 radar pixels of a row inside the map, the same values as RADAR_PX. Radar
@ chunks are 32 x 32 texels of 4 bits (rchunk + rtab[(v >> 21) * 48 + (u >> 21)] * 512); u, v are
@ 16.16 texels; the chunk is looked up again only when the point leaves it.
    .global radar_px_row
radar_px_row:
    push    {r4-r10, lr}
    ldr     r4, [sp, #32]               @ sxx
    ldr     r5, [sp, #36]               @ sxy
    ldr     r10, [sp, #40]              @ rtab
    mvn     r6, r2                      @ cu: forces a lookup first
    mov     r7, r3                      @ cv
    mov     r9, #0x1F0
1:  eor     r12, r2, r6
    eor     lr, r3, r7
    orr     r12, r12, lr
    cmp     r12, #0x200000
    bhs     3f
2:  and     r12, r9, r3, lsr #12        @ (my & 31) << 4
    and     lr, r2, #0x1E0000
    add     r12, r12, lr, lsr #17       @ + (mx & 31) >> 1
    ldrb    r12, [r8, r12]
    tst     r2, #0x10000
    movne   r12, r12, lsr #4
    and     r12, r12, #15
    strb    r12, [r0], #1
    add     r2, r2, r4
    add     r3, r3, r5
    subs    r1, r1, #1
    bgt     1b
    pop     {r4-r10, lr}
    bx      lr
3:  mov     r6, r2
    mov     r7, r3
    mov     r12, r3, lsr #21
    add     r12, r12, r12, lsl #1
    mov     r12, r12, lsl #4            @ * 48
    add     r12, r12, r2, lsr #21
    add     r12, r10, r12, lsl #1
    ldrh    r12, [r12]
    ldr     r8, [sp, #44]               @ rchunk
    add     r8, r8, r12, lsl #9
    b       2b
