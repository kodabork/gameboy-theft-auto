@ The player's car with dents: the bent picture, column by column (v3.22). src/dent.inc has the same in C (dent_columns), the formats and the idea.
@ void dent_columns(DentJob *j, int n)   n >= 1
    .syntax unified
    .set    J_X, 0
    .set    J_W, 4                      @ w, h, nx, ny, cent, pix, col, out, net, shades, recip, tall
    .set    J_ROW, 52
    .set    NET_LINE, 72                @ bytes of dent_net to the next column
    .set    ROWS, 18
    @ on the stack: the rows (16 bytes each) come first
    .set    S_N, ROWS * 16
    .set    S_MID, S_N + 4
    .set    S_COL, S_N + 8              @ where this column's rows are noted
    .set    S_END, S_N + 12             @ the end of the rows in use
    .set    S_W1, S_N + 16
    .set    S_H, S_N + 20
    .set    S_NX1, S_N + 24
    .set    S_CENT, S_N + 28
    .set    S_PIX, S_N + 32
    .set    S_NET, S_N + 36
    .set    S_SHADES, S_N + 40
    .set    S_RECIP, S_N + 44
    .set    S_LEFT, S_N + 48            @ rows left of a stretch that changes its column on the way; at, v, u, du
    .set    S_AT, S_N + 52
    .set    S_V, S_N + 56
    .set    S_U, S_N + 60
    .set    S_DU, S_N + 64
    .set    S_JOB, S_N + 68
    .set    S_COUNT, S_N + 72
    .set    S_TALL, S_N + 76            @ lines of the net 16 pixels apart (1) or 8 (0)
    .set    S_SAVE, S_N + 80            @ r5-r7
    .set    S_LI, S_N + 92              @ the light in the middle of the next stretch, and how it goes on a row
    .set    S_DLI, S_N + 96
    .set    S_SIZE, S_N + 100
    .section .fast3, "ax", %progbits
    .arm
    .align 2
    .global dent_columns
