@ Walls, one screen column at a time: everything draw_wall (render.c) needs between a wall's two ends, the same
@ picture as the C version there (kept for the PC build). v3.6: one routine instead of two, and columns are drawn
@ from the bottom up. The ground floor is where a wall's rows are known best (it stands on the ground), so the
@ storeys follow by adding, and the first one in sight need not be looked for.
@
@ Heights are kept as N = (height - camera height) * iz - (80 << 16), so a height's screen row is -(N asr 16).
@ A run of rows of one facade section (parapet, storey, ground floor) samples its texel column at
@ (N of its top edge + (row << 16) + 0x8000) * step >> 32, a line, so it can be walked in either direction.
@
@ void wall_span(const struct WallArgs *)      the argument words are listed at the frame below (render.c pins them)
@ WallTile: shu 0, pixel pointers 8 (light * 16 | fog * 4 | mip). WallStyle: st[4] 0, gr[8] 16, co 48.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2

@ ---- the frame. The first ten words are the loop's registers r4-r12, lr, in that order.
    .equ F_IZ, 4                        @ inverse depth (r5)
    .equ F_IZSTEP, 12
    .equ F_CSTART, 40                   @ the block of 4 columns: its first textured column,
    .equ F_DU, 48                       @   ua * 4, ub - ua, dva * 4, dvb - dva
    .equ F_L4, 60                       @ the wall's length * 4
    .equ F_LO, 64                       @ texels a row * 4 that keep the vertical mip: from, how many, the step's shift
    .equ F_RANGE, 68
    .equ F_SHIFT, 72
    .equ F_FRANGE, 76                   @ the same "how many" for hazy columns (F_RANGE is 0 then)
    .equ F_GTILE, 80                    @ ground-floor tile in use: first texel column, column table, pixels
    .equ F_STILE, 92                    @ storey tile in use: the same, and its height in units
    .equ F_CPIX, 108                    @ parapet tile's pixels, 0 = not looked up yet
    .equ F_TAG, 112                     @ column table row << 8 | offset of the pixel pointer in WallTile
    .equ F_KEY, 116                     @ haze level << 6 of the last column
    .equ F_UB, 120                      @ the last block's end: u, inverse depth, texels a row
    .equ F_C0, 132                      @ first column, u/z there and its step
    .equ F_TS, 144                      @ WallStyle, seed, light * 64 + 8, palette entry of flat hazy walls
    .equ F_SEED, 148
    .equ F_LIGHT, 152
    .equ F_PAL, 156
    .equ F_SAVE, 160                    @ r0-r3 over a new block
    .equ FRAME, 176

    .global wall_span
