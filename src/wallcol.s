@ Walls, one screen column at a time: everything draw_wall (render.c) needs between a wall's two ends, the same
@ picture as the C version there (kept for the PC build). v3.6: one routine instead of two, and columns are drawn
@ from the bottom up. The ground floor is where a wall's rows are known best (it stands on the ground), so the
@ storeys follow by adding, and the first one in sight need not be looked for.
@
@ Heights are kept as N = (height - camera height) * iz - (80 << 16), so a height's screen row is -(N asr 16).
@ A run of rows of one facade section (parapet, storey, ground floor) samples its texel column at
@ (N of its top edge + (row << 16) + 0x8000) * step >> 32, a line, so it can be walked in either direction.
@
@ v3.6: the way from the list of buildings to a wall's columns is in here too (city_draw).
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

@ ---- and what the buildings before it need (city_draw below)
    .equ B_VIEW, 176                    @ camera x, y, cos, sin                     (from here struct CityArgs, render.c)
    .equ B_OPEN, 192                    @ 2 x, 2 y, cos, sin, |cos|, |sin|, nm_blds + 16
    .equ B_LEVEL, 220                   @ the ground's highest level in view, less the eye's height
    .equ B_TOP, 224                     @ cols_.ymax
    .equ B_EYE, 228
    .equ B_HP, 232                      @ the height profile ahead, 0 = a flat view
    .equ B_DST, 236                     @ the walls' r9, r10 and r12: page, col_wiz, the camera's height over the foot
    .equ B_CAMH, 244
    .equ B_ROWS, 248                    @ rows the beam has passed (all, once the page is not on the screen)
    .equ B_KEY, 252                     @ the next entry of the list                (its end)
    .equ B_SEED, 256                    @ this building: its number << 12,
    .equ B_CARE, 260                    @   not 0: a corner is behind the camera, or it is a guard rail,
    .equ B_BLD, 264                     @   its box in the map data,
    .equ B_LOOK, 268                    @   material | lit faces << 8 | style << 16 | flags << 24
    .equ B_FACE, 272                    @ the face's left corner
    .equ B_LR, 276
    .equ B_CORN, 280                    @ the corners, the first one again at the end: inverse depth, screen x (8.8),
                                        @   depth (hills: first row of nearer ground), camera x
    .equ B_PAIR, 360                    @ the two of a face that needs care
    .equ B_U0, 392                      @   and u at its ends
    .equ CFRAME, 404

@ ==== the buildings in view, near to far (bld_list, render.c, has the C version)
@ int near_pick(const struct PickArgs *)
@ Each box: is its farthest corner along either side plane's normal inside the view? Then its key, distance << 20 |
@ number, goes into the sorted list; most belong at the end. The planes' terms: |n| * (sign < 0 ? near : -far edge).
    .global near_pick
near_pick:
    push    {r4-r11, lr}
    ldmia   r0!, {r11, r12}             @ camera x, y
    ldmia   r0, {r5-r8, r10}            @ |lx| |ly| |rx| |ry|, how far to look << 16 | the planes' signs in bits 3..0
    add     r0, r0, #20
    ldmia   r0, {r3, r4, lr}            @ nm_blds + 16, ids, list
    mov     r0, r4
    mov     r4, r10
    mov     r1, lr
    push    {r11, r12, lr}
    mov     r2, #0                      @ the last key so far
