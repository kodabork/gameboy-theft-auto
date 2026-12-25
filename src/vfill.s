@ Fill one framebuffer column with a 2-colour vertical dither, 8 rows per pass.
@ Each strh writes one row and steps down a row (post-increment of 240 bytes).
@ void vfill(u16 *dst, int rows, u16 c0, u16 c1)   rows >= 1 (r0 ends one line past the last row)
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global vfill, vfill2
@ u16 *vfill2(u16 *dst, int rows, u32 c)   rows >= 1: c0 = low half (first row), c1 = high half; returns dst + rows lines
vfill2:
    mov     r3, r2, lsr #16
vfill:
    subs    r1, r1, #8
    blt     2f
1:  strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    subs    r1, r1, #8
    bge     1b
2:  adds    r1, r1, #8                  @ 0..7 rows left: jump into an unrolled run that starts with c0
    bxeq    lr
    tst     r1, #1
    bne     4f
    rsb     r1, r1, #6                  @ even count: enter a 6-store run at 6 - n
    add     pc, pc, r1, lsl #2
    nop
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    bx      lr
4:  rsb     r1, r1, #7                  @ odd count: enter a 7-store run at 7 - n
    add     pc, pc, r1, lsl #2
    nop
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    strh    r3, [r0], #240
    strh    r2, [r0], #240
    bx      lr

@ Street-grid ground spans (the C versions are in render.c, used by the PC build).
@ One texel per column: b = tile_pal[((gv >> 9) & 0x3F80) | ((gu >> 16) & 127)], and for the lot codes
@ 0xFE/0xFF, b = lot_base[(gv >> 23) * 21 + (gu >> 23)] + (b & 1). A column pair is written as one word:
@ (b0 | b1 << 16) * 0x0101 + fog offsets.
@ void grid_span(u32 *dst, int n, int gu, int gv, int su, int sv, u32 pp)            n >= 1
@ void grid_span2(u32 *dst, int n, int gu, int gv, int su, int sv, u32 pp0, u32 pp1)  n >= 1 (rows y, y+1)
.macro GSAMPLE rd
    and     \rd, r9, r3, lsr #9
    mov     r12, r2, lsl #9
    orr     \rd, \rd, r12, lsr #25
    ldrb    \rd, [r8, \rd]
    cmp     \rd, #0xFE
    blhs    glot_\rd
    add     r2, r2, r4
    add     r3, r3, r5
.endm
.ifndef NEWMAP                         @ the old map's ground (the new map draws its own: nmrun.s)
    .global grid_span, grid_span2
grid_span2:
    stmfd   sp!, {r4-r11, lr}
    add     r1, r0, r1, lsl #2          @ end
    add     r12, sp, #36
    ldmia   r12, {r4-r7}                @ su, sv, pp0, pp1
    ldr     r8, =tile_pal
    mov     r9, #0x3F80