dent_columns:
    push    {r4-r11, lr}
    sub     sp, sp, #S_SIZE
    str     r0, [sp, #S_JOB]
    str     r1, [sp, #S_N]
    str     r1, [sp, #S_COUNT]
    ldmia   r0!, {r1-r12}               @ x, w, h, nx, ny, cent, pix, col, out, net, shades, recip
    str     r10, [sp, #S_NET]
    ldr     r10, [r0], #4
    str     r10, [sp, #S_TALL]
    str     r11, [sp, #S_SHADES]
    str     r12, [sp, #S_RECIP]
    str     r6, [sp, #S_CENT]
    str     r7, [sp, #S_PIX]
    str     r3, [sp, #S_H]
    sub     r2, r2, #1
    str     r2, [sp, #S_W1]
    sub     r4, r4, #1
    str     r4, [sp, #S_NX1]
    add     r8, r8, r1, lsl #2
    str     r8, [sp, #S_COL]
    mla     r8, r1, r3, r9              @ r8: the column being made
    mov     r1, r1, lsl #4
    add     r1, r1, #8
    str     r1, [sp, #S_MID]
    add     r5, r5, #1
    add     r5, sp, r5, lsl #4
    str     r5, [sp, #S_END]
    mov     r4, sp
1:  ldmia   r0!, {r1-r3, r12}
    stmia   r4!, {r1-r3, r12}
    cmp     r4, r5
    bne     1b
.Lcol:
    mov     r4, sp                      @ r4: the row; r5-r7: height and column, pixel row and light of the one above
    mov     r5, #0
    mov     r6, #0
    mov     r7, #0
    mov     r11, #255                   @ first row | end << 8
.Lrow:
    ldmia   r4, {r0-r3}
    subs    r3, r3, #1 << 16
    bmi     .Lseed
    add     r0, r0, r1
    add     r2, r2, r2, lsl #16
.Lseeded:
    stmia   r4!, {r0-r3}
    add     r1, r0, #0x7f0000
    ldr     r3, [sp, #S_H]
    mov     r1, r1, lsr #24
    cmp     r1, r3
    movgt   r1, r3
    cmp     r1, r6
    ble     .Lempty
    @ the stretch between the two rows: r3 how fast through the picture (20.12), r12 where it starts
    mov     r3, r0, lsr #16
    sub     r3, r3, r5, lsr #16
    mov     r3, r3, asr #4
    cmp     r3, #9
    movlt   r3, #9
    cmp     r3, #1020
    movgt   r3, #1020
    ldr     r10, [sp, #S_RECIP]
    add     r3, r10, r3, lsl #1
    ldrh    r3, [r3]
    ldr     r10, [sp, #S_TALL]
    mov     r12, r6, lsl #8
    mov     r3, r3, lsl r10
    add     r12, r12, #128
    sub     r12, r12, r5, lsr #16
    mul     r12, r3, r12
    sub     r9, r4, sp
    sub     r9, r9, #32                 @ (r4 is two rows on)
    mov     r9, r9, lsl r10
    mov     r12, r12, asr #8
    add     r12, r12, r9, lsl #11
    mov     lr, r5, lsl #16
    mov     r5, r0
    mov     r0, r7                      @ the light above
    mov     r7, r2
    sub     r2, r1, r6
    mov     r9, r6
    mov     r6, r1
    mov     r1, r9                      @ r1 first row, r2 how many
    mov     r9, r5, lsl #16
    mov     r9, r9, lsr #16
    sub     r9, r9, lr, lsr #16         @ how far the picture's column moves, 1/256
    add     r10, r9, #256
    cmp     r10, #512
    eorls   r10, r0, r7
    cmpls   r10, #1 << 26
    bhs     .Ltilted                    @ slanted, or the light changes on the way
    mov     r0, r0, asr #26
    cmp     r0, #4                      @ r0: the shade's table, or 0
    ldrne   r10, [sp, #S_SHADES]
    subne   r10, r10, #256
    addne   r0, r10, r0, lsl #8
    moveq   r0, #0
    mov     r10, #0
    str     r10, [sp, #S_LEFT]
    add     lr, r9, lr, lsr #15
    mov     lr, lr, lsr #9
    @ r2 pixels of the picture's column lr from r12 on, r3 each, to row r1
.Lspan:
    ldr     r10, [sp, #S_W1]
    cmp     lr, r10
    movgt   lr, r10
    ldr     r10, [sp, #S_CENT]
    ldr     lr, [r10, lr, lsl #2]
    mov     r10, lr, lsr #24
    cmp     r12, r10, lsl #12
    bge     .Lspan_end
    sub     r9, r2, #1
    mla     r9, r3, r9, r12
1:  cmp     r9, r10, lsl #12            @ past the column's last row?
    subge   r9, r9, r3
    subge   r2, r2, #1
    bge     1b
    mov     r9, lr, lsl #8
    mov     r9, r9, lsr #24
2:  cmp     r12, r9, lsl #12            @ above its first?
    bge     3f
    add     r12, r12, r3
    add     r1, r1, #1
    subs    r2, r2, #1
    bgt     2b
    b       .Lspan_end
3:  mov     lr, lr, lsl #16
    rsb     lr, r9, lr, lsr #16
    ldr     r10, [sp, #S_PIX]
    add     lr, r10, lr
    cmp     r11, #255
    moveq   r11, r1
    and     r11, r11, #255
    add     r10, r1, r2
    orr     r11, r11, r10, lsl #8
    add     r1, r8, r1
    cmp     r0, #0
    bne     .Lshaded
    subs    r2, r2, #4
    bmi     5f
4:  .rept   4
    ldrb    r10, [lr, r12, lsr #12]
    add     r12, r12, r3
    strb    r10, [r1], #1
    .endr
    subs    r2, r2, #4
    bpl     4b
5:  adds    r2, r2, #4
    beq     .Lspan_end
6:  ldrb    r10, [lr, r12, lsr #12]
    add     r12, r12, r3
    strb    r10, [r1], #1
    subs    r2, r2, #1
    bne     6b
.Lspan_end:
    ldr     r2, [sp, #S_LEFT]
    cmp     r2, #0
    bgt     .Lagain
.Lnext:
    ldr     r9, [sp, #S_END]
    cmp     r4, r9
    bne     .Lrow
    ldr     r9, [sp, #S_COL]
    str     r11, [r9], #4
    str     r9, [sp, #S_COL]
    ldr     r0, [sp, #S_H]
    add     r8, r8, r0
    ldr     r0, [sp, #S_MID]
    add     r0, r0, #16
    str     r0, [sp, #S_MID]
    ldr     r0, [sp, #S_N]
    subs    r0, r0, #1
    str     r0, [sp, #S_N]
    bne     .Lcol
    ldr     r0, [sp, #S_JOB]
    ldr     r1, [r0, #J_X]
    ldr     r2, [sp, #S_COUNT]
    add     r1, r1, r2
    str     r1, [r0], #J_ROW
    mov     r4, sp
1:  ldmia   r4!, {r1-r3, r12}
    stmia   r0!, {r1-r3, r12}
    ldr     r9, [sp, #S_END]
    cmp     r4, r9
    bne     1b
    add     sp, sp, #S_SIZE
    pop     {r4-r11, lr}
    bx      lr
.Lempty:
    mov     r5, r0
    mov     r6, r1
    mov     r7, r2
    b       .Lnext
.Lshaded:
    ldrb    r10, [lr, r12, lsr #12]
    add     r12, r12, r3
    ldrb    r10, [r0, r10]
    strb    r10, [r1], #1
    subs    r2, r2, #1
    bne     .Lshaded
    b       .Lspan_end
    @ the two rows are in different columns of the picture here, or in another light: both anew every 4 rows
.Ltilted:
    ldr     r10, [sp, #S_TALL]
    mov     r10, r3, lsr r10
    mul     r9, r10, r9
    mov     r9, r9, asr #7
    mov     r9, r9, lsl #2
    str     r9, [sp, #S_DU]
    mov     lr, lr, lsr #8
    add     lr, lr, r9, asr #1
    mov     r0, r0, asr #18
    rsb     r9, r0, r7, asr #18
    mul     r9, r10, r9
    str     r9, [sp, #S_DLI]
    mov     r0, r0, lsl #15
    add     r0, r0, r9, lsl #1
    str     r0, [sp, #S_LI]
    b       .Lpiece
.Lagain:
    add     r1, sp, #S_AT
    ldmia   r1, {r1, r12, lr}
.Lpiece:
    ldr     r10, [sp, #S_DU]
    add     r9, lr, r10
    str     r9, [sp, #S_U]
    add     r9, r12, r3, lsl #2
    str     r9, [sp, #S_V]
    add     r9, r1, #4
    str     r9, [sp, #S_AT]
    sub     r9, r2, #4
    str     r9, [sp, #S_LEFT]
    cmp     r2, #4
    movgt   r2, #4
    ldr     r10, [sp, #S_LI]
    ldr     r9, [sp, #S_DLI]
    mov     r0, r10, asr #23            @ its shade
    add     r10, r10, r9, lsl #2
    str     r10, [sp, #S_LI]
    cmp     r0, #1
    movlt   r0, #1
    cmp     r0, #6
    movgt   r0, #6
    cmp     r0, #4
    ldrne   r10, [sp, #S_SHADES]
    subne   r10, r10, #256
    addne   r0, r10, r0, lsl #8
    moveq   r0, #0
    movs    lr, lr, asr #16
    movmi   lr, #0
    b       .Lspan
    @ row r4 enters another field of the net. r3: its number | ...
.Lseed:
    add     r0, sp, #S_SAVE
    stmia   r0, {r5-r7}
    mov     r3, r3, lsl #16
    mov     r3, r3, lsr #16
    ldr     r9, [sp, #S_NET]
    sub     r10, r4, sp
    add     r9, r9, r10, lsr #2
    add     r10, r3, r3, lsl #3
    add     r9, r9, r10, lsl #3
    ldr     r12, [sp, #S_MID]
    ldr     r10, [sp, #S_NX1]
1:  ldr     lr, [r9, #NET_LINE]
    mov     r0, lr, lsl #20
    cmp     r3, r10
    bge     2f
    cmp     r12, r0, lsr #20
    addge   r3, r3, #1
    addge   r9, r9, #NET_LINE
    bge     1b
2:  ldr     r2, [r9]                    @ r2, lr: its corners on this line
    mov     r1, r2, lsl #20
    mov     r0, r0, lsr #20
    sub     r0, r0, r1, lsr #20         @ how wide
    sub     r12, r12, r1, lsr #20       @ how far in
    sub     r5, r0, r12
    add     r5, r5, #15
    mov     r5, r5, asr #4
    sub     r5, r5, #1                  @ columns left after this one
    cmp     r0, #1020
    movgt   r0, #1020
    ldr     r10, [sp, #S_RECIP]
    add     r0, r10, r0, lsl #1
    ldrh    r10, [r0]
    mov     r0, lr, lsl #8
    mov     r0, r0, lsr #20
    mov     r1, r2, lsl #8
    sub     r0, r0, r1, lsr #20
    mul     r0, r10, r0
    mov     r0, r0, asr #11             @ r0, r10: steps of the height and of the column
    mov     r10, r10, lsr #4
    mul     r6, r12, r0
    mov     r1, r1, lsr #20
    mov     r6, r6, asr #4
    add     r6, r6, r1, lsl #4
    mul     r7, r12, r10
    mov     r7, r7, asr #4
    add     r7, r7, r3, lsl #11
    orr     r3, r3, r5, lsl #16
    add     r1, r10, r0, lsl #16
    add     r0, r7, r6, lsl #16
    @ the light: how the metal is tilted now, from both neighbours, so it goes on evenly from field to field
    mov     r2, r2, asr #24             @ i0
    mov     lr, lr, asr #24             @ i1
    movs    r7, r3, lsl #16
    ldrne   r5, [r9, #-NET_LINE]
    movne   r5, r5, asr #24
    moveq   r5, r2
    sub     r5, r5, lr
    ldr     r6, [sp, #S_NX1]
    cmp     r6, r7, lsr #16
    ldrgt   r6, [r9, #2 * NET_LINE]
    movgt   r6, r6, asr #24
    movle   r6, lr
    sub     r6, r2, r6
    mov     r5, r5, lsl #2
    add     r5, r5, #1152
    mov     r6, r6, lsl #2
    add     r6, r6, #1152
    ldrsb   r7, [r9, #7]                @ j0
    ldrsb   r9, [r9, #NET_LINE + 7]     @ j1
    add     r2, r2, r7                  @ s0
    sub     r7, r2, r7, lsl #1
    cmp     r2, #0
    subgt   r5, r5, r2, lsl #1
    ldr     r2, [sp, #S_TALL]
    rsb     r2, r2, #4
    add     r7, r5, r7, lsl r2          @ l0
    add     lr, lr, r9                  @ s1
    sub     r9, lr, r9, lsl #1
    cmp     lr, #0
    subgt   r6, r6, lr, lsl #1
    add     r9, r6, r9, lsl r2          @ l1
    cmp     r4, sp
    moveq   r7, #1152                   @ (the roof keeps its colour)
    moveq   r9, #1152
    cmp     r7, #256
    movlt   r7, #256
    cmp     r7, #1792
    movge   r7, #1792
    subge   r7, r7, #1
    cmp     r9, #256
    movlt   r9, #256
    cmp     r9, #1792
    movge   r9, #1792
    subge   r9, r9, #1
    sub     r9, r9, r7
    mul     r5, r10, r9
    mov     r5, r5, asr #9
    mul     r9, r12, r5
    mov     r9, r9, asr #4
    add     r9, r9, r7, lsl #2
    mov     r5, r5, lsl #16
    mov     r5, r5, lsr #16
    orr     r2, r5, r9, lsl #16
    add     r9, sp, #S_SAVE
    ldmia   r9, {r5-r7}
    b       .Lseeded
    @ void dent_zero(u32 *p, u32 *end): clears, 32 bytes at a time
    .global dent_zero
dent_zero:
    push    {r4-r8, lr}
    mov     r2, #0
    mov     r3, #0
    mov     r4, #0
    mov     r5, #0
    mov     r6, #0
    mov     r7, #0
    mov     r8, #0
    mov     r12, #0
1:  stmia   r0!, {r2-r8, r12}
    cmp     r0, r1
    blo     1b
    pop     {r4-r8, lr}
    bx      lr
    .pool

@ void dent_points(const DentView *k, u32 *to, const s8 *net, int u, int x, int right, int ny): one column of the net (src/dent.inc, in C)
    .ifndef POINTS_FAST
    .section .romcode, "ax", %progbits
    .endif
    .arm
    .align 2
    @ on the stack: DentView first
    .set    V_KF, 4
    .set    V_DV, 12
    .set    V_LINE, 16
    .set    V_AX, 20
    .set    V_CS, 52
    .set    V_MOST, 72
    .set    V_TALL, 76
    .set    P_V, 80                     @ these two: how far we are
    .set    P_LINE, 84
    .set    P_NET, 88
    .set    P_U, 92
    .set    P_B, 96                     @ the line * 128
    .set    P_ABOVE, 100
    .set    P_GROW, 104
    .set    P_VV, 108
    .set    P_E, 112                    @ two words
    .set    P_SIZE, 120
    .set    P_X, P_SIZE + 36            @ the caller's: x, right, ny
    .set    P_RIGHT, P_X + 4
    .set    P_NY, P_X + 8
    .global dent_points
dent_points:
    push    {r4-r11, lr}
    sub     sp, sp, #P_SIZE
    mov     r11, r1                     @ r11: where the next one goes
    str     r2, [sp, #P_NET]
    str     r3, [sp, #P_U]
    ldmia   r0!, {r1-r10}
    stmia   sp, {r1-r10}
    str     r3, [sp, #P_V]
    ldmia   r0!, {r1-r10}
    add     r0, sp, #40
    stmia   r0, {r1-r10}
    mov     r1, #128
    str     r1, [sp, #P_LINE]
    mov     r1, #0
    str     r1, [sp, #P_B]
    str     r1, [sp, #P_ABOVE]
.Lpoint:
    ldr     r1, [sp, #V_LINE]           @ how deep
    ldr     r0, [sp, #P_LINE]
    add     r1, r0, r1
    str     r1, [sp, #P_LINE]
    mov     r0, r0, lsr #8
    ldr     r1, [sp, #V_MOST]
    cmp     r0, r1
    movgt   r0, r1
    ldr     r2, [sp, #P_NET]
    ldrsb   r4, [r2, r0]
    mov     r4, r4, lsl #4              @ r4: t
    ldmia   sp, {r0, r1}
    add     r0, r0, r4
    mul     r5, r0, r1
    mov     r5, r5, asr #10             @ r5: grow
    str     r5, [sp, #P_GROW]
    ldr     r6, [sp, #P_U]
    mul     r7, r6, r5
    mov     r7, r7, asr #10             @ r7: r
    ldr     r0, [sp, #P_V]
    ldr     r1, [sp, #V_DV]
    add     r1, r0, r1
    str     r1, [sp, #P_V]
    mov     r6, r0, asr #4
    str     r6, [sp, #P_VV]
    mul     r8, r6, r5
    mov     r8, r8, asr #10
    add     r0, sp, #V_AX
    ldmia   r0, {r0-r3, r9, r10, r12, lr}
    mla     r2, r0, r4, r2
    mla     r2, r1, r7, r2
    movs    r2, r2, asr #10             @ r2, r10, r0: the place in the grid
    movmi   r2, #0
    cmp     r2, #2560
    movge   r2, #2560
    subge   r2, r2, #1
    mla     r10, r3, r4, r10
    mla     r10, r9, r7, r10
    movs    r10, r10, asr #10
    movmi   r10, #0
    cmp     r10, #1024
    movge   r10, #1024
    subge   r10, r10, #1
    mul     r0, r12, r8
    sub     r0, lr, r0
    movs    r0, r0, asr #10
    movmi   r0, #0
    cmp     r0, #768
    movge   r0, #768
    subge   r0, r0, #1
    ldr     r1, =dent_grid
    mov     r3, r2, lsr #8
    add     r3, r3, r3, lsl #2
    add     r1, r1, r3, lsl #4
    mov     r3, r10, lsr #8
    add     r1, r1, r3, lsl #4
    mov     r3, r0, lsr #8
    add     r1, r1, r3, lsl #2
    and     r2, r2, #255
    and     r10, r10, #255
    and     r0, r0, #255
    mov     lr, #255
    orr     lr, lr, lr, lsl #16
    .macro  face                        @ four grid points at r1 -> r3 (x and z), r12 (y)
    ldmia   r1, {r3, r4}
    add     r1, r1, #16
    ldmia   r1, {r5, r6}
    and     r7, r3, #0xff00
    and     r8, r4, #0xff00
    sub     r8, r8, r7
    mul     r9, r8, r0
    add     r7, r7, r9, asr #8
    and     r8, r5, #0xff00
    and     r9, r6, #0xff00
    sub     r9, r9, r8
    mul     r12, r9, r0
    add     r8, r8, r12, asr #8
    sub     r8, r8, r7
    mul     r9, r8, r10
    add     r12, r7, r9, asr #8
    and     r3, r3, lr
    and     r4, r4, lr
    sub     r4, r4, r3
    mul     r7, r4, r0
    add     r3, r7, r3, lsl #8
    and     r3, lr, r3, lsr #8
    and     r5, r5, lr
    and     r6, r6, lr
    sub     r6, r6, r5
    mul     r7, r6, r0
    add     r5, r7, r5, lsl #8
    and     r5, lr, r5, lsr #8
    sub     r5, r5, r3
    mul     r4, r5, r10
    add     r3, r4, r3, lsl #8
    and     r3, lr, r3, lsr #8
    .endm
    face
    str     r3, [sp, #P_E]
    str     r12, [sp, #P_E + 4]
    add     r1, r1, #64
    face
    ldr     r4, [sp, #P_E]
    ldr     r5, [sp, #P_E + 4]
    sub     r3, r3, r4
    mul     r6, r3, r2
    add     r3, r6, r4, lsl #8
    sub     r12, r12, r5
    mul     r6, r12, r2
    add     r12, r5, r6, asr #8
    sub     r12, r12, #32768            @ r12: dy
    mov     r4, r3, lsl #16
    mov     r4, r4, lsr #16
    sub     r4, r4, #32768              @ r4: dx
    mov     r3, r3, lsr #16
    sub     r3, r3, #32768
    rsb     r3, r3, #0
    mov     r3, r3, asr #3              @ r3: down, 1/4096 m
    add     r0, sp, #V_CS
    ldmia   r0, {r5-r9}                 @ cs, sn, sny, csy, ku
    mul     r0, r4, r5
    mla     r0, r12, r7, r0
    mov     r0, r0, asr #13             @ r0: away
    mul     r1, r4, r6
    mla     r1, r12, r8, r1
    mov     r1, r1, asr #13             @ r1: to the right
    ldr     r2, [sp, #V_KF]
    mul     r10, r0, r2
    mov     r10, r10, asr #10
    ldr     r4, [sp, #P_GROW]
    rsb     r4, r4, #2048
    ldr     r5, [sp, #P_U]
    ldr     r6, [sp, #P_VV]
    mul     r7, r1, r4
    mul     r8, r5, r10
    sub     r7, r7, r8
    mov     r7, r7, asr #10
    mul     r8, r3, r4
    mul     r5, r6, r10
    sub     r8, r8, r5
    mov     r8, r8, asr #10
    mul     r1, r7, r9
    mul     r2, r8, r9
    ldr     r3, [sp, #P_X]
    ldr     r4, [sp, #P_RIGHT]
    add     r1, r3, r1, asr #12
    cmp     r1, r4
    movgt   r1, r4
    cmp     r3, #0
    moveq   r5, #0
    ldrne   r5, [r11, #-NET_LINE]
    movne   r5, r5, lsl #20
    movne   r5, r5, lsr #20
    addne   r5, r5, #16
    cmp     r1, r5
    movlt   r1, r5
    ldr     r6, [sp, #P_B]
    ldr     r7, [sp, #P_NY]
    ldr     r8, [sp, #P_ABOVE]
    ldr     r9, [sp, #V_TALL]
    mov     r7, r7, lsl #7
    sub     r5, r7, r6
    mov     r12, r7, lsl r9             @ the last line
    sub     r5, r12, r5, lsr #3
    mov     r10, r6, lsl r9
    add     r2, r10, r2, asr #12
    cmp     r2, r5
    movgt   r2, r5
    cmp     r2, r8
    movlt   r2, r8
    cmp     r6, r7
    moveq   r2, r12
    cmp     r6, #0
    moveq   r2, #0
    add     r8, r2, #16
    str     r8, [sp, #P_ABOVE]
    mov     r0, r0, asr #6
    cmp     r0, #127
    movgt   r0, #127
    cmn     r0, #127
    mvnlt   r0, #126
    mov     r0, r0, lsl #24
    orr     r0, r0, r2, lsl #12
    orr     r0, r0, r1
    str     r0, [r11], #4
    add     r6, r6, #128
    str     r6, [sp, #P_B]
    cmp     r6, r7
    ble     .Lpoint
    add     sp, sp, #P_SIZE
    pop     {r4-r11, lr}
    bx      lr
    .pool

@ void loose_run(u8 *d, int n, const u8 *tex, u32 u, u32 v, int du, int dv, int tall): a column of a hanging lid (src/loose.inc), n >= 1
    .section .fast0, "ax", %progbits
    .arm
    .align 2
    .global loose_run
loose_run:
    push    {r4-r8, lr}
    add     r12, sp, #24
    ldmia   r12, {r4-r7}                @ v, du, dv, tall
    tst     r0, #1
    beq     2f
    mov     r8, #1                      @ to an even address first
    b       4f
1:  mov     r12, r3, lsr #16            @ two rows of a colour
    add     r12, r2, r12, lsl r7
    ldrb    r12, [r12, r4, lsr #16]
    add     r3, r3, r5, lsl #1
    add     r4, r4, r6, lsl #1
    cmp     r12, #0
    orrne   r12, r12, r12, lsl #8
    strhne  r12, [r0]
    add     r0, r0, #2
2:  subs    r1, r1, #2
    bpl     1b
    adds    r1, r1, #2
    beq     5f
    mov     r8, #0
4:  mov     r12, r3, lsr #16            @ one
    add     r12, r2, r12, lsl r7
    ldrb    r12, [r12, r4, lsr #16]
    add     r3, r3, r5
    add     r4, r4, r6
    cmp     r12, #0
    strbne  r12, [r0]
    add     r0, r0, #1
    sub     r1, r1, #1
    cmp     r8, #0
    bne     2b
5:
    pop     {r4-r8, lr}
    bx      lr
@ void loose_col(u8 *d, int n, const u8 *src, u32 v, int dv): a column of a door or bumper, n >= 1
    .global loose_col
loose_col:
    str     r4, [sp, #-4]!
    ldr     r4, [sp, #4]
    tst     r1, #1
    add     r0, r0, r1                  @ counted up to 0
    rsb     r1, r1, #0
    beq     2f
    ldrb    r12, [r2, r3, lsr #16]
    add     r3, r3, r4
    cmp     r12, #0
    strbne  r12, [r0, r1]
    adds    r1, r1, #1
    beq     3f
2:  ldrb    r12, [r2, r3, lsr #16]
    add     r3, r3, r4
    cmp     r12, #0
    strbne  r12, [r0, r1]
    add     r1, r1, #1
    ldrb    r12, [r2, r3, lsr #16]
    add     r3, r3, r4
    cmp     r12, #0
    strbne  r12, [r0, r1]
    adds    r1, r1, #1
    bne     2b
3:  ldr     r4, [sp], #4
    bx      lr

@ void lean_band(u32 *to, const u32 *from, int n, int down, int step, int top, int end): src/lean.inc has the same in C; n >= 1
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global lean_band
lean_band:
    push    {r4-r11, lr}
    add     r12, sp, #36
    ldmia   r12, {r7, r8, r9}           @ step, top, end
    mov     r4, r3, asr #10             @ rows down
    mov     r3, r3, lsl #22             @ and the part of a row: a carry takes it on by one
    cmp     r7, #0
    mov     r5, #1
    movlt   r5, #-1
    rsblt   r7, r7, #0
    mvnlt   r3, r3
    mov     r7, r7, lsl #22
    orr     r6, r8, r9, lsl #8          @ an entry's rows if the band cuts it at both ends
    mov     r6, r6, lsl #16
1:  sub     r10, r8, r4                 @ the band's rows before the move: to those of a column that reaches past both ends
    sub     r11, r9, r4
    cmp     r11, #255
    movgt   r10, #-1                    @ (then none does)
    mov     r11, r11, lsl #24
2:  ldr     r12, [r1], #4
    and     lr, r12, #0xff0000
    cmp     lr, r10, lsl #16
    bgt     4f
    cmp     r12, r11
    blo     4f
    sub     r12, r12, lr, lsr #16
    add     r12, r12, r10
    mov     r12, r12, lsl #16
    orr     r12, r6, r12, lsr #16
3:  str     r12, [r0], #4
    subs    r2, r2, #1
    beq     5f
    adds    r3, r3, r7
    bcc     2b
    add     r4, r4, r5
    b       1b
4:  str     r11, [sp, #-4]!             @ any other: cut where need be
    mov     r11, r12, lsr #24
    cmp     r11, lr, lsr #16            @ (an empty one)
    add     r11, r11, r4
    sub     r12, r12, lr, lsr #16       @ where row 0 would be
    add     lr, r4, lr, lsr #16
    bls     6f
    cmp     r11, r9
    movgt   r11, r9
    sub     r12, r12, r4
    cmp     lr, r8
    movlt   lr, r8
    add     r12, r12, lr
    cmp     lr, r11
    bge     6f
    mov     r12, r12, lsl #16
    mov     r12, r12, lsr #16
    orr     r12, r12, lr, lsl #16
    orr     r12, r12, r11, lsl #24
7:  ldr     r11, [sp], #4
    b       3b
6:  mov     r12, #0xff0000
    b       7b
5:  pop     {r4-r11, lr}
    bx      lr

@ void hull_columns(HullTri *p): src/tumble.inc has the same in C. It is copied to the stack and runs there: nothing in it may depend on where it is
    .equ HT_UV, 8
    .equ HT_UX, 12
    .equ HT_DTOP, 24
    .equ HT_DEND, 32
    .equ HT_TALL, 44
    .equ HT_LO, 48
    .section .romcode, "ax", %progbits
    .arm
    .align 2
    .global hull_columns, hull_columns_end
hull_columns:
    push    {r4-r11, lr}
    ldmia   r0, {r1, r2}                @ the wrapping, the shade
    ldr     r5, [r0, #16]
    ldr     r6, [r0, #20]
    ldr     r8, [r0, #28]
    ldr     r10, [r0, #36]
    ldr     r11, [r0, #40]
1:  add     r7, r6, #0x8000
    mov     r7, r7, asr #16             @ its first row
    add     r9, r8, #0x8000
    rsb     r9, r7, r9, asr #16         @ rows
    cmp     r9, #0
    ldr     r3, [r0, #HT_UV]
    ble     3f
    ldr     r4, [r0, #HT_LO]
    ldrb    r12, [r4]
    add     lr, r7, r9
    cmp     r7, r12
    strblo  r7, [r4]
    ldrb    r12, [r4, #256]
    cmp     lr, r12
    strbhi  lr, [r4, #256]
    mla     r4, r5, r7, r3
    add     r7, r11, r7
    mov     r12, #0xf80
2:  and     r3, r12, r4, lsr #4
    add     lr, r1, r4, lsr #25
    ldrb    lr, [lr, r3]
    add     r4, r4, r5
    cmp     lr, #0
    ldrbne  lr, [r2, lr]
    strbne  lr, [r7]
    add     r7, r7, #1
    subs    r9, r9, #1
    bne     2b
    ldr     r3, [r0, #HT_UV]
3:  ldr     r4, [r0, #HT_UX]
    add     r3, r3, r4
    str     r3, [r0, #HT_UV]
    ldr     r4, [r0, #HT_DTOP]
    add     r6, r6, r4
    ldr     r4, [r0, #HT_DEND]
    add     r8, r8, r4
    ldr     r4, [r0, #HT_TALL]
    add     r11, r11, r4
    ldr     r4, [r0, #HT_LO]
    add     r4, r4, #1
    str     r4, [r0, #HT_LO]
    subs    r10, r10, #1
    bgt     1b
    str     r11, [r0, #40]              @ (the second half of a triangle goes on from here)
    pop     {r4-r11, lr}
    bx      lr
hull_columns_end:
