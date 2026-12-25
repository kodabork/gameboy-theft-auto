@ Cars and people: the tests made for every one of them in every frame (v3.6).
@ The C versions in game.c stay for the PC build (HOST) and are the reference.
@ Called from Thumb code: return with bx lr, never pop {.., pc}.
    .section .iwram, "ax", %progbits
    .arm
    .align 2

    @ struct Car (game.c has a _Static_assert for each)
    .equ CAR_X,     0
    .equ CAR_Y,     4
    .equ CAR_SPEED, 8                   @ kx 12, ky 16, spin 20
    .equ CAR_HEAD,  24
    .equ CAR_FLAGS, 28                  @ active, ai, brk, 0
    .equ CAR_WAS,   32
    .equ CAR_MODEL, 36
    .equ CAR_VX,    40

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
    ldmia   r4, {r0, r1}
    ldmia   r5, {r3, r7}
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
    ldr     r2, [r4, #CAR_HEAD]
    ldr     r8, [r5, #CAR_HEAD]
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

@ ==== the street people (update_peds, once a frame)
@ void peds_walk(Ped *p, const struct PedArgs *a)
@ The first a->end slots in turn. An ordinary walker on the way to the next point of the sidewalk is moved right here
@ (S_WALK in ped_update, ped_move, iatan2); anybody else, and anybody with something to decide, goes to a->other.
@ Walkers more than 45 m away take their turn in every fourth frame. Then: does a car touch this one? Only cars within
@ 8 m along both axes matter (car_xy, four at a time); a->cars does the exact test, from those four on.
    .equ PED_SIZE,  88                  @ struct Ped (game.c has a _Static_assert for each)
    .equ PED_HEAD,  12                  @ x, y, flags, head, phase, speed
    .equ PED_PHASE, 16
    .equ PED_AIMS,  24                  @ target; timer | wok | reach; stun | run | aim
    .equ PED_TIMER, 28
    .equ PA_STEP,   8                   @ struct PedArgs: px, py, then dt >> 6, dt, turn for every frame
    .equ PA_FAR,    20                  @ and for every fourth
    .equ PA_FRAME,  32
    .equ PA_END,    36
    .equ PA_NCARS,  40
    .equ PA_OTHER,  44
    .equ PA_CARS,   48
    .global peds_walk
peds_walk:
    push    {r4-r11, lr}
    ldr     r2, [r1, #PA_FRAME]
    ldr     r3, [r1, #PA_END]
    ldmia   r1, {r11, r12}              @ where the player is
    orr     r10, r3, r2, lsl #30        @ bits 30-31: (frame + slot) & 3; below: how many are left
.Lploop:
    ldmia   r0, {r2, r3, r4}            @ x, y, active | down | state | type
    rsbs    r5, r11, r2, asr #8
    rsbmi   r5, r5, #0
    rsbs    r6, r12, r3, asr #8
    rsbmi   r6, r6, #0
    cmp     r5, r6
    addgt   r9, r5, r6, lsr #1          @ dist_approx
    addle   r9, r6, r5, lsr #1
    cmp     r9, #45 * 16
    bls     .Lpnear
    mov     r5, #0x100
    cmp     r5, r4, lsl #8              @ equal: walking and on their feet, of whatever type; more: an empty slot
    cmpeq   r10, #0x40000000            @ and their turn?
    blo     .Lpfar
.Lpnext:
    sub     r10, r10, #0xC0000001       @ one more on top, one less below
    add     r0, r0, #PED_SIZE
    movs    r5, r10, lsl #2
    bne     .Lploop
    pop     {r4-r11, lr}
    bx      lr

.Lpfar:
    cmp     r4, #1
    bne     .Lpspecial
    cmp     r9, #95 * 16
    bhi     .Lpother                    @ out of the neighbourhood: somebody else comes along near the player
    add     r8, r1, #PA_FAR
    b       .Lpwalk
.Lpspecial:
    tst     r4, #0xff
    beq     .Lpnext
.Lpother:                               @ (only r0, r1 and r10 have to be right here)
    mov     r4, r0
    mov     r5, r1
    ldr     r1, [r5, #PA_END]
    bic     r2, r10, #0xC0000000
    sub     r1, r1, r2                  @ the slot
    ldr     r2, [r5, #PA_STEP + 4]
    ldr     r12, [r5, #PA_OTHER]
    mov     lr, pc
    bx      r12
    mov     r0, r4
    mov     r1, r5
    ldmia   r1, {r11, r12}
    b       .Lpnext

.Lpthere:                               @ within reach along both axes
    mul     lr, r4, r4
    mla     lr, r6, r6, lr
    mov     r4, r5, lsr #24
    mul     r6, r4, r4
    cmp     lr, r6
    blo     .Lpother                    @ there: the next point
    movs    r4, r11
    rsbmi   r4, r4, #0
    movs    r6, r12
    rsbmi   r6, r6, #0
    b       .Lpgo

.Lpnear:
    cmp     r4, #1
    bne     .Lpspecial
    add     r8, r1, #PA_STEP
.Lpwalk:                                @ r8: this step
    add     lr, r0, #PED_AIMS
    ldmia   lr, {r4, r5, r6}
    cmp     r6, #0                      @ not reeling, and neither ran nor aimed a moment ago
    andeq   r7, r5, #0xff0000
    cmpeq   r7, #0x10000                @ has a target
    bne     .Lpother
    ldr     r7, [r8], #4                @ dt >> 6
    mov     r6, r5, lsl #16
    cmp     r6, r7, lsl #16
    ble     .Lpother                    @ it takes too long: the next point
    sub     r5, r5, r7                  @ the time left (no borrow from above)
    mov     r11, r4, lsl #16
    mov     r11, r11, lsr #16
    sub     r11, r11, r2, asr #8        @ dx
    mov     r12, r4, lsr #16
    sub     r12, r12, r3, asr #8        @ dy
    movs    r4, r11
    rsbmi   r4, r4, #0
    movs    r6, r12
    rsbmi   r6, r6, #0
    cmp     r4, r5, lsr #24
    cmplo   r6, r5, lsr #24
    blo     .Lpthere
.Lpgo:
    strh    r5, [r0, #PED_TIMER]
    @ the way there: iatan2(dy, dx)
    cmp     r4, r6
    movhs   r5, #0
    movlo   r5, r4                      @ the longer side first
    movlo   r4, r6
    movlo   r6, r5
    movlo   r5, #1024
1:  cmp     r4, #512
    movhs   r4, r4, lsr #1
    movhs   r6, r6, lsr #1
    bhs     1b
    ldr     r7, =recip_atan
    ldr     r4, [r7, r4, lsl #2]
    mul     r7, r4, r6
    ldr     r4, =atan_tab
    mov     r7, r7, lsr #16
    add     r4, r4, r7
    ldrh    r4, [r4, r7]
    cmp     r5, #0
    rsbne   r4, r4, r5
    cmp     r11, #0
    rsblt   r4, r4, #2048
    cmp     r12, #0
    rsblt   r4, r4, #0
    @ ped_move: turn toward it, walk
    add     r7, r0, #PED_HEAD
    ldmia   r7, {r5, r6, r7}            @ heading, phase, speed
    ldmia   r8, {r8, r12}               @ dt, and the most they turn
    sub     r4, r4, r5, lsr #8
    mov     r4, r4, lsl #20
    mov     r4, r4, asr #20             @ angdiff
    cmp     r4, r12
    movgt   r4, r12
    cmn     r4, r12
    rsblt   r4, r12, #0
    add     r5, r5, r4, lsl #8
    mov     r4, r5, lsl #12
    mov     r5, r4, lsr #12             @ the new heading
    mov     r4, r4, lsr #20
    mov     r4, r4, lsl #1
    ldr     lr, =sin_tab
    ldrsh   r12, [lr, r4]               @ sin
    add     r4, r4, #2048
    bic     r4, r4, #8192
    ldrsh   r11, [lr, r4]               @ cos
    mov     r7, r7, lsr #6
    mul     r4, r8, r7
    mov     r4, r4, lsr #8              @ how far: speed / 64 * dt / 256
    mul     r7, r11, r4
    add     r2, r2, r7, asr #14
    mul     r7, r12, r4
    add     r3, r3, r7, asr #14
    mov     r7, #0xB80
    orr     r7, r7, #0x23               @ 2979 / 32768: the steps
    mul     r8, r7, r4
    add     r6, r6, r8, lsr #15
    stmia   r0, {r2, r3}
    str     r5, [r0, #PED_HEAD]
    str     r6, [r0, #PED_PHASE]
    ldmia   r1, {r11, r12}
    @ a car?
    cmp     r9, #70 * 16
    bhi     .Lpnext
    and     r4, r3, #0xf0000            @ the 16 m square (pack_car_positions)
    ldr     r5, =car_cells
    ldr     r5, [r5, r4, lsr #14]
    and     r4, r2, #0xf0000
    mov     r4, r4, lsr #16
    mov     r5, r5, lsr r4
    tst     r5, #1
    beq     .Lpnext
    mov     r8, r2, asr #8
    bic     r5, r3, #0xff
    add     r8, r8, r5, lsl #8
    sub     r8, r8, #0x00000080
    sub     r8, r8, #0x00800000
    ldr     r2, =0xff00ff00
    ldr     r3, =car_xy
    ldr     lr, [r1, #PA_NCARS]
    add     lr, r3, lr, lsl #2
2:  ldmia   r3!, {r4-r7}
    sub     r4, r4, r8
    tst     r4, r2
    subne   r5, r5, r8
    tstne   r5, r2
    subne   r6, r6, r8
    tstne   r6, r2
    subne   r7, r7, r8
    tstne   r7, r2
    beq     3f
    cmp     r3, lr
    blo     2b
    b       .Lpnext
3:  ldr     r2, =car_xy
    sub     r2, r3, r2
    mov     r2, r2, lsr #2
    sub     r2, r2, #4                  @ the first of the four
    mov     r4, r0
    mov     r5, r1
    mov     r1, r9
    ldr     r12, [r5, #PA_CARS]
    mov     lr, pc
    bx      r12
    mov     r0, r4
    mov     r1, r5
    ldmia   r1, {r11, r12}
    b       .Lpnext
    .pool
