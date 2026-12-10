@ One textured wall column (render.c draw_wall): parapet, storeys and ground floor, the same picture
@ as the C tex_column (kept in render.c for the PC build). Hand-written so the per-run work (row of the
@ storey edge, first texel, which loop) costs a few instructions and the texel loops run inline.
@ void tex_column(WallK *K, u16 *p, int rs, int re, int izc, u32 dvt, u32 dvt0, int mv, int tu)
@ WallK: TS 0, H 4, camh 8, seed 12, bay 16, shu 20, kmax 24, Tst 28, gb 32, Tgr 36 (pinned in render.c)
@ TexTile: w 0, h 1, rw 2, off[32] 4, 132 bytes. TexStyle: st[4] 2, gr[8] 6, co 14.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global tex_column

    .equ RE1, 0                         @ locals: re + 1, storey ce, co
    .equ SCE, 8
    .equ SCO, 12
    .equ IZC, 52                        @ stack arguments (9 pushed registers + 16 bytes of locals)
    .equ DVT0, 60
    .equ MV, 64
    .equ TU, 68
    .equ TT, 132                        @ sizeof(TexTile)

tex_column:
    push    {r4-r11, lr}
    sub     sp, sp, #16
    mov     r7, r0                      @ r7 K
    mov     r11, r1                     @ r11 p
    mov     r10, r2                     @ r10 cr
    add     r3, r3, #1
    str     r3, [sp, #RE1]
    ldr     r6, [sp, #56]               @ r6 dvt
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
    ldrb    r0, [r0, #14]               @ TS->co
    ldr     r1, =tex_tiles
    mov     r2, #TT
    mla     r0, r2, r0, r1              @ T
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
    add     r0, r0, r3, lsr #30
    ldrb    r0, [r0, #2]                @ TS->st[...]
    ldr     r1, =tex_tiles
    mov     r2, #TT
    mla     r0, r2, r0, r1
    str     r0, [r7, #28]               @ Tst
    ldrb    r1, [r0, #1]
    mov     r1, r1, lsl #3
    ldr     r2, =52429
    mul     r3, r1, r2
    mov     r1, r3, lsr #18             @ shu = h * 8 / 5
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
    str     r2, [sp, #SCE]
    str     r3, [sp, #SCO]
.Lsloop:
    mov     r0, #80
    sub     r0, r0, r5, asr #16
    cmp     r0, r10
    ble     .Lsnext
    ldr     r1, [sp, #RE1]
    cmp     r0, r1
    movgt   r0, r1
    add     r12, r5, r9
    rsb     r12, r12, #0x500000         @ y16 = HORIZON << 16 - (pb + step)
    ldr     r2, [sp, #SCE]
    ldr     r3, [sp, #SCO]
    bl      .Lrun
.Lsnext:
    sub     r5, r5, r9
    subs    r4, r4, #1
    blt     .Lground
    ldr     r1, [sp, #RE1]
    cmp     r10, r1
    blt     .Lsloop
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
    add     r0, r0, r12, lsr #29
    ldrb    r0, [r0, #6]                @ TS->gr[...]
    ldr     r2, =tex_tiles
    mov     r3, #TT
    mla     r0, r3, r0, r2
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
    add     sp, sp, #16
    pop     {r4-r11, lr}
    bx      lr

@ ---- texel column x of tile r0 at this mip, both fog variants: r1 x -> r2 ce, r3 co (clobbers r0, r1, r12)
.Ltile:
    ldr     r12, [sp, #MV]
    and     r12, r12, #15               @ mip
    ldrb    r2, [r0, #0]
    mov     r2, r2, lsr r12             @ wm
    mov     r1, r1, asr r12             @ xm
    cmp     r1, r2
    subge   r1, r2, #1
    cmp     r1, #0
    movlt   r1, #0
    ldrb    r2, [r0, #1]
    mov     r2, r2, lsr r12
    add     r2, r2, #6                  @ hm + TEX_PAD
    mul     r3, r1, r2
    ldr     r1, =tex_pixels
    add     r3, r3, r1                  @ tex_pixels + xo
    ldr     r12, [sp, #MV]
    mov     r1, r12, lsr #12            @ vo
    mov     r12, r12, lsr #4
    and     r12, r12, #255              @ ve
    add     r0, r0, #4
    ldr     r2, [r0, r12, lsl #2]
    add     r2, r2, r3                  @ ce
    cmp     r1, r12
    ldrne   r1, [r0, r1, lsl #2]
    addne   r3, r3, r1                  @ co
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
    subs    r0, r0, #8
    blt     2f
1:
    .rept 8
    strb    r12, [r11], #240
    adds    r1, r1, r3
    ldrbcs  r12, [r2, #1]!
    .endr
    subs    r0, r0, #8
    bge     1b
2:  adds    r0, r0, #8
    beq     4f
    rsb     r0, r0, #8
    add     r0, r0, r0, lsl #1
    add     pc, pc, r0, lsl #2
    nop
    .rept 8
    strb    r12, [r11], #240
    adds    r1, r1, r3
    ldrbcs  r12, [r2, #1]!
    .endr
4:  ldr     pc, [sp], #4
@ mixed variants (texcol): even rows from the start row's variant
.Lrunm:
    sub     r12, r10, r0
    tst     r12, #1
    movne   r12, r2
    movne   r2, r3
    movne   r3, r12
    subs    r0, r0, #4
    blt     2f
1:
    .rept 2
    ldrb    r12, [r2, r1, lsr #16]
    add     r1, r1, r6
    ldrb    lr, [r3, r1, lsr #16]
    add     r1, r1, r6
    strb    r12, [r11], #240
    strb    lr, [r11], #240
    .endr
    subs    r0, r0, #4
    bge     1b
2:  adds    r0, r0, #4
    beq     4f
3:  ldrb    r12, [r2, r1, lsr #16]
    add     r1, r1, r6
    strb    r12, [r11], #240
    mov     r12, r2
    mov     r2, r3
    mov     r3, r12
    subs    r0, r0, #1
    bne     3b
4:  ldr     pc, [sp], #4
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
