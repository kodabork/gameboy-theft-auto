@ New map ground (NEWMAP builds): one row of pixels, the same picture as nm_run in render.c.
@ void nm_run_a(u16 *p, u16 *e, u32 u, u32 v, u32 su, u32 sv, u32 pp, u32 lanes)
@ Map point (u, v): 1 m = 1 << 20; a 2 m cell is u >> 21. Mode 4 VRAM duplicates byte stores
@ across a halfword. Add fog/dither pp before storing (low half for even pixels, high for odd).
@
@ Registers in the pixel loops:
@   r0 p, r1 e, r2 du = u - cell floor, r3 dv, r4 su, r5 sv, r6 pp (low half = the pixel at cell entry),
@   r7 colour (background) or lat (segment), r8 dlat, r9 zone table (middle), r10/r11 cell floors.
@ A pixel leaves its cell when du or dv (unsigned) reaches 2 m: both are tested with one cmp/cmpcc pair.
@ In a segment's cells lat steps by dlat per pixel; it is recomputed at each cell entry from the value
@ at the pixel where the segment was set up (lat0 + pixels * dlat: the same sum, so the same result).
@ State (NmRS in render.c) lives in this function's stack frame; See nm_seg_setup for the reference math.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global nm_run_a

    .equ RS_SU, 0
    .equ RS_SV, 4
    .equ RS_INDEX, 8
    .equ RS_SEG, 12
    .equ RS_LAT0, 16
    .equ RS_DLAT, 20
    .equ RS_P0, 24
    .equ RS_LON0, 28
    .equ RS_DLON, 32
    .equ RS_ZT, 36
    .equ RS_SB, 40
    .equ RS_OK, 42                      @ r7-r9 hold the current segment's lat, dlat, zone table
    .equ RS_LANES, 45
    .equ RS_SEGS, 48
    .equ FR, 52                         @ 9 pushed registers + 52 = 88 bytes: the stack stays 8-byte aligned
    .equ CELL, 0x200000