wall_span:
    push    {r4-r11, lr}
    sub     sp, sp, #FRAME
    add     r1, r0, #40
    ldmia   r1, {r1-r7}                 @ L * 4, uz, uzstep, style, seed, light, palette entry
    str     r1, [sp, #F_L4]
    ldr     r1, [r0]
    add     r12, sp, #F_C0
    stmia   r12, {r1-r7}
    mov     r1, #0
    str     r1, [sp, #F_CSTART]         @ no column is near address 0, no depth is 0
    str     r1, [sp, #F_UB+4]
    str     r1, [sp, #F_KEY]
    str     r1, [sp, #F_TAG]
    ldmia   r0, {r4-r12, lr}
    stmia   sp, {r4-r12, lr}
    b       .Lwcol

@ r4 the column's address in cols_.ymax (cols_.gfl is 120 bytes on), r5 inverse depth, r6 first row of nearer ground
@ (16.16), r7 r8 their steps, r9 page address of row -1 less 2 * r4 | guard rail, r10 col_wiz less 4 * r4,
@ r11 r12 the wall's top and foot against the camera's height (foot: camera height above it), lr the last column's end
.Lwnext:
    ldmia   sp, {r4-r12, lr}
.Lwstep:
    add     r4, r4, #1
    add     r5, r5, r7
    add     r6, r6, r8
    cmp     r4, lr
    bhs     .Lwend
.Lwcol:
    ldrb    r3, [r4]                    @ rows still open: 0..r3-1
    cmp     r3, #0
    beq     .Lwstep
    cmp     r5, #64
    blt     .Lwclampz
    mul     r2, r5, r11
    sub     r2, r2, #0x500000           @ N of the top
    movs    r0, r2, asr #16             @ r0 = -(first row), the first row at least 0
    movpl   r0, #0
    cmn     r0, r3
    ble     .Lwstep                     @ behind nearer walls
    stmia   sp, {r4-r6}
.Lwseen:
    mul     r1, r5, r12
    rsb     r7, r0, #0
    strb    r7, [r4]
    add     lr, r1, #0x500000           @ its foot, or where nearer ground hides it
    cmp     lr, r6
    movgt   lr, r6
    movs    lr, lr, asr #16
    movmi   lr, #0
    cmp     r3, #160
    bne     .Lwold                      @ not the first wall in this column
    cmp     r3, lr
    movgt   r3, lr                      @ r3 = end of its rows
    strb    r3, [r4, #120]              @ the ground starts there
    tst     r9, #1
    bne     .Lwrail
    orr     r7, r7, r5, lsl #9
    str     r7, [r10, r4, lsl #2]
.Lwdraw:
    cmn     r0, r3
    ble     .Lwnext
    rsb     r7, r3, r3, lsl #4
    add     r7, r9, r7, lsl #4
    add     r11, r7, r4, lsl #1         @ r11 = the last row's pixel
    cmp     r5, #0x4400
    blo     .Lfar

@ ---- where on the wall: u and texels a row, exact at the ends of a block of 4 columns, linear between
.Lwblock:
    add     r12, sp, #F_CSTART
    ldmia   r12, {r6-r10, r12}
    eor     lr, r4, r6
    cmp     lr, #4
    bhs     .Lnewblock
    sub     lr, r4, r6
    mla     r7, r8, lr, r7
    mla     r9, r10, lr, r9             @ r9 = texels a row * 4 (16.16)
.Lwlerp:
    cmp     r7, r12                     @ past the wall's end (edge of the screen, near plane): stay on the wall
    movgt   r7, r12
    bic     r7, r7, r7, asr #31
    mov     r7, r7, lsr #2
    add     r7, r7, r7, lsl #2
    mov     r7, r7, lsr #3              @ r7 = texel along the wall
    add     r12, sp, #F_LO
    ldmia   r12, {r8, r10, r12}
    sub     lr, r9, r8
    cmp     lr, r10
    bhs     .Lnewmv
.Lwstepok:
    mov     r6, r9, lsr #2
    mov     r6, r6, lsl #1
    mov     r6, r6, lsr r12             @ r6 = step in the mip's own texels
    sub     r12, r2, r5, lsl #4         @ N of the parapet's foot, 1 m down
    cmp     r0, r12, asr #16
    bgt     .Lparapet

@ ---- r0 = -(first row left), r1 = camera height * iz, r3 = end of the rows, r5 = iz, r6 step, r7 texel, r11 pixel
.Lbelow:
    add     r12, sp, #F_GTILE
    ldmia   r12, {r2, r4, r8, r9, r10, r12, lr}
    sub     r2, r7, r2
    cmp     r2, #60
    bhs     .Lnewground
    sub     r9, r7, r9
    cmp     r9, #40
    bhs     .Lnewstorey
    add     r4, r4, r7, lsl #1
    ldrh    r2, [r4]
    add     r10, r10, r7, lsl #1
    ldrh    r7, [r10]
    add     r2, r8, r2, lsl #1          @ r2 = the ground floor's texel column
    add     r7, r12, r7, lsl #1         @ r7 = the storeys'
    mul     r9, r5, lr                  @ r9 = a storey's height in N
    sub     r8, r9, #0x8000
    rsb     r5, r1, r5, lsl #6
    sub     r5, r5, #0x500000           @ r5 = N of the ground floor's top edge, 4 m up
    mov     r10, r5, asr #16
    adds    lr, r3, r10
    ble     .Lnoground
.Lfirst:                                @ lr rows down to row r3 - 1, top edge r5 (r10 = -(its row))
    add     r12, r5, r3, lsl #16
    sub     r12, r12, #0x8000
    rsb     r3, lr, #0
    umull   r1, lr, r12, r6
    add     r2, r2, lr, lsl #1
    adr     r4, .Lstorey
    cmp     r10, r0
    blt     .Lrun
.Llast:                                 @ the section reaches past the first row: draw up to there
    sub     r3, r3, r0
    add     r3, r3, r10
    adr     r4, .Lwnext
    b       .Lrun
.Lnoground:                             @ the ground floor is hidden: the first storey in sight
    add     r5, r5, r9
    adds    lr, r3, r5, asr #16
    ble     .Lnoground
    mov     r10, r5, asr #16
    mov     r2, r7
    b       .Lfirst

@ ---- the next storey up: r5 = N of its foot, r10 = r5 asr 16
.Lstorey:
    mov     lr, r5, lsl #16
    add     lr, r8, lr, lsr #16
    add     r5, r5, r9
    umull   r1, r2, lr, r6
    add     r2, r7, r2, lsl #1
    sub     r3, r10, r5, asr #16
    mov     r10, r5, asr #16
    cmp     r10, r0
    bge     .Llast
@ ---- -r3 rows upward from pixel r11: texel pair r2, fraction r1, step r6, then on to r4
.Lrun:
    cmp     r6, #0x10000
    bhs     .Lrun2
    ldrh    r12, [r2]
    and     lr, r3, #15
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 15
    strh    r12, [r11], #-240
    subs    r1, r1, r6, lsl #16
    ldrhcc  r12, [r2, #-2]!
    .endr
    strh    r12, [r11], #-240
    adds    r3, r3, #16
    bxge    r4
    subs    r1, r1, r6, lsl #16
    ldrhcc  r12, [r2, #-2]!
    b       1b
@ The same for 1..2 texels a row (close walls, the 20 texel/m bank): one texel on every row, a second with the carry
.Lrun2:
    ldrh    r12, [r2]
    and     lr, r3, #15
    add     pc, pc, lr, lsl #4
    nop
1:
    .rept 15
    strh    r12, [r11], #-240
    subs    r1, r1, r6, lsl #16
    subcc   r2, r2, #2
    ldrh    r12, [r2, #-2]!
    .endr
    strh    r12, [r11], #-240
    adds    r3, r3, #16
    bxge    r4
    subs    r1, r1, r6, lsl #16
    subcc   r2, r2, #2
    ldrh    r12, [r2, #-2]!
    b       1b

@ ---- the parapet, the top metre (and all of a guard rail): r12 = N of its foot, r2 = N of its top
.Lparapet:
    mov     r4, r12, asr #16
    mov     r8, r1
    mov     r9, r3
    mov     r10, r11
    ldr     r1, [sp, #F_CPIX]
    cmp     r1, #0
    beq     .Lnewcap
.Lcap:
    ldr     lr, =52429                  @ 20 texels wide
    mul     r12, lr, r7
    mov     r12, r12, lsr #20
    add     r12, r12, r12, lsl #2
    sub     r12, r7, r12, lsl #2
    ldr     lr, [sp, #F_TAG]
    and     lr, lr, #0xF00
    add     r12, lr, r12, lsl #1
    ldr     lr, =tex_cols
    ldrh    r12, [lr, r12]
    add     r1, r1, r12, lsl #1         @ its texel column
    adds    lr, r3, r4                  @ rows of wall below it
    rsbgt   r3, r4, #0
    rsbgt   lr, lr, lr, lsl #4
    subgt   r11, r11, lr, lsl #4
    add     r12, r2, r3, lsl #16
    sub     r12, r12, #0x8000
    add     r3, r3, r0
    rsb     r3, r3, #0
    mov     r0, r4
    adrgt   r4, .Lparback
    adrle   r4, .Lallcap
    mov     r2, r1
    umull   r1, lr, r12, r6
    add     r2, r2, lr, lsl #1
    b       .Lrun
.Lparback:
    mov     r1, r8
    mov     r3, r9
    mov     r11, r10
    b       .Lbelow
.Lallcap:
    b       .Lwnext
.Lnewcap:
    ldr     r1, [sp, #F_TS]
    ldr     r1, [r1, #48]
    ldr     lr, [sp, #F_TAG]
    and     lr, lr, #0xFF
    ldr     r1, [r1, lr]
    str     r1, [sp, #F_CPIX]
    b       .Lcap

@ ---- another ground-floor or storey tile: look it up and start over with it
.Lnewground:
    ldr     lr, =17477
    mul     r2, lr, r7
    mov     r2, r2, lsr #20             @ tile = texel / 60
    ldr     r8, =40503
    ldr     r9, [sp, #F_SEED]
    mul     r10, r9, r8
    ldr     r8, =2654435761
    mla     r9, r8, r2, r10
    mov     r9, r9, lsr #29
    ldr     r10, [sp, #F_TS]
    add     r10, r10, r9, lsl #2
    ldr     r10, [r10, #16]
    rsb     r2, r2, r2, lsl #4
    mov     r2, r2, lsl #2              @ its first texel column
    ldr     r12, [sp, #F_TAG]
    and     r9, r12, #0xFF
    ldr     r9, [r10, r9]               @ its pixels
    and     r12, r12, #0xF00
    ldr     r8, =tex_cols+2*4096
    add     r8, r8, r12
    sub     r8, r8, r2, lsl #1          @ its column table, for texels along the wall
    add     r12, sp, #F_GTILE
    stmia   r12, {r2, r8, r9}
    b       .Lbelow
.Lnewstorey:
    ldr     lr, =26215
    mul     r2, lr, r7
    mov     r2, r2, lsr #20             @ bay = texel / 40
    ldr     r9, [sp, #F_SEED]
    add     r9, r9, r2
    ldr     r8, =2654435761
    mul     r8, r9, r8
    mov     r8, r8, lsr #30
    ldr     r10, [sp, #F_TS]
    ldr     r10, [r10, r8, lsl #2]
    ldr     lr, [r10]                   @ its height: 56, or 112 for a tower's tile, which spans two bays
    cmp     lr, #56
    ldreq   r8, =tex_cols+4096
    ldrne   r8, =tex_cols+3*4096
    mov     r12, r2
    bicne   r12, r12, #1
    add     r2, r2, r2, lsl #2
    mov     r2, r2, lsl #3
    add     r12, r12, r12, lsl #2
    sub     r8, r8, r12, lsl #4
    ldr     r12, [sp, #F_TAG]
    and     r9, r12, #0xFF
    ldr     r9, [r10, r9]
    and     r12, r12, #0xF00
    add     r8, r8, r12
    add     r12, sp, #F_STILE
    stmia   r12, {r2, r8, r9, lr}
    b       .Lbelow

@ ---- another mip: r9 = texels a row * 4, r8 = F_LO, lr = r9 - r8, r12 = F_SHIFT
.Lnewmv:
    cmp     r5, #0x4400
    movhs   r6, #0                      @ r6 = haze level << 6
    strhs   r6, [sp, #F_KEY]
    ldrlo   r6, [sp, #F_KEY]
    cmp     r6, #0
    beq     .Llevel
    ldr     r10, [sp, #F_FRANGE]
    cmp     lr, r10
    blo     .Lwstepok
.Llevel:
    ldr     r10, =0x40004               @ over 1 texel a row: mip 1, over 2: mip 2, over 4: mip 3
    cmp     r9, r10
    blo     .Lclose
    mov     r12, #2
    cmp     r9, r10, lsl #1
    movhs   r12, #3
    cmp     r9, r10, lsl #2
    movhs   r12, #4
    mov     r8, r10, lsl r12
    mov     r8, r8, lsr #2
    mov     r10, r8
    cmp     r12, #4
    mvneq   r10, #0x80000000
.Lsetmv:
    tst     r6, #1                      @ a corrected step holds for its own column only
    movne   r10, #0
    cmp     r6, #0
    moveq   lr, #0
    movne   lr, r10
    movne   r10, #0
    str     r8, [sp, #F_LO]
    str     r10, [sp, #F_RANGE]
    str     r12, [sp, #F_SHIFT]
    str     lr, [sp, #F_FRANGE]
    subs    r8, r12, #1
    movmi   r8, #0                      @ r8 = mip
    ldr     lr, [sp, #F_DU]             @ the horizontal level: 10/22/44 units over 4 columns = 1.6/3.4/6.9 texels a column
    cmp     lr, #0
    rsblt   lr, lr, #0
    mov     lr, lr, lsr r8
    ldr     r10, [sp, #F_LIGHT]
    add     r10, r10, r6, lsr #2
    add     r10, r10, r8, lsl #2
    add     r10, r10, r8, lsl #10
    cmp     lr, #10
    addhs   r10, r10, #256
    cmp     lr, #22
    addhs   r10, r10, #256
    cmp     lr, #44
    addhs   r10, r10, #256
    ldr     lr, [sp, #F_TAG]
    cmp     lr, r10
    beq     .Lwstepok
    str     r10, [sp, #F_TAG]
    mov     lr, #0x80000000             @ the tiles' pixels and columns change with it
    str     lr, [sp, #F_GTILE]
    str     lr, [sp, #F_STILE]
    mov     lr, #0
    str     lr, [sp, #F_CPIX]
    b       .Lwstepok
.Lclose:                                @ at most one texel a row: the 20 texel/m bank, or a hazy wall seen edge-on
    cmp     r6, #0
    bne     .Lcorrect
    mov     r8, #0
    mov     r12, #0
    mov     r10, #0x40000
    cmp     r9, r10
    blo     .Lsetmv
    sub     r9, r10, #4                 @ exactly one: a hair less, for this column
    mov     r10, #0
    b       .Lsetmv
.Lcorrect:                              @ the clamped end of a grazing wall's block: use the column's own depth
    push    {r0-r3}
    mov     r0, #0xa0000000
    mov     r1, r5
    bl      __aeabi_uidiv
    mov     r9, r0, lsl #2
    pop     {r0-r3}
    orr     r6, r6, #1
    b       .Llevel

@ ---- hazy columns (over 40 m)
.Lfar:
    ldr     r7, =wall_fog
    mov     r8, r5, lsr #8
    add     r7, r7, r8, lsl #2
    ldrh    r8, [r7]
    tst     r8, #1
    and     r8, r8, #0xC0
    bne     .Lflat
    ldr     r7, [sp, #F_KEY]
    cmp     r7, r8
    beq     .Lwblock
    str     r8, [sp, #F_KEY]
    mov     r7, #0
    str     r7, [sp, #F_RANGE]
    str     r7, [sp, #F_FRANGE]
    b       .Lwblock
.Lflat:                                 @ one colour
    ldr     r2, [sp, #F_PAL]
    add     r2, r2, r8, lsr #5
    orr     r2, r2, r2, lsl #8
    add     r1, r3, r0
    rsb     r7, r0, #1
    rsb     r7, r7, r7, lsl #4
    add     r0, r9, r7, lsl #4
    add     r0, r0, r4, lsl #1
    mov     r3, r2
    bl      vfill
    b       .Lwnext

@ ---- a new block of 4 columns: r6 = the last one's first column
.Lnewblock:
    add     r12, sp, #F_SAVE
    stmia   r12, {r0-r3}
    add     r8, r6, #4
    cmp     r8, r4
    add     r12, sp, #F_UB
    ldmia   r12, {r6, r9, r10}          @ its end: u, depth, texels a row
    cmpeq   r9, r5
    blne    .Lwstart                    @ not where this one starts
    ldr     r8, [sp, #F_IZ]
    ldr     r9, [sp, #F_IZSTEP]
    add     r8, r8, r9, lsl #2
    cmp     r8, #64
    movlt   r8, #64
    add     r12, sp, #F_C0
    ldmia   r12, {r7, r9, r12}
    sub     r7, r4, r7
    add     r7, r7, #4
    mla     r7, r12, r7, r9
    bl      .Lwends
    cmp     r8, r5, lsr #1              @ limit the extrapolation past the wall for the vertical samples
    blt     .Lsteep
.Lwsteepok:
    add     r12, sp, #F_UB
    stmia   r12, {r7-r9}
    sub     r8, r7, r6
    mov     r7, r6, lsl #2
    sub     r0, r9, r10
    mov     r9, r10, lsl #2
    mov     r10, r0
    mov     r6, r4
    add     r12, sp, #F_CSTART
    stmia   r12, {r6-r10}
    mov     lr, #0
    str     lr, [sp, #F_RANGE]
    str     lr, [sp, #F_FRANGE]
    add     lr, sp, #F_SAVE
    ldmia   lr, {r0-r3}
    ldr     r12, [sp, #F_L4]
    b       .Lwlerp
.Lsteep:
    mov     r8, r5, lsr #1
    mov     r0, #0xa0000000
    mov     r1, r8
    bl      __aeabi_uidiv
    mov     r9, r0
    b       .Lwsteepok
.Lwstart:                               @ u and texels a row at this column -> r6, r10
    str     lr, [sp, #F_CSTART]
    add     r12, sp, #F_C0
    ldmia   r12, {r7, r9, r12}
    sub     r7, r4, r7
    mla     r7, r12, r7, r9
    mov     r8, r5
    bl      .Lwends
    mov     r6, r7
    mov     r10, r9
    ldr     pc, [sp, #F_CSTART]
@ u = r7 / (r8 >> 4) -> r7 (rounded to 0), 0xa0000000 / r8 -> r9; keeps r4-r6, r8, r10, r11
.Lwends:
    ldr     r3, =div_recip              @ floor((2^32 - 1) / d) for d < 32768: at most one too low after the product
    mov     r1, r8, lsr #4
    cmp     r1, #32768
    bhs     .Lwslow
    cmp     r7, #0
    blt     .Lwslow
    ldr     r2, [r3, r1, lsl #2]
    umull   r12, r0, r2, r7
    mul     r12, r0, r1
    sub     r12, r7, r12
    cmp     r12, r1
    addhs   r0, r0, #1
    mov     r7, r0
    cmp     r8, #32768
    bhs     1f
    ldr     r2, [r3, r8, lsl #2]
    add     r2, r2, r2, lsl #2          @ * 0xa0000000 >> 32 = * 5 >> 3
    mov     r9, r2, lsr #3
    mul     r12, r9, r8
    rsb     r12, r12, #0xa0000000
    cmp     r12, r8
    addhs   r9, r9, #1
    bx      lr
1:  add     r9, r2, r2, lsl #2          @ close: a first guess from r8 >> 4, then the rest with the same reciprocal
    mov     r9, r9, lsr #7
    mul     r12, r9, r8
    rsb     r12, r12, #0xa0000000
    smull   r3, r0, r12, r2
    add     r9, r9, r0, asr #4
    mul     r12, r9, r8
    rsbs    r12, r12, #0xa0000000
    submi   r9, r9, #1
    addmi   r12, r12, r8
    cmp     r12, r8
    addhs   r9, r9, #1
    bx      lr
.Lwslow:                                @ against the near plane, or past the wall's start
    push    {r4, lr}
    mov     r0, r7
    bl      __aeabi_idiv
    mov     r7, r0
    mov     r0, #0xa0000000
    mov     r1, r8
    bl      __aeabi_uidiv
    mov     r9, r0
    pop     {r4, lr}
    bx      lr

@ ---- rare columns
.Lwclampz:                              @ a wall seen edge-on: its rounded step runs past the end
    stmia   sp, {r4-r6}
    mov     r5, #64
    mov     r2, r11, lsl #6
    sub     r2, r2, #0x500000
    movs    r0, r2, asr #16
    movpl   r0, #0
    cmn     r0, r3
    ble     .Lwnext
    b       .Lwseen
.Lwrail:                                @ a guard rail: things behind it show above it
    mov     r8, #256
    str     r8, [r10, r4, lsl #2]
    bic     r9, r9, #1
    ldr     r8, =cols_
    sub     r8, r4, r8
    ldr     r10, =col_liz
    str     r5, [r10, r8, lsl #2]
    ldr     r10, =col_ltop
    add     r10, r10, r8, lsl #1
    strh    r7, [r10]
    b       .Lwdraw
.Lwold:                                 @ a nearer, lower wall is in this column: ground may show between the two
    cmp     lr, r3
    bge     1f
    push    {r0-r3, lr}
    mov     r2, r3
    mov     r1, lr
    cmp     r1, r7
    movlt   r1, r7
    ldr     r0, =cols_
    sub     r0, r4, r0
    bl      wall_gap
    pop     {r0-r3, lr}
1:  cmp     r3, lr
    movgt   r3, lr
    ldr     r8, [r10, r4, lsl #2]
    cmp     r8, #512
    bhs     2f
    tst     r9, #1
    orreq   r8, r8, r5, lsl #9          @ only guard rails before it
    orreq   r8, r8, r7
    streq   r8, [r10, r4, lsl #2]
2:  bic     r9, r9, #1
    b       .Lwdraw
.Lwend:
    add     sp, sp, #FRAME
    pop     {r4-r11, pc}
    .ltorg

@ One row of the radar disc from the 128 x 128 texel window round the player (hud.c radar_window, v2.37):
@ u and v are texels << 25, so they wrap round it on their own. Rows are 64 bytes, bit 25 of u is the nibble.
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
    @ Nine instructions per sample, jump past the initial rim.
    add     r8, r8, r8, lsl #3
    add     pc, pc, r8, lsl #2
    nop
1:
    .irp shift,0,4,8,12,16,20,24,28
    mov     r12, r3, lsr #25
    add     r12, r6, r12, lsl #6
    ldrb    r12, [r12, r2, lsr #26]
    tst     r2, #0x2000000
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
4:
    mov     r12, r3, lsr #25
    add     r12, r6, r12, lsl #6
    ldrb    r12, [r12, r2, lsr #26]
    tst     r2, #0x2000000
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

@ const u8 *car_columns(u32 *d, const u8 *src, int w): a packed car view's column table (v2.37, see render.c).
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global car_columns
    .type car_columns, %function
car_columns:
    push    {r4, r5, lr}
    mov     r4, #0                      @ top
    mov     r5, #0                      @ end
    mov     lr, #0                      @ offset
1:  ldrb    r3, [r1], #1
    cmp     r3, #0xF0
    ldrbhs  r4, [r1], #1
    ldrbhs  r5, [r1], #1
    addlo   r4, r4, r3, lsr #4
    sublo   r4, r4, #8
    andlo   r3, r3, #15
    addlo   r5, r5, r3
    sublo   r5, r5, #8
    orr     r12, lr, r4, lsl #16
    orr     r12, r12, r5, lsl #24
    str     r12, [r0], #4
    subs    r3, r5, r4
    addgt   lr, lr, r3
    subs    r2, r2, #1
    bne     1b
    mov     r0, r1
    pop     {r4, r5, lr}
    bx      lr

@ car_unpack_to(CarStream *cs, const u8 *stop): unpack a near car's pixels until dst reaches stop (v2.36).
@ The C version and the format are in render.c. Pixels go to EWRAM (16-bit bus), so copies whose two ends are
@ equally aligned move halfwords; an offset of 2 or more is then safe.
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global car_unpack_to
    .type car_unpack_to, %function
car_unpack_to:
    push    {r0, r4, r5}
    mov     r2, r1                      @ stop
    ldmia   r0, {r0, r1}                @ dst, src
    b       .Lnext
.Lone:
    moveq   r3, #0                      @ 120: transparent
    addne   r3, r3, #224                @ code + 104
    strb    r3, [r0], #1
.Lnext:
    cmp     r0, r2
    bhs     .Lout
.Lcode:
    ldrb    r3, [r1], #1
    subs    r3, r3, #120
    bls     .Lone
    subs    r4, r3, #8
    bhs     .Lcopy
    ldrb    r12, [r0, #-1]              @ 121..127: the last colour 2..8 times more
1:  strb    r12, [r0], #1
    subs    r3, r3, #1
    bpl     1b
    b       .Lnext
.Lcopy:
    ldrb    r12, [r1], #1
    and     r3, r4, #3
    add     r12, r12, r3, lsl #8        @ distance - 1
    mov     r4, r4, lsr #2
    add     r4, r4, #3                  @ length 3..34
    mvn     r12, r12
    add     r12, r0, r12                @ from
    eor     r3, r0, r12
    tst     r3, #1
    bne     3f
    tst     r0, #1
    ldrbne  r3, [r12], #1
    strbne  r3, [r0], #1
    subne   r4, r4, #1
    subs    r4, r4, #4
    blo     2f
1:  ldrh    r3, [r12], #2
    strh    r3, [r0], #2
    ldrh    r3, [r12], #2
    strh    r3, [r0], #2
    subs    r4, r4, #4
    bhs     1b
2:  tst     r4, #2
    ldrhne  r3, [r12], #2
    strhne  r3, [r0], #2
    tst     r4, #1
    ldrbne  r3, [r12]
    strbne  r3, [r0], #1
    b       .Lnext
3:  tst     r4, #1
    ldrbne  r3, [r12], #1
    strbne  r3, [r0], #1
    bic     r4, r4, #1
4:  ldrb    r3, [r12], #1
    strb    r3, [r0], #1
    ldrb    r3, [r12], #1
    strb    r3, [r0], #1
    subs    r4, r4, #2
    bne     4b
    b       .Lnext
.Lout:
    pop     {r3, r4, r5}
    stmia   r3, {r0, r1}
    bx      lr
