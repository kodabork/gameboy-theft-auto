@ New map ground (NEWMAP builds): one row of pixels, the same picture as nm_run in render.c.
@ void nm_run_a(u16 *p, u16 *e, u32 u, u32 v, u32 su, u32 sv, u32 pp, u32 lanes)
@ Map point (u, v): 1 m = 1 << 20; a 2 m cell is u >> 21. Each pixel is one halfword: palette base * 0x0101
@ plus the fog/dither pair pp (low half for even pixels from p, high half for odd: ror #16).
@
@ Registers in the pixel loops:
@   r0 p, r1 e, r2 du = u - cell floor, r3 dv, r4 su, r5 sv, r6 pp (low half = the pixel at cell entry),
@   r7 colour pair (background) or lat (segment), r8 dlat, r9 zone table (middle), r10/r11 cell floors.
@ A pixel leaves its cell when du or dv (unsigned) reaches 2 m: both are tested with one cmp/cmpcc pair.
@ In a segment's cells lat steps by dlat per pixel; it is recomputed at each cell entry from the value
@ at the pixel where the segment was set up (lat0 + pixels * dlat: the same sum, so the same result).
@ State (NmRS in render.c) lives in this function's stack frame; nm_chunk_ld and nm_seg_ld (C) fill it.
    .syntax unified
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global nm_run_a

    .equ RS_SU, 0
    .equ RS_SV, 4
    .equ RS_KEY, 8
    .equ RS_CELLS, 12
    .equ RS_LIST, 16
    .equ RS_SEG, 20
    .equ RS_LAT0, 24
    .equ RS_DLAT, 28
    .equ RS_P0, 32
    .equ RS_LON0, 36
    .equ RS_DLON, 40
    .equ RS_ZT, 44
    .equ RS_SB, 48
    .equ RS_OK, 50                      @ pad0[0]: r7-r9 hold the current segment's lat, dlat, zone table
    .equ RS_LOCAL, 51                   @ cached chunk-local segment index, 255 invalid
    .equ RS_LANES, 53
    .equ RS_SEGS, 56
    .equ FR, 60                         @ 9 pushed registers + 60 = 96 bytes: the stack stays 8-byte aligned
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
    mvn     r12, #0
    str     r12, [sp, #RS_KEY]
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
    movcs   r12, #0x81
    bcs     .Lbg
    mov     lr, r11, lsr #26
    add     lr, lr, lr, lsl #1
    mov     r12, r10, lsr #26
    add     r12, r12, lr, lsl #4        @ chunk key = cy * 48 + cx
    ldr     lr, [sp, #RS_KEY]
    cmp     r12, lr
    blne    .Lchunk
    ldr     r12, [sp, #RS_CELLS]
    and     lr, r11, #0x03E00000
    add     r12, r12, lr, lsr #16       @ + ((v >> 21) & 31) << 5
    and     lr, r10, #0x03E00000
    ldrb    r12, [r12, lr, lsr #21]     @ + ((u >> 21) & 31)
    cmp     r12, #127
    bhs     .Lbg
    @ Crossing a cell boundary often stays on the same road. Its local
    @ index is unique within the chunk, so skip the ROM indirection.
    ldrb    lr, [sp, #RS_LOCAL]
    cmp     r12, lr
    beq     .Lsame
    strb    r12, [sp, #RS_LOCAL]
    ldr     lr, [sp, #RS_LIST]
    add     r12, lr, r12, lsl #1
    ldrh    r12, [r12]
    ldr     lr, [sp, #RS_SEGS]
    add     r12, lr, r12, lsl #4        @ the segment
    ldr     lr, [sp, #RS_SEG]
    cmp     r12, lr
    bne     .Lsegnew
.Lsame:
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
@ 0xF0.. (negative as signed bytes) are resolved by .Lspecial. The cell test and the end of the row
@ share one flag test (carry: left the cell, or reached e).
.Lwide:
    @ Four adjacent pixels: both coordinates vary monotonically, so
    @ the fourth pixel alone proves the entire group is in this cell.
    add     r12, r4, r4, lsl #1
    add     r12, r2, r12
    add     lr, r5, r5, lsl #1
    add     lr, r3, lr
    cmp     r12, #CELL
    cmpcc   lr, #CELL
    add     r12, r0, #6
    cmpcc   r12, r1
    bcs     .Lseg0
    .rept 2
    mov     r12, r7, asr #17
    ldrsb   r12, [r9, r12]
    orrs    r12, r12, r12, lsl #8
    blmi    .Lspecial
    add     r12, r12, r6
    strh    r12, [r0], #2
    add     r7, r7, r8
    mov     r12, r7, asr #17
    ldrsb   r12, [r9, r12]
    orrs    r12, r12, r12, lsl #8
    blmi    .Lspecial
    add     r12, r12, r6, ror #16
    strh    r12, [r0], #2
    add     r7, r7, r8
    .endr
    add     r2, r2, r4, lsl #2
    add     r3, r3, r5, lsl #2
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcc     .Lwide
    b       .Lchk
.Lseg0:
    mov     r12, r7, asr #17
    ldrsb   r12, [r9, r12]
    orrs    r12, r12, r12, lsl #8
    blmi    .Lspecial
    add     r12, r12, r6
    strh    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcs     .Lodd
    mov     r12, r7, asr #17
    ldrsb   r12, [r9, r12]
    orrs    r12, r12, r12, lsl #8
    blmi    .Lspecial
    add     r12, r12, r6, ror #16
    strh    r12, [r0], #2
    add     r7, r7, r8
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcc     .Lseg0
    b       .Lchk

@ ---- background or junction cell: code in r12
.Lsegnew:
    bl      .Lsegld
    b       .Lsegload

.Lbg:
    mov     r8, #0                      @ r7-r9 are reused here: the next segment cell reloads them
    strb    r8, [sp, #RS_OK]
    ldr     lr, =nm_pal8
    cmp     r12, #127
    ldrbeq  r7, [lr, #7]                @ junction asphalt: no shading
    beq     .Lbgc
    and     r12, r12, #7
    ldrb    r7, [lr, r12]
    cmp     r12, #4                     @ golf fairway: diagonal mowing stripes 4 m wide
    beq     .Lstripe
    cmp     r12, #6                     @ golf green and tee: even, no shading
    beq     .Lbgc
    ldr     lr, =0x9E3779B1             @ per-cell shade: ((u >> 21) * K1 ^ (v >> 21) * K2) >> 31
    mov     r12, r10, lsr #21
    mul     r8, lr, r12
    ldr     lr, =0x85EBCA77
    mov     r12, r11, lsr #21
    mul     r9, lr, r12
    eor     r8, r8, r9
    add     r7, r7, r8, lsr #31
.Lbgc:
    orr     r7, r7, r7, lsl #8
    b       .Lbg0
.Lstripe:
    add     r12, r10, r11
    mov     r12, r12, lsr #22
    and     r12, r12, #1
    add     r7, r7, r12
    orr     r7, r7, r7, lsl #8
.Lbg0:
    add     r12, r7, r6
    strh    r12, [r0], #2
    add     r2, r2, r4
    add     r3, r3, r5
    cmp     r2, #CELL
    cmpcc   r3, #CELL
    cmpcc   r0, r1
    bcs     .Lodd
    add     r12, r7, r6, ror #16
    strh    r12, [r0], #2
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

@ ---- zone codes 0xF0.. : side surfaces and dashes (r12 in: code in the low byte, out: palette base * 0x0101)
.Lspecial:
    and     r12, r12, #0xFF
    cmp     r12, #0xF2
    addlo   r12, r12, sp
    ldrblo  r12, [r12, #RS_SB - 0xF0]
    orrlo   r12, r12, r12, lsl #8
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
    orr     r12, r12, r12, lsl #8
    pop     {r8, r9}
    bx      lr

@ ---- the chunk changed: key in r12
.Lchunk:
    push    {r0-r3, r12, lr}
    mov     r0, #255
    strb    r0, [sp, #24 + RS_LOCAL]
    add     r0, sp, #24
    mov     r1, r12
    bl      nm_chunk_ld
    pop     {r0-r3, r12, lr}
    bx      lr

@ ---- the segment changed: segment in r12
.Lsegld:
    push    {r0-r3, r12, lr}
    str     r0, [sp, #24 + RS_P0]
    mov     r1, r12
    add     r2, r2, r10
    add     r3, r3, r11
    add     r0, sp, #24
    bl      nm_seg_ld
    pop     {r0-r3, r12, lr}
    bx      lr
    .ltorg

@ void nm_copy2(u32 *d, int n, u32 k): the row below gets the same colours with its own fog offsets,
@ d[i + 60] = d[i] + k for i < n (n >= 1; whole words, so no byte carries: see gen_span2)
    .global nm_copy2
nm_copy2:
    push    {r4-r10}
    cmp     r2, #0
    bne     5f
    @ Identical fog on both rows: copy eight words with no colour math.
    add     r12, r0, #240
    subs    r1, r1, #8
    blt     2f
6:  ldmia   r0!, {r3-r10}
    stmia   r12!, {r3-r10}
    subs    r1, r1, #8
    bge     6b
    b       2f
5:  subs    r1, r1, #8
    blt     2f
1:  ldmia   r0, {r3-r10}
    add     r3, r3, r2
    add     r4, r4, r2
    add     r5, r5, r2
    add     r6, r6, r2
    add     r7, r7, r2
    add     r8, r8, r2
    add     r9, r9, r2
    add     r10, r10, r2
    add     r12, r0, #240
    stmia   r12, {r3-r10}
    add     r0, r0, #32
    subs    r1, r1, #8
    bge     1b
2:  adds    r1, r1, #8
    beq     3f
4:  ldr     r3, [r0], #4
    add     r3, r3, r2
    str     r3, [r0, #236]
    subs    r1, r1, #1
    bne     4b
3:  pop     {r4-r10}
    bx      lr
