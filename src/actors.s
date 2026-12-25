@ Cars and people: the tests made for every one of them in every frame (v3.6).
@ The C versions in game.c stay for the PC build (HOST) and are the reference.
@ Called from Thumb code: return with bx lr, never pop {.., pc}.
    .section .iwram, "ax", %progbits
    .arm
    .align 2

    @ struct Car (game.c has a _Static_assert for each)
    .equ CAR_X,     0
    .equ CAR_Y,     4
    .equ CAR_HEAD,  8
    .equ CAR_MODEL, 16

@ ==== which cars touch? (car_car_collisions, once a substep)
@ void car_contacts(const u8 *near, int n, Car *cars, void (*hit)(Car *, Car *, u32 delta))
@ All pairs of the cars near the player, by where they stood when the substep began: two 16-bit positions in a word, so
@ one subtraction and one mask tell whether two are within 8 m along both axes. For the few that are: the separating
@ axis test of collide_pair, rounded so that it never misses a contact; collide_pair itself does the exact one.
    .equ K_POS,   0                     @ up to 60 positions, and room for the last group of four
    .equ K_ARGS,  260                   @ near, n, cars, hit
    .equ K_SAVE,  36                    @ what a pair saves below that
    .global car_contacts
car_contacts:
    cmp     r1, #2
    bxlt    lr
    push    {r0-r11, lr}
    sub     sp, sp, #K_ARGS
    mov     r12, sp
    add     r10, sp, r1, lsl #2
    sub     r10, r10, #4                @ the last car's position
1:  ldrb    r4, [r0], #1
    add     r4, r4, r4, lsl #2
    add     r4, r2, r4, lsl #4          @ 80 bytes a car
    ldmia   r4, {r4, r5}                @ x, y (1/256 units)
    mov     r4, r4, asr #8
    bic     r5, r5, #0xff
    add     r4, r4, r5, lsl #8
    str     r4, [r12], #4
    cmp     r12, r10
    bls     1b
    ldr     lr, =0xff00ff00
    mov     r11, sp
.Lcfirst:
    ldr     r9, [r11], #4
    mov     r8, r11
    sub     r9, r9, #0x00000080
    sub     r9, r9, #0x00800000         @ the differences + 128 are then 0..255
.Lcothers:
    ldmia   r8!, {r0-r3}
    sub     r0, r0, r9
    tst     r0, lr
    subne   r1, r1, r9
    tstne   r1, lr
    subne   r2, r2, r9
    tstne   r2, lr
    subne   r3, r3, r9
    tstne   r3, lr
    beq     .Lcfour
.Lcmore:
    cmp     r8, r10
    bls     .Lcothers
    cmp     r11, r10
    blo     .Lcfirst
    add     sp, sp, #K_ARGS + 16
    pop     {r4-r11, lr}
    bx      lr

.Lcfour:                                @ at least one of these four
    sub     r8, r8, #16
    mov     r7, #4
.Lcone:
    ldr     r6, [r8], #4
    sub     r6, r6, r9
    tst     r6, lr
    bne     .Lcnot
    sub     r0, r8, #4
    cmp     r0, r10                     @ (past the last car: whatever was on the stack)
    bls     .Lcpair
.Lcnot:
    subs    r7, r7, #1
    bne     .Lcone
    b       .Lcmore