nm_run_a:
    push    {r4-r11, lr}
    add     lr, sp, #36
    ldmia   lr, {r4-r6, r12}
    sub     sp, sp, #FR
    cmp     r0, r1
    bhs     .Ldone
    stmia   sp, {r4, r5}
    strb    r12, [sp, #RS_LANES]
    ldr     r12, =nm_index_p
    ldr     r12, [r12]
    str     r12, [sp, #RS_INDEX]
    @ For two-row spans preserve the flag across halfword rotations.
    tst     r6, #0x80000000
    movne   r6, #0x80000000
    orrne   r6, r6, #0x8000
    mov     r12, #0
    str     r12, [sp, #RS_SEG]
    ldr     r12, =nm_segs_p
    ldr     r12, [r12]
    str     r12, [sp, #RS_SEGS]
    mov     r10, #0                     @ floors 0: du, dv hold the whole u, v until the first cell entry
    mov     r11, #0
    b       .Lcell

.Lodd:                                  @ the next pixel takes the high half of pp
    mov     r6, r6, ror #16
.Lchk:                                  @ left the cell or reached the end of the row
    cmp     r0, r1
    bhs     .Ldone

@ ---- a new cell at pixel r0 (r6 low half belongs to it)
.Lcell:
    bic     r10, r10, #7
    add     r2, r2, r10
    add     r3, r3, r11
    mov     r10, r2, lsr #21
    mov     r10, r10, lsl #21
    sub     r2, r2, r10
    mov     r11, r3, lsr #21
    mov     r11, r11, lsl #21
    sub     r3, r3, r11
    cmp     r10, #0xC0000000            @ NM_UNITS << 16: off the map is water
    cmpcc   r11, #0xC0000000
    bcs     .Lwater
    @ Shared 4x4 tiles. Byte offset of the tile ID is ty*768 + tx*2.
    mov     lr, r11, lsr #23
    add     lr, lr, lr, lsl #1
    ldr     r12, [sp, #RS_INDEX]
    add     lr, r12, lr, lsl #8
    add     lr, lr, r10, lsr #23
    add     lr, lr, r10, lsr #23
    ldrh    lr, [lr]
    add     r12, r12, #0x48000
    tst     lr, #0x8000
    bne     .Lwhole
    add     r12, r12, lr, lsl #5
    and     lr, r11, #0x00600000
    add     r12, r12, lr, lsr #18
    and     lr, r10, #0x00600000
    add     r12, r12, lr, lsr #20
    ldrh    r12, [r12]
    tst     r12, #0x8000
    bne     .Lbg
    tst     r12, #0x4000
    bne     .Lquadrant
    orr     r10, r10, #1
.Lroad:
    ldr     lr, [sp, #RS_SEGS]
    add     r12, lr, r12, lsl #4        @ the segment
    ldr     lr, [sp, #RS_SEG]
    cmp     r12, lr
    bne     .Lsegnew
    ldrb    lr, [sp, #RS_OK]            @ same segment as the last cell, and no background cell since:
    cmp     lr, #0                      @ r7 (stepped every pixel), r8 and r9 still hold its values
    bne     .Lwide
.Lsegload:
    mov     lr, #1
    strb    lr, [sp, #RS_OK]
    ldr     r8, [sp, #RS_DLAT]
    ldr     r9, [sp, #RS_ZT]
    ldr     r12, [sp, #RS_P0]
    sub     r12, r0, r12
    mov     r12, r12, asr #1
    ldr     lr, [sp, #RS_LAT0]
    mla     r7, r12, r8, lr             @ lat at this pixel

@ ---- segment pixels, unrolled by two for the fog phase. Zone codes < 0x80 are palette bases, codes
@ 0xF0.. are resolved by .Lspecial. Bitmap VRAM replicates each byte store
@ to both pixels of the aligned halfword, just like the wall renderer. The cell test and the end of the row
@ share one flag test (carry: left the cell, or reached e).
.Lwide:
    cmp     r6, #0
    bmi     .Lpairwide
.Lsingle:
    @ Check the next group's first pixel. Monotone coordinates mean
    @ that all four samples fit and we can advance without a second test.
    add     r12, r2, r4, lsl #2
    add     lr, r3, r5, lsl #2
    cmp     r12, r10, lsl #21
    cmpcc   lr, r10, lsl #21
    add     r12, r0, #8
    cmpcc   r12, r1
    bcs     .Lseg0
    .rept 2
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0xF0
    blhs    .Lspecial
    add     r12, r12, r6
    strb    r12, [r0], #2
    add     r7, r7, r8
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0xF0
    blhs    .Lspecial
    add     r12, r12, r6, ror #16
    strb    r12, [r0], #2
    add     r7, r7, r8
    .endr
    add     r2, r2, r4, lsl #2
    add     r3, r3, r5, lsl #2
    b       .Lsingle
.Lseg0:
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0xF0
    blhs    .Lspecial
    add     r12, r12, r6
    strb    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, r10, lsl #21
    cmpcc   r3, r10, lsl #21
    cmpcc   r0, r1
    bcs     .Lodd
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0xF0
    blhs    .Lspecial
    add     r12, r12, r6, ror #16
    strb    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, r10, lsl #21
    cmpcc   r3, r10, lsl #21
    cmpcc   r0, r1
    bcc     .Lseg0
    b       .Lchk

.Lpairwide:
    @ Check the next group's first pixel. Monotone coordinates mean
    @ that all eight samples fit and we can advance without a second test.
    add     r12, r2, r4, lsl #3
    add     lr, r3, r5, lsl #3
    cmp     r12, r10, lsl #21
    cmpcc   lr, r10, lsl #21
    add     r12, r0, #16
    cmpcc   r12, r1
    bcs     .Lpair0
    .rept 4
    ldrb    r12, [r9, r7, asr #15]
    cmp     r12, #0x80
    blhs    .Ldetail
    strb    r12, [r0, #240]
    strb    r12, [r0], #2
    add     r7, r7, r8
    ldrb    r12, [r9, r7, asr #15]
    cmp     r12, #0x80
    blhs    .Ldetail
    strb    r12, [r0, #240]
    strb    r12, [r0], #2
    add     r7, r7, r8
    .endr
    add     r2, r2, r4, lsl #3
    add     r3, r3, r5, lsl #3
    b       .Lpairwide
.Lpair0:
    ldrb    r12, [r9, r7, asr #15]
    cmp     r12, #0x80
    blhs    .Ldetail
    strb    r12, [r0, #240]
    strb    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, r10, lsl #21
    cmpcc   r3, r10, lsl #21
    cmpcc   r0, r1
    bcs     .Lodd
    ldrb    r12, [r9, r7, asr #15]
    cmp     r12, #0x80
    blhs    .Ldetail
    strb    r12, [r0, #240]
    strb    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, r10, lsl #21
    cmpcc   r3, r10, lsl #21
    cmpcc   r0, r1
    bcc     .Lpair0
    b       .Lchk

@ High contrast edges use the two physical sample centres. Both
@ neighbours are regular road colours here (never a dash or verge).
.Ldetail:
    cmp     r12, #0xF0
    bhs     .Lspecial
    sub     r12, r7, r8, asr #2
    ldrb    r12, [r9, r12, asr #15]
    add     r6, r7, r8, asr #2
    ldrb    r6, [r9, r6, asr #15]
    orr     r12, r12, r6, lsl #8
    bic     r12, r12, #0x8000
    bic     r12, r12, #0x80
    mov     r6, #0x80000000
    orr     r6, r6, #0x8000
    strh    r12, [r0, #240]
    strh    r12, [r0], #2
    add     pc, lr, #8                  @ replace both replicated byte stores

@ r10 bits 0..2 hold the span width in cells. Shifting by 21
@ drops the aligned origin and folds the width into each limit test.
.Lquadrant:
    bic     r12, r12, #0x4000
    and     lr, r10, #0x200000
    add     r2, r2, lr
    sub     r10, r10, lr
    and     lr, r11, #0x200000
    add     r3, r3, lr
    sub     r11, r11, lr
    orr     r10, r10, #2
    b       .Lroad
.Lwhole:
    bic     r12, lr, #0x8000
    and     lr, r10, #0x600000
    add     r2, r2, lr
    sub     r10, r10, lr
    and     lr, r11, #0x600000
    add     r3, r3, lr
    sub     r11, r11, lr
    orr     r10, r10, #4
    b       .Lroad

@ ---- First sample of a new segment. Keep the Q14 dot products in 64 bits.
.Lsegnew:
    str     r12, [sp, #RS_SEG]
    str     r0, [sp, #RS_P0]
    bic     lr, r10, #7
    add     r7, r2, lr
    add     r8, r3, r11
    push    {r0-r3,r6,lr}
    ldmia   r12, {r0-r2,r6}             @ midpoint, direction, class, sides and chainage
    @ The two verges share a shade, except on the golf course.
    mov     r12, r7, lsr #21
    ldr     lr, =0x9E3779B1
    mul     r3, lr, r12
    mov     r12, r8, lsr #21
    ldr     lr, =0x85EBCA77
    mul     r12, lr, r12
    eor     r3, r3, r12
    mov     r3, r3, lsr #31
    ldr     lr, =nm_pal8
    and     r12, r6, #7
    ldrb    r12, [lr, r12]
    add     r12, r12, r3
    strb    r12, [sp, #24+RS_SB+1]
    mov     r12, r6, lsr #8
    and     r12, r12, #7
    cmp     r12, #4
    addeq   r3, r7, r8
    moveq   r3, r3, lsr #22
    andeq   r3, r3, #1
    ldrb    r12, [lr, r12]
    add     r12, r12, r3
    strb    r12, [sp, #24+RS_SB]
    mov     r12, #1
    strb    r12, [sp, #24+RS_OK]
    sub     r7, r7, r0, lsl #16
    mov     r0, r0, lsr #16
    sub     r8, r8, r0, lsl #16
    mov     r0, r1, lsl #16
    mov     r0, r0, asr #16             @ tx
    mov     r1, r1, asr #16
    smull   r3, lr, r7, r0
    smlal   r3, lr, r8, r1
    mov     r3, r3, lsr #14
    orr     r3, r3, lr, lsl #18
    mov     r6, r6, lsr #16
    add     r3, r3, r6, lsl #16
    str     r3, [sp, #24+RS_LON0]
    smull   r3, lr, r4, r0
    smlal   r3, lr, r5, r1
    mov     r3, r3, lsr #14
    orr     r3, r3, lr, lsl #18
    str     r3, [sp, #24+RS_DLON]
    rsb     r1, r1, #0                  @ -ty
    smull   r3, lr, r7, r1
    smlal   r3, lr, r8, r0
    mov     r7, r3, lsr #14
    orr     r7, r7, lr, lsl #18
    smull   r3, lr, r4, r1
    smlal   r3, lr, r5, r0
    mov     r8, r3, lsr #14
    orr     r8, r8, lr, lsl #18
    ldrb    r0, [sp, #24+RS_LANES]
    mov     r2, r2, lsr #24
    cmp     r0, #2
    ldreq   r9, =road_detail+1024
    addeq   r9, r9, r2, lsl #11
    ldrne   r9, =nm_zs+256
    addne   r2, r2, r0
    addne   r2, r2, r0, lsl #2
    addne   r9, r9, r2, lsl #9
    pop     {r0-r3,r6,lr}
    add     lr, sp, #RS_LAT0
    stmia   lr, {r7,r8}
    str     r9, [sp, #RS_ZT]
    b       .Lwide

.Lwater:
    ldr     lr, =nm_pal8
    ldrb    r7, [lr, #1]
    ldr     lr, =0x9E3779B1             @ per-cell shade: ((u >> 21) * K1 ^ (v >> 21) * K2) >> 31
    mov     r12, r10, lsr #21
    mul     r8, lr, r12
    ldr     lr, =0x85EBCA77
    mov     r12, r11, lsr #21
    mul     r9, lr, r12
    eor     r8, r8, r9
    add     r7, r7, r8, lsr #31
    b       .Lbgc
.Lbg:
    and     r7, r12, #255
.Lbgc:
    mov     r8, #0
    strb    r8, [sp, #RS_OK]
.Lbg0:
    cmp     r6, #0
    strbmi  r7, [r0, #240]
    add     r12, r7, r6
    strb    r12, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcs     .Lodd
    cmp     r6, #0
    strbmi  r7, [r0, #240]
    add     r12, r7, r6, ror #16
    strb    r12, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcc     .Lbg0
    b       .Lchk

.Ldone:
    add     sp, sp, #FR
    pop     {r4-r11, lr}
    bx      lr

@ ---- zone codes 0xF0.. : side surfaces and dashes (r12 in: code in the low byte, out: palette index)
.Lspecial:
    cmp     r12, #0xF2
    addlo   r12, r12, sp
    ldrblo  r12, [r12, #RS_SB - 0xF0]
    bxlo    lr
    push    {r8, r9}
    ldr     r8, [sp, #8 + RS_P0]
    sub     r8, r0, r8
    mov     r8, r8, asr #1
    ldr     r9, [sp, #8 + RS_DLON]
    mul     r8, r9, r8
    ldr     r9, [sp, #8 + RS_LON0]
    add     r8, r8, r9                  @ lon at this pixel
    ldr     r9, =nm_pal8
    tst     r8, #0x400000               @ 4 m on, 4 m off
    ldrbne  r12, [r9, #7]
    addeq   r12, r12, r9
    ldrbeq  r12, [r12, #8 - 0xF2]
    pop     {r8, r9}
    bx      lr

    .ltorg
