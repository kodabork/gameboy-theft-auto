@ New map ground (NEWMAP builds): all the street, lot, lawn and water pixels of a frame, row by row (v3.6).
@ void nm_ground(const NmGround *g). render.c nm_ground and nm_run are the reference (the PC build draws with them).
@
@ 1. cols_ (the columns' limits left by the walls) becomes the first row's mask of ground columns and, for every row, a
@    list of the columns that start or stop being ground there. A link is one byte: column + 1, or column + 129 for a
@    column that stops at a low wall. The links of the first kind take the place of cols_.gfl, which nobody needs any more.
@ 2. Rows from the top down. Near rows go in pairs that share their samples. A mask that changes gives a new list of runs;
@    most rows take the last one again. A column that is ground in one row of a pair only is drawn in both, then the
@    wall's pixel is put back.
@ 3. A run goes from map cell to map cell (2, 4 or 8 m). A road piece's numbers are worked out once a frame (.Lmiss, the
@    cache in the stack frame), as its lateral and lengthwise positions are linear in depth and in the column.
@
@ In the pixel loops: r0 this pixel, r1 the run's end, r2 r3 its place in the cell (1 m = 1 << 20), r4 r5 their steps,
@ r7 lat, r8 its step, r9 the zone table (middle), r10 r11 the cell's corner (r10 bits 0..2: its size in 2 m), r12 lr
@ scratch, r6 the fog in single rows, scratch in pairs. A pixel has left its cell when r2 or r3 (unsigned) reaches the
@ size: one cmp/cmpcc pair tests both, and the end of the run. Mode 4 video memory doubles byte stores across a halfword.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global nm_ground
    .type nm_ground, %function
    .global nm_gr_rows, nm_gr_toggles, nm_gr_pair, nm_gr_run, nm_gr_edge, nm_gr_piece, nm_gr_single

    .equ F_U0, 0                        @ this row: the map point at column 0 and its step per column
    .equ F_V0, 4
    .equ F_SU, 8
    .equ F_SV, 12
    .equ F_ROW, 16                      @ its first pixel
    .equ F_LV, 20                       @ where a cache entry has the zone table for this distance
    .equ F_Z, 24                        @ its depth
    .equ F_K, 28                        @ pairs: (depth of the row below - z) / z, 1 / 2^20; single rows: the fog, in both bytes
    .equ F_SEG, 32                      @ number << 17 of the road piece in r7-r9; + 1: r7 is not of this pixel (background or a gap came after it); 2: none
    .equ F_RUNP, 36                     @ the last byte used of the run list
    .equ F_LATC, 40                     @ the piece in r7-r9: lat under the camera, lat at column 0, lon there, lon per half column
    .equ F_LAT0, 44
    .equ F_LON0, 48
    .equ F_DLON, 52
    .equ F_CU, 56                       @ from NmGround: cu cv du0 dv0 ddu ddv
    .equ F_DU0, 64
    .equ F_BOTTOM, 80
    .equ F_DIRTY, 84                    @ bit 0: the run list is out of date; bit 1: a frame with gaps (gtog)
    .equ F_Y, 88                        @ the next row, its first pixel, its depth in row_z
    .equ F_NEXT, 92
    .equ F_RZ, 96
    .equ F_KEEPE, 100                   @ end of the wall pixels to put back (nm_keep), or 0
    .equ F_GAP, 104
    .equ F_TMP, 108
    .equ F_M, 112                       @ this row's ground columns, 4 words
    .equ F_A, 128                       @ ... and those of either row of a pair
    .equ F_T, 144
    .equ F_SB, 0xF0                     @ the colours beside the piece (its zone codes 0xF0 lat >= 0, 0xF1 lat < 0), then
                                        @ those of the dashes, 0xF2..0xF5 on, + 4 off
    .equ F_CACHE, 0x100                 @ 8 road pieces x 48 bytes: number << 17 | side colours, latc, LU, LX, lonc, MU, MX, -,
    .equ F_ZT, 32                       @ zone tables for far, mid, near and near rows past FRINGE_Z
    .equ F_HEAD, 0x280                  @ per row: the first of the columns that start or stop there
    .equ F_RUNS, 0x320                  @ first column, end column, ..., 255
    .equ F_COVER, 0x39C                 @ the columns that cars will hide (nm_cover, render.c street_cover)
    .equ F_END, 0x3AC                   @ the first row not to draw; F_BOTTOM is the next row where a cover starts or stops
    .equ FRAME, 0x3B4

    .macro local_xy shift, width        @ r2, r3 on the map -> the cell's corner and size in r10, r11; r2, r3 in the cell
    mov     r10, r2, lsr #\shift
    mov     r11, r3, lsr #\shift
    sub     r2, r2, r10, lsl #\shift
    sub     r3, r3, r11, lsl #\shift
    mov     r10, r10, lsl #\shift
    mov     r11, r11, lsl #\shift
    orr     r10, r10, #\width
    .endm

@ const u32 *cols_clear(const u32 *col, const u32 *end, u32 front): the first column (col_wiz) where a wall is nearer
@ than front or a rail stands, or end (street_cover; col < end)
    .global cols_clear