.Lpnext:
    ldrh    r9, [r0], #2
    cmp     r9, #0xFF00
    bhs     .Lpend
    rsb     r9, r9, r9, lsl #3          @ * 56
    add     r9, r3, r9, lsl #3
    ldmia   r9, {r9, r10}               @ x0 | y0 << 16, x1 | y1 << 16
    ldmia   sp, {r11, r12}
    mov     lr, r9, lsl #16
    rsb     r9, r12, r9, lsr #16        @ y0
    rsb     lr, r11, lr, lsr #16        @ x0
    sub     r12, r12, r10, lsr #16      @ -y1
    mov     r10, r10, lsl #16
    sub     r11, r11, r10, lsr #16      @ -x1
    movs    r10, r4, lsl #29            @ C: lx < 0, N: ly < 0
    mulcs   r10, r5, lr
    mulcc   r10, r5, r11
    mlami   r10, r6, r9, r10
    mlapl   r10, r6, r12, r10
    cmp     r10, #163840
    bgt     .Lpnext
    movs    r10, r4, lsl #31            @ C: rx < 0, N: ry < 0
    mulcs   r10, r7, lr
    mulcc   r10, r7, r11
    mlami   r10, r8, r9, r10
    mlapl   r10, r8, r12, r10
    cmp     r10, #163840
    bgt     .Lpnext
    cmp     lr, r11
    movlt   lr, r11
    bic     lr, lr, lr, asr #31         @ how far away in x, 0 = beside it
    cmp     r9, r12
    movlt   r9, r12
    bic     r9, r9, r9, asr #31         @ and in y
    cmp     lr, r9
    addgt   r9, lr, r9, asr #1
    addle   r9, r9, lr, asr #1
    cmp     r9, r4, lsr #16
    bgt     .Lpnext
    ldrh    r10, [r0, #-2]
    orr     r9, r10, r9, lsl #20
    cmp     r9, r2
    strhs   r9, [r1], #4
    movhs   r2, r9
    bhs     .Lpnext
    mov     r10, r1                     @ not the farthest so far: move the farther ones up
1:  ldr     r11, [r10, #-4]             @ (a zero stands before the list)
    cmp     r11, r9
    strhi   r11, [r10], #-4
    bhi     1b
    str     r9, [r10]
    add     r1, r1, #4
    b       .Lpnext
.Lpend:
    pop     {r11, r12, lr}
    sub     r0, r1, lr
    mov     r0, r0, lsr #2
    pop     {r4-r11, lr}
    bx      lr

@ ==== the buildings, near to far
@ void city_draw(const struct CityArgs *)
@ The list (visk) ends with ~0. Each building goes through three steps:
@   its bounding box, turned into the view and a little larger than the building: passed over when it is surely
@     behind nearer walls in every column (four of five are);
@   its corners, projected;
@   its faces: corners go round anticlockwise, so a face we see from outside runs from left to right on the
@     screen. No other test is needed as long as both ends are in front of the camera.
    .global city_draw
city_draw:
    push    {r4-r11, lr}
    sub     sp, sp, #CFRAME
    add     r12, sp, #B_VIEW
    ldmia   r0!, {r1-r10}
    stmia   r12!, {r1-r10}
    ldmia   r0, {r1-r10}
    stmia   r12, {r1-r10}
.Lbnext:
    ldr     r0, [sp, #B_KEY]
    add     r1, sp, #B_OPEN
    ldr     lr, =recip_z
.Lbbox:
    ldr     r2, [r0], #4
    ldmia   r1, {r6-r12}
    cmn     r2, #1
    beq     .Lbdone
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
    mul     r8, r7, r8
    sub     r5, r5, r8                  @ 2 * offset to the side
    mul     r6, r10, r2
    mla     r6, r11, r3, r6             @ the box's extent ahead and
    mul     r7, r11, r2
    mla     r7, r10, r3, r7             @ to the side
    sub     r8, r4, r6
    sub     r8, r8, #32768              @ nearest depth, a unit to spare
    cmp     r8, #64*32768               @ (so the products below fit)
    blt     .Lbopen
    mov     r8, r8, asr #15
    cmp     r8, #4080
    movgt   r8, #4080
    add     r9, r4, r6
    mov     r9, r9, asr #15
    add     r9, r9, #2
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
    add     r2, r2, #127*512
    add     r3, r3, #127*512
    mov     r4, #60
    adds    r2, r4, r2, asr #17         @ first column
    movmi   r2, #0
    add     r3, r4, r3, asr #17
    cmp     r3, #120
    movgt   r3, #120                    @ and the end
    cmp     r2, r3
    bge     .Lbbox
    ldrh    r4, [r12,#32]               @ its height
    add     r5, r1, #B_LEVEL-B_OPEN
    ldmia   r5, {r5,r6}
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
    bne     .Lbopen
    subs    r3, r3, #1
    bne     1b
    b       .Lbbox
2:  ldr     r4, [r6], #4                @ it reaches the top row: only full columns hide it
    cmp     r4, #0
    bne     .Lbopen
    subs    r3, r3, #1
    bne     2b
    b       .Lbbox
.Lbdone:
    add     sp, sp, #CFRAME
    pop     {r4-r11, lr}
    bx      lr

@ ---- a building to draw: r0 = the next entry, r12 = its box, lr = recip_z
.Lbopen:
    ldr     r2, [r0, #-4]
    mov     r2, r2, lsl #12
    mov     r3, #0
    add     r1, sp, #B_KEY
    stmia   r1, {r0, r2, r3, r12}
    ldmdb   r12, {r4-r7}                @ x of corners 0 1, 2 3, y of 0 1, 2 3
    add     r1, sp, #B_VIEW
    ldmia   r1, {r8-r11}
    add     r0, sp, #B_CORN
1:  mov     r1, r4, lsl #16
    rsb     r1, r8, r1, lsr #16
    mov     r2, r6, lsl #16
    rsb     r2, r9, r2, lsr #16
    .irp    half, 0, 1
    .if     \half
    rsb     r1, r8, r4, lsr #16
    rsb     r2, r9, r6, lsr #16
    .endif
    mul     r3, r10, r1
    mla     r3, r11, r2, r3
    mul     r12, r11, r1
    mul     r1, r10, r2
    sub     r12, r12, r1
    mov     r12, r12, asr #14           @ to the right of the camera
    mov     r3, r3, asr #14             @ ahead of it
    cmp     r3, #63
    bllt    .Lbclose
    blt     2f
    cmp     r3, #4096
    movge   r3, #4096
    subge   r3, r3, #1
    ldr     r1, [lr, r3, lsl #2]
    mul     r2, r1, r12                 @ (18 and 13 bits)
    mov     r2, r2, asr #9
    add     r2, r2, #0x3c00
2:  stmia   r0!, {r1, r2, r3, r12}
    .endr
    mov     r4, r5
    movs    r6, r7                      @ (no corner lies on the map's edge)
    mov     r7, #0
    bne     1b
    sub     r0, r0, #64
    ldmia   r0, {r1-r4}
    add     r0, r0, #64
    stmia   r0, {r1-r4}
    ldr     r5, [sp, #B_CARE]
    cmp     r5, #0
    bne     .Lbbeside
.Lbset:
    ldr     r12, [sp, #B_BLD]
    add     r12, r12, #32
    ldmia   r12, {r2, r3}               @ height | base level << 16, B_LOOK
    str     r3, [sp, #B_LOOK]
    tst     r3, #0x02000000
    movne   r5, #1
    strne   r5, [sp, #B_CARE]
    ldr     r1, [sp, #B_HP]
    cmp     r1, #0
    bne     .Lbprofile
.Lbstand:                               @ the camera's height over its foot is known
    add     r1, sp, #B_DST
    ldmia   r1, {r9, r10, r12}
    tst     r3, #0x02000000             @ a guard rail
    orrne   r9, r9, #1
    mov     r2, r2, lsl #16
    rsb     r11, r12, r2, lsr #16       @ its top against the camera's height
    add     r1, sp, #20
    stmia   r1, {r9-r12}
    and     r1, r3, #0xFF0000
    add     r2, r1, r1, lsl #1
    add     r1, r1, r2, lsl #2          @ WallStyle: 52 bytes
    ldr     r2, =wall_styles
    add     r1, r2, r1, lsr #14
    str     r1, [sp, #F_TS]
    add     r0, sp, #B_CORN
    cmp     r5, #0
    bne     .Lbcare
    ldr     r2, [r0, #4]
    add     r3, r0, #64
    b       1f
.Lbwalldone:
    ldr     r5, [sp, #B_CARE]
    ldr     r0, [sp, #B_FACE]
    cmp     r5, #0
    bne     .Lbcnext
    ldr     r2, [r0, #20]
    add     r3, sp, #B_CORN + 64
.Lbface:
    add     r0, r0, #16
    cmp     r0, r3
    beq     .Lbnext
1:  mov     r1, r2
    ldr     r2, [r0, #20]
    cmp     r1, r2
    bge     .Lbface

@ ---- a wall: r0 = its left corner, the right one follows
    str     r0, [sp, #B_FACE]
    ldmia   r0, {r1-r6}                 @ inverse depth, screen x of both (r1 r2, r5 r6)
    mov     r7, #0
.Lbwall:                                @ r7 = 2: B_U0 has u at its ends, 0: they are 0 and its length
    add     r8, r2, #127
    movs    r8, r8, asr #8
    movmi   r8, #0                      @ first column
    add     r9, r6, #127
    mov     r9, r9, asr #8
    cmp     r9, #120
    movgt   r9, #120                    @ and the end
    cmp     r8, r9
    bge     .Lbwalldone
    ldr     r10, [sp, #28]
    mul     r11, r1, r10
    mul     r12, r5, r10
    cmp     r11, r12
    movlt   r11, r12
    mov     r11, r11, asr #16
    rsbs    r11, r11, #80               @ the highest row it reaches
    movmi   r11, #0
    ldr     r10, [sp, #B_TOP]
    add     r0, r10, r8                 @ r0 = its first column
    add     lr, r10, r9                 @ lr = the end
    mov     r4, r0
1:  ldrb    r10, [r4], #1
    cmp     r10, r11
    bhi     2f
    cmp     r4, lr
    bne     1b
    b       .Lbwalldone                 @ behind nearer walls
2:  sub     r4, r4, #1                  @ r4 = the first one that may show
    rsb     r8, r2, r8, lsl #8
    add     r8, r8, #128                @ r8 = from the left end to the middle of its first column, 8.8
    sub     r9, r6, r2
    movs    r9, r9, asr #4
    moveq   r9, #1                      @ r9 = its width, 1/16 columns
    cmp     r9, #32768
    bhs     .Lbwide
    ldr     r10, =div_recip             @ floor((2^32 - 1) / r9): at most one too low after the product
    ldr     r10, [r10, r9, lsl #2]
    subs    r12, r5, r1
    rsbmi   r12, r12, #0
    mov     r12, r12, lsl #4
    umull   r2, r11, r10, r12
    mul     r2, r11, r9
    sub     r12, r12, r2
    cmp     r12, r9
    addhs   r11, r11, #1
    cmp     r5, r1
    rsblt   r11, r11, #0                @ r11 = inverse depth a column
.Lbizok:
    ldr     r6, [sp, #B_FACE]
    add     r2, sp, #B_CORN
    sub     r6, r6, r2                  @ r6 = edge * 16
    ldr     r2, [sp, #B_BLD]
    add     r2, r2, r6, lsr #3
    ldrh    r2, [r2, #24]               @ its length
    mov     r3, r2, lsl #2
    str     r3, [sp, #F_L4]
    mov     r5, r5, lsr #4
    cmp     r7, #0
    bne     .Lbuslow
    mul     r12, r5, r2                 @ u / z at the right end; 0 at the left
    umull   r2, r5, r10, r12
    mul     r2, r5, r9
    sub     r12, r12, r2
    cmp     r12, r9
    addhs   r5, r5, #1
    mov     r10, r5, lsl #4             @ r10 = u / z a column
    mov     r3, #0
.Lbuok:                                 @ r3 = u / z at the left end
    smull   r2, r12, r11, r8
    add     r5, r1, r2, lsr #8
    add     r5, r5, r12, lsl #24        @ r5 = inverse depth in the first column
    smull   r2, r12, r10, r8
    add     r9, r3, r2, lsr #8
    add     r9, r9, r12, lsl #24        @ r9 = u / z there
    add     r12, sp, #F_C0
    stmia   r12, {r0, r9, r10}
    ldr     r1, [sp, #B_SEED]
    mul     r2, r1, r6
    add     r1, r1, r1, lsl #1
    add     r1, r1, r2, lsr #3
    mov     r1, r1, lsr #12             @ its seed: number * (3 + 2 * edge)
    ldr     r3, [sp, #B_LOOK]
    mov     r2, r6, lsr #4
    add     r2, r2, #8
    mov     r2, r3, lsr r2
    and     r2, r2, #1                  @ lit or in the shade
    and     r3, r3, #0xFF
    add     r3, r2, r3, lsl #3
    add     r3, r3, #8                  @ WPAL(material, 0, lit)
    mov     r2, r2, lsl #6
    add     r2, r2, #8
    add     r12, sp, #F_SEED
    stmia   r12, {r1-r3}
    ldr     r12, [sp, #B_HP]
    cmp     r12, #0
    bne     .Lbhill
    mov     r6, #160 << 16              @ no nearer ground hides its foot
    mov     r8, #0
.Lbhillok:
    subs    r2, r4, r0
    mlane   r5, r11, r2, r5             @ on to the first column that may show
    mov     r0, #0                      @ no column is near address 0, no depth is 0
    mov     r1, #0
    mov     r2, #0
    mov     r3, #0
    add     r12, sp, #F_TAG
    stmia   r12, {r0-r3}
    str     r0, [sp, #F_CSTART]
    mov     r7, r11
    stmia   sp, {r4-r8}
    str     lr, [sp, #36]
    ldr     r12, [sp, #B_ROWS]
    cmp     r12, #160
    blt     .Lbbeam
.Lbbeamok:
    add     r12, sp, #20
    ldmia   r12, {r9-r12}
    b       .Lwcol

@ ---- the page may still be on the screen: only rows the beam has passed (gba_main.c, head start)
.Lbbeam:
    sub     r1, lr, r4
    sub     r1, r1, #1
    mla     r1, r11, r1, r5             @ the last column's inverse depth
    cmp     r1, r5
    movlt   r1, r5
    cmp     r1, #64
    movlt   r1, #64
    ldr     r2, [sp, #32]
    cmp     r2, #0
    mulgt   r0, r1, r2
    movle   r0, #0
    mov     r0, r0, asr #16
    add     r0, r0, #80                 @ the wall's lowest row
    cmp     r0, r12
    ble     .Lbbeamok
    str     r0, [sp, #B_ROWS]
    push    {r4, lr}
    bl      fb_row_wait
    pop     {r4, lr}
    ldr     r0, =fb_early
    ldrb    r0, [r0]
    cmp     r0, #0
    mvneq   r0, #0x80000000             @ it has flipped
    streq   r0, [sp, #B_ROWS]
    b       .Lbbeamok

@ ---- a corner less than 4 m ahead: r3 = depth, r12 = camera x. Returns with "lt".
.Lbclose:
    str     lr, [sp, #B_LR]
    ldr     lr, =recip_z
    cmp     r3, #8
    movlt   r1, #1
    strlt   r1, [sp, #B_CARE]           @ behind the camera: its place on the screen means nothing
    ldrge   r1, [lr, r3, lsl #2]
    smullge r2, r1, r12, r1
    movge   r2, r2, lsr #9
    orrge   r2, r2, r1, lsl #23
    addge   r2, r2, #0x3c00
    ldrge   r1, [lr, r3, lsl #2]
    cmp     r3, #63
    ldr     pc, [sp, #B_LR]

@ ---- some corner is behind the camera: nothing to draw if all are, or all are right or left of the view
.Lbbeside:
    sub     r0, r0, #64
    mov     r12, #7
    mov     r11, #86
    mov     r4, #4
1:  add     r1, r0, #8
    ldmia   r1, {r1, r2}
    add     r0, r0, #16
    mul     r3, r2, r11
    cmp     r1, #8
    bicge   r12, r12, #1
    rsb     r1, r1, r1, lsl #5
    cmp     r3, r1, lsl #1              @ x * 86 against z * 62
    bicle   r12, r12, #2
    cmn     r3, r1, lsl #1
    bicge   r12, r12, #4
    subs    r4, r4, #1
    bne     1b
    cmp     r12, #0
    beq     .Lbset
    b       .Lbnext

@ ---- faces of a building with a corner behind the camera, and guard rails
.Lbcnext:
    add     r0, r0, #16
    add     r1, sp, #B_CORN + 64
    cmp     r0, r1
    beq     .Lbnext
.Lbcare:
    str     r0, [sp, #B_FACE]
    add     r1, sp, #B_CORN
    sub     r1, r0, r1
    mov     r1, r1, lsr #4
    add     r1, r1, #28
    ldr     r2, [sp, #B_LOOK]
    mov     r2, r2, lsr r1
    tst     r2, #1
    bne     .Lbcnext                    @ a guard rail's end where the next piece joins
    ldmia   r0, {r1-r8}                 @ inverse depth, screen x, depth, camera x of both
    add     r12, sp, #B_PAIR
    stmia   r12, {r1-r8}
    mov     r11, #0
    cmp     r3, #8
    cmpge   r7, #8
    bge     .Lbcfront
    cmp     r3, #8
    cmplt   r7, #8
    blt     .Lbcnext                    @ all of it behind the camera
    mul     r9, r4, r7
    mul     r10, r8, r3
    cmp     r9, r10
    bge     .Lbcnext                    @ seen from inside
    @ where it crosses the near plane: r3 r4 = depth and x of the end behind it, r10 u there, r7 r8 r11 the other end's
    ldr     r12, [sp, #B_BLD]
    add     r1, sp, #B_CORN
    sub     r1, r0, r1
    add     r12, r12, r1, lsr #3
    ldrh    r9, [r12, #24]
    add     r6, sp, #B_PAIR
    cmp     r3, #8
    movlt   r10, #0
    movlt   r11, r9
    blt     1f
    mov     r10, r9
    mov     r11, #0
    add     r6, r6, #16
    mov     r0, r3
    mov     r3, r7
    mov     r7, r0
    mov     r0, r4
    mov     r4, r8
    mov     r8, r0
1:  rsb     r0, r3, #8
    mov     r0, r0, lsl #12
    sub     r1, r7, r3
    bl      __aeabi_uidiv
    sub     r1, r8, r4
    mul     r2, r1, r0
    add     r4, r4, r2, asr #12
    sub     r1, r11, r10
    mul     r2, r1, r0
    add     r10, r10, r2, asr #12
    add     r12, sp, #B_U0
    add     r0, sp, #B_PAIR
    cmp     r6, r0
    stmiaeq r12, {r10, r11}
    strne   r11, [r12]
    strne   r10, [r12, #4]
    ldr     r1, =recip_z
    ldr     r1, [r1, #8*4]
    smull   r2, r3, r1, r4
    mov     r2, r2, lsr #9
    orr     r2, r2, r3, lsl #23
    add     r2, r2, #0x3c00
    mov     r3, #8
    stmia   r6, {r1-r4}
    mov     r11, #2
.Lbcfront:
    ldr     r8, [sp, #B_HP]
    cmp     r8, #0
    beq     2f
    add     r0, sp, #B_PAIR
    mov     r9, #2
1:  ldr     r1, [r0]
    ldr     r10, [r0, #8]
    bl      .Lbground
    str     r6, [r0, #8]
    add     r0, r0, #16
    subs    r9, r9, #1
    bne     1b
2:  add     r0, sp, #B_PAIR
    ldmia   r0, {r1-r6}
    mov     r7, r11
    b       .Lbwall

@ ---- a very wide wall, or one cut at the near plane
.Lbwide:
    push    {r0, r1, lr}
    sub     r0, r5, r1
    mov     r0, r0, lsl #4
    mov     r1, r9
    bl      __aeabi_idiv
    mov     r11, r0
    pop     {r0, r1, lr}
    cmp     r7, #0
    moveq   r7, #1
    b       .Lbizok
.Lbuslow:
    cmp     r7, #2
    movne   r3, #0
    movne   r12, r2
    ldreq   r3, [sp, #B_U0]
    ldreq   r12, [sp, #B_U0+4]
    mov     r10, r1, lsr #4
    mul     r3, r10, r3
    mul     r12, r5, r12
    push    {r0, r1, r3, lr}
    sub     r0, r12, r3
    mov     r1, r9
    bl      __aeabi_idiv
    mov     r10, r0, lsl #4
    pop     {r0, r1, r3, lr}
    b       .Lbuok

@ ---- hills: the height profile straight ahead holds across the view (hill_prep, render.c)
@ The ground's level at depth r10 -> r7, and the first row of ground nearer than that -> r6 (below the screen: where
@ the ground there would be); r1 = its inverse depth. Changes r4, r12.
.Lbground:
    ldr     r12, =hill_t                @ hp 0, y 216
    mov     r4, r10, lsr #8
    add     r4, r12, r4, lsl #1
    ldrsh   r7, [r4]
    ldrsh   r6, [r4, #2]
    sub     r6, r6, r7
    and     r4, r10, #255
    mul     r4, r6, r4
    add     r7, r7, r4, asr #8
    ldr     r6, =hz_of
    ldrb    r6, [r6, r10, lsr #4]
    add     r6, r6, r12
    ldrb    r6, [r6, #216]
    cmp     r6, #160
    bxlt    lr
    ldr     r4, [sp, #B_EYE]
    sub     r4, r4, r7
    mul     r12, r4, r1
    mov     r4, r12, asr #16
    add     r4, r4, #80
    cmp     r4, #16000
    movgt   r4, #16000
    cmp     r4, r6
    movgt   r6, r4
    bx      lr
.Lbprofile:                             @ a building stands on the lowest ground under its corners (keeps r2, r3, r5)
    add     r0, sp, #B_CORN
    mov     r8, #0x8000
    mov     r9, #4
1:  ldr     r1, [r0]
    ldr     r10, [r0, #8]
    bic     r10, r10, r10, asr #31
    bl      .Lbground
    cmp     r7, r8
    movlt   r8, r7
    cmp     r5, #0
    streq   r6, [r0, #8]
    add     r0, r0, #16
    subs    r9, r9, #1
    bne     1b
    ldr     r1, [sp, #B_CORN+8]
    str     r1, [sp, #B_CORN+72]
    ldr     r1, [sp, #B_EYE]
    sub     r1, r1, r8
    str     r1, [sp, #B_CAMH]
    b       .Lbstand
.Lbhill:                                @ where nearer ground hides its foot: exact at its ends, a line between -> r6, r8 a column
    ldr     r1, [sp, #B_CARE]
    cmp     r1, #0
    ldreq   r1, [sp, #B_FACE]
    addne   r1, sp, #B_PAIR
    ldr     r12, [r1, #4]
    ldr     r2, [r1, #8]
    ldr     r3, [r1, #24]
    ldr     r1, [r1, #20]
    sub     r1, r1, r12
    cmp     r1, #256
    blt     3f
    sub     r3, r3, r2
    bic     r8, r8, r8, asr #31
    cmp     r8, r1
    movgt   r8, r1
    mov     r9, #0
1:  cmp     r1, #32768
    movhs   r1, r1, lsr #1
    addhs   r9, r9, #1
    bhs     1b
    mov     r8, r8, lsr r9
    mov     r10, #0
2:  cmp     r1, #512
    movhs   r1, r1, lsr #1
    addhs   r10, r10, #1
    bhs     2b
    ldr     r12, =rcp24
    ldr     r1, [r12, r1, lsl #2]
    mov     r1, r1, lsr r10
    mul     r12, r1, r8
    mov     r12, r12, lsr #8
    mul     r8, r3, r1
    mov     r8, r8, asr r9              @ a column
    mul     r6, r12, r3
    add     r6, r6, r2, lsl #16
    add     r6, r6, #32768
    sub     r2, r4, r0
    mla     r6, r8, r2, r6
    b       .Lbhillok
3:  cmp     r2, r3
    movgt   r2, r3
    mov     r6, r2, lsl #16
    mov     r8, #0
    b       .Lbhillok
    .ltorg

@ ==== one wall, column by column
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
    b       .Lbwalldone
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

@ Packed pictures (v3.17; the C versions are in render.c, tools/zip_pack.py describes the format). CarStream: dst, src,
@ bits, rows, col, pixels.
    .macro nibble rd                    @ r1 src, r7 bits: what is left of the last halfword, under a 1
    cmp     r7, #1
    ldrheq  r7, [r1], #2
    orreq   r7, r7, #0x10000
    and     \rd, r7, #15
    mov     r7, r7, lsr #4
    .endm
    .section .fast3, "ax", %progbits     @ a few times a frame: slower memory will do
    .arm
    .align 2
@ void car_columns(CarStream *s, u32 *d, const u32 *tokens, int w)
    .global car_columns
    .type car_columns, %function
car_columns:
    push    {r0, r4-r11, lr}
    mov     r10, r2                     @ tokens, a row of 48 for every last column byte
    mov     r2, r1                      @ d
    ldr     r1, [r0, #4]
    ldr     r7, [r0, #8]
    mov     r8, #0x88
    mov     r5, #0                      @ top
    mov     r6, #0                      @ end
    mov     r11, #0                     @ offset
.Lc_token:
    nibble  r9
    cmp     r9, #14
    blo     1f
    nibble  r12
    add     r9, r12, r9, lsl #4
    sub     r9, r9, #208
1:  add     r12, r8, r8, lsl #1
    add     r12, r10, r12, lsl #6
    ldr     r4, [r12, r9, lsl #2]
    cmp     r4, #0
    bne     2f
    nibble  r4
    nibble  r12
    orr     r4, r4, r12, lsl #4
    orr     r4, r4, #1 << 24
2:  mov     r9, r4, lsr #24
3:  and     r8, r4, #255
    cmp     r8, #0xf0
    bhs     .Lc_far
    add     r5, r5, r8, lsr #4
    sub     r5, r5, #8
    and     r12, r8, #15
    add     r6, r6, r12
    sub     r6, r6, #8
4:  orr     r12, r11, r5, lsl #16
    orr     r12, r12, r6, lsl #24
    str     r12, [r2], #4
    subs    r12, r6, r5
    addgt   r11, r11, r12
    mov     r4, r4, lsr #8
    sub     r3, r3, #1
    subs    r9, r9, #1
    bne     3b
    cmp     r3, #0
    bgt     .Lc_token
    pop     {r0}
    str     r1, [r0, #4]
    str     r7, [r0, #8]
    pop     {r4-r11, lr}
    bx      lr
.Lc_far:
    nibble  r5
    nibble  r12
    orr     r5, r5, r12, lsl #4
    nibble  r6
    nibble  r12
    orr     r6, r6, r12, lsl #4
    b       4b

    .pool
    .section .iwram, "ax", %progbits
    .arm
    .align 2
@ void car_unpack_to(CarStream *cs, const u8 *stop). Pixels go to EWRAM (16-bit bus), so copies move halfwords.
    .global car_unpack_to
    .type car_unpack_to, %function
car_unpack_to:
    push    {r0, r4-r11, lr}
    mov     r2, r1                      @ stop
    ldmia   r0, {r0, r1, r7, r9, r11, r12}      @ dst, src, bits, rows, col, pixels
    mov     r6, #0                      @ end of the column
    push    {r12}
    cmp     r7, #0
    beq     .Lz_plain
    cmp     r0, r12
    ldrbhi  r4, [r0, #-1]               @ the last pixel
    movls   r4, #0
.Lz_row:                                @ r8 = the row of the last pixel, r4
    add     r8, r4, r4, lsl #1
    add     r8, r9, r8, lsl #4
    cmp     r0, r2
    bhs     .Lz_out
.Lz_op:
    nibble  r3
    cmp     r3, #14
    bhs     .Lz_two
    ldrb    r4, [r8, r3]
.Lz_code:
    cmp     r4, #104                    @ 1..103: a copy; 0 (see-through) goes that way too and comes back
    blo     .Lz_low
.Lz_pixel:
    strb    r4, [r0], #1
    add     r8, r4, r4, lsl #1
    add     r8, r9, r8, lsl #4
    cmp     r0, r2
    blo     .Lz_op
.Lz_out:
    pop     {r12}
    pop     {r3}
    cmp     r6, #0
    subne   r11, r11, #4                @ it looks at this column again
    stmia   r3, {r0, r1, r7, r9, r11}
    pop     {r4-r11, lr}
    bx      lr
.Lz_plain:                              @ not packed (police cars): whole words, up to 3 pixels further into the padding
    subs    r12, r2, r0
    bls     .Lz_out
    subs    r12, r12, #16
    ldmiahs r1!, {r3-r5, r8}
    stmiahs r0!, {r3-r5, r8}
    bhi     .Lz_plain
    ldrlo   r3, [r1], #4
    strlo   r3, [r0], #4
    blo     .Lz_plain
    b       .Lz_out
.Lz_two:
    nibble  r12
    add     r3, r12, r3, lsl #4
    sub     r3, r3, #208
    ldrb    r4, [r8, r3]
    cmp     r4, #224
    bne     .Lz_code
    nibble  r4                          @ in full
    nibble  r12
    orr     r4, r4, r12, lsl #4
    b       .Lz_code
.Lz_column:                             @ on to the column dst is in. r5 = how far back the pixel to the left is
    ldr     r12, [r11, #-4]
    ldr     lr, [r11], #4
    mov     r5, lr, lsl #16
    sub     r5, r5, r12, lsl #16
    mov     r5, r5, lsr #16
    and     r6, lr, #0xff0000
    sub     r5, r5, r6, lsr #16
    and     r12, r12, #0xff0000
    add     r5, r5, r12, lsr #16
    subs    r12, lr, r6, lsl #8         @ end - top, in the top byte
    mov     r6, lr, lsl #16
    mov     r6, r6, lsr #16
    addhi   r6, r6, r12, lsr #24
    ldr     r12, [sp]
    add     r6, r6, r12
    b       .Lz_copy
.Lz_low:
    subs    r3, r4, #1
    bmi     .Lz_pixel
    subs    r12, r3, #56
    bhs     .Lz_any
.Lz_copy:
    cmp     r0, r6
    bhs     .Lz_column
    subs    r12, r3, #24
    bhs     1f
    add     r4, r3, #2
    sub     r12, r0, r5                 @ from: the left neighbour,
    cmp     r3, #23
    bne     .Lz_go
    b       .Lz_long
1:  subs    r3, r12, #16
    sublo   r3, r12, #0
    sub     r12, r0, r5
    sublo   r12, r12, #1                @ the one above it,
    addhs   r12, r12, #1                @ or below it
    add     r4, r3, #2
    cmp     r3, #15
    bne     .Lz_go
.Lz_long:
    nibble  r3
    nibble  lr
    add     r4, r4, r3
    add     r4, r4, lr, lsl #4
.Lz_go:                                 @ r4 pixels from r12 on
    cmp     r4, #3                      @ mostly 2 or 3: no set-up
    bhi     3f
    ldrbeq  r3, [r12], #1
    strbeq  r3, [r0], #1
    ldrb    r3, [r12], #1
    strb    r3, [r0], #1
    ldrb    r4, [r12]
    strb    r4, [r0], #1
    b       .Lz_row
3:  add     r10, r0, r4                 @ to
@ Whole halfwords; a pixel too many at the end is written over by the next code (or falls into the padding of the
@ view's place in the arena).
    tst     r0, #1
    ldrbne  r3, [r12], #1
    strbne  r3, [r0], #1
    addeq   r4, r4, #1
    mov     r4, r4, lsr #1              @ halfwords
    tst     r12, #1
    bne     .Lz_odd
4:  ldrh    r3, [r12], #2
    subs    r4, r4, #1
    strh    r3, [r0], #2
    bgt     4b
.Lz_done:
    mov     r0, r10
    ldrb    r4, [r0, #-1]
    b       .Lz_row
.Lz_odd:                                @ the two ends differ in alignment: a halfword read gives halves of two written
    ldrb    lr, [r12], #1
4:  ldrh    r3, [r12], #2
    orr     lr, lr, r3, lsl #8
    strh    lr, [r0], #2
    mov     lr, r3, lsr #8
    subs    r4, r4, #1
    bgt     4b
    b       .Lz_done
.Lz_any:
    subs    r4, r12, #24
    bhs     .Lz_same
    nibble  r3                          @ from anywhere before (no run: those have a code of their own)
    nibble  lr
    add     r3, r3, lr, lsl #4
    add     r4, r12, #3
    cmp     r12, #23
    mvn     r3, r3
    add     r12, r0, r3
    beq     .Lz_long
    b       .Lz_go
.Lz_same:                               @ the pixel before, over and over: r8 stays
    cmp     r4, #22
    bne     5f
    nibble  r3
    nibble  lr
    add     r4, r4, r3
    add     r4, r4, lr, lsl #4
5:  add     r4, r4, #2
    ldrb    r3, [r0, #-1]
    add     r10, r0, r4
    tst     r0, #1
    strbne  r3, [r0], #1
    subne   r4, r4, #1
    orr     r3, r3, r3, lsl #8
6:  strh    r3, [r0], #2
    subs    r4, r4, #2
    bgt     6b
    mov     r0, r10
    cmp     r0, r2
    blo     .Lz_op
    b       .Lz_out
