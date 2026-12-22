@ One textured wall column (render.c draw_wall): parapet, storeys and ground floor, the same picture
@ as the C tex_column (kept in render.c for the PC build). Hand-written so the per-run work (row of the
@ storey edge, first texel, which loop) costs a few instructions and the texel loops run inline.
@ void tex_column(WallK *K, u16 *p, int rs, int re, int izc, u32 dvt0, int mv, int tu)
@ WallK: TS 0, H 4, camh 8, seed 12, bay 16, shu 20, kmax 24, Tst 28, gb 32, Tgr 36, hint 40 (pinned in render.c)
@ WallTile: shu 0, columns 4, pixel pointers 8. WallStyle: st[4] 0, gr[8] 16, co 48.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2

    .equ RE1, 0                         @ locals: re + 1, saved r7
    .equ IZC, 44                        @ stack arguments (9 pushed registers + 8 bytes of locals)
    .equ DVT0, 48
    .equ MV, 52
    .equ TU, 56

@ ---- first texel pair of column x of tile r0: r1 x, r12 MV -> r2 (clobbers r1, r3)
@ MV: pointer's offset in WallTile | column table row << 20
    .macro tile_addr tab                @ tab: the column table of the tile's width (tex_cols[w / 20 - 1])
    mov     r2, r12, lsl #20
    ldr     r2, [r0, r2, lsr #20]
    add     r3, \tab, r12, lsr #12
    bic     r1, r1, r1, asr #31
    add     r3, r3, r1, lsl #1
    ldrh    r1, [r3]
    add     r2, r2, r1, lsl #1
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
    mov     r4, #0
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
    subs    r2, r2, r1
    mov     r4, r2                      @ r4 units along the wall over 4 columns
    rsbmi   r4, r4, #0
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
    tst     r8, #0xc0                   @ no fogged variant stores mip zero
    bne     .Lcorrect
    @ Magnified (at most one texel a row): the 20 texel/m bank. DVT0 stays for the
    @ wall's geometry, only the scan step doubles (1..2 texels: .Lpaired2).
    cmp     r6, #0x10000
    subeq   r6, r6, #1
    mov     r6, r6, lsl #1
    and     r8, r8, #0x100              @ light: pointer 0 or 16
    mov     r8, r8, lsr #2
    add     r8, r8, #8
    mov     r12, #0
.Lhoriz:
    @ horizontal level: 10/22/44 units over 4 columns = 1.6/3.4/6.9 texels a column
    mov     r1, r4, lsr r12
    mov     r12, r12, lsl #2
    cmp     r1, #10
    addhs   r12, r12, #1
    cmp     r1, #22
    addhs   r12, r12, #1
    cmp     r1, #44
    addhs   r12, r12, #1
    orr     r8, r8, r12, lsl #20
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
    ldr     r3, =tex_cols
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
    cmp     r0, #0                      @ the wall's first bay? (every storey tile of a style has one height)
    ldr     r0, [r7, #12]               @ seed
    add     r1, r1, r0
    ldr     r12, =2654435761
    mul     r0, r12, r1
    ldr     r12, [r7]
    mov     r0, r0, lsr #30
    ldr     r0, [r12, r0, lsl #2]       @ TS->st
    str     r0, [r7, #28]
    mov     r1, r2
    mov     r2, r3
    bge     .Lclip
    ldr     r1, [r0]                    @ shu
    str     r1, [r7, #20]
    ldr     r2, [r7, #4]
    sub     r2, r2, #80
    cmp     r1, #56
    movne   r2, r2, asr #1
    ldr     r3, =1171
    mul     r12, r2, r3
    mov     r2, r12, asr #16
    str     r2, [r7, #24]               @ kmax
@ The highest storey in sight: its lower edge is below row cr. The column before found one (r7[40] = that
@ storey + 1, -1 at the wall's first column). If the storey over it still ends above cr, go down from there,
@ else work it out from the height at row cr (v2.30: that was done for every column).
.Lclip:
    mul     r9, r5, r1                  @ r9 step = shu * izc
    ldr     r3, [r7, #8]
    rsb     r3, r3, #64
    ldr     r12, [r7, #40]
    cmp     r12, #0
    blt     .Lfull
    cmp     r12, r2
    bgt     .Ltop                       @ nothing above it at all
    mla     lr, r12, r1, r3
    mul     r4, r5, lr                  @ pb = (64 + k * shu - camh) * izc
    mov     lr, #80
    sub     lr, lr, r4, asr #16
    cmp     lr, r10
    bgt     .Lfull
    mov     r5, r4
    mov     r4, r12
    b       .Llower
.Lfull:
    rsb     r12, r10, #80               @ height at row cr: camh + ((80 - cr) * dvt0 * 26215) >> 30
    ldr     lr, =26215
    mul     r4, r12, lr
    ldr     r12, [sp, #DVT0]
    smull   lr, r12, r4, r12
    mov     lr, lr, lsr #30
    orr     lr, lr, r12, lsl #2
    subs    lr, lr, r3                  @ hcr - 64
    blt     .Ltop
    cmp     r1, #56
    movne   lr, lr, asr #1
    ldr     r12, =1171
    mul     r4, lr, r12
    mov     r12, r4, asr #16
    add     r12, r12, #1                @ k1 + 1
    cmp     r12, r2
    movlt   r2, r12
.Ltop:
    cmp     r2, #0
    blt     .Lground
    mov     r4, r2
    mla     lr, r4, r1, r3
    mul     r12, r5, lr
    mov     r5, r12
    b       2f
.Llower:
    sub     r5, r5, r9
    subs    r4, r4, #1
    movlt   r4, #0
    strlt   r4, [r7, #40]
    blt     .Lground
2:  mov     lr, #80
    sub     lr, lr, r5, asr #16
    cmp     lr, r10
    ble     .Llower
    add     r12, r4, #1
    str     r12, [r7, #40]
    @ A 40-texel storey spans one bay, an 80-texel tower two.
    cmp     r1, #56
    ldr     r1, [r7, #16]
    ldreq   lr, =tex_cols+4096
    ldrne   lr, =tex_cols+3*4096
    bicne   r1, r1, #1
    add     r1, r1, r1, lsl #2
    sub     r1, r8, r1, lsl #3
    ldr     r12, [sp,#MV]
    str     r7, [sp,#4]
    tile_addr lr
    mov     r7, r2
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
    b       .Lvariant
.Lhigher:
    mov     r6, r6, lsr #1
    cmp     r6, #0x10000
    movls   r12, #2
    movhi   r12, #3
    movhi   r6, r6, lsr #1
.Lvariant:
    mov     r0, r8, lsr #12             @ light * 16 | fog * 4 | mip
    orr     r0, r0, r12
    mov     r8, r0, lsl #2
    add     r8, r8, #8
    b       .Lhoriz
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
    ldr     r3, =tex_cols+2*4096
    bl      .Ltile_run
.Ldone:
    add     sp, sp, #8
    pop     {r4-r11, pc}

@ Parapet and ground floor both use the tile exactly once. Resolve it
@ here, keeping the return address in the spent height register.
@ r4 = exclusive end, r9 = (section top - camera height) * izc.
.Ltile_run:
    ldr     r12, [sp,#MV]
    tile_addr r3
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
