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
    .global nm_run_wide, nm_run_chk, nm_run_special

    .equ RS_SEG, 0
    .equ RS_LAT0, 4
    .equ RS_DLAT, 8
    .equ RS_P0, 12
    .equ RS_LON0, 16
    .equ RS_DLON, 20
    .equ RS_ZT, 24
    .equ RS_SB, 28
    .equ RS_XW, 30                      @ crosswalk piece: bit 0 end a, bit 1 end b, bit 2 far rows (dither), bit 7 set up
    .equ RS_LANES, 31
    .equ RS_LA, 32                      @ lon where end a's crosswalk band starts
    .equ RS_LB, 36                      @ ... end b's (counted backwards)
    .equ RS_AW, 40                      @ |lat| below this is asphalt
    .equ RS_SHLO, 44                    @ shaded lat lo..hi (white paint there takes the shade colour)
    .equ RS_SHHI, 48
    .equ RS_E, 52                       @ the row's real end (r1 can stop short at a crosswalk band edge)
    .equ RS_A, 76                       @ near pair rows: lat of the row below minus this row's, at RS_P0, less (RS_P0 >> 1) * RS_B
    .equ RS_B, 80                       @ ... and its change per column
    .equ FR, 84                         @ 9 pushed registers + 84 = 120 bytes, 8-byte aligned (nmxw.s uses 56..75)
    .equ CELL, 0x200000

