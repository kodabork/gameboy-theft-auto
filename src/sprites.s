@ Cars, people and props, far to near (v3.6): one routine for the whole list, from the sorted depths to the pixels.
@ It took the place of draw_sprites, blit, sprite_pairs and four column loops. The C versions in render.c (HOST) are the
@ reference: every pixel is the same.
@
@ A picture is a directory with one word a column, offset | first row << 16 | end << 24, and the pixels of those rows, one
@ column after the other (0 = see-through; tools/make_pack.py). The screen has 120 pairs of pixels a row. A pair shows two
@ columns of the picture, nearly always neighbours, and those rows of them that both have stored (each covers the rows its
@ neighbour needs). From one pair to the next the rows seldom change, so the last ones are kept and tried first; if they
@ do change it is by a few, and .Lrows steps there.
@
@ Registers all through a picture:
@   r7  wall word (col_wiz) of the next pair        r8  its left source column, 12.20
@   r9  source rows a screen row, 16.16             r10 source columns a pixel, 12.20 (negative: mirrored)
@   r11 column directory
    .section .iwram, "ax", %progbits
    .arm
    .align 2

    @ the stack frame. The first seven words are loaded together for every pair.
    .equ S_W,      0                    @ ((1 / depth + 1) << 9) - 1: a wall word above this is nearer than the sprite
    .equ S_PIX,    4                    @ the picture's pixels
    .equ S_V,      8                    @ the rows of the last pair: source position of the first, 16.16,
    .equ S_VE,     12                   @ and of the one after the last,
    .equ S_DST,    16                   @ where the first one is on the screen, less r7 / 2,
    .equ S_N,      20                   @ and how many there are
    .equ S_END,    24                   @ r7 after the last pair that needs no checks
    .equ S_FIRST,  28                   @ r7, r8 at the first pair
    .equ S_X0,     32
    .equ S_STOP,   36                   @ r7 after the last whole pair
    .equ S_EDGE,   40                   @ 1: then half a pair; 2: the first pair is a half; 4: check every pair; 8: a car
    .equ S_BANDS,  44                   @ directories to follow, for further bands of rows (tools/split_rows.py)
    .equ S_WIDTH,  48
    .equ S_RS,     52                   @ first row on the screen
    .equ S_RE,     56                   @ and the end: of the picture, the screen, or where nearer ground starts
    .equ S_ROW0,   60                   @ source position of screen row 0
    .equ S_VMIN,   64                   @ above every source position that would lie over the first row
    .equ S_LIM,    68                   @ source position of the first row that must not be drawn in this pair
    .equ S_TMP,    72
    .equ S_RET,    76
    .equ S_KEY,    80                   @ from here on: struct SprList (render.c)
    .equ S_SPR,    84
    .equ S_EYE,    88
    .equ S_FOCUS,  92
    .equ S_CAMH,   96
    .equ S_BLDS,   100
    .equ S_PAGE,   104
    .equ S_LIM0,   108                  @ source position of screen row S_RE
    .equ S_DIR2,   112                  @ ready-made pairs of pixels (tools/pixel_pairs.py): this band's directory
    .equ S_PIX2,   116                  @ and their pixels
    .equ S_SIZE,   124                  @ (with the nine saved registers a multiple of 8)

    .equ HILLY,    0x80000000
    .equ MAGNIFY,  0xB800               @ fewer source rows a row than this: each is read once and repeated

    .macro  c_call name                 @ C code is Thumb, in ROM or VRAM
    ldr     r12, =\name
    mov     lr, pc
    bx      r12
    .endm

@ void spr_blit(int picture, int sx8, int sb8, int z, int mirrored, unsigned mods): one picture (blit_outline, spr_kit)
    .global spr_blit