1:  GSAMPLE r10
    GSAMPLE r11
    orr     r10, r10, r11, lsl #16
    add     r10, r10, r10, lsl #8
    add     r11, r10, r7
    str     r11, [r0, #240]
    add     r10, r10, r6
    str     r10, [r0], #4
    cmp     r0, r1
    blo     1b
    ldmfd   sp!, {r4-r11, lr}
    bx      lr
grid_span:
    stmfd   sp!, {r4-r11, lr}
    add     r1, r0, r1, lsl #2
    add     r12, sp, #36
    ldmia   r12, {r4-r6}                @ su, sv, pp
    ldr     r8, =tile_pal
    mov     r9, #0x3F80
1:  GSAMPLE r10
    GSAMPLE r11
    orr     r10, r10, r11, lsl #16
    add     r10, r10, r10, lsl #8
    add     r10, r10, r6
    str     r10, [r0], #4
    cmp     r0, r1
    blo     1b
    ldmfd   sp!, {r4-r11, lr}
    bx      lr
@ lot surfaces: rd = lot32[(gv >> 23) * 32 + (gu >> 23)] + (rd & 1); lot32 is lot_base with rows of 32, stored
@ right after tile_pal (render.c: tile_pal[16384 + ...]), so r8 reaches it
.macro GLOT rd
glot_\rd:
    mov     r12, r3, asr #18
    bic     r12, r12, #31
    add     r12, r12, r2, asr #23
    add     r12, r12, #0x4000
    and     \rd, \rd, #1
    ldrb    r12, [r8, r12]
    add     \rd, \rd, r12
    bx      lr
.endm
    GLOT r10
    GLOT r11
    .pool

@ Off-grid ground runs (C versions gen_run / gen_run2 in render.c, used by the PC build; render.c
@ checks the constants below with static asserts). u, v: terrain-map units (cell = 1 << 20).
@ A pixel inside the current reuse square uses its colour: r8, r9 = u, v of the pixel that set it,
@ r10 = colour * 0x0101 << 16 | (square size >> 16). The square is a whole terrain cell (size 1 << 20)
@ for plain terrain and the open sea, half a cell (1 << 19: one cell and one block of road samples)
@ for road with no lane line through that block; r8 = ~u (no reuse) for street-grid texels and
@ pixels with a lane line nearby. gmiss works out a new colour.
@ void gen_run(u16 *p, u16 *e, u32 u, u32 v, u32 su8, u32 sv8, u32 pp)
@ void gen_run2(u16 *p, u16 *e, u32 u, u32 v, u32 su8, u32 sv8, u32 pp0, u32 pp1)   rows y and y+1
    .global gen_run, gen_run2
gen_run2:
    stmfd   sp!, {r4-r11, lr}
    add     r12, sp, #36
    ldmia   r12, {r4-r7}
    mvn     r8, r2
    mov     r9, r3
    mov     r10, #16
    cmp     r0, r1
    bhs     9f
1:  eor     r11, r2, r8
    eor     r12, r3, r9
    orr     r11, r11, r12
    cmp     r11, r10, lsl #16
    blhs    gmiss
    add     r11, r7, r10, lsr #16
    strh    r11, [r0, #240]
    add     r11, r6, r10, lsr #16
    strh    r11, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    mov     r6, r6, ror #16
    mov     r7, r7, ror #16
    cmp     r0, r1
    blo     1b
9:  ldmfd   sp!, {r4-r11, lr}
    bx      lr
gen_run:
    stmfd   sp!, {r4-r11, lr}
    add     r12, sp, #36
    ldmia   r12, {r4-r6}
    mvn     r8, r2
    mov     r9, r3
    mov     r10, #16
    cmp     r0, r1
    bhs     9f
1:  eor     r11, r2, r8
    eor     r12, r3, r9
    orr     r11, r11, r12
    cmp     r11, r10, lsl #16
    blhs    gmiss
    add     r11, r6, r10, lsr #16
    strh    r11, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    mov     r6, r6, ror #16
    cmp     r0, r1
    blo     1b
9:  ldmfd   sp!, {r4-r11, lr}
    bx      lr
@ r10 = palette base (in r10) * 0x0101 << 16 | size
.macro PACK size
    mov     r10, r10, lsl #16
    orr     r10, r10, r10, lsl #8
    orr     r10, r10, #\size
.endm
@ in: r2 u, r3 v (r0-r7 preserved); out: r10, r8, r9 as above
gmiss:
    stmfd   sp!, {lr}
    sub     r11, r2, #0x04000000        @ g = gu << 3 (street-grid texel coordinates)
    sub     r12, r3, #0x04000000
    ldr     lr, =0x50F00000             @ GRID_TX << 19
    cmp     r11, lr
    cmplo   r12, lr
    bhs     1f
    mov     lr, r12, lsr #19            @ street grid: tile_pal[((h >> 19) & 127) << 7 | ((g >> 19) & 127)]
    and     lr, lr, #127
    mov     r10, r11, lsr #19
    and     r10, r10, #127
    orr     lr, r10, lr, lsl #7
    ldr     r10, =tile_pal
    ldrb    r10, [r10, lr]
    cmp     r10, #0xFE
    bhs     5f
4:  PACK    16
    mvn     r8, r2                      @ grid texels are smaller than a cell: no reuse
    ldmfd   sp!, {pc}
5:  and     r10, r10, #1                @ lot surface: lot_base[(h >> 26) * 21 + (g >> 26)] + (b & 1)
    mov     lr, r12, lsr #26
    add     r12, lr, lr, lsl #2
    add     r12, lr, r12, lsl #2
    add     r12, r12, r11, lsr #26
    ldr     lr, =lot_base
    ldrb    lr, [lr, r12]
    add     r10, r10, lr
    b       4b
1:  mov     r8, r2
    mov     r9, r3
    ldr     lr, =0x58E00000             @ (TMAP_W - 2) << 20
    cmp     r2, lr
    cmplo   r3, lr
    bhs     3f
    mov     r11, r3, lsr #20            @ idx = ring index of the cell (render.c ring_lo / ring_hi)
    mov     lr, r2, lsr #20
    cmp     lr, #712
    ldrlo   r12, =ring_lo
    ldrhs   r12, =ring_hi
    ldr     r11, [r12, r11, lsl #2]
    add     r11, r11, lr
    ldr     r12, =tring_m
    ldrb    r12, [r12, r11]             @ m
    and     lr, r12, #127               @ material
    cmp     lr, #5                      @ TM_ROAD .. TM_ROADE get lane lines (when gen_lanes)
    blo     2f
    cmp     lr, #8                      @ TM_PATH
    beq     2f
    ldr     r10, =gen_lanes
    ldr     r10, [r10]
    cmp     r10, #0
    beq     2f
    @ lane lines (lane_px in render.c), from the precomputed ring tables (tools/gen_lanez.py)
    stmfd   sp!, {r4-r7}
    mov     r7, #8                      @ reuse size (>> 16): half a cell
    sub     r10, r2, #0x80000           @ su = u - (8 << 16)
    sub     lr, r3, #0x80000            @ sv
    mov     r4, r10, asr #20            @ block x
    mov     r5, lr, asr #20             @ block y
    ldr     r6, =1423
    cmp     r4, r6
    cmplo   r5, r6                      @ (unsigned: negative = out)
    bhs     14f
    cmp     r5, #64
    blo     20f
    ldr     r6, =1358
    cmp     r5, r6
    bhs     21f
    cmp     r4, #64
    blo     22f
    cmp     r4, r6
    blo     14f                         @ not in the ring (cannot happen off the grid)
    sub     r4, r4, r6                  @ right strip: x - 1358 + 64
    add     r4, r4, #64
22: sub     r5, r5, #64                 @ middle rows: 64 * 1424 + (y - 64) * 130 + x'
    mov     r6, #130
    mul     r6, r5, r6
    add     r4, r4, r6
    ldr     r6, =91136
    add     r4, r4, r6
    b       23f
21: sub     r5, r5, r6                  @ bottom rows: 259356 + (y - 1358) * 1424 + x
    ldr     r6, =1424
    mul     r6, r5, r6
    add     r4, r4, r6
    ldr     r6, =259356
    add     r4, r4, r6
    b       23f
20: ldr     r6, =1424                   @ top rows: y * 1424 + x
    mla     r4, r5, r6, r4
23: ldr     r6, =lane_ring
    add     r6, r6, r4, lsl #1
    ldrh    r5, [r6]
    ldr     r6, =0xFFF0
    cmp     r5, r6
    blo     24f
    sub     r5, r5, r6                  @ 0..8: one zone for the block; 14: plain terrain; 13: per pixel
    cmp     r5, #14
    beq     8f
    cmp     r5, #13
    bne     10f
    b       14f
24: mov     r6, #68                     @ texel map: zone of this 1/16 m texel
    mul     r6, r5, r6
    ldr     r4, =lane_side
    add     r4, r4, r6                  @ entry: palette[4], codes[16][4]
    mov     r5, lr, lsr #16
    and     r5, r5, #15                 @ fy
    add     r6, r4, r5, lsl #2
    mov     r5, r10, lsr #16
    and     r5, r5, #15                 @ fx
    add     r6, r6, r5, lsr #2
    ldrb    r6, [r6, #4]
    and     r5, r5, #3
    mov     r5, r5, lsl #1
    mov     r6, r6, lsr r5
    and     r6, r6, #3
    ldrb    r5, [r4, r6]                @ zone
    mov     r7, #1                      @ reuse over the 1/16 m texel
    b       10f
14: ldr     r4, =1424                   @ worked out from the samples (lane_blk cache, lane_block)
    mov     r5, lr, asr #20
    mul     r6, r5, r4
    mov     r5, r10, asr #20
    add     r6, r6, r5                  @ rk
    ldr     r4, =lane_blk
    ldr     r5, [r4]
    cmp     r5, r6
    bne     6f
7:  ldr     r5, [r4, #4]                @ ok: every sample on a road
    cmp     r5, #0
    beq     8f
    ldr     r5, [r4, #8]                @ zone of the whole block, or -1
    cmp     r5, #0
    bge     10f
    mvn     r8, r2                      @ a lane line crosses this block: per pixel
    mov     r5, r10, lsr #16
    and     r5, r5, #15                 @ fx
    ldr     r6, [r4, #16]
    mul     r6, r5, r6
    ldr     r10, [r4, #12]
    add     r10, r10, r6                @ la = a0 + fx * da
    ldr     r6, [r4, #24]
    mul     r6, r5, r6
    ldr     r5, [r4, #20]
    add     r6, r6, r5                  @ lb = b0 + fx * db
    sub     r6, r6, r10
    mov     r5, lr, lsr #16
    and     r5, r5, #15                 @ fy
    mul     r6, r5, r6
    add     r6, r6, r10, lsl #4
    mov     r6, r6, asr #5              @ t
    ldr     r5, =zone_of_t
    ldrb    r5, [r5, r6]
10: cmp     r5, #0
    cmpne   r5, #8
    beq     12f
    cmp     r5, #4
    bne     11f
    ldr     r6, =tring_r
    ldrb    r6, [r6, r11]
    tst     r6, #0x80
    movne   r10, #25                    @ dashed centre line: 8 + MAT_YELLOW * 8 + 1
    bne     13f
11: ldr     r6, =zone_base
    ldrb    r10, [r6, r5]
    b       13f
12: mov     r10, #56                    @ concrete: 8 + MAT_CONCRETE * 8 + lit
    add     r10, r10, r12, lsr #7
    b       13f
8:  ldr     r6, =tm_b8                  @ not all samples on a road: plain terrain
    and     r5, r12, #127
    ldrb    r10, [r6, r5]
    add     r10, r10, r12, lsr #7
13: mov     r10, r10, lsl #16           @ reuse over r7 (half-cell or 1/16 m texel) when r8 = u
    orr     r10, r10, r10, lsl #8
    orr     r10, r10, r7
    ldmfd   sp!, {r4-r7}
    ldmfd   sp!, {pc}
6:  stmfd   sp!, {r0-r3, r12, lr}       @ a new sample block (lr holds sv)
    mov     r0, r6
    mov     r1, r10, asr #20
    mov     r2, lr, asr #20
    bl      lane_block                  @ lane_block(rk, bx, by)
    ldmfd   sp!, {r0-r3, r12, lr}
    b       7b
2:  ldr     r10, =tm_b8                 @ plain terrain: tm_b8[material] + lit
    ldrb    r10, [r10, lr]
    add     r10, r10, r12, lsr #7
    PACK    16
    ldmfd   sp!, {pc}
3:  eor     r10, r2, r3                 @ open sea beyond the map: 2 m checker
    mov     r10, r10, lsr #21
    and     r10, r10, #1
    add     r10, r10, #80               @ 8 + MAT_WATER * 8
    PACK    16
    ldmfd   sp!, {pc}
    .pool

.endif
@ Photo-textured wall column: one texel per row, rows alternating between two fog variants.
@ u16 *texcol(u16 *dst, int rows, const u8 *ca, const u8 *cb, u32 t, u32 dt)   rows >= 1
@ row i reads (i even ? ca : cb)[t >> 16] then t += dt; each texel is written to both pixels.
    @ NEWMAP uses wallcol.s for the complete column. Keep these legacy
    @ helpers out of the limited fast RAM.
.ifdef NEWMAP
    .section .romcode, "ax", %progbits
.else
    .section .iwram, "ax", %progbits
.endif
    .arm
    .align 2
    .global texcol
texcol:
    push    {r4-r7, lr}
    ldr     r4, [sp, #20]               @ t
    ldr     r5, [sp, #24]               @ dt
    subs    r1, r1, #4
    blt     2f
1:  ldrb    r6, [r2, r4, lsr #16]
    add     r4, r4, r5
    ldrb    r7, [r3, r4, lsr #16]
    add     r4, r4, r5
    strb    r6, [r0], #240
    strb    r7, [r0], #240
    ldrb    r6, [r2, r4, lsr #16]
    add     r4, r4, r5
    ldrb    r7, [r3, r4, lsr #16]
    add     r4, r4, r5
    strb    r6, [r0], #240
    strb    r7, [r0], #240
    subs    r1, r1, #4
    bge     1b
2:  adds    r1, r1, #4
    beq     4f
3:  ldrb    r6, [r2, r4, lsr #16]
    add     r4, r4, r5
    strb    r6, [r0], #240
    mov     r7, r2                      @ swap variants for the next row
    mov     r2, r3
    mov     r3, r7
    subs    r1, r1, #1
    bne     3b
4:  pop     {r4-r7, lr}
    bx      lr

@ Wall texels are written with STRB: in bitmap modes a byte write to BG VRAM (up to 0x6013FFF, both
@ pages) stores the byte in BOTH halves of the halfword (GBATEK), which is exactly the doubled wall pixel.
@ texcol1(u16 *dst, int rows, const u8 *col, u32 t, u32 dt): one texture variant for every row
@ (both fog dithers equal), dt < 0x10000 (at most one new texel per row). The texel only changes when
@ the fraction carries, so most magnified rows skip the ROM read. Row i uses texel (t + i*dt) >> 16,
@ exactly like texcol.
    .arm
    .align 2
    .global texcol1
texcol1:
    push    {r4, r5, lr}
    ldr     r12, [sp, #12]              @ dt
    add     r2, r2, r3, lsr #16         @ texel pointer
    mov     r3, r3, lsl #16             @ fraction in the top half
    mov     r12, r12, lsl #16           @ step in the top half
    ldrb    r4, [r2]
    subs    r1, r1, #8
    blt     2f
1:
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    subs    r1, r1, #8
    bge     1b
2:  adds    r1, r1, #8              @ 1..7 rows left: jump into the block, skipping 8 - n rows
    beq     4f
    rsb     r1, r1, #8
    add     r1, r1, r1, lsl #1
    add     pc, pc, r1, lsl #2          @ 3 instructions (12 bytes) per row
    nop
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    strb    r4, [r0], #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
4:  pop     {r4, r5, lr}
    bx      lr

@ sky_columns(dst, col_ymax, col_ang, heading, last_sky_row, clear_sky)
@ Two horizontal samples per row, two rows per word. Stop at the roof.
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global sky_columns
sky_columns:
    push    {r4-r11, lr}
    ldr     r4, =sky_panorama
    ldr     r5, [sp, #36]
    ldr     r6, [sp, #40]
    add     r5, r5, #1
.Lskycol:
    ldrb    r12, [r1], #1
    cmp     r12, #0
    strbeq  r12, [r6], #1
    addeq   r2, r2, #2
    beq     .Lskynext
    cmp     r12, r5
    movgt   r12, r5
    sub     lr, r12, #1
    ldrb    r8, [r6]
    strb    r12, [r6], #1
    movs    r9, r3, lsr #16
    cmpne   r8, #0
    bne     .Lskyturn
    tst     r3, #1024
    movne   r8, #0
.Lskytest:
    cmp     r12, r8
    addls   r2, r2, #2
    bls     .Lskynext
    ldrh    r7, [r2], #2
    add     r7, r7, r3
    mov     r7, r7, lsl #22
    mov     r7, r7, lsr #22
.Lskybase:
    add     r9, r7, r7, lsl #2
    add     r7, r7, r9, lsl #3         @ 41 words per bearing
    add     r7, r4, r7, lsl #2
    @ Keep the undamaged prefix when a lower roof exposes extra sky.
    @ Round down to a whole source word (two rows).
    bic     r8, r8, #1
    add     r7, r7, r8, lsl #1
    sub     lr, lr, r8
    rsb     r8, r8, r8, lsl #4
    add     r12, r0, r8, lsl #4
    cmp     lr, #7
    blt     .Lskytail
.Lsky8:
    ldmia   r7!, {r8-r11}
    .irp reg,r8,r9,r10,r11
    strh    \reg, [r12], #240
    mov     \reg, \reg, lsr #16
    strh    \reg, [r12], #240
    .endr
    sub     lr, lr, #8
    cmp     lr, #7
    bge     .Lsky8
    cmp     lr, #0
    blt     .Lskynext
.Lskytail:
    ldr     r8, [r7], #4
    strh    r8, [r12], #240
    cmp     lr, #1
    movge   r8, r8, lsr #16
    strhge  r8, [r12], #240
    subs    lr, lr, #2
    bge     .Lskytail
.Lskynext:
    add     r0, r0, #2
    and     r12, r0, #255               @ Mode 4 pages are 256-byte aligned
    cmp     r12, #240
    blo     .Lskycol
    pop     {r4-r11, pc}

@ On short turns compare the two exact bearings. The lookup is
@ symmetric, so for negative turns index it by the old bearing.
.Lskyturn:
    ldrh    r7, [r2], #2
    add     r7, r7, r3
    mov     r7, r7, lsl #22
    mov     r7, r7, lsr #22
    cmp     r9, #32
    movls   r10, r7
    bls     .Lskyshort
    add     r10, r9, r7
    bic     r10, r10, #1024
    rsb     r9, r9, #1024
    cmp     r9, #32
    bls     .Lskyshort
    ldr     r11, =sky_common
    ldrb    r9, [r11,r7]
    ldrb    r10, [r11,r10]
    cmp     r9, r10
    movhi   r9, r10
    b       .Lskybound
.Lskyshort:
    ldr     r11, =sky_turn-1024
    add     r10, r10, r9, lsl #10
    ldrb    r9, [r11,r10]
.Lskybound:
    cmp     r8, r9
    movhi   r8, r9
    cmp     r12, r8
    bhi     .Lskybase
    b       .Lskynext

@ Copy a preprojected chase view. Zero count ends the opaque runs.
@ Masked pairs preserve the scene through windows, trim and shadow gaps.
    .global chase_copy
chase_copy:
    push    {r4-r7, lr}
1:  ldr     r2, [r1], #4
    movs    r3, r2, lsr #16
    beq     4f
    bic     r2, r2, r3, lsl #16
    add     r2, r0, r2
2:  cmp     r3, #4
    ldmiage r1!, {r4-r7}
    stmiage r2!, {r4-r7}
    subge   r3, r3, #4
    bge     2b
    cmp     r3, #0
    beq     1b
3:  ldr     r4, [r1], #4
    str     r4, [r2], #4
    subs    r3, r3, #1
    bne     3b
    b       1b
4:  ldr     r2, [r1], #4
    movs    r3, r2, lsr #16
    beq     5f
    bic     r2, r2, r3, lsl #16
    ldrh    r4, [r0, r2]
    tst     r3, #255
    andeq   r5, r4, #255
    orreq   r3, r3, r5
    tst     r3, #0xff00
    andeq   r5, r4, #0xff00
    orreq   r3, r3, r5
    strh    r3, [r0, r2]
    b       4b
5:  pop     {r4-r7, lr}
    bx      lr                          @ (called from Thumb: spr_focus)

.ifdef NEWMAP
    @ Clear the 120-word packed depth array, then the 60-word packed
    @ column limits. Only rows from ytop onward consume ground masks.
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global reset_columns
reset_columns:
    push    {r4-r11, lr}
    mov     r4, #0
    mov     r5, #0
    mov     r6, #0
    mov     r7, #0
    mov     r8, #0
    mov     r9, #0
    mov     r10, #0
    mov     r11, #0
    mov     r12, #15
1:  stmia   r1!, {r4-r11}
    subs    r12, r12, #1
    bne     1b
    ldr     r4, =0xa0a0a0a0
    mov     r5, r4
    mvn     r8, #0
    mov     r9, r8
    mov     r12, #15
4:  stmia   r0!, {r4-r5}
    stmia   r2!, {r8-r9}              @ 8 byte-sized ground limits
    subs    r12, r12, #1
    bne     4b
    pop     {r4-r11, pc}
    .ltorg
.endif

.ifdef NEWMAP
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global project_quad
@ Load all four pairs of coordinates in a single sequential cartridge read.
project_quad:
    push    {r4-r11, lr}
    ldmia   r0, {r4-r7}
    ldmia   r1, {r8-r12}              @ cx, cy, unused height, cos, sin
    rsb     r10, r11, #0
    mov     lr, #2
1:
    mov     r0, r4, lsl #16
    mov     r1, r6, lsl #16
    rsb     r0, r8, r0, lsr #16
    rsb     r1, r9, r1, lsr #16
    mul     r1, r10, r1
    @ recover dy for the other projection
    mla     r1, r12, r0, r1
    mov     r1, r1, asr #14
    str     r1, [r2], #4
    mov     r1, r6, lsl #16
    rsb     r1, r9, r1, lsr #16
    mul     r1, r12, r1
    mla     r1, r11, r0, r1
    mov     r1, r1, asr #14
    str     r1, [r3], #4
    rsb     r0, r8, r4, lsr #16
    rsb     r1, r9, r6, lsr #16
    mul     r1, r10, r1
    mla     r1, r12, r0, r1
    mov     r1, r1, asr #14
    str     r1, [r2], #4
    rsb     r1, r9, r6, lsr #16
    mul     r1, r12, r1
    mla     r1, r11, r0, r1
    mov     r1, r1, asr #14
    str     r1, [r3], #4
    mov     r4, r5
    mov     r6, r7
    subs    lr, lr, #1
    bne     1b
    pop     {r4-r11, pc}
.endif

.ifdef NEWMAP
    .arm
    .align 2
    .global next_open
@ const u32 *next_open(const u32 *key, const struct OpenArgs *a)
@ The next building in the near-to-far list that is not behind nearer walls in every column it could touch.
@ Works on the bounding box turned into the view, a little larger than the building: passing one over is
@ certain, stopping at one means "look properly" (project_quad, quad_base). Flat views only: a building's top is
@ worked out from the ground at the eye. Four of five buildings of a street view are passed over here (v3.5).
@ The list ends with ~0. a: 2 cx, 2 cy, cos, sin, |cos|, |sin|, nm_blds + 16, ground - eye height, col_ymax
next_open:
    push    {r4-r11,lr}
.Lonext:
    ldr     r2, [r0], #4
    ldmia   r1, {r6-r12}
    cmn     r2, #1
    beq     .Lopen
    mov     r2, r2, lsl #12             @ the building's number * 56
    rsb     r2, r2, r2, lsl #3
    add     r12, r12, r2, lsr #9
    ldmia   r12, {r4,r5}                @ x0 | y0 << 16, x1 | y1 << 16
    sub     r2, r5, r4
    mov     r3, r2, lsr #16             @ depth
    sub     r2, r2, r3, lsl #16         @ width
    mov     r5, r4, lsl #16
    add     r5, r2, r5, lsr #15
    sub     r6, r5, r6                  @ 2 * (middle - camera), x
    mov     r4, r4, lsr #16
    add     r4, r3, r4, lsl #1
    sub     r7, r4, r7                  @ and y
    mul     r4, r6, r8
    mla     r4, r7, r9, r4              @ 2 * distance ahead of the middle, Q14
    mul     r5, r6, r9
    mul     lr, r7, r8
    sub     r5, r5, lr                  @ 2 * offset to the side
    mul     r6, r10, r2
    mla     r6, r11, r3, r6             @ the box's extent ahead and
    mul     r7, r11, r2
    mla     r7, r10, r3, r7             @ to the side
    sub     r8, r4, r6
    sub     r8, r8, #32768              @ nearest depth, a unit to spare
    cmp     r8, #64*32768               @ (so the products below fit)
    blt     .Lopen
    mov     r8, r8, asr #15
    cmp     r8, #4080
    movgt   r8, #4080
    add     r9, r4, r6
    mov     r9, r9, asr #15
    add     r9, r9, #2
    ldr     lr, =recip_z
    ldr     r8, [lr,r8,lsl #2]          @ large
    cmp     r9, #4096
    ldrlt   r9, [lr,r9,lsl #2]          @ small
    movge   r9, #2736                   @ (under recip_z[4095], as far as anything is drawn)
    sub     r4, r5, r7
    sub     r4, r4, #32768
    movs    r4, r4, asr #15             @ left edge
    mulmi   r2, r8, r4
    mulpl   r2, r9, r4
    add     r5, r5, r7
    add     r5, r5, #65536
    movs    r5, r5, asr #15             @ right edge
    mulmi   r3, r9, r5
    mulpl   r3, r8, r5
    mov     lr, #0x3c00
    add     lr, lr, #127
    add     r2, lr, r2, asr #9
    add     r3, lr, r3, asr #9
    mov     r2, r2, asr #8
    mov     r3, r3, asr #8
    bic     r2, r2, r2, asr #31
    cmp     r3, #120
    movgt   r3, #120
    cmp     r2, r3
    bge     .Lonext
    ldrh    r4, [r12,#32]               @ its height
    add     r12, r1, #28
    ldmia   r12, {r5,r6}
    adds    r4, r4, r5
    mulmi   r7, r9, r4
    mulpl   r7, r8, r4
    mov     r7, r7, asr #16
    rsbs    r7, r7, #80                 @ highest row its top can reach
    add     r3, r3, #3
    mov     r3, r3, lsr #2
    sub     r3, r3, r2, lsr #2          @ words of four columns
    bic     r2, r2, #3
    add     r6, r6, r2
    ble     2f
    @ Is each of four rows <= r7? Compared as halves: y / 2 < (r7 + 1) / 2, all four in one subtraction.
    add     r7, r7, #1
    mov     r7, r7, lsr #1
    orr     r7, r7, r7, lsl #8
    orr     r7, r7, r7, lsl #16
    ldr     r5, =0x80808080
1:  ldr     r4, [r6], #4
    orr     r4, r5, r4, lsr #1
    sub     r4, r4, r7
    tst     r4, r5
    bne     .Lopen
    subs    r3, r3, #1
    bne     1b
    b       .Lonext
2:  ldr     r4, [r6], #4                @ it reaches the top row: only full columns hide it
    cmp     r4, #0
    bne     .Lopen
    subs    r3, r3, #1
    bne     2b
    b       .Lonext
.Lopen:
    sub     r0, r0, #4
    pop     {r4-r11,pc}
    .ltorg

    .global quad_base
@ Four heights and the exact projected limits of a convex building.
@ Return 32768 (outside the signed height range) when fully hidden.
quad_base:
    push    {r4-r11,lr}
    ldmia   r1, {r4-r7}
    cmp     r4, #8
    cmpge   r5, #8
    cmpge   r6, #8
    cmpge   r7, #8
    blt     .Lcross
    bl      .Lheights
    push    {r4-r7}
    ldr     r1, =recip_z
    ldr     r11, [sp,#52]
    add     r11, r11, r3
    mov     r5, #0x7fffffff             @ leftmost, rightmost, highest
    mov     r6, #0x80000000
    mov     r7, #0x80000000
    mov     r9, #4
1:  ldr     r4, [sp], #4
    ldr     r8, [r0], #4
    ldr     r4, [r1,r4,lsl #2]
    smull   r12, lr, r4, r8
    mov     r12, r12, lsr #9
    orr     r12, r12, lr, lsl #23
    mul     lr, r4, r11
    mov     lr, lr, asr #16
    cmp     r12, r5
    movlt   r5, r12
    cmp     r12, r6
    movgt   r6, r12
    cmp     lr, r7
    movgt   r7, lr
    subs    r9, r9, #1
    bne     1b
    mov     lr, #0x3c00
    add     lr, lr, #127
    add     r0, r5, lr
    add     r2, r6, lr
    mov     r0, r0, asr #8
    mov     r2, r2, asr #8
    bic     r0, r0, r0, asr #31
    cmp     r2, #120
    movgt   r2, #120
    subs    r2, r2, r0
    ble     .Lhidden
    ldr     r1, [sp,#40]
    add     r1, r1, r0
    rsb     r8, r7, #80
    bic     r8, r8, r8, asr #31
.Lscan:
    ldrb    lr, [r1], #1
    cmp     lr, r8
    bhi     .Lvisible
    subs    r2, r2, #1
    bne     .Lscan
.Lhidden:
    mov     r3, #32768
.Lvisible:
    mov     r0, r3
    pop     {r4-r11,pc}
.Lcross:
    mov     r12, #7
    push    {r4-r7}
    mov     r1, #4
1:  ldr     r11, [r0], #4
    ldr     r8, [sp], #4
    mov     r10, #86
    mul     r10, r11, r10
    cmp     r8, #8
    bicge   r12, r12, #1
    rsb     lr, r8, r8, lsl #5
    cmp     r10, lr, lsl #1             @ x * 86 against z * 62
    bicle   r12, r12, #2
    cmn     r10, lr, lsl #1
    bicge   r12, r12, #4
    subs    r1, r1, #1
    bne     1b
    cmp     r12, #0
    bne     .Lhidden
    bl      .Lheights
    b       .Lvisible
@ r4-r7 held within 0..4095, r3 = the lowest profile height there (r2 = 0: flat, r3 stays)
.Lheights:
    mov     r12, #4096
    sub     r12, r12, #1
    .irp z,r4,r5,r6,r7
    bic     \z, \z, \z, asr #31
    cmp     \z, r12
    movgt   \z, r12
    .endr
    cmp     r2, #0
    bxeq    lr
    push    {r4-r7}
    mov     r3, #32768
    mov     r11, #4
1:  ldr     r12, [sp], #4
    mov     r8, r12, lsr #8
    add     r8, r2, r8, lsl #1
    ldrsh   r9, [r8]
    ldrsh   r10, [r8,#2]
    sub     r10, r10, r9
    and     r8, r12, #255
    mul     r8, r10, r8
    add     r9, r9, r8, asr #8
    cmp     r9, r3
    movlt   r3, r9
    subs    r11, r11, #1
    bne     1b
    bx      lr
    .ltorg
.endif

