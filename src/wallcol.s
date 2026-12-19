@ One textured wall column (render.c draw_wall): parapet, storeys and ground floor, the same picture
@ as the C tex_column (kept in render.c for the PC build). Hand-written so the per-run work (row of the
@ storey edge, first texel, which loop) costs a few instructions and the texel loops run inline.
@ void tex_column(WallK *K, u16 *p, int rs, int re, int izc, u32 dvt0, int mv, int tu)
@ WallK: TS 0, H 4, camh 8, seed 12, bay 16, shu 20, kmax 24, Tst 28, gb 32, Tgr 36 (pinned in render.c)
@ WallTile: pair stride 0, columns 4, shu 8, pixel pointers 12, paired 140. WallStyle: st[4] 0, gr[8] 16, co 48.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2

    .equ RE1, 0                         @ locals: re + 1, saved r7
    .equ IZC, 44                        @ stack arguments (9 pushed registers + 8 bytes of locals)
    .equ DVT0, 48
    .equ MV, 52
    .equ TU, 56

@ ---- texel column x of tile r0 at this mip, both fog variants: r1 x -> r2 ce, r3 co (clobbers r0, r1, r12)
    .macro tile_columns
    and     r3, r12, #3               @ mip
    ldr     r2, [r0, #4]
    add     r2, r2, r3, lsl #8
    cmp     r1, #0
    movlt   r1, #0
    add     r2, r2, r1, lsl #1
    ldrh    r3, [r2]
    mov     r1, r12, lsr #12
    and     r12, r12, #0xff0
    add     r0, r0, #12
    ldr     r2, [r0, r12, lsr #2]
    add     r2, r2, r3
    cmp     r12, r1, lsl #4
    ldrne   r1, [r0, r1, lsl #2]
    addne   r3, r3, r1
    moveq   r3, r2
    .endm

    .ifndef NEWMAP
    .global tex_column
tex_column:
    push    {r4-r11, lr}
    sub     sp, sp, #8
    mov     r7, r0                      @ r7 K
    mov     r11, r1                     @ r11 p
    mov     r10, r2                     @ r10 cr
    add     r3, r3, #1
    str     r3, [sp, #RE1]
    add     r12, sp, #IZC
    ldmia   r12, {r5,r6,r8,r9}        @ izc, dvt0, variants, tu
    b       .Lchoose
    .endif

@ Entry from wall_span with exclusive bottom r3 and K in r11.
@ Reuse its four interpolation endpoints after saving the loop registers.
    .global tex_interpolate
tex_interpolate:
    push    {r4-r11,lr}
    sub     sp, sp, #8
    mov     r7, r11
    mov     r11, r1
    mov     r10, r2
    str     r3, [sp,#RE1]
    add     r12, sp, #IZC+16
    ldmia   r12, {r1,r2,r6,r9}         @ ua, ub, dva, dvb
    sub     r2, r2, r1
    mul     lr, r2, r0
    add     r2, r1, lr, asr #2
    ldr     lr, [sp,#IZC+96+20]        @ L
    bic     r2, r2, r2, asr #31
    cmp     r2, lr
    movgt   r2, lr
    sub     r9, r9, r6
    mul     lr, r9, r0
    add     r6, r6, lr, asr #2
    add     r9, r2, r2, lsl #2
    mov     r9, r9, lsr #3
    str     r9, [sp,#TU]
    ldr     r5, [sp,#IZC]
    ldr     r8, [sp,#MV]
    str     r6, [sp,#DVT0]
.Lchoose:
    cmp     r6, #0x10000
    bhi     .Lmips
    @ No fogged variant stores mip zero.
    orr     r12, r8, r8, lsr #8
    tst     r12, #0xc0
    bne     .Lcorrect
    cmp     r6, #0x10000
    beq     .Lbase
    @ Negative byte offset selects a full-resolution paired column.
    @ Magnified (under one texel a row): use the double-height pair bank (20 texels/m).
    @ Keep DVT0 unchanged for wall geometry and double only the scan step; a doubled
    @ step of one texel or more goes through .Lpaired2.
    cmp     r6, #0x10000
    movlo   r6, r6, lsl #1
    movlo   r8, r8, lsr #14
    movhs   r8, r8, lsr #10
    rsb     r8, r8, #0
    sublo   r8, r8, #268
    subhs   r8, r8, #140
.Lsetmv:
    str     r8, [sp, #MV]
.Lbase:
    mov     r8, r9
@ ---- parapet: the top metre
    ldmia   r7, {r0, r1, r2}
    sub     r1, r1, r2
    mul     r9, r5, r1                  @ reuse the roof product for both edges
    sub     r1, r9, r5, lsl #4
    mov     r4, #80
    sub     r4, r4, r1, asr #16
    cmp     r4, r3
    movgt   r4, r3
    cmp     r4, r10
    ble     .Lbay
    ldr     r0, [r0, #48]               @ TS->co
    @ All parapets repeat at 20 texels.
    ldr     r1, =52429
    mul     r1, r8, r1
    mov     r1, r1, lsr #20
    add     r1, r1, r1, lsl #2
    sub     r1, r8, r1, lsl #2
    bl      .Ltile_run
@ ---- storeys from 4 m up, one tile per bay
.Lstoreys:
    ldr     r3, [sp, #RE1]
    cmp     r10, r3
    bge     .Ldone
.Lbay:
    ldr     r1, =26215
    mul     r2, r8, r1
    mov     r1, r2, asr #20             @ bay = tu / 40
    add     r12, r7, #16
    ldmia   r12, {r0,r2,r3,r4}          @ cached bay, height, highest storey, tile
    cmp     r1, r0
    moveq   r0, r4
    moveq   r1, r2
    moveq   r2, r3
    beq     .Lclip
    str     r1, [r7, #16]
    ldr     r2, [r7, #12]               @ seed
    add     r1, r1, r2
    ldr     r2, =2654435761
    mul     r3, r2, r1
    ldr     r0, [r7]
    mov     r3, r3, lsr #30
    ldr     r0, [r0, r3, lsl #2]        @ TS->st
    str     r0, [r7, #28]
    ldr     r1, [r0, #8]                @ shu
    str     r1, [r7, #20]
    ldr     r2, [r7, #4]
    sub     r2, r2, #80
    cmp     r1, #56
    movne   r2, r2, asr #1
    ldr     r3, =1171
    mul     r12, r2, r3
    mov     r2, r12, asr #16
    str     r2, [r7, #24]               @ kmax
.Lclip:
    cmp     r2, #1                      @ clipping can only reduce k to >= 1
    ble     1f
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
    @ A 40-texel storey spans one bay, an 80-texel tower two.
    cmp     r1, #56
    ldr     r1, [r7, #16]
    bicne   r1, r1, #1
    add     r1, r1, r1, lsl #2
    sub     r1, r8, r1, lsl #3
    ldr     r12, [sp,#MV]
    cmp     r12, #0
    bpl     .Lstore_general
    str     r7, [sp,#4]
    ldr     r2, [r0,-r12]
    ldr     r3, [r0]
    cmn     r12, #256
    movlt   r3, r3, lsl #1             @ close pair offsets -268 / -272
    bic     r1, r1, r1, asr #31
    mla     r7, r3, r1, r2
    ldr     r8, [sp, #RE1]
.Lnear:
    mov     r0, #80
    sub     r0, r0, r5, asr #16
    cmp     r0, r10
    ble     .Lnextnear
    cmp     r0, r8
    movgt   r0, r8
    @ Product high word is the first texel, low word holds the
    @ fractional phase. Starting before the top clamps both to zero.
    add     r2, r5, r9
    sub     r2, r2, #0x500000
    add     r2, r2, #32768
    adds    r2, r2, r10, lsl #16
    movmi   r2, #0
    umull   r1, r3, r2, r6
    add     r2, r7, r3, lsl #1
    sub     r3, r0, r10
    mov     r10, r0
    adr     r0, .Lnear_end
@ Both opaque wall paths use the same paired texels. Enter partway
@ through a 16-row group, leaving the last texel advance until we
@ know another group is needed. r0 is the continuation, r3 the count.
.Lpaired:
    cmp     r6, #0x10000
    bhs     .Lpaired2
    ldrh    r12, [r2]
    rsb     lr, r3, #0
    and     lr, lr, #15
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 15
    strh    r12, [r11], #240
    adds    r1, r1, r6, lsl #16
    ldrhcs  r12, [r2, #2]!
    .endr
    strh    r12, [r11], #240
    subs    r3, r3, #16
    bxle    r0
    adds    r1, r1, r6, lsl #16
    ldrhcs  r12, [r2, #2]!
    b       1b
@ The same for a scan step of 1..2 texels (the 20 texel/m bank at 1..2 rows a texel):
@ always one texel on, a second one when the fraction carries.
.Lpaired2:
    ldrh    r12, [r2]
    rsb     lr, r3, #0
    and     lr, lr, #15
    add     pc, pc, lr, lsl #4
    nop
1:
    .rept 15
    strh    r12, [r11], #240
    adds    r1, r1, r6, lsl #16
    addcs   r2, r2, #2
    ldrh    r12, [r2, #2]!
    .endr
    strh    r12, [r11], #240
    subs    r3, r3, #16
    bxle    r0
    adds    r1, r1, r6, lsl #16
    addcs   r2, r2, #2
    ldrh    r12, [r2, #2]!
    b       1b
.Lnear_end:
    cmp     r10, r8
    bge     .Ldone
.Lnextnear:
    sub     r5, r5, r9
    subs    r4, r4, #1
    bge     .Lnear
    ldr     r7, [sp, #4]
    ldr     r8, [sp, #TU]
    b       .Lground
.Lcorrect:
    @ A grazing edge can underestimate depth at a clamped block end.
    @ Recover the actual step before indexing the sparse fog bank.
    mov     r0, #0xa0000000
    mov     r1, r5
    bl      __aeabi_uidiv
    mov     r6, r0
    str     r6, [sp,#DVT0]
    ldr     r3, [sp,#RE1]
.Lmips:
    mov     r12, #1
    mov     r6, r6, lsr #1
    cmp     r6, #0x10000
    bhi     .Lhigher
    tst     r8, #0x80
    tsteq   r8, #0x8000
    bne     .Lcorrect
    b       .Lvariant
.Lhigher:
    mov     r6, r6, lsr #1
    cmp     r6, #0x10000
    movls   r12, #2
    movhi   r12, #3
    movhi   r6, r6, lsr #1
.Lvariant:
    mov     r0, r8, lsr #12
    and     r1, r8, #0xff0
    cmp     r1, r0, lsl #4
    bne     .Lmixed
    cmp     r6, #0x10000
    blo     .Ltestpair
.Lmixed:
    orr     r8, r8, r12
    orr     r8, r8, r12, lsl #4
    orr     r8, r8, r12, lsl #12
    b       .Lsetmv
.Ltestpair:
    @ Bit 10 tags a paired mip. Low ten bits select the column
    @ table row. Upper bits hold the paired pointer byte offset.
    add     r0, r0, r12
    add     r0, r0, #35
    mov     r8, r0, lsl #14
    orr     r8, r8, r12, lsl #8
    orr     r8, r8, #1024
    b       .Lsetmv
    .macro mip_pair
    ldr     r2, [r0,r12,lsr #12]
    ldr     r3, [r0,#4]
    and     r12, r12, #0x300
    add     r3, r3, r12
    bic     r1, r1, r1, asr #31
    add     r3, r3, r1, lsl #1
    ldrh    r1, [r3]
    .endm
.Lstore_general:
    tst     r12, #1024
    beq     .Lstore_mixed
    mip_pair
    str     r7, [sp,#4]
    add     r7, r2, r1, lsl #1
    ldr     r8, [sp,#RE1]
    b       .Lnear
.Lstore_mixed:
    tile_columns
.Lgeneral:
    @ Keep both fog columns across storeys. The loop ends on an odd
    @ row if the exclusive end is even, just as in .Lrunm below.
    str     r7, [sp, #4]
    mov     r7, r2
    mov     r8, r3
.Lsloop:
    mov     r0, #80
    sub     r0, r0, r5, asr #16
    cmp     r0, r10
    ble     .Lsnext
    ldr     lr, [sp, #RE1]
    cmp     r0, lr
    movgt   r0, lr
    add     r2, r5, r9
    sub     r2, r2, #0x500000
    add     r2, r2, #32768
    add     r2, r2, r10, lsl #16
    smull   r1, r3, r2, r6
    mov     r1, r1, lsr #16
    orrs    r1, r1, r3, lsl #16
    movmi   r1, #0
    sub     r12, r0, r10
    mov     r10, r0
    tst     r0, #1
    moveq   r2, r7
    movne   r2, r8
    moveq   r3, r8
    movne   r3, r7
    rsb     r0, r12, #0
    and     r0, r0, #7
    add     r0, r0, r0, lsl #1
    add     pc, pc, r0, lsl #2
    nop
1:
    .rept 4
    ldrb    r0, [r2, r1, lsr #16]
    add     r1, r1, r6
    strb    r0, [r11], #240
    ldrb    r0, [r3, r1, lsr #16]
    add     r1, r1, r6
    strb    r0, [r11], #240
    .endr
    subs    r12, r12, #8
    bgt     1b
    cmp     r10, lr
    bge     .Ldone
.Lsnext:
    sub     r5, r5, r9
    subs    r4, r4, #1
    bge     .Lsloop
    ldr     r7, [sp, #4]
    ldr     r8, [sp, #TU]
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
    mla     r12, r2, r1, r3
    ldr     r0, [r7]
    add     r0, r0, #16
    mov     r12, r12, lsr #29
    ldr     r0, [r0, r12, lsl #2]       @ TS->gr
    str     r0, [r7, #36]               @ Tgr
2:  ldr     r2, [r7, #8]
    @ The caller clips re+1 to floor(base), already <= ceil(base).
    ldr     r12, [sp, #IZC]
    ldr     r4, [sp, #RE1]
    rsb     r9, r2, #64
    mul     r9, r12, r9                 @ same height product as the parapet
    rsb     r2, r1, r1, lsl #4
    sub     r1, r8, r2, lsl #2
    bl      .Ltile_run
.Ldone:
    add     sp, sp, #8
    pop     {r4-r11, pc}

@ Parapet and ground floor both use the tile exactly once. Resolve it
@ here, keeping the return address in the spent height register.
@ r4 = exclusive end, r9 = (section top - camera height) * izc.
.Ltile_run:
    ldr     r12, [sp,#MV]
    cmp     r12, #0
    bpl     .Ltile_slow
    ldr     r2, [r0,-r12]
    ldr     r3, [r0]
    cmn     r12, #256
    movlt   r3, r3, lsl #1             @ close pair offsets -268 / -272
    bic     r1, r1, r1, asr #31
    mla     r2, r3, r1, r2
.Ltile_start:
    add     r1, r9, r10, lsl #16
    sub     r1, r1, #0x500000
    adds    r1, r1, #32768
    movmi   r1, #0
    umull   r12, r0, r1, r6
    add     r2, r2, r0, lsl #1
    mov     r1, r12
    mov     r0, lr
    sub     r3, r4, r10
    mov     r10, r4
    b       .Lpaired
.Ltile_slow:
    tst     r12, #1024
    beq     .Ltile_mixed
    mip_pair
    add     r2, r2, r1, lsl #1
    b       .Ltile_start
.Ltile_mixed:
    tile_columns
    add     r1, r9, r10, lsl #16
    sub     r1, r1, #0x500000
    add     r1, r1, #32768
    mov     r9, lr
    smull   r12, lr, r1, r6
    mov     r1, r12, lsr #16
    orrs    r1, r1, lr, lsl #16
    movmi   r1, #0
    sub     r0, r4, r10
    mov     r10, r4
@ Mixed fog variants. The last row is always from r3 when the
@ exclusive end is even. This also aligns odd-length first groups.
.Lrunm:
    tst     r10, #1
    movne   r12, r2
    movne   r2, r3
    movne   r3, r12
    rsb     lr, r0, #0
    and     lr, lr, #7
    add     lr, lr, lr, lsl #1
    add     pc, pc, lr, lsl #2
    nop
1:
    .rept 4
    ldrb    r12, [r2, r1, lsr #16]
    add     r1, r1, r6
    strb    r12, [r11], #240
    ldrb    r12, [r3, r1, lsr #16]
    add     r1, r1, r6
    strb    r12, [r11], #240
    .endr
    subs    r0, r0, #8
    bgt     1b
    bx      r9
    .ltorg

@ Inside-map row, 16.16 texels. Each 1536-pixel scanline is 768
@ bytes. Offset = 3*y*256 + x/2, with bit 16 of u selecting the nibble.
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
    @ Ten instructions per sample, jump past the initial rim.
    add     r8, r8, r8, lsl #2
    add     pc, pc, r8, lsl #3
    nop
1:
    .irp shift,0,4,8,12,16,20,24,28
    mov     r12, r3, lsr #16
    add     r12, r12, r12, lsl #1
    add     r12, r6, r12, lsl #8
    ldrb    r12, [r12, r2, lsr #17]
    tst     r2, #0x10000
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
4:  mov     r12, r3, lsr #16
    add     r12, r12, r12, lsl #1
    add     r12, r6, r12, lsl #8
    ldrb    r12, [r12, r2, lsr #17]
    tst     r2, #0x10000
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