.Lcpair:
    sub     r1, r11, #4
    sub     r1, r1, sp
    sub     r0, r0, sp
    ldr     r2, [sp, #K_ARGS]
    ldr     r3, [sp, #K_ARGS + 8]
    ldrb    r1, [r2, r1, lsr #2]
    ldrb    r0, [r2, r0, lsr #2]
    add     r1, r1, r1, lsl #2
    add     r4, r3, r1, lsl #4          @ car a
    add     r0, r0, r0, lsl #2
    add     r5, r3, r0, lsl #4          @ car b
    push    {r4-r11, lr}
    ldr     r2, =((1 << 22) + CAR_SET_FRAMES - 1) / CAR_SET_FRAMES
    ldr     r3, =car_dims
    ldrh    r0, [r4, #CAR_MODEL]
    ldrh    r1, [r5, #CAR_MODEL]
    mul     r7, r0, r2                  @ dims_of: half length and width by the car's set
    mul     r8, r1, r2
    mov     r7, r7, lsr #22
    mov     r8, r8, lsr #22
    cmp     r7, #CAR_NSETS
    movhs   r7, #(CAR_SEDAN_SILVER / CAR_SET_FRAMES)       @ CAR_WRECK
    cmp     r8, #CAR_NSETS
    movhs   r8, #(CAR_SEDAN_SILVER / CAR_SET_FRAMES)
    ldrb    r9, [r3, r7, lsl #1]!       @ r9, r10: a's
    ldrb    r10, [r3, #1]
    sub     r3, r3, r7, lsl #1
    ldrb    r11, [r3, r8, lsl #1]!      @ r11, r12: b's
    ldrb    r12, [r3, #1]
    add     lr, r9, r11
    add     lr, lr, #8                  @ within reach: when the substep began,
    sub     r0, lr, #128
    and     r1, r6, #0xff
    add     r1, r1, r0
    cmp     r1, lr, lsl #1
    addls   r1, r0, r6, lsr #16
    cmpls   r1, lr, lsl #1
    bhi     .Lcapart
    ldmia   r4, {r0, r1, r2}
    ldmia   r5, {r3, r7, r8}
    mov     r3, r3, asr #8
    sub     r3, r3, r0, asr #8          @ dx
    mov     r7, r7, asr #8
    sub     r7, r7, r1, asr #8          @ dy
    add     r0, r3, lr                  @ and still, after this substep's earlier contacts?
    cmp     r0, lr, lsl #1
    addls   r0, r7, lr
    cmpls   r0, lr, lsl #1
    bhi     .Lcapart
    ldr     lr, =sin_tab
    mov     r2, r2, lsl #12
    mov     r2, r2, lsr #20
    mov     r2, r2, lsl #1
    ldrsh   r1, [lr, r2]                @ r0, r1: cos, sin of a's heading
    add     r2, r2, #2048
    bic     r2, r2, #8192
    ldrsh   r0, [lr, r2]
    mov     r8, r8, lsl #12
    mov     r8, r8, lsr #20
    mov     r8, r8, lsl #1
    ldrsh   r5, [lr, r8]                @ r4, r5: of b's
    add     r8, r8, #2048
    bic     r8, r8, #8192
    ldrsh   r4, [lr, r8]
    mul     r2, r0, r4
    mla     r2, r1, r5, r2
    cmp     r2, #0
    rsblt   r2, r2, #0
    add     r2, r2, #0x4000
    mov     r2, r2, lsr #14             @ how much they point the same way, rounded up
    mul     r6, r1, r4
    mul     r8, r0, r5
    subs    r6, r6, r8
    rsblt   r6, r6, #0
    add     r6, r6, #0x4000
    mov     r6, r6, lsr #14             @ and across
    @ along each car's two axes: half a's extent + half b's against the distance, in 1/16384 units
    mul     lr, r2, r12                 @ a's side
    mla     lr, r6, r11, lr
    add     lr, lr, r10, lsl #14
    mul     r8, r1, r3
    rsb     r8, r8, #0
    mla     r8, r0, r7, r8
    cmp     r8, #0
    rsblt   r8, r8, #0
    cmp     lr, r8
    ble     .Lcapart
    mul     lr, r2, r11                 @ a's length
    mla     lr, r6, r12, lr
    add     lr, lr, r9, lsl #14
    mul     r8, r0, r3
    mla     r8, r1, r7, r8
    cmp     r8, #0
    rsblt   r8, r8, #0
    cmp     lr, r8
    ble     .Lcapart
    mul     lr, r2, r10                 @ b's side
    mla     lr, r6, r9, lr
    add     lr, lr, r12, lsl #14
    mul     r8, r5, r3
    rsb     r8, r8, #0
    mla     r8, r4, r7, r8
    cmp     r8, #0
    rsblt   r8, r8, #0
    cmp     lr, r8
    ble     .Lcapart
    mul     lr, r2, r9                  @ b's length
    mla     lr, r6, r10, lr
    add     lr, lr, r11, lsl #14
    mul     r8, r4, r3
    mla     r8, r5, r7, r8
    cmp     r8, #0
    rsblt   r8, r8, #0
    cmp     lr, r8
    ble     .Lcapart
    ldmia   sp, {r0, r1, r2}
    ldr     r12, [sp, #K_SAVE + K_ARGS + 12]
    mov     lr, pc
    bx      r12
.Lcapart:
    pop     {r4-r11, lr}
    b       .Lcnot
    .pool
