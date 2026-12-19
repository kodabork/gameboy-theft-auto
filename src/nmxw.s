#if NM_XWALK   /* crosswalks are off since v2.3 (owner's choice); CROSSWALKS=1 in gen_map.py brings them back */
@ New map ground, crosswalk pieces (the 16 m at a road's end at a junction, gen_map.py segments): zebra
@ stripes and the stop line over the zone colour. nm_run_a (nmrun.s) jumps to nm_xwgo at each cell run
@ of such a piece, with all of its pixel-loop registers live. Along a row, the distance into each end's
@ band changes linearly, so nm_xwgo works out how many pixels are left before it crosses the next band
@ edge (stripes 0..3 m, gap, stop line 3.61..4.02 m) and sets r1 there (nm_run_a's .Ldone picks the row's
@ real end back up). Pixels outside both bands go through the ordinary fast loops (nm_run_wide); pixels
@ in a band are drawn by .Lband, whose paint depends only on lat and the column. render.c nm_run (with
@ nm_xwalk) is the per-pixel reference: the picture is the same.
@
@ Registers (as in nmrun.s): r0 p, r1 e, r2/r3 position in the cell, r4/r5 steps, r6 pp (bit 31: paired
@ rows), r7 lat, r8 dlat, r9 zone table (middle), r10/r11 cell floors (r10 bits 0..2: cell run width).
    .syntax unified

    .equ RS_SEG, 0
    .equ RS_DLAT, 8
    .equ RS_P0, 12
    .equ RS_LON0, 16
    .equ RS_DLON, 20
    .equ RS_XW, 30
    .equ RS_LA, 32
    .equ RS_LB, 36
    .equ RS_AW, 40
    .equ RS_SHLO, 44
    .equ RS_SHHI, 48
    .equ RS_E, 52
    .equ RS_R11, 56                     @ r11 while .Lband uses it for the band flags
    .equ RS_N, 60                       @ pixels to the next band edge
    .equ RS_PLO, 64                     @ fast band loops: paint where lat - PLO < width (unsigned; width in r11)
    .equ RS_SHW, 68                     @ shade width: SHHI - SHLO + 1, or 0
    .equ RS_WC, 72                      @ paint colours: byte 0 white, byte 1 white in shadow
    .equ RS_M7, 76                      @ stripe test: a pixel stays unpainted when lat & M7 or p & M0
    .equ RS_M0, 80
    .equ STOP0, 0x39C000                @ stop line from 3.61 m ...
    .equ STOP1, 0x43C000                @ ... to 4.23 m past the band start

@ carry set when r4 (distance into a band) is so far outside 0..STOP1 that no pixel of this cell run
@ (all within 3 m of lon per 2 m of run width) can reach the band or an edge of it. Uses r5, lr.
    .macro  far_test
    and     lr, r10, #7
    add     lr, lr, lr, lsl #1
    mov     lr, lr, lsl #20             @ reach
    add     r5, r4, lr                  @ d + reach
    add     lr, lr, lr
    add     lr, lr, #(STOP1 & 0xFF0000)
    add     lr, lr, #(STOP1 & 0x00FFFF)
    cmp     r5, lr                      @ unsigned: outside 0 .. STOP1 + 2 * reach
    .endm

    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global nm_xwgo
nm_xwgo:
    ldrb    r12, [sp, #RS_XW]
    tst     r12, #0x80
    moveq   lr, pc
    ldreq   pc, =nm_xwinit              @ first cell of this piece in this row (VRAM)
    ldrb    r12, [sp, #RS_XW]
    tst     r12, #3
    beq     nm_run_wide                 @ this row cannot reach either band: an ordinary piece
    ldr     lr, [sp, #RS_SEG]
    orr     lr, lr, #2                  @ tag: every cell of this piece comes back through .Lsegload
    str     lr, [sp, #RS_SEG]
    str     r11, [sp, #RS_R11]
    push    {r4, r5}
    ldr     r4, [sp, #8+RS_P0]
    sub     r4, r0, r4
    mov     r4, r4, asr #1
    ldr     lr, [sp, #8+RS_DLON]
    mul     r12, lr, r4
    ldr     lr, [sp, #8+RS_LON0]
    add     r12, r12, lr                @ lon at this pixel
    mvn     lr, #0x80000000
    str     lr, [sp, #8+RS_N]
    ldrb    r5, [sp, #8+RS_XW]
    mov     r11, #0                     @ band flags: 1 a stripes, 2 a stop line, 4 b stripes, 8 b stop line
    tst     r5, #4
    orrne   r11, r11, #16               @ 16: far rows, stripes dithered by column
    tst     r5, #1
    beq     1f
    ldr     r4, [sp, #8+RS_LA]
    sub     r4, r12, r4                 @ into end a's band
    far_test
    bhs     1f                          @ nowhere near it from this cell run
    mov     r5, #0
    mov     lr, pc
    ldr     pc, =nm_xwend
1:  ldrb    r5, [sp, #8+RS_XW]
    tst     r5, #2
    beq     2f
    ldr     r4, [sp, #8+RS_LB]
    sub     r4, r4, r12                 @ into end b's band (counted backwards)
    far_test
    bhs     2f
    mov     r5, #1
    mov     lr, pc
    ldr     pc, =nm_xwend
2:  ldr     r4, [sp, #8+RS_N]
    ldr     r5, [sp, #8+RS_E]
    sub     lr, r5, r0
    cmp     r4, lr, lsr #1
    addlo   r1, r0, r4, lsl #1          @ stop at the band edge
    movhs   r1, r5
    pop     {r4, r5}
    ands    r12, r11, #15
    ldreq   r11, [sp, #RS_R11]
    beq     nm_run_wide
@ The paint as one lat window [PLO, PLO + width) (width in r11) with a stripe test. gen_map.py keeps the
@ two ends' bands apart, so one band flag is set: stripes (1 or 4) over |lat| < AW, 1 m wide by lat
@ (M7 = bit 20), none on far rows (M0 stays 0); end a's stop line (2) over
@ 1/4 m < lat < AW; end b's (8) over -AW < lat < -1/4 m. render.c nm_xwalk is the reference.
    ldr     lr, [sp, #RS_AW]
    tst     r12, #5
    beq     .Lstop
    rsb     r12, lr, #1
    str     r12, [sp, #RS_PLO]
    subs    r12, lr, #0
    movle   r12, #0
    add     r12, r12, r12
    subgt   r12, r12, #1                @ width 2 AW - 1
    tst     r11, #16
    movne   r12, #0                     @ far rows: no stripes (they would alias into dots)
    mov     lr, #0x100000
    str     lr, [sp, #RS_M7]
    mov     lr, #0
    str     lr, [sp, #RS_M0]
    mov     r11, r12
    b       .Lband
.Lstop:
    tst     r12, #2
    ldrne   r12, =0x40001
    rsbeq   r12, lr, #1
    str     r12, [sp, #RS_PLO]
    ldr     r12, =0x40001
    subs    r11, lr, r12
    movlt   r11, #0
    mov     lr, #0
    str     lr, [sp, #RS_M7]
    str     lr, [sp, #RS_M0]

@ pixels in the band, up to r1 or the end of the cell run
.Lband:
    cmp     r6, #0
    bmi     .Lbp
.Lb1:
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0xF0
    blhs    nm_run_special
    bl      .Lpaint
    add     r12, r12, r6
    strb    r12, [r0], #2
    mov     r6, r6, ror #16
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, r10, lsl #21
    cmpcc   r3, r10, lsl #21
    cmpcc   r0, r1
    bcc     .Lb1
    ldr     r11, [sp, #RS_R11]
    b       nm_run_chk
.Lbp:
    ldrb    r12, [r9, r7, asr #15]
    cmp     r12, #0xF0
    blhs    nm_run_special
    cmp     r12, #0x80
    orrlo   r12, r12, r12, lsl #8
    blo     2f
    sub     r12, r7, r8, asr #2         @ paint edge: the two physical sample centres (as .Ldetail)
    ldrb    r12, [r9, r12, asr #15]
    add     lr, r7, r8, asr #2
    ldrb    lr, [r9, lr, asr #15]
    orr     r12, r12, lr, lsl #8
    bic     r12, r12, #0x8000
    bic     r12, r12, #0x80
2:  bl      .Lpaint
    strh    r12, [r0, #240]
    strh    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, r10, lsl #21
    cmpcc   r3, r10, lsl #21
    cmpcc   r0, r1
    bcc     .Lbp
    ldr     r11, [sp, #RS_R11]
    b       nm_run_chk

@ r12 = the colour (pair) of this pixel; replaced by white paint (both bytes) on a stripe or stop line.
@ Called with sp at the frame (lr is the return address, so the frame is read before it is pushed).
.Lpaint:
    push    {lr}
    ldr     lr, [sp, #4+RS_PLO]
    sub     lr, r7, lr
    cmp     lr, r11
    bhs     9f
    ldr     lr, [sp, #4+RS_M7]
    tst     r7, lr
    ldreq   lr, [sp, #4+RS_M0]
    tsteq   r0, lr
    bne     9f
    ldr     lr, [sp, #4+RS_SHLO]
    sub     lr, r7, lr
    ldr     r12, [sp, #4+RS_SHW]
    cmp     lr, r12
    ldrblo  r12, [sp, #4+RS_WC+1]
    ldrbhs  r12, [sp, #4+RS_WC]
    orr     r12, r12, r12, lsl #8
9:  pop     {pc}

    .ltorg

@ ---- set-up once per piece and row, and the band edges of cells near a band.
@ Set-up: Band starts in lon, asphalt half width, the
@ shade range (white paint in a building's shadow takes the shade colour), far rows. Keeps r0-r11.
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global nm_xwinit
nm_xwinit:
    push    {r4, r5, lr}
    ldr     r12, [sp, #12+RS_SEG]
    bic     r12, r12, #3                @ the segment
    ldr     r4, [r12, #12]              @ side0 | side1 << 8 | s0 << 16
    mov     r4, r4, lsr #16
    mov     r4, r4, lsl #16             @ lon at the midpoint
    ldr     lr, [r12, #8]               @ hl | w8 << 16 | cls << 24
    mov     r5, lr, lsr #16
    and     r5, r5, #0xFF
    mov     r5, r5, lsl #17
    sub     r5, r5, #0x60000            @ w - 3/8 m
    str     r5, [sp, #12+RS_AW]
    mov     lr, lr, lsl #16             @ hl << 16
    sub     r5, r4, lr                  @ lon at end a
    add     r4, r4, lr                  @ lon at end b
    ldr     lr, =nm_blob+NM_OFF_SEGS
    sub     r12, r12, lr
    ldr     lr, =nm_blob+NM_OFF_SEG_X
    ldr     r12, [lr, r12, lsr #2]      @ variant | xwa << 16 | xwb << 24 (1/4 m set-backs)
    mov     lr, r12, lsr #16
    and     lr, lr, #0xFF
    add     r5, r5, lr, lsl #18
    str     r5, [sp, #12+RS_LA]
    mov     lr, r12, lsr #24
    sub     r4, r4, lr, lsl #18
    str     r4, [sp, #12+RS_LB]
    mvn     r4, #0x80000000             @ no shade: lo > hi
    rsb     r5, r4, #0
    movs    r12, r12, lsl #16
    beq     6f
    ldr     lr, =nm_blob+NM_OFF_ZVAR-4
    add     lr, lr, r12, lsr #14        @ variant * 4
    ldrsb   r4, [lr, #1]
    ldrsb   r5, [lr, #2]
    mov     r4, r4, lsl #18
    mov     r5, r5, lsl #18
6:  str     r4, [sp, #12+RS_SHLO]
    str     r5, [sp, #12+RS_SHHI]
    @ The lon of this call's pixels runs linearly from here (r0) to the last pixel before RS_E: an end
    @ whose band (0 .. STOP1 in) lies outside that range is dropped for this call. Rows over 4 m per pixel
    @ keep both (no overflow in the products).
    push    {r0-r3}
    ldr     r1, [sp, #28+RS_DLON]
    cmp     r1, #0
    rsblt   r2, r1, #0
    movge   r2, r1
    cmp     r2, #0x400000
    bhs     8f
    ldr     r2, [sp, #28+RS_P0]
    sub     r3, r0, r2
    mov     r3, r3, asr #1              @ index of this pixel
    ldr     lr, [sp, #28+RS_E]
    sub     lr, lr, r2
    sub     lr, lr, #1
    mov     lr, lr, asr #1              @ index of the last pixel
    ldr     r2, [sp, #28+RS_LON0]
    mla     r3, r1, r3, r2              @ lon here
    mla     lr, r1, lr, r2              @ lon at the last pixel
    ldrb    r5, [sp, #28+RS_XW]
    ldr     r4, =STOP1
    tst     r5, #1
    beq     1f
    ldr     r2, [sp, #28+RS_LA]
    sub     r0, r3, r2
    sub     r1, lr, r2
    cmp     r0, r1
    movgt   r2, r0
    movgt   r0, r1
    movgt   r1, r2                      @ r0 .. r1: distances into end a's band
    cmp     r1, #0
    blt     2f
    cmp     r0, r4
    blt     1f
2:  bic     r5, r5, #1
1:  tst     r5, #2
    beq     3f
    ldr     r2, [sp, #28+RS_LB]
    sub     r0, r2, r3
    sub     r1, r2, lr
    cmp     r0, r1
    movgt   r2, r0
    movgt   r0, r1
    movgt   r1, r2
    cmp     r1, #0
    blt     2f
    cmp     r0, r4
    blt     3f
2:  bic     r5, r5, #2
3:  strb    r5, [sp, #28+RS_XW]
8:  ldr     r0, [sp, #28+RS_SHLO]
    ldr     r1, [sp, #28+RS_SHHI]
    subs    r1, r1, r0
    addge   r1, r1, #1
    movlt   r1, #0
    str     r1, [sp, #28+RS_SHW]
    ldr     r0, =nm_pal8
    ldrb    r1, [r0, #9]
    strb    r1, [sp, #28+RS_WC]
    ldrb    r1, [r0, #11]
    strb    r1, [sp, #28+RS_WC+1]
    pop     {r0-r3}
    ldrb    r5, [sp, #12+RS_XW]
    orr     r5, r5, #0x80
    cmp     r8, #0
    rsblt   lr, r8, #0
    movge   lr, r8
    cmp     lr, #0x80000                @ a pixel over 1/2 m across: stripes would alias, leave them out
    orrge   r5, r5, #4
    strb    r5, [sp, #12+RS_XW]
    pop     {r4, r5, pc}

@ one end: r4 = distance into its band at this pixel, r5 = 0 (end a) or 1 (end b, distance runs the
@ other way). Sets the band flags in r11 and lowers RS_N to the pixels left before the next band edge
@ (only when that edge lies within this cell run's reach, under 3 m per 2 m of run width).
.global nm_xwend
nm_xwend:
    push    {r0-r3, r12, lr}            @ frame at sp + 32
    ldr     r3, [sp, #32+RS_DLON]
    cmp     r5, #0
    rsbne   r3, r3, #0                  @ change per pixel
    mov     r2, #0
    cmp     r4, #0x300000
    movlo   r2, #1
    sub     r0, r4, #STOP0
    cmp     r0, #(STOP1 - STOP0)
    movlo   r2, #2
    cmp     r5, #0
    movne   r2, r2, lsl #2
    orr     r11, r11, r2
    and     r1, r10, #7
    add     r1, r1, r1, lsl #1
    mov     r1, r1, lsl #20             @ reach of this cell run
    cmp     r3, #0
    beq     9f
    bmi     5f
    @ rising: the smallest edge above d
    cmp     r4, #0
    movlt   r0, #0
    blt     6f
    cmp     r4, #0x300000
    movlt   r0, #0x300000
    blt     6f
    ldr     r0, =STOP0
    cmp     r4, r0
    blt     6f
    ldr     r0, =STOP1
    cmp     r4, r0
    bge     9f
6:  sub     r0, r0, r4
    cmp     r0, r1
    bhi     9f
    add     r0, r0, r3
    sub     r0, r0, #1
    mov     r1, r3
    mov     lr, pc
    ldr     pc, =__aeabi_uidiv          @ ceil((edge - d) / step)
    b       7f
5:  @ falling: the largest edge at or below d; it is crossed once d drops under it
    rsb     r3, r3, #0
    ldr     r0, =STOP1
    cmp     r4, r0
    bge     8f
    ldr     r0, =STOP0
    cmp     r4, r0
    bge     8f
    cmp     r4, #0x300000
    movge   r0, #0x300000
    bge     8f
    cmp     r4, #0
    blt     9f
    mov     r0, #0
8:  sub     r0, r4, r0
    cmp     r0, r1
    bhs     9f
    mov     r1, r3
    mov     lr, pc
    ldr     pc, =__aeabi_uidiv
    add     r0, r0, #1                  @ floor((d - edge) / step) + 1
7:  ldr     r1, [sp, #32+RS_N]
    cmp     r0, r1
    strlo   r0, [sp, #32+RS_N]
9:  pop     {r0-r3, r12, pc}
    .ltorg

#endif