cols_clear:
1:  ldr     r3, [r0], #4
    cmp     r2, r3
    tsths   r3, #256
    subne   r0, r0, #4
    bxne    lr
    cmp     r0, r1
    bne     1b
    bx      lr
nm_ground:
    push    {r4-r11, lr}
    sub     sp, sp, #FRAME
    ldmia   r0, {r1-r12}                @ cu cv du0 dv0 ddu ddv, cols_, first row, bottom, page, row_z, gtog or 0
    add     r0, sp, #F_CU
    stmia   r0, {r1-r6}
    str     r12, [sp, #F_GAP]
    cmp     r12, #0
    mov     r0, #1
    movne   r0, #3
    str     r0, [sp, #F_DIRTY]
    str     r9, [sp, #F_END]
    str     r8, [sp, #F_BOTTOM]         @ look at the covers before the first row
    rsb     r0, r8, r8, lsl #4
    add     r10, r10, r0, lsl #4        @ + first row * 240
    add     r11, r11, r8, lsl #1
    str     r8, [sp, #F_Y]
    str     r10, [sp, #F_NEXT]
    str     r11, [sp, #F_RZ]
    mov     r0, r7
    mov     r1, r8
    @ ---- the columns' limits (render.c draw_ground has the rules). r0 ymax, r1 first row, r2 the rows' lists, r3 + id its
    @ link, r4 columns done = this column's id, r5 the mask (new columns come in at the top), r6 four open columns,
    @ r7 r8 four columns' limits, r10 the column at which this mask word is full, r11 where it goes
    add     r2, sp, #F_HEAD
    mov     r4, #0
    str     r4, [sp, #F_KEEPE]
    mov     r5, r4
    mov     r6, r4
    mov     r7, r4
    mov     r8, r4
    mov     r9, r4
    mov     r10, r4
    mov     r11, r4
    mov     r12, r2
    .rept 5
    stmia   r12!, {r4-r11}
    .endr
    add     r3, r0, #119
    ldr     r6, =0xA0A0A0A0
    mov     r10, #32
    add     r11, sp, #F_M
.Lcols:
    ldr     r7, [r0], #4
    mov     r5, r5, lsr #4
    cmp     r7, r6
    bne     .Lcol4
    orr     r5, r5, #0xF0000000         @ no wall: ground from the first row
    add     r4, r4, #4
.Lcolsn:
    cmp     r4, r10
    bne     .Lcols
    cmp     r4, #120
    moveq   r5, r5, lsr #8
    str     r5, [r11], #4
    beq     .Lcolsdone
    add     r10, r10, #32
    cmp     r10, #120
    movhi   r10, #120
    b       .Lcols
.Lcol4:
    ldr     r8, [r0, #116]              @ gfl: the first row of ground below the nearest wall
    .rept 4
    add     r4, r4, #1
    and     lr, r7, #255
    and     r9, r8, #255
    cmp     r9, r1
    movlo   r9, r1
    cmp     lr, r1
    blhi    .Llow                       @ ground above it as well
    cmp     r9, #160
    ldrblo  r12, [r2, r9]
    strblo  r4, [r2, r9]
    strblo  r12, [r3, r4]
    mov     r7, r7, lsr #8
    mov     r8, r8, lsr #8
    .endr
    b       .Lcolsn
.Llow:                                  @ ground from the first row down to ymax: a low wall, or none
    ands    r12, r4, #3
    moveq   r12, #4
    mov     r6, #0x08000000
    orr     r5, r5, r6, lsl r12
    ldr     r6, =0xA0A0A0A0
    and     r12, r7, #255
    cmp     r12, r9
    movhs   r9, #160                    @ every row
    bxhs    lr
    add     r4, r4, #128
    str     r10, [sp, #F_TMP]
    ldrb    r10, [r2, r12]
    strb    r4, [r2, r12]
    strb    r10, [r3, r4]
    ldr     r10, [sp, #F_TMP]
    sub     r4, r4, #128
    bx      lr
.Lcolsdone:
    mvn     r12, #0                     @ an empty cache
    add     lr, sp, #F_CACHE
    mov     r4, #8
1:  str     r12, [lr], #48
    subs    r4, r4, #1
    bne     1b
    ldr     r4, =nm_pal8+8              @ the dashes' colours
    add     lr, sp, #F_SB+2
    mov     r5, #4
1:  ldrh    r12, [r4], #2
    strh    r12, [lr], #2
    subs    r5, r5, #1
    bne     1b

@ ---- rows. r5 dirty, r6 the row, r7 its first pixel, r8 -> its depth, r10 the depth
nm_gr_rows:
.Lrow:
    add     lr, sp, #F_BOTTOM
    ldmia   lr, {r4-r8}
    cmp     r6, r4
    bhs     .Lend
    add     r9, sp, r6
    ldrh    r10, [r8]
    ldrb    r12, [r9, #F_HEAD]
    orr     lr, r5, r12
    cmp     r10, #448
    cmplo   r6, #159
    bhs     .Lsrow
    ldrb    r11, [r9, #F_HEAD+1]
    orrs    lr, lr, r11
    bne     .Lptog
.Lpgo:                                  @ a pair of rows
    ldrb    r5, [sp, #F_RUNS]
    ldrh    r3, [r8, #2]
    add     r0, r6, #2
    add     r1, r7, #480
    add     r2, r8, #4
    add     lr, sp, #F_Y
    stmia   lr, {r0-r2}
    cmp     r5, #255
    beq     .Lrow                       @ no ground in either
    ldr     lr, =div_recip
    ldr     lr, [lr, r10, lsl #2]
    sub     r3, r3, r10
    mov     lr, lr, lsr #12
    mul     r11, lr, r3
    cmp     r10, #192                   @ FRINGE_Z
    movlo   r9, #F_ZT+8
    movhs   r9, #F_ZT+12
    mov     r12, #2
    add     lr, sp, #F_ROW
    stmia   lr, {r7, r9, r10, r11, r12}
    mov     r12, r5
    add     lr, sp, #F_CU
    ldmia   lr, {r0-r5}
    mla     r0, r2, r10, r0
    mla     r1, r3, r10, r1
    mul     r4, r10, r4
    mul     r5, r10, r5
    stmia   sp, {r0, r1, r4, r5}
    add     r6, sp, #F_RUNS
    ldrb    lr, [r6, #1]!
    str     r6, [sp, #F_RUNP]
    mla     r2, r4, r12, r0
    mla     r3, r5, r12, r1
    add     r1, r7, lr, lsl #1
    add     r0, r7, r12, lsl #1
    b       .Lplook
.Lprunend:
    ldr     r6, [sp, #F_RUNP]
    ldrb    r12, [r6, #1]!
    cmp     r12, #255
    beq     .Lprowdone
    ldrb    lr, [r6, #1]!
    str     r6, [sp, #F_RUNP]
    ldr     r2, [sp, #F_SEG]            @ r7 is of the last run's end
    orr     r2, r2, #1
    str     r2, [sp, #F_SEG]
    ldmia   sp, {r2-r6}
    mla     r2, r4, r12, r2
    mla     r3, r5, r12, r3
    add     r1, r6, lr, lsl #1
    add     r0, r6, r12, lsl #1
    b       .Lplook
.Lprowdone:
    ldr     r3, [sp, #F_KEEPE]
    cmp     r3, #0
    beq     .Lrow
    ldr     r7, [sp, #F_ROW]            @ the wall's pixels go back
    ldr     r4, =nm_keep
1:  ldr     r0, [r4], #4
    mov     r1, r0, lsr #16
    strh    r0, [r7, r1]
    cmp     r4, r3
    bne     1b
    mov     r3, #0
    str     r3, [sp, #F_KEEPE]
    b       .Lrow

.Lsrow:                                 @ a single row
    cmp     lr, #0
    bne     .Lstog
.Lsgo:
    ldrb    r5, [sp, #F_RUNS]
    add     r0, r6, #1
    add     r1, r7, #240
    add     r2, r8, #2
    add     lr, sp, #F_Y
    stmia   lr, {r0-r2}
    cmp     r5, #255
    beq     .Lrow
    mov     r3, r10, lsr #5
    ldr     lr, =fogpair
    ldrb    r11, [lr, r3, lsl #2]
    orr     r11, r11, r11, lsl #8
    cmp     r10, #640
    movlo   r9, #F_ZT+4
    movhs   r9, #F_ZT
    mov     r12, #2
    add     lr, sp, #F_ROW
    stmia   lr, {r7, r9, r10, r11, r12}
    mov     r6, r11
    mov     r12, r5
    add     lr, sp, #F_CU
    ldmia   lr, {r0-r5}
    mla     r0, r2, r10, r0
    mla     r1, r3, r10, r1
    mul     r4, r10, r4
    mul     r5, r10, r5
    stmia   sp, {r0, r1, r4, r5}
    add     r9, sp, #F_RUNS
    ldrb    lr, [r9, #1]!
    str     r9, [sp, #F_RUNP]
    mla     r2, r4, r12, r0
    mla     r3, r5, r12, r1
    add     r1, r7, lr, lsl #1
    add     r0, r7, r12, lsl #1
    b       .Lslook
.Lsrunend:
    ldr     r10, [sp, #F_RUNP]
    ldrb    r12, [r10, #1]!
    cmp     r12, #255
    beq     .Lrow
    ldrb    lr, [r10, #1]!
    str     r10, [sp, #F_RUNP]
    ldr     r2, [sp, #F_SEG]
    orr     r2, r2, #1
    str     r2, [sp, #F_SEG]
    ldmia   sp, {r2-r5}
    ldr     r1, [sp, #F_ROW]
    mla     r2, r4, r12, r2
    mla     r3, r5, r12, r3
    add     r0, r1, r12, lsl #1
    add     r1, r1, lr, lsl #1
    b       .Lslook

.Lend:                                  @ r6 = the row: all done, or time to look at the covers
    ldr     r4, [sp, #F_END]
    cmp     r6, r4
    bhs     .Lover
    orr     r5, r5, #1                  @ (a new list of runs)
    str     r5, [sp, #F_DIRTY]
    mov     r0, #0
    mov     r1, #0
    mov     r2, #0
    mov     r3, #0
    ldr     r8, =nm_cover
    ldr     r9, [r8], #4
1:  subs    r9, r9, #1
    bmi     3f
    ldmia   r8!, {r10, r11}             @ rows r10 to r11 - 1; pairs of rows: the last one is left out
    sub     r11, r11, #1
    cmp     r6, r11
    bhs     2f
    cmp     r6, r10
    movlo   r11, r10
    cmp     r11, r4
    movlo   r4, r11                     @ the next row to look again
    cmp     r11, r10
    beq     2f                          @ (starts further down)
    ldmia   r8, {r10-r12, lr}
    orr     r0, r0, r10
    orr     r1, r1, r11
    orr     r2, r2, r12
    orr     r3, r3, lr
2:  add     r8, r8, #16
    b       1b
3:  add     lr, sp, #F_COVER
    stmia   lr, {r0-r3}
    str     r4, [sp, #F_BOTTOM]
    b       .Lrow
.Lover:
    tst     r5, #2
    beq     2f
    ldr     r0, [sp, #F_GAP]            @ a frame with gaps: leave no flips behind in the rows nobody drew
    add     r0, r0, r6, lsl #4
    mov     r1, #0
    mov     r2, #0
    mov     r3, #0
    mov     r4, #0
1:  stmia   r0!, {r1-r4}
    add     r6, r6, #1
    cmp     r6, #160
    bls     1b
2:  add     sp, sp, #FRAME
    pop     {r4-r11, lr}
    bx      lr
    .ltorg

@ ---- columns that start or stop being ground. All of this keeps r6 r7 r8 r10
nm_gr_toggles:
.Lflip:                                 @ flip the columns of list r12 in the mask at r3 (keeps r5, r11)
    cmp     r12, #0
    bxeq    lr
    ldr     r9, =cols_+119
    mov     r4, #1
1:  sub     r0, r12, #1
    ldrb    r12, [r9, r12]
    and     r1, r0, #0x60
    and     r0, r0, #31
    ldr     r2, [r3, r1, lsr #3]
    eor     r2, r2, r4, lsl r0
    str     r2, [r3, r1, lsr #3]
    cmp     r12, #0
    bne     1b
    bx      lr
.Lgaprow:                               @ gap frames: flip row r0's columns in the mask at r3 (keeps r5, r11), clear them in gtog
    ldr     r1, [sp, #F_GAP]
    add     r0, r1, r0, lsl #4
    ldmia   r0, {r1, r2, r4, r9}
    ldr     r12, [r3]
    eor     r12, r12, r1
    str     r12, [r3]
    ldr     r12, [r3, #4]
    eor     r12, r12, r2
    str     r12, [r3, #4]
    ldr     r12, [r3, #8]
    eor     r12, r12, r4
    str     r12, [r3, #8]
    ldr     r12, [r3, #12]
    eor     r12, r12, r9
    str     r12, [r3, #12]
    mov     r1, #0
    mov     r2, #0
    mov     r4, #0
    mov     r9, #0
    stmia   r0, {r1, r2, r4, r9}
    bx      lr

.Lstog:
    add     r3, sp, #F_M
    bl      .Lflip
    tst     r5, #2
    beq     1f
    mov     r0, r6
    add     r3, sp, #F_M
    bl      .Lgaprow
1:  and     r5, r5, #2
    str     r5, [sp, #F_DIRTY]
    add     r9, sp, #F_M
    bl      .Lbuild
    b       .Lsgo

    .macro keep1                        @ column r0 changes between the two rows of a pair: r4 1, r3 -> nm_keep, r5 dirty
    mov     r1, r0, lsr #5
    add     r1, sp, r1, lsl #2
    and     r12, r0, #31
    mov     r12, r4, lsl r12
    ldr     r2, [r1, #F_M]
    mov     r0, r0, lsl #1
    tst     r2, r12
    eor     r2, r2, r12
    str     r2, [r1, #F_M]
    addne   r0, r0, #240                @ ground above, wall below: that is the pixel to keep, and the next row is without it
    orrne   r5, r5, #1
    ldr     r2, [r1, #F_A]
    orr     r2, r2, r12
    str     r2, [r1, #F_A]
    ldrh    r2, [r7, r0]
    orr     r0, r2, r0, lsl #16
    str     r0, [r3], #4
    .endm
.Lptog:                                 @ r12, r11: the lists of this row and the one below
    add     r3, sp, #F_M
    bl      .Lflip
    tst     r5, #2
    bne     .Lpgap
    cmp     r11, #0
    beq     .Lpsame
    add     r9, sp, #F_M
    ldmia   r9!, {r0-r3}
    stmia   r9, {r0-r3}                 @ F_A
    ldr     r3, =nm_keep
    ldr     r9, =cols_+119
    mov     r4, #1
    mov     r5, #0
1:  sub     r0, r11, #1
    ldrb    r11, [r9, r11]
    and     r0, r0, #127
    keep1
    cmp     r11, #0
    bne     1b
.Lpkept:
    str     r3, [sp, #F_KEEPE]
    str     r5, [sp, #F_DIRTY]
    add     r9, sp, #F_A
    bl      .Lbuild
    b       .Lpgo
.Lpsame:
    str     r11, [sp, #F_DIRTY]         @ 0
    add     r9, sp, #F_M
    bl      .Lbuild
    b       .Lpgo
.Lpgap:                                 @ gap frames: a column can be in gtog and in the lists, and must then stay as it is
    mov     r0, r6
    add     r3, sp, #F_M
    bl      .Lgaprow
    add     r3, sp, #F_T
    mov     r0, #0
    str     r0, [r3]
    str     r0, [r3, #4]
    str     r0, [r3, #8]
    str     r0, [r3, #12]
    mov     r12, r11
    bl      .Lflip
    add     r0, r6, #1
    bl      .Lgaprow
    add     r9, sp, #F_M
    ldmia   r9!, {r0-r3}
    stmia   r9, {r0-r3}
    ldr     r3, =nm_keep
    mov     r4, #1
    mov     r5, #2
    mov     r9, #0
2:  add     r0, sp, r9
    ldr     r11, [r0, #F_T]
    cmp     r11, #0
    beq     4f
3:  rsb     r0, r11, #0
    and     r0, r0, r11
    eor     r11, r11, r0
    ldr     r1, =0x077CB531
    mul     r2, r1, r0
    adr     r1, .Lctz
    ldrb    r0, [r1, r2, lsr #27]
    add     r0, r0, r9, lsl #3
    keep1
    cmp     r11, #0
    bne     3b
4:  add     r9, r9, #4
    cmp     r9, #16
    bne     2b
    ldr     r1, =nm_keep
    cmp     r3, r1
    moveq   r3, #0
    b       .Lpkept

    .macro edges reg, base              @ the numbers of the word's set bits
    cmp     \reg, #0
    beq     2f
1:  rsb     r12, \reg, #0
    and     r12, r12, \reg
    eors    \reg, \reg, r12
    mul     r11, r9, r12
    ldrb    r12, [r4, r11, lsr #27]
    .if \base
    add     r12, r12, #\base
    .endif
    strb    r12, [r5], #1
    bne     1b
2:
    .endm
.Lbuild:                                @ the run list of the mask at r9
    ldmia   r9, {r0-r3}
    add     r9, sp, #F_COVER
    ldmia   r9, {r4, r5, r9, r12}
    bic     r0, r0, r4
    bic     r1, r1, r5
    bic     r2, r2, r9
    bic     r3, r3, r12
    eor     r3, r3, r3, lsl #1          @ columns unlike the one before: where runs start and end
    eor     r3, r3, r2, lsr #31
    eor     r2, r2, r2, lsl #1
    eor     r2, r2, r1, lsr #31
    eor     r1, r1, r1, lsl #1
    eor     r1, r1, r0, lsr #31
    eor     r0, r0, r0, lsl #1
    add     r5, sp, #F_RUNS
    ldr     r9, =0x077CB531
    adr     r4, .Lctz
    edges   r0, 0
    edges   r1, 32
    edges   r2, 64
    edges   r3, 96
    mov     r12, #255
    strb    r12, [r5]
    bx      lr
.Lctz:                                  @ which bit (de Bruijn)
    .byte 0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8
    .byte 31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9
    .ltorg

@ ---- the cell under a pixel, for pairs (p) and single rows (s)
    .macro lookup k
.L\k\()chk:                             @ the next pixel is in another cell, or the run is over
    cmp     r0, r1
    bhs     .L\k\()runend
    bic     r10, r10, #7
    add     r2, r2, r10
    add     r3, r3, r11
.L\k\()look:                            @ r2, r3: its place on the map
    cmp     r2, #0xC0000000
    cmpcc   r3, #0xC0000000
    bcs     .L\k\()water
    mov     lr, r3, lsr #23             @ the 8 m tile: bit 15 one road piece, else four squares
    add     lr, lr, lr, lsl #1
    ldr     r12, =nm_blob+NM_OFF_GROUND_INDEX
    add     lr, r12, lr, lsl #8
    add     lr, lr, r2, lsr #23
    add     lr, lr, r2, lsr #23
    ldrh    lr, [lr]
    add     r12, r12, #0x48000
    movs    lr, lr, lsl #17
    bcs     .L\k\()whole
    add     r12, r12, lr, lsr #14       @ its 4 m square (v3.15.1)
    and     lr, r3, #0x00400000
    add     r12, r12, lr, lsr #20
    and     lr, r2, #0x00400000
    add     r12, r12, lr, lsr #21
    ldrh    r12, [r12]
    movs    r12, r12, lsl #17
    bcs     .L\k\()quad                 @ bit 15: the same road piece in all of it
    ldr     lr, =nm_blob+NM_OFF_GROUND_QUADS
    add     r12, lr, r12, lsr #14
    tst     r3, #0x00200000
    addne   r12, r12, #4
    tst     r2, #0x00200000
    addne   r12, r12, #2
    ldrh    r12, [r12]
    movs    r12, r12, lsl #17
    bcs     .L\k\()bg                   @ bit 15: background, its colour in the low byte
    local_xy 21, 1
.L\k\()road:                            @ r12: the road piece's number << 17
    ldr     lr, [sp, #F_SEG]
    cmp     r12, lr
    bne     .L\k\()other
    .endm

    .macro cells k                      @ the rarer ends of the look-up
.L\k\()quad:
    local_xy 22, 2
    b       .L\k\()road
.L\k\()whole:
    mov     r12, lr
    local_xy 23, 4
    b       .L\k\()road
.L\k\()water:                           @ off the map
    ldr     lr, =nm_pal8
    ldrb    r12, [lr, #1]
    mov     r12, r12, lsl #17
.L\k\()bg:
    local_xy 21, 1
    ldr     lr, [sp, #F_SEG]
    orr     lr, lr, #1
    str     lr, [sp, #F_SEG]
    .ifc \k, p
    mov     lr, r12, lsr #17
1:  strb    lr, [r0, #240]
    .else
    add     lr, r6, r12, lsr #17
1:
    .endif
    strb    lr, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #0x200000
    cmpcc   r3, #0x200000
    cmpcc   r0, r1
    bcc     1b
    b       .L\k\()chk
.L\k\()back:                            @ the same piece as before the background: r8 and r9 are still right
    str     r12, [sp, #F_SEG]
    ldr     lr, [sp, #F_ROW]
    ldr     r12, [sp, #F_LAT0]
    sub     lr, r0, lr
    mov     lr, lr, lsr #1
    mla     r7, r8, lr, r12
    b       .L\k\()wide
.L\k\()other:                           @ another road piece (render.c nm_seg_setup)
    eor     lr, lr, r12
    cmp     lr, #1
    beq     .L\k\()back
    str     r12, [sp, #F_SEG]
    and     r9, r12, #7 << 17
    mov     r9, r9, lsr #13
    add     r9, r9, r9, lsl #1
    add     r9, r9, sp
    ldr     r7, [r9, #F_CACHE]!
    eor     r8, r7, r12
    cmp     r8, #0x20000
    blhs    .Lmiss
    strh    r7, [sp, #F_SB]
    ldr     r12, [sp, #F_Z]
    ldmib   r9, {r4, r5, r7}            @ latc, LU, LX
    .ifc \k, p
    str     r4, [sp, #F_LATC]
    .endif
    mul     r8, r5, r12
    add     r4, r4, r8, asr #2          @ lat at column 0
    str     r4, [sp, #F_LAT0]
    mul     r8, r7, r12
    mov     r8, r8, asr #9              @ per column
    ldr     lr, [sp, #F_ROW]
    sub     lr, r0, lr
    mov     lr, lr, lsr #1
    mla     r7, r8, lr, r4              @ at this pixel
    add     lr, r9, #16
    ldmia   lr, {r4, r5, lr}            @ lonc, MU, MX
    mul     r5, r12, r5
    add     r4, r4, r5, asr #2
    mul     r5, lr, r12
    mov     r5, r5, asr #10
    str     r4, [sp, #F_LON0]
    str     r5, [sp, #F_DLON]
    ldr     lr, [sp, #F_LV]
    ldr     r9, [r9, lr]
    add     lr, sp, #F_SU
    ldmia   lr, {r4, r5}
    b       .L\k\()wide
    .endm

@ ---- pairs of rows: one sample for two pixels in each row
nm_gr_pair:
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
    lookup  p
.Lpwide:                                @ do the next eight samples, and the one after, lie in this cell and in the run?
    add     r12, r2, r4, lsl #3
    add     lr, r3, r5, lsl #3
    cmp     r12, r10, lsl #21
    cmpcc   lr, r10, lsl #21
    add     r12, r0, #16
    cmpcc   r12, r1
    bcs     .Lpair4
    @ One zone from here to the ninth (the zone numbers are 1024 bytes on, make_zones.c)?
    add     lr, r7, #0x2000000
    add     r12, lr, r8, lsl #3
    ldrb    lr, [r9, lr, asr #15]
    ldrb    r12, [r9, r12, asr #15]
    cmp     lr, r12
    beq     .Lrun
.Lmixed:
    .rept 8
    ldrb    r12, [r9, r7, asr #15]
    cmp     r12, #0x80
    blhs    .Ldetail
    strb    r12, [r0, #240]
    strb    r12, [r0], #2
    add     r7, r7, r8
    .endr
    add     r2, r2, r4, lsl #3
    add     r3, r3, r5, lsl #3
    b       .Lpwide

@ Eight columns of one colour, then on while the next eight stay in the zone, the cell and the run (v2.30)
    .macro runtail
    add     r7, r7, r8, lsl #3
    add     r2, r2, r4, lsl #3
    add     r3, r3, r5, lsl #3
    add     lr, r2, r4, lsl #3
    cmp     lr, r10, lsl #21
    add     lr, r3, r5, lsl #3
    cmpcc   lr, r10, lsl #21
    add     lr, r0, #16
    cmpcc   lr, r1
    bcs     .Lpair4
    add     lr, r7, #0x2000000
    add     lr, lr, r8, lsl #3
    ldrb    lr, [r9, lr, asr #15]
    cmp     lr, r12
    beq     1b
    b       .Lmixed
    .endm
nm_gr_run:
.Lrun:
    ldrb    r6, [r9, r7, asr #15]
    cmp     r6, #0x80
    bhs     3f
2:  orr     r6, r6, r6, lsl #8
    tst     r0, #2
    orr     r6, r6, r6, lsl #16
    bne     4f
1:  .rept 4
    str     r6, [r0, #240]
    str     r6, [r0], #4
    .endr
    runtail
3:  cmp     r6, #0xF0                   @ beside the street: one colour as well
    blo     .Lmixed
    cmp     r6, #0xF2
    bhs     .Lmixed                     @ dashes: pixel by pixel
    ldrb    r6, [sp, r6]
    b       2b
4:                                      @ from an odd column
1:  strh    r6, [r0, #240]
    strh    r6, [r0], #2
    .rept 3
    str     r6, [r0, #240]
    str     r6, [r0], #4
    .endr
    strh    r6, [r0, #240]
    strh    r6, [r0], #2
    runtail

@ A sample on a zone code >= 0x80 (r12): the colours beside the street, dashes and fringes give their colour in r12.
@ On an edge (bit 7, nmzones.h) both pixels take a sample of their own, and so do the two in the row below, whose lat
@ is (lat - latc) * F_K further; one on a code >= 0xF0 takes the centre's colour (below: that of the pixel above it).
nm_gr_edge:
.Ldetail:
    cmp     r12, #0xF0
    blo     .Ledge
    cmp     r12, #0xF2
    ldrblo  r12, [sp, r12]
    bxlo    lr
    cmp     r12, #0xF6
    bhs     .Lfringe
.Ldash:                                 @ 8 m on, 8 m off along the street
    str     r11, [sp, #F_TMP]
    ldr     r6, [sp, #F_ROW]
    ldr     r11, [sp, #F_DLON]
    sub     r6, r0, r6
    mul     r6, r11, r6
    ldr     r11, [sp, #F_LON0]
    add     r6, r6, r11
    ldr     r11, [sp, #F_TMP]
    tst     r6, #0x800000
    addne   r12, r12, #4
    ldrb    r12, [sp, r12]
    bx      lr
.Lfringe:                               @ beside a lane line (0xF6 + 2 k + shade, k = 1/8 m from it): the line when it lies
    ldr     r6, [sp, #F_LATC]           @ within one row's change of lat, or it would break into dots; else asphalt
    str     r11, [sp, #F_TMP]
    ldr     r11, [sp, #F_K]
    sub     r6, r7, r6
    mov     r6, r6, asr #14
    mul     r6, r11, r6
    movs    r6, r6, asr #6
    rsbmi   r6, r6, #0
    sub     r12, r12, #0xF6
    orr     r11, r12, #1
    and     r12, r12, #1
    cmp     r6, r11, lsl #16
    ldr     r11, [sp, #F_TMP]
    mov     r12, r12, lsl #1
    addlt   r12, r12, #0xF7
    ldrblt  r12, [sp, r12]
    bxlt    lr
    add     r12, r12, #0xF3
    b       .Ldash
.Ledge:
    push    {r2, r3}
    ldr     r6, [sp, #8+F_LATC]
    ldr     r2, [sp, #8+F_K]
    sub     r6, r7, r6
    mov     r6, r6, asr #14
    mul     r3, r2, r6
    add     r6, r7, r3, asr #6          @ lat in the row below
    sub     r2, r7, r8, asr #2
    ldrb    r2, [r9, r2, asr #15]
    add     r3, r7, r8, asr #2
    ldrb    r3, [r9, r3, asr #15]
    orr     r2, r2, r3, lsl #8
    sub     r3, r6, r8, asr #2
    ldrb    r3, [r9, r3, asr #15]
    orr     r2, r2, r3, lsl #16
    add     r3, r6, r8, asr #2
    ldrb    r3, [r9, r3, asr #15]
    orr     r2, r2, r3, lsl #24
    ldr     r6, =0x80808080
    and     r3, r2, r2, lsl #1          @ any of the four >= 0xF0?
    and     r3, r3, r3, lsl #2
    tst     r3, r6
    bne     2f
1:  bic     r2, r2, r6
    mov     r3, r2, lsr #16
    strh    r3, [r0, #240]
    strh    r2, [r0], #2
    pop     {r2, r3}
    add     pc, lr, #8                  @ past the two byte stores
2:  and     r3, r2, #0xFF
    cmp     r3, #0xF0
    bichs   r2, r2, #0xFF
    orrhs   r2, r2, r12
    and     r3, r2, #0xFF00
    cmp     r3, #0xF000
    bichs   r2, r2, #0xFF00
    orrhs   r2, r2, r12, lsl #8
    and     r3, r2, #0xFF0000
    cmp     r3, #0xF00000
    andhs   r3, r2, #0xFF
    bichs   r2, r2, #0xFF0000
    orrhs   r2, r2, r3, lsl #16
    cmp     r2, #0xF0000000
    andhs   r3, r2, #0xFF00
    bichs   r2, r2, #0xFF000000
    orrhs   r2, r2, r3, lsl #16
    b       1b
    .ltorg

nm_gr_piece:
    cells   p

.Lmiss:                                 @ the first look at road piece r12 >> 17 this frame: its numbers into the cache entry r9.
    push    {r0-r3, r6, r10-r12, lr}    @ Returns its first word in r7; r4, r5, r8 are lost
    ldr     r0, =nm_blob+NM_OFF_SEGS
    add     r0, r0, r12, lsr #13
    ldmia   r0, {r1-r4}                 @ middle, direction, class (top byte), sides and length up to it
    ldr     r5, =nm_pal8
    and     r6, r4, #7
    ldrb    r6, [r5, r6]
    mov     r7, r4, lsr #8
    and     r7, r7, #7
    ldrb    r7, [r5, r7]
    orr     r7, r7, r6, lsl #8
    orr     r7, r7, r12
    str     r7, [r9]
    ldr     r5, =nm_blob+NM_OFF_SEG_X
    add     r5, r5, r12, lsr #16
    ldrh    r5, [r5]                    @ in a building's shadow: its own tables, else its class's
    cmp     r5, #0
    moveq   r5, r3, lsr #24
    addeq   r5, r5, #NM_N_ZVAR+1
    ldr     r6, =nm_zones
    add     r6, r6, r5, lsl #4
    ldmia   r6, {r5, r8, r10, r11}
    add     r5, r5, r6
    add     r8, r8, r6
    add     r10, r10, r6
    add     r11, r11, r6
    add     r0, r9, #F_ZT
    stmia   r0, {r5, r8, r10, r11}
    ldr     r10, [sp, #36+F_CU]
    ldr     r11, [sp, #36+F_CU+4]
    sub     r10, r10, r1, lsl #16       @ the camera from the middle
    mov     r1, r1, lsr #16
    sub     r11, r11, r1, lsl #16
    mov     r0, r2, lsl #16
    mov     r0, r0, asr #16             @ tx
    mov     r1, r2, asr #16             @ ty
    rsb     r2, r1, #0
    mov     r4, r4, lsr #16
    smull   r3, r5, r10, r2
    smlal   r3, r5, r11, r0
    mov     r3, r3, lsr #14
    orr     r3, r3, r5, lsl #18
    str     r3, [r9, #4]                @ latc
    smull   r3, r5, r10, r0
    smlal   r3, r5, r11, r1
    mov     r3, r3, lsr #14
    orr     r3, r3, r5, lsl #18
    add     r3, r3, r4, lsl #16
    str     r3, [r9, #16]               @ lonc
    add     r3, sp, #36+F_DU0
    ldmia   r3, {r3-r6}                 @ du0 dv0 ddu ddv
    mul     r8, r3, r2
    mla     r8, r4, r0, r8
    mov     r8, r8, asr #12
    str     r8, [r9, #8]                @ LU
    mul     r8, r5, r2
    mla     r8, r6, r0, r8
    mov     r8, r8, asr #5
    str     r8, [r9, #12]               @ LX
    mul     r8, r3, r0
    mla     r8, r4, r1, r8
    mov     r8, r8, asr #12
    str     r8, [r9, #20]               @ MU
    mul     r8, r5, r0
    mla     r8, r6, r1, r8
    mov     r8, r8, asr #5
    str     r8, [r9, #24]               @ MX
    pop     {r0-r3, r6, r10-r12, pc}
    .ltorg

@ ---- single rows (far away): one sample for two pixels, and the haze
nm_gr_single:
.Ls0:
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0x80
    blhs    .Ldet1
    add     r12, r12, r6
    strb    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, r10, lsl #21
    cmpcc   r3, r10, lsl #21
    cmpcc   r0, r1
    bcc     .Ls0
    lookup  s
.Lswide:
    add     r12, r2, r4, lsl #2
    add     lr, r3, r5, lsl #2
    cmp     r12, r10, lsl #21
    cmpcc   lr, r10, lsl #21
    add     r12, r0, #8
    cmpcc   r12, r1
    bcs     .Ls0
    .rept 4
    ldrb    r12, [r9, r7, asr #17]
    cmp     r12, #0x80
    blhs    .Ldet1
    add     r12, r12, r6
    strb    r12, [r0], #2
    add     r7, r7, r8
    .endr
    add     r2, r2, r4, lsl #2
    add     r3, r3, r5, lsl #2
    b       .Lswide
    cells   s

.Ldet1:                                 @ as .Ldetail, for one row
    cmp     r12, #0xF0
    blo     1f
    cmp     r12, #0xF2
    ldrblo  r12, [sp, r12]
    bxlo    lr
    push    {r2, r3}
    ldr     r2, [sp, #8+F_ROW]
    ldr     r3, [sp, #8+F_DLON]
    sub     r2, r0, r2
    mul     r2, r3, r2
    ldr     r3, [sp, #8+F_LON0]
    add     r2, r2, r3
    tst     r2, #0x800000
    pop     {r2, r3}
    addne   r12, r12, #4
    ldrb    r12, [sp, r12]
    bx      lr
1:  push    {r2, r3}
    and     r12, r12, #0x7F
    sub     r2, r7, r8, asr #2
    ldrb    r2, [r9, r2, asr #17]
    cmp     r2, #0xF0
    movhs   r2, r12
    add     r3, r7, r8, asr #2
    ldrb    r3, [r9, r3, asr #17]
    cmp     r3, #0xF0
    movhs   r3, r12
    orr     r2, r2, r3, lsl #8
    bic     r2, r2, #0x8000
    bic     r2, r2, #0x80
    add     r2, r2, r6                  @ the haze, in both bytes
    strh    r2, [r0], #2
    pop     {r2, r3}
    add     pc, lr, #8                  @ past the caller's add and byte store
    .ltorg

    .section .ewram, "aw", %nobits
    .align 2
nm_keep:                                @ the wall pixels under a pair: offset from the row << 16 | colours
    .space 480
