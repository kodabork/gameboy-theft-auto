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

    .section .iwram, "ax", %progbits
@ Sprite columns (blit in render.c). Packed pixel values are palette indices (make_pack.py adds
@ SPR_PAL_BASE), 0 = transparent; a single pixel of a framebuffer halfword is written by halfword
@ read-modify-write.
@ Row i reads source row (v + i*inv) >> 16, exactly like the C loops.
@
@ sprcol1(u16 *dst, int rows, const u8 *src, u32 v, u32 inv): both pixels of the pair from one column,
@ so a byte store (duplicated into both pixels by bitmap-mode VRAM) writes the pair.
    .arm
    .align 2
    .global sprcol1
sprcol1:
    push    {r4, lr}
    mov     r3, r12
    mov     r12, r9
    cmp     r12, #0x10000
    bhs     5f
    @ magnified (inv < 1): the source pixel only changes when the fraction carries
    add     r2, r2, r3, lsr #16
    mov     r3, r3, lsl #16
    mov     r12, r12, lsl #16
    ldrb    r4, [r2]
    tst     r1, #1
    beq     2f
1:  cmp     r4, #0                      @ odd row count: one row first
    strbne  r4, [r0]
    add     r0, r0, #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    subs    r1, r1, #1
    beq     9f
2:  cmp     r4, #0
    strbne  r4, [r0]
    add     r0, r0, #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    cmp     r4, #0
    strbne  r4, [r0]
    add     r0, r0, #240
    adds    r3, r3, r12
    ldrbcs  r4, [r2, #1]!
    subs    r1, r1, #2
    bgt     2b
    b       9f
    @ minified: a read every row
5:  ldrb    r4, [r2, r3, lsr #16]
    add     r3, r3, r12
    cmp     r4, #0
    strbne  r4, [r0]
    add     r0, r0, #240
    subs    r1, r1, #1
    bgt     5b
9:  pop     {r4, pc}

@ v3.4: the three column loops are called from sprite_pairs alone, with v in r12 and inv in r9 (kept).
@ sprcol2(u16 *dst, int rows, const u8 *sa, const u8 *sb, u32 v, u32 inv): left pixel from column sa,
@ right pixel from column sb (both inside the image). A row with one transparent pixel keeps the other
@ framebuffer byte (halfword read-modify-write).
    .arm
    .align 2
    .global sprcol2
    .ifndef SPR_MAG
    .equ SPR_MAG, 0xB800
    .endif
sprcol2:
    push    {r4-r6, lr}
    cmp     r9, #SPR_MAG
    blo     .Lmag
    @ Enter the four-row loop with a partial group. The transparent
    @ helper preserves the saved source positions and advances dst.
    rsb     r6, r1, #0
    and     r6, r6, #3
    add     pc, pc, r6, lsl #5
    nop
1:
    .rept 4
    ldrb    r4, [r2, r12, lsr #16]
    ldrb    r5, [r3, r12, lsr #16]
    add     r12, r12, r9
    cmp     r4, #0
    cmpne   r5, #0
    orrne   r4, r4, r5, lsl #8
    strhne  r4, [r0], #240
    bleq    2f
    .endr
    subs    r1, r1, #4
    bgt     1b
    pop     {r4-r6, pc}
2:  orrs    r6, r4, r5, lsl #8
    addeq   r0, r0, #240
    bxeq    lr
    ldrh    r5, [r0]
    cmp     r4, #0
    andeq   r5, r5, #255
    andne   r5, r5, #0xff00
    orr     r6, r6, r5
    strh    r6, [r0], #240
    bx      lr
    @ v3.3: magnified by more than 1.4 (a tree or lamp right at the camera): two reads a source row, then the rows that
    @ show it. r6 = both pixels; after the last row addsne leaves the carry of subs set, so the loops end in .Lmload.
.Lmag:
    add     r2, r2, r12, lsr #16
    add     r3, r3, r12, lsr #16
    mov     r12, r12, lsl #16
.Lmload:
    cmp     r1, #0
    popeq   {r4-r6, pc}
    ldrb    r4, [r2], #1
    ldrb    r5, [r3], #1
    orrs    r6, r4, r5, lsl #8
    beq     .Lmnone
    cmp     r4, #0
    cmpne   r5, #0
    beq     .Lmhalf
.Lmboth:
    .rept 3
    strh    r6, [r0], #240
    subs    r1, r1, #1
    addsne  r12, r12, r9, lsl #16
    bcs     .Lmload
    .endr
    b       .Lmboth
.Lmnone:
    add     r0, r0, #240
    subs    r1, r1, #1
    addsne  r12, r12, r9, lsl #16
    bcc     .Lmnone
    b       .Lmload
.Lmhalf:
    cmp     r4, #0
    moveq   r5, #0xff
    movne   r5, #0xff00
1:  ldrh    r4, [r0]
    and     r4, r4, r5
    orr     r4, r4, r6
    strh    r4, [r0], #240
    subs    r1, r1, #1
    addsne  r12, r12, r9, lsl #16
    bcc     1b
    b       .Lmload

@ sprcol2c(u16 *dst, int rows, const u8 *sa, const u8 *sb, u32 v, u32 inv, u32 rng): like sprcol2 for two
@ source columns that are not neighbours (far, shrunken sprites): sa / sb point at row 0 of each column,
@ which stores only rows ta..ea-1 / tb..eb-1 (rng = ta | ea << 8 | tb << 16 | eb << 24); a row outside a
@ column's stored rows reads as transparent.
    .arm
    .align 2
    .global sprcol2c
sprcol2c:
    push    {r4-r11, lr}
    mov     r6, r12
    mov     r7, r9
    ldr     lr, [sp, #36]               @ rng: sprite_pairs' one local
    and     r9, lr, #255                @ ta
    mov     r10, lr, lsr #8
    and     r10, r10, #255
    sub     r10, r10, r9                @ la = ea - ta
    mov     r11, lr, lsr #16
    and     r11, r11, #255              @ tb
    mov     r12, lr, lsr #24
    @ v2.30: up to three stretches (one column, both, one column) instead of two range tests a row
    sub     sp, sp, #12
    cmp     r10, #0
    beq     .Lconlyb                    @ (the caller passes 0..0 for an empty column)
    cmp     r12, r11
    beq     .Lconlya
    add     r8, r9, r10                 @ ea
    cmp     r9, r11
    movhi   r4, r9
    movls   r4, r11                     @ first row both store
    cmp     r8, r12
    movlo   r5, r8
    movhs   r5, r12                     @ ... and the end of those
    cmp     r4, r5
    bhs     .Lcapart
    stmia   sp, {r8, r12}               @ ea, eb
    mov     r5, r5, lsl #16
    str     r5, [sp, #8]
    cmp     r9, r11
    beq     .Lcboth
    mov     r9, r4, lsl #16
    movlo   r8, r2
    movlo   r10, #0xff00
    movlo   r11, #0
    movhi   r8, r3
    movhi   r10, #0xff
    movhi   r11, #8
    cmp     r6, r9
    bllo    .Lcone
.Lcboth:
    ldr     r9, [sp, #8]
    cmp     r6, r9
    bhs     .Lctail
1:  ldrb    r4, [r2, r6, lsr #16]
    ldrb    r5, [r3, r6, lsr #16]
    add     r6, r6, r7
    cmp     r4, #0
    cmpne   r5, #0
    orrne   r4, r4, r5, lsl #8
    strhne  r4, [r0]
    beq     3f
2:  add     r0, r0, #240
    subs    r1, r1, #1
    beq     4f
    cmp     r6, r9
    blo     1b
.Lctail:
    ldmia   sp, {r8, r12}
    cmp     r8, r12
    mvn     r9, #0
    movhi   r8, r2
    movhi   r10, #0xff00
    movhi   r11, #0
    movls   r8, r3
    movls   r10, #0xff
    movls   r11, #8
    bl      .Lcone
3:  orrs    r5, r4, r5, lsl #8
    beq     2b
    ldrh    lr, [r0]
    cmp     r4, #0
    andeq   lr, lr, #255
    andne   lr, lr, #0xff00
    orr     lr, lr, r5
    strh    lr, [r0]
    b       2b
.Lcend:
4:  add     sp, sp, #12
    pop     {r4-r11, pc}
.Lconlyb:
    mov     r8, r3
    mov     r10, #0xff
    mov     r11, #8
    mvn     r9, #0
    b       .Lcone
.Lconlya:
    mov     r8, r2
    mov     r10, #0xff00
    mov     r11, #0
    mvn     r9, #0
@ one column (r8) down to source row r9 >> 16: returns at that row, leaves sprcol2c after the last row
.Lcone:
    ldrb    r4, [r8, r6, lsr #16]
    add     r6, r6, r7
    cmp     r4, #0
    ldrhne  r5, [r0]
    andne   r5, r5, r10
    orrne   r5, r5, r4, lsl r11
    strhne  r5, [r0]
    add     r0, r0, #240
    subs    r1, r1, #1
    beq     .Lcend
    cmp     r6, r9
    blo     .Lcone
    bx      lr
.Lcapart:
    add     sp, sp, #12
    sub     r12, r12, r11               @ lb = eb - tb
1:  mov     r8, r6, lsr #16             @ source row
    add     r6, r6, r7
    sub     lr, r8, r9
    cmp     lr, r10
    ldrblo  r4, [r2, r8]
    movhs   r4, #0
    sub     lr, r8, r11
    cmp     lr, r12
    ldrblo  r5, [r3, r8]
    movhs   r5, #0
    cmp     r4, #0
    cmpne   r5, #0
    beq     3f
    orr     r4, r4, r5, lsl #8          @ both opaque
    strh    r4, [r0], #240
    subs    r1, r1, #1
    bgt     1b
    pop     {r4-r11, pc}
3:  orrs    r5, r4, r5, lsl #8
    beq     4f
    ldrh    lr, [r0]
    cmp     r4, #0
    andeq   lr, lr, #255
    andne   lr, lr, #0xff00
    orr     lr, lr, r5
    strh    lr, [r0]
4:  add     r0, r0, #240
    subs    r1, r1, #1
    bgt     1b
    pop     {r4-r11, pc}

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
5:  pop     {r4-r7, pc}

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
    mov     r1, r3
    ldr     r3, [sp, #36]
    movs    r3, r3, lsr #1
    stmiacs r1!, {r4-r7}
    beq     3f
2:  stmia   r1!, {r4-r11}
    subs    r3, r3, #1
    bne     2b
3:  ldr     r4, =0xa0a0a0a0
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
    .global sprite_pairs
@ r4 physical x, r5 source x, r6 signed step, r7 column directory (bit 0: this pair needs sprcol2c),
@ r8 rows to the clip, r9 vertical step, r10 source y, r11 reciprocal.
@ One local word (rng for sprcol2c) + 36 saved, then the arguments: inv, v0, rinv, end, col_wiz, izs, rs, re,
@ p0, p1, pix, FB, col_liz, col_ltop, pad.
    .equ PA, 40
    .equ P_END, PA+12
    .equ P_RS, PA+24
    .equ P_P0, PA+32
    .equ P_P1, PA+36
    .equ P_PIX, PA+40
    .equ P_FB, PA+44
    .equ P_LIZ, PA+48
    .equ P_LTOP, PA+52
    .equ P_PAD, PA+56
    .macro sp_head                      @ clip at the column's wall and rail, then the pair's two directory words
    ldr     r0, [r1,r4,lsl #1]
    cmp     r2, r0, lsr #9
    andlo   r1, r0, #255
    cmplo   r1, r8
    movlo   r8, r1
    tst     r0, #256
    blne    .Lsrail
    subs    r8, r8, r3
    ble     .Lsadvance
    mov     r12, r5, lsr #20
    add     lr, r5, r6
    mov     lr, lr, lsr #20
    ldr     r2, [r7,r12,lsl #2]
    ldr     r3, [r7,lr,lsl #2]
    sub     lr, lr, r12
    .endm
    @ ceil(d / inv) = floor((d-1)/inv)+1. The reciprocal
    @ underestimates by less than one row, so correct once.
    .macro sp_row reg
    rsbs    lr, r10, \reg, lsl #16
    movle   \reg, #0
    ble     8f
    sub     lr, lr, #1
    umull   r12, \reg, r11, lr
    add     \reg, \reg, #1
    mul     r12, r9, \reg
    cmp     lr, r12
    addhs   \reg, \reg, #1
8:
    .endm
sprite_pairs:
    push    {r4-r11,lr}
    sub     sp, sp, #4
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
    add     r0, sp, #PA
    ldmia   r0, {r9-r11}
    ldr     r0, [sp,#P_FB]              @ FB: row rs
    ldr     r1, [sp,#P_RS]
    rsb     r1, r1, r1, lsl #4
    add     r0, r0, r1, lsl #4
    str     r0, [sp,#P_FB]
    ldr     r1, [sp,#P_END]             @ end: pairs from here on may have only one pixel inside
    ldr     r2, [sp,#P_P1]
    sub     r2, r2, #1
    cmp     r1, r2
    strgt   r2, [sp,#P_END]
    add     r12, sp, #P_END
    ldmia   r12, {r0-r3,r8}
.Lsfirst:                               @ the first pair and the last one: a pixel outside reads as an empty column
    sp_head
    ldr     r0, [sp,#P_P0]
    cmp     r4, r0
    movlt   r2, #0
    ldr     r0, [sp,#P_P1]
    sub     r0, r0, #1
    cmp     r4, r0
    movge   r3, #0
    b       .Lscols
.Lsedge:
    ldr     r0, [sp,#P_P1]
    cmp     r4, r0
    cmplt   r4, #240
    blt     .Lsfirst
    add     sp, sp, #4
    pop     {r4-r11,pc}
.Lsadvance:
    add     r4, r4, #2
    add     r5, r5, r6, lsl #1
    bic     r7, r7, #1
    add     r12, sp, #P_END
    ldmia   r12, {r0-r3,r8}
    cmp     r4, r0
    bge     .Lsedge
    sp_head
.Lscols:
    @ r2, r3: row 0 of each column; r0, r1: its stored rows, first | end << 8
    mov     r0, r2, lsr #16
    mov     r1, r3, lsr #16
    ldr     r12, [sp,#P_PIX]
    mov     r2, r2, lsl #16
    add     r2, r12, r2, lsr #16
    mov     r3, r3, lsl #16
    add     r3, r12, r3, lsr #16
    and     r12, r0, #255
    sub     r2, r2, r12
    cmp     r12, r0, lsr #8
    and     r12, r1, #255
    sub     r3, r3, r12
    bhs     .Lsaempty
    cmp     r12, r1, lsr #8
    bhs     .Lsbempty
    @ Equal stored ranges never require checked reads, even at distance.
    cmp     r0, r1
    beq     .Lsequal
    ldr     r12, [sp,#P_PAD]
    add     lr, lr, r12
    cmp     lr, r12, lsl #1
    and     r12, r0, #255
    and     lr, r1, #255
    bhi     .Lsfar
    @ Intersection for neighbours, union for the checked sampler.
    cmp     r12, lr
    movlt   r12, lr
    mov     lr, r0, lsr #8
    cmp     lr, r1, lsr #8
    movgt   lr, r1, lsr #8
    cmp     r12, lr
    bge     .Lsadvance
    mov     r0, r12
    mov     r1, lr
.Lsrows:
    sp_row  r0
    sp_row  r1
    cmp     r1, r8
    movgt   r1, r8
    subs    r1, r1, r0
    ble     .Lsadvance
    mla     r12, r9, r0, r10
    ldr     lr, [sp,#P_FB]
    rsb     r0, r0, r0, lsl #4
    add     lr, lr, r4
    add     r0, lr, r0, lsl #4
    tst     r7, #1
    adr     lr, .Lsadvance
    bne     sprcol2c
    cmp     r2, r3
    bne     sprcol2
    b       sprcol1
.Lsequal:
    mov     r1, r0, lsr #8
    and     r0, r0, #255
    b       .Lsrows
.Lsaempty:
    cmp     r12, r1, lsr #8
    bhs     .Lsadvance
    mov     lr, r1, lsl #16
    mov     r0, r12
    mov     r1, r1, lsr #8
    b       .Lschecked
.Lsbempty:
    mov     lr, r0
    mov     r1, r0, lsr #8
    and     r0, r0, #255
    b       .Lschecked
.Lsfar:
    cmp     r12, lr
    movgt   r12, lr
    orr     lr, r0, r1, lsl #16
    mov     r0, r0, lsr #8
    cmp     r0, r1, lsr #8
    movlt   r0, r1, lsr #8
    mov     r1, r0
    mov     r0, r12
.Lschecked:
    str     lr, [sp]
    orr     r7, r7, #1
    b       .Lsrows
.Lsrail:
    ldr     r0, [sp,#P_LIZ]
    ldr     r0, [r0,r4,lsl #1]
    cmp     r2, r0
    ldrlt   r0, [sp,#P_LTOP]
    ldrshlt r0, [r0,r4]
    cmplt   r0, r8
    movlt   r8, r0
    bx      lr
.endif

.ifdef NEWMAP
    .arm
    .align 2
    .global wall_span
@ draw_wall inner loop. Keep all three interpolants and their increments
@ in registers across the texture calls. Bottom edges are exclusive.
    .equ WA, 96
wall_span:
    push    {r4-r11,lr}
    sub     sp, sp, #60
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    mov     r7, r3
    add     r0, sp, #WA
    ldmia   r0, {r8-r11}
    @ r4 = the column's address in col_ymax (4-aligned, col_gfl 120 bytes on); the other tables are biased to match
    ldr     lr, [sp,#WA+36]
    add     r4, r4, lr
    add     r12, sp, #WA+44
    ldmia   r12, {r0-r3}               @ col_wiz, fog, FB, hc
    sub     r0, r0, lr, lsl #2
    sub     r2, r2, lr, lsl #1
    stmia   r12, {r0-r3}
    ldr     r0, [sp,#WA+16]
    add     r0, r0, lr
    str     r0, [sp,#WA+16]
    mvn     r0, #7
    str     r0, [sp,#32]              @ previous block start
    str     r0, [sp,#36]              @ previous end depth
    b       .Lwcol
.Lwstep:
    ldr     lr, [sp,#WA+16]
    add     r4, r4, #1
    add     r5, r5, r8
    add     r6, r6, r9
    add     r7, r7, r10
    cmp     r4, lr
    bge     .Lwend
.Lwcol:
    ldrb    r3, [r4]
    cmp     r3, #0
    beq     .Lwstep
    ldr     r1, [sp,#WA+56]
    cmp     r5, #64
    movge   r12, r5
    movlt   r12, #64
    mul     r1, r12, r1
    mov     lr, #80
    sub     r2, lr, r1, asr #16
    cmp     r2, r3
    bge     .Lwstep
    bic     r2, r2, r2, asr #31
    strb    r2, [r4]
    str     r12, [sp]
    ldr     r0, [r11,#8]
    mul     r1, r12, r0
    add     r1, lr, r1, asr #16
    cmp     r1, r7, asr #16
    movgt   r1, r7, asr #16
    ldrb    lr, [r4,#120]
    cmp     lr, #160
    bls     .Lwold
    bic     lr, r1, r1, asr #31
    cmp     lr, #160
    movhi   lr, #160
    strb    lr, [r4,#120]
.Lwdepth:
    cmp     r3, r1
    movgt   r3, r1
    ldr     r0, [sp,#WA+44]
    ldr     lr, [r0,r4,lsl #2]
    cmp     lr, #512
    bhs     .Lwdraw
    ldr     r1, [sp,#WA+32]
    cmp     r1, #0
    bne     .Lwrail
    orr     lr, lr, r12, lsl #9
    orr     lr, lr, r2
    str     lr, [r0,r4,lsl #2]
.Lwdraw:
    cmp     r2, r3
    bge     .Lwstep
    ldr     r0, [sp,#WA+52]
    rsb     r1, r2, r2, lsl #4
    add     r1, r0, r1, lsl #4
    add     r1, r1, r4, lsl #1
    mov     r0, #0
    cmp     r12, #0x4400
    blo     .Lwfog
.Lwtex:
    ldr     lr, [sp,#WA+24]
    orr     r0, r0, lr
    str     r0, [sp,#8]
    ldr     r0, [sp,#32]
    eor     lr, r0, r4
    cmp     lr, #4
    bhs     .Lwblock
.Lwlerp:
    sub     r0, r4, r0
    bl      tex_interpolate
    b       .Lwstep
.Lwblock:
    add     lr, sp, #40
    stmia   lr, {r1-r3}
    add     r0, r0, #4
    cmp     r0, r4
    ldreq   r0, [sp,#20]
    beq     .Lwub
    mov     r0, r6
    mov     r1, r12, lsr #4
    bl      __aeabi_idiv
.Lwub:
    str     r0, [sp,#16]
    add     r1, r5, r8, lsl #2
    cmp     r1, #64
    movlt   r1, #64
    str     r1, [sp,#52]
    add     r0, r6, r9, lsl #2
    mov     r1, r1, lsr #4
    bl      __aeabi_idiv
    str     r0, [sp,#20]
    ldr     r1, [sp]
    ldr     r2, [sp,#36]
    cmp     r1, r2
    ldreq   r0, [sp,#28]
    movne   r0, #0xa0000000
    blne    __aeabi_uidiv
    str     r0, [sp,#24]
    ldr     r1, [sp,#52]
    ldr     r2, [sp]
    cmp     r1, r2, lsr #1
    movlt   r1, r2, lsr #1
    str     r1, [sp,#36]
    cmp     r1, r2
    movne   r0, #0xa0000000
    blne    __aeabi_uidiv
    str     r0, [sp,#28]
    str     r4, [sp,#32]
    add     lr, sp, #40
    ldmia   lr, {r1-r3}
    mov     r0, r4
    b       .Lwlerp
.Lwold:
    cmp     r1, r3
    bge     .Lwdepth
    str     r1, [sp,#40]
    str     r2, [sp,#44]
    str     r3, [sp,#48]
    cmp     r1, r2
    movlt   r1, r2
    mov     r2, r3
    ldr     r0, [sp,#WA+36]
    sub     r0, r4, r0
    bl      wall_gap
    ldr     r12, [sp]
    add     r0, sp, #40
    ldmia   r0, {r1-r3}
    b       .Lwdepth
.Lwrail:
    tst     lr, #256
    bne     .Lwdraw
    mov     lr, #256
    str     lr, [r0,r4,lsl #2]
    ldr     r0, [sp,#WA+36]
    sub     lr, r4, r0
    ldr     r0, [sp,#WA+60]
    str     r12, [r0,lr,lsl #2]
    ldr     r0, [sp,#WA+64]
    add     r0, r0, lr, lsl #1
    strh    r2, [r0]
    b       .Lwdraw
.Lwfog:
    ldr     r0, [sp,#WA+48]
    and     lr, r4, #1
    add     r0, r0, lr, lsl #1
    mov     lr, r12, lsr #8
    add     r0, r0, lr, lsl #2
    ldrh    r0, [r0]
    tst     r0, #1
    beq     .Lwtex
    sub     r3, r3, r2
    tst     r2, #1
    movne   r0, r0, ror #8
    mov     r12, r1
    mov     r1, r3
    ldr     lr, [sp,#WA+28]
    and     r2, r0, #0xc0
    add     r2, lr, r2, lsr #5
    orr     r2, r2, r2, lsl #8
    moveq   r0, r0, lsr #8
    movne   r0, r0, lsr #24
    and     r3, r0, #0xc0
    add     r3, lr, r3, lsr #5
    orr     r3, r3, r3, lsl #8
    mov     r0, r12
    bl      vfill
    b       .Lwstep
.Lwend:
    add     sp, sp, #60
    pop     {r4-r11,pc}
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

.ifdef NEWMAP
    .arm
    .align 2
    .global ground_limits
@ Convert column limits to toggles, using exclusive rows throughout.
@ In each mask word the two bits of a pair are eight bytes apart.
ground_limits:
    push    {r4-r10,lr}
    ldr     r4, [sp,#32]
    mov     r5, #1
    add     r6, r0, #120
1:  ldrb    r7, [r0], #1
    ldrb    r8, [r1], #1
    cmp     r8, #160
    movhi   r8, #160
    cmp     r8, r3
    movlt   r8, r3
    cmp     r7, r3
    bhi     2f
    cmp     r8, r4
    movgt   r4, r8
    cmp     r8, #160
    beq     3f
4:  ldr     r9, [r2,r8,lsl #4]
    eor     r9, r9, r5
    str     r9, [r2,r8,lsl #4]
3:  tst     r0, #1
    addne   r2, r2, #8
    subeq   r2, r2, #8
    moveq   r5, r5, ror #31
    cmpeq   r5, #1
    addeq   r2, r2, #4
    cmp     r0, r6
    bne     1b
    mov     r0, r4
    pop     {r4-r10,pc}
2:  ldr     r9, [r2,r3,lsl #4]
    eor     r9, r9, r5
    str     r9, [r2,r3,lsl #4]
    cmp     r7, r8
    bhs     3b
    ldr     r9, [r2,r7,lsl #4]
    eor     r9, r9, r5
    str     r9, [r2,r7,lsl #4]
    cmp     r8, r4
    movgt   r4, r8
    cmp     r8, #160
    bne     4b
    b       3b
.endif