spr_blit:
    push    {r4-r11, lr}
    sub     sp, sp, #S_SIZE
    mov     r10, r0
    mov     r5, r3
    mov     r3, r1
    mov     r1, r2
    ldr     r6, [sp, #S_SIZE + 36]
    ldr     r2, [sp, #S_SIZE + 40]
    mov     r6, r6, lsl #15
    orr     r6, r6, r2, lsl #16
    ldr     r2, =recip_z
    ldr     r2, [r2, r5, lsl #2]
    ldr     r0, =skey_                  @ the end of the list: nothing after this one
    str     r0, [sp, #S_KEY]
    ldr     r0, =spr_page
    ldr     r0, [r0]
    str     r0, [sp, #S_PAGE]
    b       .Lpicture

@ void spr_draw(const struct SprList *l)
    .global spr_draw
spr_draw:
    push    {r4-r11, lr}
    sub     sp, sp, #S_SIZE
    ldmia   r0, {r1-r7}
    add     r0, sp, #S_KEY
    stmia   r0, {r1-r7}

.Lnext:
    ldr     r12, [sp, #S_KEY]
    ldr     r4, [r12], #-4              @ depth << 8 | number; a 0 ends the list
    str     r12, [sp, #S_KEY]
    movs    r5, r4, lsr #8
    beq     .Ldone
    and     r4, r4, #255
    ldr     r0, [sp, #S_SPR]
    add     r0, r0, r4, lsl #3
    ldmia   r0, {r6, r8}                @ Sprite
    mov     r7, r6, asr #16             @ height over its own ground
    mov     r9, r8, asr #16             @ how far to the right
    mov     r6, r6, lsl #16
    mov     r6, r6, lsr #16             @ frame, bit 15: mirrored
    bic     r8, r8, r9, lsl #16         @ mods
    bic     r10, r6, #0x8000
    cmp     r10, #0x3E80                @ stains, trees, street props, cats, water towers, lights
    bhs     .Lspecial
.Lplain:
    ldr     r3, [sp, #S_EYE]            @ the eye over flat ground
    cmp     r3, #HILLY
    beq     .Lhills
.Lstand:
    sub     r11, r3, r7                 @ the eye over the sprite's foot
    ldr     r2, =recip_z
    ldr     r2, [r2, r5, lsl #2]        @ 1 / z
    mul     r0, r2, r11
    mov     r1, r0, asr #8
    add     r1, r1, #0x5000             @ foot, rows 8.8 (the horizon is row 80)
    mul     r0, r2, r9
    mov     r3, r0, asr #9
    add     r3, r3, #0x3C00             @ middle, pairs 8.8
    tst     r10, #0x4000
    bne     .Lother                     @ a light, or someone with a red outline
    cmp     r9, #0
    beq     .Lmiddle
.Lmods:
    cmp     r8, #0
    bne     .Lpainted

@ r10 the picture's number, r5 z, r2 1 / z, r3 middle, r1 foot, r6 frame | mods << 16
.Lpicture:
    ldr     r11, =spr_frames
.Lsize:
    add     r12, r10, r10, lsl #1
    add     r12, r11, r12, lsl #2
    ldmia   r12, {r4, r7, r12}          @ SprFrame: w | h << 8 | ox << 16, oy | upx << 16, finer | coarser << 16
    mov     r9, r7, lsr #16
    add     r0, r9, r9, lsl #2          @ another size of it (LOD_COARSE, LOD_FINE)?
    rsb     lr, r0, r0, lsl #5
    cmp     lr, r5, lsl #7              @ upx * 155 < z * 128
    blo     .Lcoarser
    rsb     lr, r0, r0, lsl #4
    cmp     lr, r5, lsl #7              @ upx * 75 > z * 128
    bhi     .Lfiner
.Lsized:
    mov     r0, r5, lsl #16
    ldr     r12, =upx_m
    cmp     r9, #512
    bhs     .Lhalve
.Lscale:
    ldr     r12, [r12, r9, lsl #2]      @ 2^37 / upx, rounded up
    umull   lr, r9, r12, r0             @ hi >> 5 = (z << 16) / upx
    ldr     r12, =3196254733            @ 2^37 / 43, rounded up
    bic     r0, r9, #31
    umull   lr, r9, r12, r0             @ hi >> 4 = that * 64 / 43
    mov     r9, r9, lsr #4
    cmp     r9, #4096
    movlo   r9, #4096
    mov     r0, r9, lsr #4
    cmp     r0, #32768
    bhs     .Ltiny
    ldr     r12, =div_recip
    ldr     r12, [r12, r0, lsl #2]
    sub     lr, r0, #1
    mov     r12, r12, lsr #2            @ 2^30 / r0; the table has (2^32 - 1) / r0: one short for a power of two
    tst     lr, r0
    addeq   r12, r12, #1
.Lextent:
    mov     r11, r4, lsl #8
    mov     r11, r11, asr #24
    and     r5, r4, #255
    tst     r6, #0x8000
    addne   r11, r11, r5                @ mirrored: the other edge is the left one
    rsbne   r11, r11, #0
    mul     lr, r12, r11
    mov     lr, lr, asr #10
    add     r3, lr, r3, lsl #1          @ left edge, pixels 8.8
    mul     lr, r12, r5
    add     lr, r3, lr, lsr #10         @ right edge
    add     r11, r3, #127
    mov     r11, r11, asr #8            @ pixels r11 to lr - 1
    add     lr, lr, #127
    mov     lr, lr, asr #8
    cmp     lr, #240
    movgt   lr, #240
    cmp     r11, lr
    bge     .Lnext
    cmp     lr, #0
    ble     .Lnext
    mov     r7, r7, lsl #16
    mov     r7, r7, asr #16
    mul     r5, r12, r7
    add     r1, r1, r5, asr #10         @ top edge, rows 8.8
    and     r7, r4, #0xff00
    mov     r7, r7, lsr #8
    mul     r5, r12, r7
    add     r8, r1, r5, lsr #10         @ bottom edge
    add     r8, r8, #127
    mov     r8, r8, asr #8
    cmp     r8, #160
    movgt   r8, #160
    add     r5, r1, #127
    movs    r5, r5, asr #8
    movmi   r5, #0
    cmp     r5, r8                      @ rows r5 to r8 - 1
    bge     .Lnext
    @ Many sprites stand wholly behind a building: find the first pair that shows.
    mvn     r2, r2
    mvn     r2, r2, lsl #9
    mov     r0, r11, asr #1
    bic     r0, r0, r0, asr #31
    ldr     r12, =col_wiz
    add     r7, r12, r0, lsl #2
    add     r0, lr, #1
    bic     r0, r0, #1
    add     r12, r12, r0, lsl #1
    mvn     r5, r5
    mov     r5, r5, lsl #24             @ -(first row + 1): the sum below has a carry if the wall's top is lower
1:  ldr     r0, [r7], #4
    cmp     r2, r0
    cmnlo   r5, r0, lsl #24
    bhs     2f
    cmp     r7, r12
    bne     1b
    b       .Lnext

2:  str     r2, [sp, #S_W]
    sub     r7, r7, #4
    mvn     r5, r5, lsr #24
    and     r5, r5, #255
    cmp     r5, #80
    bls     .Lsky
.Lskydone:
    ldr     r2, =col_wiz
    sub     r2, r7, r2
    rsb     r0, r2, r11, lsl #1
    and     lr, lr, #1                  @ an odd right edge: half a pair at the end
    cmp     r0, #2
    orreq   lr, lr, #2                  @ an odd left edge (and that pair shows)
    tst     lr, #1
    subne   r12, r12, #4
    mov     r0, r9, lsr #4
    add     r2, r2, #1
    rsb     r3, r3, r2, lsl #7
    mul     r11, r3, r0                 @ source column at the middle of the first pixel
    rsb     r3, r1, r5, lsl #8
    add     r3, r3, #128
    mul     r1, r3, r0
    mov     r1, r1, lsr #4              @ source row at the middle of the first row
    mov     r0, r0, lsl #8
    tst     r6, #0x8000
    andne   r3, r4, #255
    rsbne   r11, r11, r3, lsl #20
    subne   r11, r11, #1
    rsbne   r0, r0, #0
    ldr     r3, =spr_ylim
    ldr     r3, [r3]
    cmp     r8, r3
    movgt   r8, r3
    cmp     r5, r8
    bge     .Lnext
    str     r5, [sp, #S_RS]
    str     r8, [sp, #S_RE]
    mul     r3, r9, r5
    sub     r3, r1, r3
    str     r3, [sp, #S_ROW0]
    mla     r3, r9, r8, r3
    str     r3, [sp, #S_LIM0]
    and     r2, r4, #0xff00
    cmp     r3, r2, lsl #8              @ lo: cut off before the picture's last row,
    cmphs   r9, #MAGNIFY                @ much magnified
    add     r2, r1, #1
    cmphs   r9, r2                      @ or cut off at the top: every pair takes the checked way (.Lband)
    orrlo   lr, lr, #4
    sub     r2, r2, r9
    str     r2, [sp, #S_VMIN]
    cmp     r10, #0x1AC0                @ (the last car's far views do without)
    orrlo   lr, lr, #8
    add     r2, r1, r9
    ldr     r3, [sp, #S_PAGE]
    rsb     r5, r5, r5, lsl #4
    add     r3, r3, r5, lsl #4
    mov     r5, #1
    add     r8, sp, #S_V
    stmia   r8, {r1, r2, r3, r5}        @ to start from: the first row alone
    add     r8, sp, #S_FIRST
    stmia   r8, {r7, r11, r12, lr}
    mov     r8, r11
    ldr     r1, =spr_pack
    ldr     r3, [r1, r10, lsl #2]
    add     r3, r1, r3
    ldr     r2, [r3], #4                @ the pixels' offset | further bands << 28 | packed << 31
    cmp     r2, #0x80000000
    cmplo   r6, #0x10000
    bhs     .Lunpack                    @ packed, or in other colours
    mov     r10, r0
    mov     r11, r3
    mov     r5, r2, lsr #28
    str     r5, [sp, #S_BANDS]
    and     r4, r4, #255
    str     r4, [sp, #S_WIDTH]
    tst     r2, #0x08000000
    bic     r2, r2, #0xf8000000
    add     r2, r2, r1
    str     r2, [sp, #S_PIX]
    bne     .Lready
.Lbandstart:
    ldr     r5, [sp, #S_EDGE]
    tst     r5, #2
    bne     .Lleft
.Lleftdone:
    ldr     lr, [sp, #S_STOP]
    tst     r5, #4
    movne   lr, r7
    tst     r5, #16
    movne   lr, #0
    str     lr, [sp, #S_END]
    b       .Lpair
    .ltorg

@ ---- rows ------------------------------------------------------------------------------------------------------------
@ Other rows than the last pair's. r2 = first row - wanted, r4 = end - wanted (source positions), r12 wanted first row,
@ r3, r5, r6 the last rows (S_V, S_DST, S_N), r0, r1 row 0 of the two columns.
.Lup8:
    sub     r2, r2, r9, lsl #3
    sub     r5, r5, #1920
    add     r6, r6, #8
    b       .Ltop
.Ldown8:
    add     r2, r2, r9, lsl #3
    add     r5, r5, #1920
    sub     r6, r6, #8
    b       .Ltop
.Lrows:
    cmp     r12, #0xff0000              @ a column with nothing in it
    beq     .Lpair
.Ltop:
    cmp     r2, r9
    blo     .Lbottom
    cmp     r2, #0
    blt     2f
    cmp     r2, r9, lsl #3
    bge     .Lup8
1:  sub     r2, r2, r9
    sub     r5, r5, #240
    add     r6, r6, #1
    cmp     r2, r9
    bhs     1b
    b       .Lbottom
2:  cmn     r2, r9, lsl #3
    ble     .Ldown8
3:  add     r5, r5, #240
    sub     r6, r6, #1
    adds    r2, r2, r9
    bmi     3b
.Lbottom:
    cmp     r4, r9
    blo     .Lset
    cmp     r4, #0
    blt     2f
    cmp     r4, r9, lsl #3
    subge   r4, r4, r9, lsl #3
    subge   r6, r6, #8
    bge     .Lbottom
1:  sub     r4, r4, r9
    sub     r6, r6, #1
    cmp     r4, r9
    bhs     1b
    b       .Lset
2:  cmn     r4, r9, lsl #3
    addle   r4, r4, r9, lsl #3
    addle   r6, r6, #8
    ble     .Lbottom
3:  add     r6, r6, #1
    adds    r4, r4, r9
    bmi     3b
.Lset:
    cmp     r6, #0
    ble     .Lpair
    add     r3, r2, r12
    mla     r4, r9, r6, r3
    add     lr, sp, #S_V
    stmia   lr, {r3-r6}
    cmp     r1, #1
    beq     .Lpairs
    cmp     r0, r1
    beq     .Lone
    cmp     r9, #MAGNIFY
    blo     .Lmagnify

@ ---- pixels ----------------------------------------------------------------------------------------------------------
@ r0, r1 row 0 of the two columns, r3 source position, r5 S_DST, r6 rows
.Ldraw:
    add     r5, r5, r7, lsr #1
    rsb     r4, r6, #0
    and     r4, r4, #7
    add     pc, pc, r4, lsl #5          @ eight instructions a row
    nop
1:  .rept 8
    ldrb    r2, [r0, r3, lsr #16]
    ldrb    r4, [r1, r3, lsr #16]
    add     r3, r3, r9
    cmp     r2, #0
    cmpne   r4, #0
    orrne   r2, r2, r4, lsl #8
    strhne  r2, [r5], #240
    bleq    .Lhalfpair
    .endr
    subs    r6, r6, #8
    bgt     1b

.Lpair:
    ldmia   sp, {r1-r6, lr}
    cmp     r7, lr
    bhs     .Lband
    ldr     r0, [r7], #4
    cmp     r1, r0
    tsths   r0, #256
    bne     .Lclip                      @ a wall in front of it, or a guard rail somewhere
    mov     r0, r8, lsr #20
    add     r12, r8, r10
    add     r8, r12, r10
    mov     r12, r12, lsr #20
    sub     lr, r12, r0
    add     lr, lr, #1
    cmp     lr, #2
    bhi     .Lfar
.Lnear:
    ldr     r0, [r11, r0, lsl #2]
    ldr     r1, [r11, r12, lsl #2]
    cmp     r0, r1
    beq     .Lsame
    movlo   lr, r0, lsr #24
    movhs   lr, r1, lsr #24
    sub     r4, r4, lr, lsl #16
    and     r12, r0, #0xff0000
    and     lr, r1, #0xff0000
    mov     r0, r0, lsl #16
    mov     r1, r1, lsl #16
    add     r0, r2, r0, lsr #16
    add     r1, r2, r1, lsr #16
    sub     r0, r0, r12, lsr #16
    sub     r1, r1, lr, lsr #16
    cmp     r12, lr
    movlo   r12, lr
    sub     r2, r3, r12
    cmp     r2, r9                      @ the same rows as the last pair: the first and the end are the nearest
    cmplo   r4, r9                      @ screen rows at or after the wanted source rows
    blo     .Ldraw
    b       .Lrows

.Lhalfpair:                             @ one of the two is see-through, or both
    orrs    r2, r2, r4, lsl #8
    addeq   r5, r5, #240
    bxeq    lr
    ldrh    r12, [r5]
    cmp     r4, #0
    andeq   r12, r12, #0xff00
    andne   r12, r12, #0xff
    orr     r2, r2, r12
    strh    r2, [r5], #240
    bx      lr

@ Stretched by more than 1.4 (right in front of the camera): two reads a source row, then the rows that show it. After the
@ last row addsne leaves the carry of subs set, so every loop ends in .Lmload.
.Lmagnify:
    add     r5, r5, r7, lsr #1
    add     r0, r0, r3, lsr #16
    add     r1, r1, r3, lsr #16
    mov     r3, r3, lsl #16
.Lmload:
    cmp     r6, #0
    beq     .Lpair
    ldrb    r2, [r0], #1
    ldrb    r4, [r1], #1
    orrs    r12, r2, r4, lsl #8
    beq     2f
    cmp     r2, #0
    cmpne   r4, #0
    beq     3f
1:  .rept 3
    strh    r12, [r5], #240
    subs    r6, r6, #1
    addsne  r3, r3, r9, lsl #16
    bcs     .Lmload
    .endr
    b       1b
2:  add     r5, r5, #240
    subs    r6, r6, #1
    addsne  r3, r3, r9, lsl #16
    bcc     2b
    b       .Lmload
3:  cmp     r2, #0
    moveq   r4, #0xff
    movne   r4, #0xff00
4:  ldrh    r2, [r5]
    and     r2, r2, r4
    orr     r2, r2, r12
    strh    r2, [r5], #240
    subs    r6, r6, #1
    addsne  r3, r3, r9, lsl #16
    bcc     4b
    b       .Lmload

@ Both pixels show the same column (the picture is stretched): one read, and a byte written to VRAM fills both. A new
@ source row is read on the carry; it also calls .Lhole if that pixel is see-through. lr is then the next row's place in
@ the loop.
.Lsame:
    and     r12, r0, #0xff0000
    mov     lr, r0, lsr #24
    sub     r4, r4, lr, lsl #16
    mov     r0, r0, lsl #16
    add     r0, r2, r0, lsr #16
    sub     r0, r0, r12, lsr #16
    mov     r1, r0
    sub     r2, r3, r12
    cmp     r2, r9
    cmplo   r4, r9
    bhs     .Lrows
.Lone:
    cmp     r9, #0x10000
    bhs     .Ldraw                      @ (shrunk: two columns with the same pixels)
    add     r5, r5, r7, lsr #1
    add     r0, r0, r3, lsr #16
    mov     r3, r3, lsl #16
    rsb     r4, r6, #0
    and     r4, r4, #7
    add     r4, r4, r4, lsl #2
    cmp     r0, r0                      @ the way in is the end of the row before: carry set, so it reads
    add     pc, pc, r4, lsl #2
    nop
    ldrbcs  r2, [r0], #1
    rsbscs  r12, r2, #0
    blcs    .Lhole
1:  .rept 8
    strb    r2, [r5], #240
    adds    r3, r3, r9, lsl #16
    ldrbcs  r2, [r0], #1
    rsbscs  r12, r2, #0
    blcs    .Lhole
    .endr
.Loneend:
    subs    r6, r6, #8
    bgt     1b
    b       .Lpair
.Lhole:
    adr     r1, .Loneend
1:  cmp     r1, lr
    subeq   lr, lr, #160
    subseq  r6, r6, #8
    ble     .Lpair
    add     r5, r5, #240
    add     lr, lr, #20
    adds    r3, r3, r9, lsl #16
    bcc     1b
    ldrb    r2, [r0], #1
    cmp     r2, #0
    beq     1b
    bx      lr

@ ---- ready-made pairs of pixels --------------------------------------------------------------------------------------
@ Trees, lamps and the like (tools/pixel_pairs.py). r3 = the picture's directory, r9 less than 2 rows a row.
.Lready:
    movs    lr, r9, lsr #17
    tsteq   r6, #0x8000                 @ (nor mirrored)
    bne     .Lbandstart
    ldr     r2, [r3, #-8]
    add     r2, r1, r2
    ldr     r4, [r2], #4
    add     r4, r1, r4
    add     r5, sp, #S_DIR2
    stmia   r5, {r2, r4}
    ldr     r5, [sp, #S_EDGE]
    orr     r5, r5, #16
    str     r5, [sp, #S_EDGE]
.Lreadyband:                            @ any of its rows in sight?
    ldr     r2, [sp, #S_DIR2]
    ldr     r2, [r2]
    mov     r4, r2, lsr #24
    and     r2, r2, #0xff0000
    ldr     r5, [sp, #S_LIM0]
    cmp     r2, r5
    bge     .Lrightdone
    ldr     r5, [sp, #S_VMIN]
    cmp     r5, r4, lsl #16
    blt     .Lbandstart
    b       .Lrightdone

.Lreadycut:                             @ a wall in front of it, or a guard rail somewhere
    bl      .Llimit
    addle   r8, r8, r10, lsl #1
    ble     .Lreadypair
    ldr     r12, [sp, #S_LIM]
    b       1f
.Lreadypair:
    ldr     lr, [sp, #S_STOP]
    ldr     r1, [sp, #S_W]
    cmp     r7, lr
    beq     .Lbandend
    ldr     r0, [r7], #4
    ldr     r12, [sp, #S_LIM0]
    cmp     r1, r0
    tsths   r0, #256
    bne     .Lreadycut
1:  mov     r0, r8, lsr #20             @ r12 = source position of the first row not to be drawn
    add     r1, r8, r10
    add     r8, r1, r10
    rsbs    r1, r0, r1, lsr #20         @ 0, 1 or 2 columns to the next one
    beq     .Lreadyone
    ldr     lr, [sp, #S_DIR2]
    add     lr, lr, r0, lsl #3
    ldr     r2, [lr, r1, lsl #2]
    ldr     lr, [sp, #S_PIX2]
    mov     r1, #1
    mov     r0, r2, lsl #16
    add     r0, lr, r0, lsr #15
    and     r3, r2, #0xff0000
    sub     r0, r0, r3, lsr #15         @ row 0 of the pairs
2:  mov     r2, r2, lsr #24
    cmp     r12, r2, lsl #16
    movgt   r12, r2, lsl #16            @ r12 = the end of its rows
    ldr     r2, [sp, #S_VMIN]
    cmp     r3, r2
    movlt   r3, r2                      @ r3 = the first
    cmp     r3, r12
    bge     .Lreadypair
    mov     r2, r12
    mov     r12, r3
    add     lr, sp, #S_V
    ldmia   lr, {r3-r6}
    sub     r4, r4, r2
    sub     r2, r3, r12
    cmp     r2, r9
    cmplo   r4, r9
    bhs     .Ltop
    cmp     r1, #1
    beq     .Lpairs
    b       .Lone
.Lreadyone:                             @ both pixels show one column: as it is stored for everything else
    ldr     r2, [r11, r0, lsl #2]
    ldr     lr, [sp, #S_PIX]
    mov     r0, r2, lsl #16
    add     r0, lr, r0, lsr #16
    and     r3, r2, #0xff0000
    sub     r0, r0, r3, lsr #16
    mov     r1, r0
    b       2b

@ r0 row 0 of the pairs, r3 source position, r5 S_DST, r6 rows. A pair with a see-through pixel is below 256.
.Lpairs:
    add     r5, r5, r7, lsr #1
    mov     r2, r3, lsr #16
    add     r0, r0, r2, lsl #1
    mov     r3, r3, lsl #16
    rsb     r4, r6, #0
    and     r4, r4, #7
    cmp     r9, #0x10000
    bhs     .Lpairs2
    add     r4, r4, r4, lsl #2          @ less than a row a row: as in .Lone
    cmp     r0, r0
    add     pc, pc, r4, lsl #2
    nop
    ldrhcs  r2, [r0], #2
    rsbscs  r12, r2, #255
    blcs    .Lhalf1
1:  .rept 8
    strh    r2, [r5], #240
    adds    r3, r3, r9, lsl #16
    ldrhcs  r2, [r0], #2
    rsbscs  r12, r2, #255
    blcs    .Lhalf1
    .endr
.Lpairs1end:
    subs    r6, r6, #8
    bgt     1b
    b       .Lreadypair
.Lhalf1:                                @ one pixel or none, for as many rows as show it
    adr     r1, .Lpairs1end
    cmp     r2, #120
    beq     3f
    tst     r2, #128
    bic     r2, r2, #128
    add     r2, r2, #104
    movne   r2, r2, lsl #8
    movne   r4, #0xff
    moveq   r4, #0xff00
1:  cmp     r1, lr
    subeq   lr, lr, #160
    subseq  r6, r6, #8
    ble     .Lreadypair
    ldrh    r12, [r5]
    and     r12, r12, r4
    orr     r12, r12, r2
    strh    r12, [r5], #240
    add     lr, lr, #20
    adds    r3, r3, r9, lsl #16
    bcc     1b
2:  ldrh    r2, [r0], #2
    cmp     r2, #256
    blo     .Lhalf1
    bx      lr
3:  cmp     r1, lr
    subeq   lr, lr, #160
    subseq  r6, r6, #8
    ble     .Lreadypair
    add     r5, r5, #240
    add     lr, lr, #20
    adds    r3, r3, r9, lsl #16
    bcc     3b
    b       2b

.Lpairs2:                               @ 1..2 rows a row
    add     r4, r4, r4, lsl #1
    add     pc, pc, r4, lsl #3
    nop
1:  .rept 8
    ldrh    r2, [r0], #2
    adds    r3, r3, r9, lsl #16
    addcs   r0, r0, #2
    cmp     r2, #256
    strhhs  r2, [r5], #240
    bllo    .Lhalf2
    .endr
    subs    r6, r6, #8
    bgt     1b
    b       .Lreadypair
.Lhalf2:
    cmp     r2, #120
    addeq   r5, r5, #240
    bxeq    lr
    ldrh    r12, [r5]
    tst     r2, #128
    bic     r2, r2, #128
    add     r2, r2, #104
    andeq   r12, r12, #0xff00
    andne   r12, r12, #0xff
    orreq   r12, r12, r2
    orrne   r12, r12, r2, lsl #8
    strh    r12, [r5], #240
    bx      lr

@ ---- the end of the pairs --------------------------------------------------------------------------------------------
.Lband:
    cmp     lr, #0
    beq     .Lreadypair
    ldr     lr, [sp, #S_STOP]
    cmp     r7, lr
    bne     .Lchecked
.Lbandend:
    ldr     r5, [sp, #S_EDGE]
    tst     r5, #1
    bne     .Lright
.Lrightdone:
    ldr     r5, [sp, #S_BANDS]
    subs    r5, r5, #1
    bmi     .Lnext
    str     r5, [sp, #S_BANDS]
    ldr     r4, [sp, #S_WIDTH]
    add     r11, r11, r4, lsl #2
    ldr     r7, [sp, #S_FIRST]
    ldr     r8, [sp, #S_X0]
    ldr     r5, [sp, #S_EDGE]
    tst     r5, #16
    beq     .Lbandstart
    ldr     r2, [sp, #S_DIR2]
    add     r2, r2, r4, lsl #3
    add     r2, r2, #4
    str     r2, [sp, #S_DIR2]
    b       .Lreadyband
.Lchecked:                              @ every pair comes this way: S_END is always the next one
    ldr     r0, [r7], #4
    str     r7, [sp, #S_END]

@ ---- a pair that may be cut off --------------------------------------------------------------------------------------
@ r0 its wall word, r1 S_W
.Lclip:
    bl      .Llimit
    addle   r8, r8, r10, lsl #1
    ble     .Lpair
    mov     r0, r8, lsr #20
    add     r12, r8, r10
    add     r8, r12, r10
    mov     r12, r12, lsr #20
    sub     lr, r12, r0
    add     lr, lr, #1
    cmp     lr, #2
    bhi     .Lfarcut
.Lnearcut:
    ldr     r2, [r11, r0, lsl #2]
    ldr     r3, [r11, r12, lsl #2]
.Lboth:                                 @ the rows both columns have, down to S_LIM
    and     r12, r2, #0xff0000
    and     lr, r3, #0xff0000
    cmp     r12, lr
    movlo   r12, lr
    cmp     r2, r3
    movlo   r4, r2, lsr #24
    movhs   r4, r3, lsr #24
    mov     r4, r4, lsl #16
    ldr     lr, [sp, #S_VMIN]
    cmp     r12, lr
    movlt   r12, lr
    ldr     lr, [sp, #S_LIM]
    cmp     r4, lr
    movgt   r4, lr
    cmp     r12, r4
    bge     .Lpair
    ldr     lr, [sp, #S_PIX]
    mov     r0, r2, lsl #16
    mov     r1, r3, lsl #16
    add     r0, lr, r0, lsr #16
    add     r1, lr, r1, lsr #16
    and     r2, r2, #0xff0000
    and     r3, r3, #0xff0000
    sub     r0, r0, r2, lsr #16
    sub     r1, r1, r3, lsr #16
    mov     r2, r4
    add     lr, sp, #S_V
    ldmia   lr, {r3-r6}
    sub     r4, r4, r2
    sub     r2, r3, r12
    b       .Ltop

@ The first row not to be drawn in a pair, r12, and its source position in S_LIM: the sprite's own end, the top of a wall
@ in front of it, the top of a guard rail in front of it. r0 the pair's wall word, r1 S_W. le: nothing shows.
.Llimit:
    ldr     r12, [sp, #S_RE]
    cmp     r1, r0
    andlo   r3, r0, #255
    cmplo   r3, r12
    movlo   r12, r3
    tst     r0, #256
    bne     2f
1:  ldr     r3, [sp, #S_ROW0]
    mla     r2, r9, r12, r3
    str     r2, [sp, #S_LIM]
    ldr     r3, [sp, #S_RS]
    cmp     r12, r3
    bx      lr
2:  ldr     r2, =col_wiz + 4
    sub     r3, r7, r2
    ldr     r2, =col_liz
    ldr     r2, [r2, r3]
    cmp     r1, r2, lsl #9
    bhs     1b
    ldr     r2, =col_ltop
    mov     r3, r3, lsr #1
    ldrsh   r2, [r2, r3]
    cmp     r2, r12
    movlt   r12, r2
    b       1b

@ ---- columns further apart than one ----------------------------------------------------------------------------------
@ Shrunk pictures. A column has stored the rows its neighbour needs (a car's column those of two on either side), so
@ here the two may need different rows: those only one of them has are drawn alone.
.Lfar:                                  @ from .Lpair: not cut off
    ldr     r1, [sp, #S_EDGE]
    tst     r1, #8
    beq     1f
    add     lr, lr, #1
    cmp     lr, #4
    bls     .Lnear
1:  mvn     r1, #0x80000000
    str     r1, [sp, #S_LIM]
    b       .Lapart
.Lfarcut:                               @ from .Lclip
    ldr     r1, [sp, #S_EDGE]
    tst     r1, #8
    beq     .Lapart
    add     lr, lr, #1
    cmp     lr, #4
    bls     .Lnearcut
.Lapart:
    ldr     r2, [r11, r0, lsl #2]
    ldr     r3, [r11, r12, lsl #2]
    and     r4, r2, #0xff0000
    mov     r5, r2, lsr #24
    and     r6, r3, #0xff0000
    mov     r12, r3, lsr #24
    cmp     r4, r5, lsl #16
    bhs     .Lrightonly
    cmp     r6, r12, lsl #16
    bhs     .Lleftonly
    cmp     r4, r12, lsl #16
    cmplo   r6, r5, lsl #16
    bhs     .Lapartrows
    cmp     r4, r6                      @ rows above the common ones
    beq     2f
    bhi     1f
    mov     r0, r2
    mov     r1, r4
    mov     r12, r6
    bl      .Lleftrows
    b       2f
1:  mov     r0, r3
    mov     r1, r6
    mov     r12, r4
    bl      .Lrightrows
2:  mov     r4, r2, lsr #24             @ rows below them
    mov     r6, r3, lsr #24
    cmp     r4, r6
    beq     .Lboth
    blo     3f
    mov     r0, r2
    mov     r1, r6, lsl #16
    mov     r12, r4, lsl #16
    bl      .Lleftrows
    b       .Lboth
3:  mov     r0, r3
    mov     r1, r4, lsl #16
    mov     r12, r6, lsl #16
    bl      .Lrightrows
    b       .Lboth
.Lapartrows:
    mov     r0, r2
    bl      .Lleftall
.Lrightonly:
    mov     r0, r3
    bl      .Lrightall
    b       .Lpair
.Lleftonly:
    mov     r0, r2
    bl      .Lleftall
    b       .Lpair

@ ---- half a pair at either edge --------------------------------------------------------------------------------------
.Lleft:
    ldr     r0, [r7], #4
    ldr     r1, [sp, #S_W]
    bl      .Llimit
    add     r0, r8, r10
    add     r8, r0, r10
    mov     r0, r0, lsr #20
    ldrgt   r0, [r11, r0, lsl #2]
    blgt    .Lrightall
    ldr     r5, [sp, #S_EDGE]
    b       .Lleftdone
.Lright:
    ldr     r0, [r7], #4
    bl      .Llimit
    mov     r0, r8, lsr #20
    ldrgt   r0, [r11, r0, lsl #2]
    blgt    .Lleftall
    b       .Lrightdone

@ Rows of one column (r0 its directory word), from source position r1 to r12, or all it has: the left or right pixels of
@ this pair. Keeps r2, r3.
.Lleftall:
    and     r1, r0, #0xff0000
    mov     r12, r0, lsr #24
    mov     r12, r12, lsl #16
.Lleftrows:
    str     lr, [sp, #S_RET]
    bl      .Lseek
1:  cmp     r4, r12
    ldrge   pc, [sp, #S_RET]
    ldrb    r1, [r0, r4, lsr #16]
    add     r4, r4, r9
    cmp     r1, #0
    ldrhne  r5, [r6]
    andne   r5, r5, #0xff00
    orrne   r5, r5, r1
    strhne  r5, [r6]
    add     r6, r6, #240
    b       1b
.Lrightall:
    and     r1, r0, #0xff0000
    mov     r12, r0, lsr #24
    mov     r12, r12, lsl #16
.Lrightrows:
    str     lr, [sp, #S_RET]
    bl      .Lseek
1:  cmp     r4, r12
    ldrge   pc, [sp, #S_RET]
    ldrb    r1, [r0, r4, lsr #16]
    add     r4, r4, r9
    cmp     r1, #0
    ldrhne  r5, [r6]
    andne   r5, r5, #0xff
    orrne   r5, r5, r1, lsl #8
    strhne  r5, [r6]
    add     r6, r6, #240
    b       1b
.Lseek:                                 @ r0 row 0 of the column, r4 source position and r6 address of the first row, r12 the end
    ldr     r4, [sp, #S_VMIN]
    cmp     r1, r4
    movlt   r1, r4
    ldr     r4, [sp, #S_LIM]
    cmp     r12, r4
    movgt   r12, r4
    cmp     r1, r12
    ldrge   pc, [sp, #S_RET]
    str     r12, [sp, #S_TMP]
    and     r4, r0, #0xff0000
    mov     r0, r0, lsl #16
    mov     r0, r0, lsr #16
    sub     r0, r0, r4, lsr #16
    ldr     r4, [sp, #S_PIX]
    add     r0, r0, r4
    add     r12, sp, #S_V
    ldmia   r12, {r4, r5, r6, r12}
    cmp     r1, r5                      @ start from the nearer end of the last pair's rows
    movge   r4, r5
    rsbge   r12, r12, r12, lsl #4
    addge   r6, r6, r12, lsl #4
    subs    r5, r4, r1
    bmi     3f
1:  cmp     r5, r9, lsl #3
    subge   r5, r5, r9, lsl #3
    subge   r6, r6, #1920
    bge     1b
2:  cmp     r5, r9
    subhs   r5, r5, r9
    subhs   r6, r6, #240
    bhs     2b
    b       5f
3:  cmn     r5, r9, lsl #3
    addle   r5, r5, r9, lsl #3
    addle   r6, r6, #1920
    ble     3b
4:  cmp     r5, #0
    addlt   r5, r5, r9
    addlt   r6, r6, #240
    blt     4b
5:  add     r4, r5, r1
    add     r6, r6, r7, lsr #1
    ldr     r12, [sp, #S_TMP]
    bx      lr

@ ---- the less common ways through the set-up -------------------------------------------------------------------------
.Lspecial:
    ldr     r0, =BLOOD_POOL
    sub     r0, r10, r0
    cmp     r0, #15
    sublo   r5, r5, #48                 @ stains on the ground sort 3 m further away, under what stands on them
    blo     .Lplain
    cmp     r0, #PROP_WATERTOWER - BLOOD_POOL
    bne     .Lplain
    ldr     r3, [sp, #S_EYE]
    cmp     r3, #HILLY
    beq     .Lplain
    bl      .Lroof
    b       .Lplain
.Lroof:                                 @ a water tower's height is its building's number: stand it on the roof
    ldr     r0, [sp, #S_BLDS]
    rsb     r7, r7, r7, lsl #3
    add     r7, r0, r7, lsl #3
    ldrh    r7, [r7, #48]
    bx      lr

.Lhills:                                @ on the ground as it is drawn at this depth (spr_ground)
    ldr     r0, =hz_of
    sub     r1, r5, #64
    cmp     r1, #8
    movlt   r1, #8
    ldrb    r0, [r0, r1, lsr #4]
    ldr     r3, =hill_t
    add     r0, r0, #216
    ldrb    r0, [r3, r0]
    ldr     r1, =spr_ylim               @ nearer ground from this row down
    str     r0, [r1]
    mov     r0, r5, lsr #8
    add     r3, r3, r0, lsl #1
    ldrsh   r1, [r3]
    ldrsh   r2, [r3, #2]
    sub     r2, r2, r1
    and     r0, r5, #255
    mul     r3, r2, r0
    add     r1, r1, r3, asr #8
    ldr     r2, =PROP_WATERTOWER
    cmp     r10, r2
    bne     1f
    mov     r0, r7
    c_call  tower_base
    mov     r1, r0
    bl      .Lroof
1:  ldr     r3, [sp, #S_CAMH]
    sub     r3, r3, r1
    b       .Lstand

.Lmiddle:                               @ straight ahead: you? The starter car has ready-made views (spr_focus)
    ldr     r0, [sp, #S_FOCUS]
    cmp     r4, r0
    tsteq   r8, #63
    bne     .Lmods
    ldr     r0, [sp, #S_SPR]
    add     r0, r0, r4, lsl #3
    mov     r9, r1
    mov     r4, r3
    str     r11, [sp, #-8]!
    mov     r2, r1
    mov     r1, r3
    mov     r3, r5
    c_call  spr_focus
    add     sp, sp, #8
    cmp     r0, #0
    bne     .Lnext
    mov     r1, r9
    mov     r3, r4
    ldr     r4, [sp, #S_FOCUS]
    ldr     r2, =recip_z
    ldr     r2, [r2, r5, lsl #2]
    b       .Lmods
.Lpainted:
    tst     r8, #0x20C0                 @ (SPR_DENT: something may hang from it)
    tsteq   r8, #0xC700                 @ SPR_LEANS, or what you wear
    orreq   r6, r6, r8, lsl #16
    beq     .Lpicture
    ldr     r0, [sp, #S_SPR]            @ with extra body parts (spr_kit)
    add     r0, r0, r4, lsl #3
    mov     r2, r1
    mov     r1, r3
    mov     r3, r5
    c_call  spr_kit
    b       .Lnext
.Lother:
    cmp     r10, #0x7F00
    bhs     .Llamp
    mov     r6, r6, lsr #15
    str     r8, [sp, #-4]!              @ blit_outline(&spr_frames[...], sx8, sb8, z, mirrored, mods)
    str     r6, [sp, #-4]!
    bic     r10, r10, #0x4000
    add     r10, r10, r10, lsl #1
    ldr     r0, =spr_frames
    add     r0, r0, r10, lsl #2
    mov     r2, r1
    mov     r1, r3
    mov     r3, r5
    c_call  blit_outline
    add     sp, sp, #8
    b       .Lnext
.Llamp:                                 @ lamp_dot(sx8, sb8, z, kind)
    mov     r0, r3
    mov     r2, r5
    and     r3, r10, #15
    c_call  lamp_dot
    b       .Lnext

.Lcoarser:
    movs    r12, r12, lsr #16
    b       1f
.Lfiner:
    movs    r12, r12, lsl #16
    mov     r12, r12, lsr #16
1:  beq     .Lsized
    tst     r6, #0x3f0000               @ garage paint goes by picture number: that size only
    tsteq   r6, #0x20000000             @ and so do dents
    bne     .Lsized
    ldr     r10, =SPR_NFRAMES - 1
    add     r10, r10, r12
    b       .Lsize
.Lhalve:                                @ half sizes have exact doubles: the quotient is the same
    mov     r0, r0, lsr #1
    mov     r9, r9, lsr #1
    cmp     r9, #512
    bhs     .Lhalve
    b       .Lscale
.Ltiny:
    push    {r1-r3}
    mov     r1, r0
    mov     r0, #0x40000000
    bl      __aeabi_uidiv
    mov     r12, r0
    pop     {r1-r3}
    b       .Lextent

.Lsky:                                  @ it stands in the sky: the next picture on this page renews that part (draw_sky)
    str     r3, [sp, #S_TMP]
    ldr     r0, =sky_rows
    ldr     r0, [r0]
    ldr     r3, =col_wiz
    sub     r3, r7, r3
    add     r0, r0, r3, lsr #2
    sub     r2, r12, r7
1:  ldrb    r3, [r0], #1
    cmp     r3, r5
    strbhi  r5, [r0, #-1]
    subs    r2, r2, #4
    bgt     1b
    ldr     r3, [sp, #S_TMP]
    b       .Lskydone

.Lunpack:                               @ car_pixels(id, mods, &pixels) gives the directory
    mov     r5, r0
    ldr     r3, [sp, #S_STOP]           @ the last column on the screen: no need to unpack more
    ldr     r2, [sp, #S_X0]
    sub     r3, r3, r7
    add     r3, r3, #4
    mov     r3, r3, lsr #1
    mla     r3, r5, r3, r2
    cmp     r3, r2
    movlt   r3, r2
    mov     r3, r3, asr #20
    mov     r0, r10
    mov     r1, r6, lsr #16
    add     r2, sp, #S_PIX
    c_call  spr_columns
    str     r1, [sp, #S_BANDS]
    and     r4, r4, #255
    str     r4, [sp, #S_WIDTH]
    mov     r11, r0
    mov     r10, r5
    b       .Lbandstart

.Ldone:
    add     sp, sp, #S_SIZE
    pop     {r4-r11, lr}
    bx      lr
    .ltorg

@ void spr_lean(const SprFrame *f, int sx8, int sb8, int z, int mirrored, unsigned mods): a car that leans, its record in RAM (src/lean.inc)
    .section .romcode, "ax", %progbits
    .arm
    .align 2
    .global spr_lean
spr_lean:
    push    {r4-r11, lr}
    sub     sp, sp, #S_SIZE
    ldmia   r0, {r4, r7}                @ w | h << 8 | ox << 16, oy | upx << 16
    mov     r9, r7, lsr #16
    mov     r5, r3
    mov     r3, r1
    mov     r1, r2
    ldr     r6, [sp, #S_SIZE + 36]
    ldr     r2, [sp, #S_SIZE + 40]
    mov     r6, r6, lsl #15
    orr     r6, r6, r2, lsl #16
    ldr     r2, =recip_z
    ldr     r2, [r2, r5, lsl #2]
    ldr     r0, =skey_
    str     r0, [sp, #S_KEY]
    ldr     r0, =spr_page
    ldr     r0, [r0]
    str     r0, [sp, #S_PAGE]
    ldr     r10, =SPR_RECORDS - 2       @ SPR_PARTS
    ldr     pc, =.Lsized
    .ltorg