nm_run_a:
    push    {r4-r11, lr}
    add     lr, sp, #36
    ldmia   lr, {r4-r6, r12}
    sub     sp, sp, #FR
    str     r1, [sp, #RS_E]
    cmp     r0, r1
    bhs     .Ldone
    strb    r12, [sp, #RS_LANES]
    @ For two-row spans preserve the flag across halfword rotations.
    tst     r6, #0x80000000
    movne   r6, #0x80000000
    orrne   r6, r6, #0x8000
    mov     r12, #0
    str     r12, [sp, #RS_SEG]
    b       .Llookup

.Lodd:
    mov     r6, r6, ror #16
nm_run_chk:
.Lchk:
    cmp     r0, r1
    bhs     .Ldone
.Lchk2:
    bic     r10, r10, #7
    add     r2, r2, r10
    add     r3, r3, r11
.Llookup:
    @ Keep absolute coordinates until we know the cell size.
    cmp     r2, #0xC0000000
    cmpcc   r3, #0xC0000000
    bcs     .Lwater
    @ Shared 4x4 tiles. Byte offset of the tile ID is ty*768 + tx*2.
    mov     lr, r3, lsr #23
    add     lr, lr, lr, lsl #1
    ldr     r12, =nm_blob+NM_OFF_GROUND_INDEX
    add     lr, r12, lr, lsl #8
    add     lr, lr, r2, lsr #23
    add     lr, lr, r2, lsr #23
    ldrh    lr, [lr]
    add     r12, r12, #0x48000
    tst     lr, #0x8000
    bne     .Lwhole
    add     r12, r12, lr, lsl #5
    and     lr, r3, #0x00600000
    add     r12, r12, lr, lsr #18
    and     lr, r2, #0x00600000
    add     r12, r12, lr, lsr #20
    ldrh    r12, [r12]
    tst     r12, #0x8000
    bne     .Lbg
    tst     r12, #0x4000
    bne     .Lquadrant
    .macro local_xy shift, width
    mov     r10, r2, lsr #\shift
    mov     r11, r3, lsr #\shift
    sub     r2, r2, r10, lsl #\shift
    sub     r3, r3, r11, lsl #\shift
    mov     r10, r10, lsl #\shift
    mov     r11, r11, lsl #\shift
    orr     r10, r10, #\width
    .endm
    local_xy 21,1
.Lroad:
    ldr     lr, =nm_blob+NM_OFF_SEGS
    add     r12, lr, r12, lsl #4        @ the segment
    ldr     lr, [sp, #RS_SEG]
    cmp     r12, lr
    beq     .Lwide                      @ same segment, registers still live
    bic     lr, lr, #3                  @ background (bit 0) or crosswalk (bit 1) tag: reload saved state
    cmp     r12, lr
    bne     .Lsegnew
.Lsegload:
    str     r12, [sp, #RS_SEG]
    ldr     r8, [sp, #RS_DLAT]
    ldr     r9, [sp, #RS_ZT]
    ldr     r12, [sp, #RS_P0]
    sub     r12, r0, r12
    mov     r12, r12, asr #1
    ldr     lr, [sp, #RS_LAT0]
    mla     r7, r12, r8, lr             @ lat at this pixel
#if NM_XWALK
    ldrb    lr, [sp, #RS_XW]
    cmp     lr, #0
    ldrne   pc, =nm_xwgo                @ a crosswalk piece (nmxw.s, in VRAM)
#endif

@ ---- segment pixels, unrolled by two for the fog phase. Zone codes < 0x80 are palette bases, codes
@ 0xF0.. are resolved by .Lspecial. Bitmap VRAM replicates each byte store
@ to both pixels of the aligned halfword, just like the wall renderer. The cell test and the end of the row
@ share one flag test (carry: left the cell, or reached e).
nm_run_wide:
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
    cmp     r12, #0x80
    blhs    .Ldet1e
    add     r12, r12, r6
    strb    r12, [r0], #2
    add     r7, r7, r8
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0x80
    blhs    .Ldet1o
    add     r12, r12, r6, ror #16
    strb    r12, [r0], #2
    add     r7, r7, r8
    .endr
    add     r2, r2, r4, lsl #2
    add     r3, r3, r5, lsl #2
    b       .Lsingle
.Lseg0:
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0x80
    blhs    .Ldet1e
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
    cmp     r12, #0x80
    blhs    .Ldet1o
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
    bcs     .Lpair4
    @ One zone from here to the first sample of the next group (the zone numbers 1024 bytes on, make_zones.c)?
    add     lr, r7, #0x2000000
    add     r12, lr, r8, lsl #3
    ldrb    lr, [r9, lr, asr #15]
    ldrb    r12, [r9, r12, asr #15]
    cmp     lr, r12
    beq     .Lrun
.Lmixed:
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

@ Eight pairs of one colour, then on while the next eight stay in the zone, the cell and the row (v2.30).
.Lrun:
    ldrb    r6, [r9, r7, asr #15]
    cmp     r6, #0x80
    blo     1f
    sub     r6, r6, #0xF0
    cmp     r6, #2                      @ beyond the sidewalk: one colour as well
    addlo   r6, r6, sp
    ldrblo  r6, [r6, #RS_SB]
    bhs     3f                          @ an edge or a dash: pixel by pixel
1:  orr     r6, r6, r6, lsl #8
    tst     r0, #2                      @ words need an even column: one pair on its own first
    bne     5f
    orr     r6, r6, r6, lsl #16
2:  .rept 4
    str     r6, [r0, #240]
    str     r6, [r0], #4
    .endr
    add     r7, r7, r8, lsl #3
    add     r2, r2, r4, lsl #3
    add     r3, r3, r5, lsl #3
    add     lr, r2, r4, lsl #3
    cmp     lr, r10, lsl #21
    add     lr, r3, r5, lsl #3
    cmpcc   lr, r10, lsl #21
    add     lr, r0, #16
    cmpcc   lr, r1
    bcs     4f
    add     lr, r7, #0x2000000
    add     lr, lr, r8, lsl #3
    ldrb    lr, [r9, lr, asr #15]
    cmp     lr, r12
    beq     2b
    mov     r6, #0x80000000
    orr     r6, r6, #0x8000
    b       .Lmixed
5:  strh    r6, [r0, #240]
    strh    r6, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    mov     r6, #0x80000000
    orr     r6, r6, #0x8000
    b       .Lpairwide
3:  mov     r6, #0x80000000
    orr     r6, r6, #0x8000
    b       .Lmixed
4:  mov     r6, #0x80000000
    orr     r6, r6, #0x8000
.Lpair4:
    add     r12, r2, r4, lsl #2
    add     lr, r3, r5, lsl #2
    cmp     r12, r10, lsl #21
    cmpcc   lr, r10, lsl #21
    add     r12, r0, #8
    cmpcc   r12, r1
    bcs     .Lpair0
    .rept 4
    ldrb    r12, [r9, r7, asr #15]
    cmp     r12, #0x80
    blhs    .Ldetail
    strb    r12, [r0, #240]
    strb    r12, [r0], #2
    add     r7, r7, r8
    .endr
    add     r2, r2, r4, lsl #2
    add     r3, r3, r5, lsl #2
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
    bcc     .Lpair0
    b       .Lchk

@ Mid rows: a column at an edge (bit 7, nm_zs level 1) takes two samples, one per physical pixel, at
@ lat -+ dlat / 4; a sample on a special code takes the centre colour. The fog (r6's half for this
@ column: e even, o odd) goes on both bytes and the halfword replaces the caller's add and byte store.
.Ldet1o:
    cmp     r12, #0xF0
    bhs     .Lspecial
    push    {r2, r3}
    mov     r2, r6, lsr #16
    b       1f
.Ldet1e:
    cmp     r12, #0xF0
    bhs     .Lspecial
    push    {r2, r3}
    mov     r2, r6, lsl #16
    mov     r2, r2, lsr #16
1:  and     r12, r12, #0x7F
    sub     r3, r7, r8, asr #2
    ldrb    r3, [r9, r3, asr #17]
    cmp     r3, #0xF0
    movhs   r3, r12
    add     r2, r2, r3                  @ left pixel (+ its fog in both bytes)
    add     r3, r7, r8, asr #2
    ldrb    r3, [r9, r3, asr #17]
    cmp     r3, #0xF0
    movhs   r3, r12
    bic     r3, r3, #0x80
    add     r2, r2, r3, lsl #8
    bic     r2, r2, #0x80               @ the left sample's bit 7 (the fog never carries into it)
    strh    r2, [r0], #2
    pop     {r2, r3}
    add     pc, lr, #8

@ High contrast edges (paint and kerb, road_detail bit 7) take two samples, the two physical pixels,
@ for this row and, with the lat of the row below (RS_A, RS_B), two more for it. A sample that lands on
@ a code needing .Lspecial takes the centre colour (row below: this row's pixel above it).
.Ldetail:
    cmp     r12, #0xF0
    bhs     .Lspecial
    push    {r2, r3}
    and     r2, r12, #0x7F
    sub     r12, r7, r8, asr #2
    ldrb    r12, [r9, r12, asr #15]
    add     r6, r7, r8, asr #2
    ldrb    r6, [r9, r6, asr #15]
    cmp     r12, #0xF0
    movhs   r12, r2
    cmp     r6, #0xF0
    movhs   r6, r2
    orr     r12, r12, r6, lsl #8
    bic     r12, r12, #0x8000
    bic     r12, r12, #0x80
    mov     r2, r0, lsr #1
    ldr     r3, [sp, #8+RS_B]
    ldr     r6, [sp, #8+RS_A]
    mla     r6, r3, r2, r6
    add     r6, r6, r7                  @ lat of the row below
    sub     r3, r6, r8, asr #2
    ldrb    r3, [r9, r3, asr #15]
    add     r6, r6, r8, asr #2
    ldrb    r6, [r9, r6, asr #15]
    cmp     r3, #0xF0
    andhs   r3, r12, #0xFF
    cmp     r6, #0xF0
    movhs   r6, r12, lsr #8
    orr     r3, r3, r6, lsl #8
    bic     r3, r3, #0x8000
    bic     r3, r3, #0x80
    strh    r3, [r0, #240]
    strh    r12, [r0], #2
    pop     {r2, r3}
    mov     r6, #0x80000000
    orr     r6, r6, #0x8000
    add     pc, lr, #8                  @ replace both replicated byte stores

@ r10 bits 0..2 hold the span width in cells. Shifting by 21
@ drops the aligned origin and folds the width into each limit test.
.Lquadrant:
    bic     r12, r12, #0x4000
    local_xy 22,2
    b       .Lroad
.Lwhole:
    bic     r12, lr, #0x8000
    local_xy 23,4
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
    @ near pair rows: how the row below's lat differs (nm_d1, set by draw_ground; render.c nm_run is the
    @ reference): A at this pixel, B per column. Only .Ldetail (edge pairs) uses it.
    ldrb    r3, [sp, #24+RS_LANES]
    cmp     r3, #2
    blo     2f
    str     r2, [sp, #24+RS_A]          @ park the class
    add     lr, sp, #24+RS_LAT0
    stmia   lr, {r7, r8}                @ park lat0, dlat
    ldr     lr, =nm_d1
    ldmia   lr, {r2, r3, r7, r8}        @ DuK, DvK, Dsu, Dsv
    ldr     lr, [sp, #24+RS_P0]
    mov     lr, lr, lsr #1
    mla     r2, lr, r7, r2              @ Du here
    mla     r3, lr, r8, r3              @ Dv here
    mov     r2, r2, asr #6
    mov     r3, r3, asr #6
    mul     r6, r2, r1                  @ (Du >> 6) * -ty
    mla     r6, r3, r0, r6
    mov     r6, r6, asr #8              @ A
    mov     r7, r7, asr #6
    mov     r8, r8, asr #6
    mul     lr, r7, r1
    mla     lr, r8, r0, lr
    mov     lr, lr, asr #8              @ B
    ldr     r7, [sp, #24+RS_P0]
    mov     r7, r7, lsr #1
    mul     r7, lr, r7
    sub     r6, r6, r7                  @ stored as A - (P0 >> 1) * B: .Ldetail adds (p >> 1) * B
    ldr     r2, [sp, #24+RS_A]
    str     r6, [sp, #24+RS_A]
    str     lr, [sp, #24+RS_B]
    add     lr, sp, #24+RS_LAT0
    ldmia   lr, {r7, r8}
2:
    ldrb    r0, [sp, #24+RS_LANES]
    @ street details (gen_map.py street_details): a street in a building's shadow reads a shaded copy of
    @ its zone table (zones.bin); a crosswalk piece goes on to nm_xwgo (nmxw.s), which sets up its bands.
    @ Nearly every street in view has a shadow variant, so that is looked up first (v2.31)
    ldr     r12, [sp, #24+RS_SEG]
    ldr     lr, =nm_blob+NM_OFF_SEGS
    sub     r3, r12, lr
    ldr     lr, =nm_blob+NM_OFF_SEG_X
    ldr     r3, [lr, r3, lsr #2]        @ variant | xwa << 16 | xwb << 24
    movs    lr, r3, lsl #16
    beq     3f
    ldr     r12, =nm_zones
    mov     lr, lr, lsr #16             @ variant
2:  add     lr, r12, lr, lsl #4
    ldr     r9, [lr, r0, lsl #2]        @ middle of the table for this row's detail level
    add     r9, r9, r12
1:
#if NM_XWALK
    mov     r1, #0
    tst     r3, #0x00FF0000
    orrne   r1, r1, #1
    tst     r3, #0xFF000000
    orrne   r1, r1, #2
    strb    r1, [sp, #24+RS_XW]
#endif
    pop     {r0-r3,r6,lr}
    add     lr, sp, #RS_LAT0
    stmia   lr, {r7,r8}
    str     r9, [sp, #RS_ZT]
#if NM_XWALK
    ldrb    lr, [sp, #RS_XW]
    cmp     lr, #0
    ldrne   pc, =nm_xwgo
#endif
    b       .Lwide
3:  mov     r2, r2, lsr #24             @ no shadow: the class's own table (near rows: zones.bin, the rest: EWRAM)
    cmp     r0, #2
    addhs   lr, r2, #(NM_N_ZVAR+1)
    ldrhs   r12, =nm_zones
    bhs     2b
    ldr     r9, =nm_zs+256
    add     r12, r2, r0
    add     r12, r12, r0, lsl #2
    add     r9, r9, r12, lsl #9
    b       1b

.Lwater:
    ldr     lr, =nm_pal8
    ldrb    r7, [lr, #1]
    ldr     lr, =0x9E3779B1             @ per-cell shade: ((u >> 21) * K1 ^ (v >> 21) * K2) >> 31
    mov     r12, r2, lsr #21
    mul     r8, lr, r12
    ldr     lr, =0x85EBCA77
    mov     r12, r3, lsr #21
    mul     r9, lr, r12
    eor     r8, r8, r9
    add     r7, r7, r8, lsr #31
    b       .Lbgc
.Lbg:
    and     r7, r12, #255
.Lbgc:
    local_xy 21,1
    ldr     r8, [sp, #RS_SEG]
    orr     r8, r8, #1
    str     r8, [sp, #RS_SEG]
    cmp     r6, #0
    bmi     .Lpairbg
.Lbg0:
    add     r12, r7, r6
    strb    r12, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcs     .Lodd
    add     r12, r7, r6, ror #16
    strb    r12, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcc     .Lbg0
    b       .Lchk

.Lpairbg:
    strb    r7, [r0, #240]
    strb    r7, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcc     .Lpairbg
    b       .Lchk
.Ldone:
    ldr     r12, [sp, #RS_E]
    cmp     r0, r12
    movlo   r1, r12                     @ stopped at a crosswalk band edge (nmxw.s): go on
    blo     .Lchk2
    add     sp, sp, #FR
    pop     {r4-r11, pc}

@ ---- zone codes 0xF0.. : side surfaces and dashes (r12 in: code in the low byte, out: palette index)
nm_run_special:
.Lspecial:
    cmp     r12, #0xF2
    addlo   r12, r12, sp
    ldrblo  r12, [r12, #RS_SB - 0xF0]
    bxlo    lr
    push    {r8, r9}
    cmp     r12, #0xF6
    bhs     .Lfringe
.Ldash:
    ldr     r8, [sp, #8 + RS_P0]
    sub     r8, r0, r8
    mov     r8, r8, asr #1
    ldr     r9, [sp, #8 + RS_DLON]
    mul     r8, r9, r8
    ldr     r9, [sp, #8 + RS_LON0]
    add     r8, r8, r9                  @ lon at this pixel
    ldr     r9, =nm_pal8
    tst     r8, #0x800000               @ 8 m on, 8 m off (v2.29): on colours at nm_pal8[8..11], off at [12..15]
    addne   r12, r12, #4
    add     r12, r12, r9
    ldrb    r12, [r12, #8 - 0xF2]
    pop     {r8, r9}
    bx      lr

@ Beside a lane divider (near pair rows past FRINGE_Z, v2.29). A line far to the side moves more than its own
@ width from one row pair to the next and used to break into dots: paint this pixel when the line lies within
@ one row's lat step (RS_A + column * RS_B, as in .Ldetail). Code 0xF6 + 2 * k + shade, k = 1/8 m bins from the
@ line. render.c nm_seg_px is the reference.
.Lfringe:
    ldr     r8, [sp, #8 + RS_B]
    mov     r9, r0, lsr #1
    mul     r8, r9, r8
    ldr     r9, [sp, #8 + RS_A]
    adds    r8, r8, r9
    rsbmi   r8, r8, #0
    sub     r12, r12, #0xF6
    orr     r9, r12, #1
    and     r12, r12, #1
    cmp     r8, r9, lsl #16
    movge   r12, r12, lsl #1
    addge   r12, r12, #0xF3
    bge     .Ldash
    ldr     r9, =nm_pal8
    add     r12, r9, r12, lsl #1
    ldrb    r12, [r12, #13]             @ asphalt (13) or shaded asphalt (15)
    pop     {r8, r9}
    bx      lr

    .ltorg
