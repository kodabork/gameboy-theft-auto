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
    .equ CAR_FLAGS, 28                  @ active, ai, brk, lean
    .equ CAR_WAS,   32
    .equ CAR_MODEL, 36
    .equ CAR_VX,    40

    .equ CAR_SIZE,  80
    .equ MAX_CARS,  60
    .equ SEDAN_SET, CAR_SEDAN_SILVER / CAR_SET_FRAMES      @ a wreck counts as this one
    .equ SET_RCP,   ((1 << 22) + CAR_SET_FRAMES - 1) / CAR_SET_FRAMES

@ ==== the cars' turn (step by step in game.c: the C versions of cars_look and cars_go)
@ One word per car with something to do, in the order of the slots:
@ bits 0-7 slot, 16-19 its substeps in this frame, 20-23 the phase of those, 26-31 its place in near_cars, and
    .equ LIVE_TWICE, 1 << 8             @ far or unseen traffic: every second frame, twice the time
    .equ LIVE_NEAR,  1 << 9             @ in near_cars
    .equ LIVE_CLOSE, 1 << 10            @ within 70 m
    .equ LIVE_REST,  1 << 11            @ stands still: only moves if another car hits it in this frame
    .equ LIVE_LOST,  1 << 12            @ traffic more than 150 m away
    .equ LIVE_ME,    1 << 13            @ the player's own car
    .equ LIVE_ENDS,  61 * 4             @ parked cars near the player, at rest: they end here, and this word: how many bytes

@ int cars_look(u32 *live): fills near_cars, n_near, car_xy and the list; how many cars have a turn
    .equ LK_VIEW, 0                     @ the last camera: x, y, cos, sin
    .equ LK_TURN, 16                    @ frame_no
    .equ LK_LIVE, 20
    .equ LK_REST, 24
    .equ LK_SIZE, 28
    .global cars_look
cars_look:
    push    {r4-r11, lr}
    sub     sp, sp, #LK_SIZE
    ldr     r4, =pl
    ldmia   r4, {r1, r2, r3}            @ r1: the player's car (slot), r2, r3: where the player is
    mov     r2, r2, asr #8
    mov     r3, r3, asr #8
    ldr     r4, =vw
    ldmia   r4, {r5-r9}
    cmp     r9, #0
    moveq   r7, #0                      @ no picture yet: nothing counts as out of view
    moveq   r8, #0
    ldr     r9, =frame_no
    ldr     r9, [r9]
    mov     r10, r0
    add     r11, r0, #LIVE_ENDS
    stmia   sp, {r5-r11}
    ldr     r4, =car_xy
    ldr     r5, =near_cars
    ldr     r6, =cars
    mov     r7, #0
    b       .Lkcar
.Lkrest:                                @ near, but parked and at rest
    ldr     lr, [sp, #LK_REST]
    orr     r12, r12, #1 << 16
    str     r12, [lr, #-4]!
    str     lr, [sp, #LK_REST]
.Lknext:
    add     r7, r7, #1
    add     r6, r6, #CAR_SIZE
    cmp     r7, #MAX_CARS
    beq     .Lkdone
.Lkcar:
    ldr     r8, [r6, #CAR_FLAGS]
    tst     r8, #0xff
    beq     .Lknext                     @ an empty slot
    ldmia   r6, {r9, r10}
    rsbs    r11, r2, r9, asr #8
    rsbmi   r11, r11, #0
    rsbs    r12, r3, r10, asr #8
    rsbmi   r12, r12, #0
    cmp     r11, r12
    addgt   r11, r11, r12, lsr #1       @ dist_approx
    addle   r11, r12, r11, lsr #1
    cmp     r11, #70 * 16
    bhs     .Lkfar
    mov     r9, r9, asr #8
    mov     r10, r10, asr #8
    add     lr, r9, r10, lsl #16
    str     lr, [r4]
    strb    r7, [r5], #1
    ldr     lr, =car_xy
    sub     lr, r4, lr
    add     r4, r4, #4
    orr     r12, r7, lr, lsl #24
    orr     r12, r12, #LIVE_NEAR | LIVE_CLOSE
    cmp     r7, r1
    beq     .Lkme
    cmp     r8, #1                      @ no driver, no brake lights, not moving
    beq     .Lkrest
    and     r8, r8, #0xff00
    cmp     r8, #0x100                  @ traffic?
    bne     .Lklive
    cmp     r11, #25 * 16
    bls     .Lklive
.Lkview:                                @ out_of_view(r9, r10)?
    ldr     r8, [sp, #LK_VIEW]
    ldr     r11, [sp, #LK_VIEW + 4]
    sub     r9, r9, r8
    sub     r10, r10, r11
    ldr     r8, [sp, #LK_VIEW + 8]
    ldr     r11, [sp, #LK_VIEW + 12]
    mul     lr, r8, r9
    mla     lr, r11, r10, lr
    mul     r9, r11, r9
    mul     r10, r8, r10
    sub     r9, r9, r10
    movs    r9, r9, asr #14             @ how far to the side
    rsbmi   r9, r9, #0
    mov     lr, lr, asr #14             @ and ahead
    cmn     lr, #6 * 16
    blt     .Lkunseen                   @ behind the camera
    subs    r9, r9, #10 * 16
    ble     .Lklive
    cmp     lr, #0
    movlt   lr, #0
    mov     r8, #86                     @ FX
    mul     r9, r8, r9
    mov     r8, #95
    mul     lr, r8, lr
    cmp     r9, lr
    ble     .Lklive
.Lkunseen:
    ldr     r8, [sp, #LK_TURN]
    add     r8, r8, r7
    tst     r8, #1
    bne     .Lknext                     @ not in this frame
    orr     r12, r12, #LIVE_TWICE
.Lklive:
    str     r12, [r0], #4
    b       .Lknext
.Lkfar:
    mov     r12, r7
    cmp     r7, r1
    beq     .Lkme
    cmp     r8, #1
    beq     .Lkfarrest
    and     r8, r8, #0xff00
    cmp     r8, #0x100
    bne     .Lklive
    cmp     r11, #80 * 16
    movls   r9, r9, asr #8
    movls   r10, r10, asr #8
    bls     .Lkview
    cmp     r11, #150 * 16
    bls     .Lkunseen
    sub     r8, r7, #1
    cmp     r8, #20                     @ the traffic slots
    orrlo   r12, r12, #LIVE_LOST
    b       .Lkunseen
.Lkfarrest:                             @ a police car or wreck left behind is taken away by car_think
    sub     r8, r7, #50
    cmp     r8, #5
    bhs     .Lknext
    cmp     r11, #120 * 16
    bls     .Lknext
    b       .Lklive
.Lkme:
    orr     r12, r12, #LIVE_ME
    b       .Lklive
.Lkdone:
    ldr     r1, =car_xy
    ldr     r2, =n_near
    sub     r1, r4, r1
    mov     r1, r1, lsr #2
    str     r1, [r2]
    ldr     r4, [sp, #LK_LIVE]
    ldr     r2, [sp, #LK_REST]
    add     r3, r4, #LIVE_ENDS
    sub     r2, r3, r2
    str     r2, [r3]
    sub     r0, r0, r4
    mov     r0, r0, lsr #2
    add     sp, sp, #LK_SIZE
    pop     {r4-r11, lr}
    bx      lr
    .pool

@ void cars_go(u32 *live, int n, int dt)
@ The moves of the ordinary cars are in fast memory (cars_move), the rest is in a gap of the video memory: half as fast,
@ but there is room.
    .equ G_LIVE,  0
    .equ G_END,   4                     @ after planning: the end of the list
    .equ G_STEPS, 8                     @ how many substeps this frame has
    .equ G_DT,    12
    .equ G_HIT,   16                    @ cars have touched
    .equ G_PX,    20                    @ where the player is
    .equ G_PY,    24
    .equ G_SIZE,  28
    .section .fast1, "ax", %progbits
    .arm
    .align 2
    .global cars_go
cars_go:
    push    {r4-r11, lr}
    sub     sp, sp, #G_SIZE
    ldr     r3, =pl + 4
    ldmia   r3, {r5, r6}
    mov     r5, r5, asr #8
    mov     r6, r6, asr #8
    mov     r3, #1
    mov     r4, #0
    str     r0, [sp, #G_LIVE]
    str     r3, [sp, #G_STEPS]
    str     r2, [sp, #G_DT]
    str     r4, [sp, #G_HIT]
    str     r5, [sp, #G_PX]
    str     r6, [sp, #G_PY]
    add     r9, r0, r1, lsl #2          @ r11 reads the list, r10 writes what is left of it, r9: its end
    mov     r10, r0
    mov     r11, r0
    b       .Lgplan
.Lgstill:                               @ it stands: a car near the player can still be hit
    tst     r4, #LIVE_NEAR
    beq     .Lgplan
    orr     r4, r4, #LIVE_REST
.Lgone:
    mov     r3, #1
.Lgkeep:
    orr     r4, r4, r3, lsl #16
    str     r4, [r10], #4
.Lgplan:
    cmp     r11, r9
    bhs     .Lgmoves
    @ the driver, and what the car does by itself
    ldr     r4, [r11], #4
    ldr     r8, [sp, #G_DT]
    tst     r4, #LIVE_TWICE
    movne   r8, r8, lsl #1
    and     r0, r4, #0xff
    ldr     r5, =cars
    add     r1, r0, r0, lsl #2
    add     r5, r5, r1, lsl #4          @ 80 bytes a car
    mov     r1, r8
    mov     r2, r4
    ldrb    r3, [r5, #CAR_FLAGS + 1]
    ldr     r12, =car_think
    cmp     r3, #1                      @ traffic
    tsteq   r4, #LIVE_LOST | LIVE_ME
    ldreq   r12, =car_traffic
    mov     lr, pc
    bx      r12
    add     r12, r5, #CAR_SPEED
    ldmia   r12, {r0-r3, r6, r7}        @ speed, knock x, y, spin, heading, active | ai | brk | 0
    ldr     r12, [r5, #CAR_WAS]
    str     r0, [r5, #CAR_WAS]
    tst     r7, #0xff
    beq     .Lgplan                     @ taken away
    @ brake lights: on for six turns when it slows harder than 2.5 m/s2, and while a driver waits
    mov     lr, r8, lsr #2
    add     lr, lr, lr, lsl #2
    cmp     r0, #0
    ble     1f
    sub     r12, r12, r0
    cmp     r12, lr, lsr #1
    movgt   lr, #6
    bgt     3f
1:  tst     r7, #0xff00
    beq     2f
    cmp     r0, #2048                   @ (unsigned: not while it rolls back)
    bhs     2f
    tst     r4, #LIVE_ME
    moveq   lr, #2
    beq     3f
2:  mov     lr, r7, lsr #16
    ands    lr, lr, #0x7f
    subne   lr, lr, #1
3:  orr     r7, r1, r2
    orr     r12, r0, r7
    orrs    r12, r12, r3
    orrne   lr, lr, #0x80               @ CAR_AWAKE
    strb    lr, [r5, #CAR_FLAGS + 2]
    @ how many substeps: 0.6 m each
    tst     r4, #LIVE_ME
    bne     .Lgmine
    cmp     r12, #0
    beq     .Lgstill
    tst     r4, #LIVE_NEAR
    beq     .Lgone
    cmp     r7, #0
    bne     4f
    movs    r12, r0
    rsbmi   r12, r12, #0
    mov     r12, r12, lsr #8
    add     r12, r12, #3
    mul     lr, r8, r12
    cmp     lr, #1 << 17
    blo     .Lgone                      @ surely one
4:  ldr     lr, =sin_tab                @ car_vel
    mov     r6, r6, lsl #12
    mov     r6, r6, lsr #20
    mov     r6, r6, lsl #1
    ldrsh   r7, [lr, r6]
    add     r6, r6, #2048
    bic     r6, r6, #8192
    ldrsh   r6, [lr, r6]
    mov     r0, r0, asr #4
    mul     r12, r6, r0
    add     r1, r1, r12, asr #10
    mul     r12, r7, r0
    add     r2, r2, r12, asr #10
.Lgspeed:
    movs    r1, r1, asr #8
    rsbmi   r1, r1, #0
    movs    r2, r2, asr #8
    rsbmi   r2, r2, #0
    cmp     r1, r2
    addgt   r1, r1, r2, lsr #1
    addle   r1, r2, r1, lsr #1
    mul     r2, r1, r8
    mov     r2, r2, asr #14
    mov     r3, #0x1C00
    orr     r3, r3, #0x72               @ 7282
    mul     r1, r3, r2
    mov     r3, r1, asr #16
    add     r3, r3, #1
    cmp     r3, #8
    movgt   r3, #8
    ldr     r12, [sp, #G_STEPS]
    cmp     r3, r12
    strgt   r3, [sp, #G_STEPS]
    b       .Lgkeep
.Lgmine:
    tst     r4, #LIVE_NEAR
    beq     .Lgone
    add     r12, r5, #CAR_VX
    ldmia   r12, {r1, r2}
    b       .Lgspeed

    @ the substeps: every car's moves are spread evenly over them
.Lgmoves:
    str     r10, [sp, #G_END]
    ldr     r10, [sp, #G_STEPS]
.Lgstep:
    sub     r10, r10, #1                @ how many come after this one
    ldr     r11, [sp, #G_LIVE]
    ldr     r9, [sp, #G_END]
    ldr     pc, =.Lgnext
.Lglast:                                @ the last of several: what is left of the time
    adr     r2, .Lgparts
    ldr     r2, [r2, r1, lsl #2]
    mul     r3, r2, r8
    mov     r3, r3, lsr #16
    sub     r1, r1, #1
    mul     r2, r3, r1
    sub     r8, r8, r2
    ldr     pc, =.Lgmove
.Lgnotlast:
    cmp     r1, #1
    ldreq   pc, =.Lgnext
    ldr     r2, [sp, #G_STEPS]
    mov     r0, r4, lsr #20
    and     r0, r0, #15
    add     r0, r0, r1
    bic     r4, r4, #0x00f00000
    cmp     r0, r2
    subhs   r0, r0, r2
    orr     r4, r4, r0, lsl #20
    str     r4, [r11, #-4]
    ldrlo   pc, =.Lgnext
    adr     r2, .Lgparts
    ldr     r2, [r2, r1, lsl #2]
    mul     r3, r2, r8
    mov     r8, r3, lsr #16             @ ticks / substeps
    ldr     pc, =.Lgmove
.Lgparts:                               @ 65536 / n, rounded up: exact for up to 4096 ticks
    .word   0, 65536, 32768, 21846, 16384, 13108, 10923, 9363, 8192
.Lgall:
    @ all have moved. In the last substep: whoever stood still and was hit in an earlier one
    cmp     r10, #0
    bne     .Lgtouch
    ldr     r0, [sp, #G_HIT]
    cmp     r0, #0
    beq     .Lgtouch
    mov     r0, #0
    str     r0, [sp, #G_HIT]
    ldr     r9, [sp, #G_LIVE]
    add     r9, r9, #LIVE_ENDS
    ldr     r0, [r9]
    sub     r11, r9, r0
    ldr     pc, =.Lgnext
.Lgtouch:
    ldr     r12, =car_contacts
    mov     lr, pc
    bx      r12
    cmp     r0, #0
    strne   r0, [sp, #G_HIT]
    cmpeq   r10, #0
    beq     .Lgcells                    @ nobody was hit, and this was the last substep
    mov     r8, r0
    @ the player's car may have been pushed into a wall just now (keep_out; it does nothing where it looked last)
    ldr     r0, =pl
    ldr     r0, [r0]
    cmp     r0, #0
    blt     1f
    ldr     r5, =cars
    add     r0, r0, r0, lsl #2
    add     r5, r5, r0, lsl #4
    ldr     r3, =clear
    ldmia   r3, {r1, r2, r3}            @ x, y, car
    ldmia   r5, {r6, r7}
    cmp     r1, r6
    cmpeq   r2, r7
    cmpeq   r3, r5
    beq     1f
    mov     r0, r5
    ldr     r12, =keep_out
    mov     lr, pc
    bx      r12
    b       2f
1:  cmp     r8, #0
    beq     .Lgstep                     @ (r10 is not 0 here)
2:  ldr     r0, =near_cars              @ where the near cars are now
    ldr     r1, =n_near
    ldr     r1, [r1]
    ldr     r2, =car_xy
    ldr     r3, =cars
3:  ldrb    r5, [r0], #1
    add     r5, r5, r5, lsl #2
    add     r5, r3, r5, lsl #4
    ldmia   r5, {r6, r7}
    mov     r6, r6, asr #8
    bic     r7, r7, #0xff
    add     r6, r6, r7, lsl #8
    str     r6, [r2], #4
    subs    r1, r1, #1
    bgt     3b
    cmp     r10, #0
    bne     .Lgstep
.Lgcells:                               @ for the people: a bit for every 16 m square within 4.5 m of a car
    ldr     r0, =car_cells
    mov     r1, #0
    mov     r2, #0
    mov     r3, #0
    mov     r4, #0
    mov     r5, #0
    mov     r6, #0
    mov     r7, #0
    mov     r8, #0
    stmia   r0!, {r1-r8}
    stmia   r0, {r1-r8}
    sub     r0, r0, #32
    ldr     r1, =car_xy
    ldr     r2, =n_near
    ldr     r2, [r2]
    add     r2, r1, r2, lsl #2
    mov     r12, #1
    b       5f
4:  ldr     r3, [r1], #4
    sub     r4, r3, #72
    add     r5, r3, #72
    mov     r4, r4, lsr #8
    and     r4, r4, #15
    mov     r5, r5, lsr #8
    and     r5, r5, #15
    mov     r6, r12, lsl r4
    orr     r6, r6, r12, lsl r5
    mov     r3, r3, lsr #16
    sub     r4, r3, #72
    and     r4, r4, #0xf00
    add     r5, r3, #72
    and     r5, r5, #0xf00
    ldr     r7, [r0, r4, lsr #6]
    orr     r7, r7, r6
    str     r7, [r0, r4, lsr #6]
    ldr     r7, [r0, r5, lsr #6]
    orr     r7, r7, r6
    str     r7, [r0, r5, lsr #6]
5:  cmp     r1, r2
    blo     4b
    add     sp, sp, #G_SIZE
    pop     {r4-r11, lr}
    bx      lr
.Lgkick:                                @ knocked about or spinning
    push    {r4, r9-r11}
    ldr     r11, =sin_tab
    mov     r4, r12, lsl #12
    mov     r4, r4, lsr #20
    mov     r4, r4, lsl #1
    ldrsh   r9, [r11, r4]
    add     r4, r4, #2048
    bic     r4, r4, #8192
    ldrsh   r10, [r11, r4]
    cmp     r2, #0
    addlt   r2, r2, #63
    mov     r2, r2, asr #6
    muls    lr, r2, r8
    addmi   lr, lr, #255
    mov     lr, lr, asr #8
    mul     r4, r10, lr
    add     r0, r0, r4, asr #14
    mul     r4, r9, lr
    add     r1, r1, r4, asr #14
    movs    r4, r3
    addmi   r4, r4, #63
    mov     r4, r4, asr #6
    muls    lr, r4, r8
    addmi   lr, lr, #255
    add     r0, r0, lr, asr #8
    movs    r4, r6
    addmi   r4, r4, #63
    mov     r4, r4, asr #6
    muls    lr, r4, r8
    addmi   lr, lr, #255
    add     r1, r1, lr, asr #8
    add     r4, r8, r8, lsl #1          @ the knock dies off: 6 a second
    mov     r4, r4, lsl #1
    cmp     r4, #16384
    movhi   r4, #16384
    mov     r4, r4, lsr #7
    mov     r9, r3, asr #7
    mul     r10, r9, r4
    sub     r3, r3, r10
    mov     r9, r6, asr #7
    mul     r10, r9, r4
    sub     r6, r6, r10
    add     r9, r3, #63
    cmp     r9, #126
    movls   r3, #0
    add     r9, r6, #63
    cmp     r9, #126
    movls   r6, #0
    movs    r9, r7                      @ the spin turns it
    addmi   r9, r9, #63
    mov     r9, r9, asr #6
    muls    r10, r9, r8
    addmi   r10, r10, #255
    add     r12, r12, r10, asr #8
    mov     r12, r12, lsl #12
    mov     r12, r12, lsr #12
    mov     r4, r8, lsl #2              @ and dies off: 4 a second
    cmp     r4, #16384
    movhi   r4, #16384
    mov     r4, r4, lsr #7
    mov     r9, r7, asr #7
    mul     r10, r9, r4
    sub     r7, r7, r10
    movs    r9, r7
    rsbmi   r9, r9, #0
    cmp     r9, #256
    movlo   r7, #0
    stmia   r5, {r0, r1}
    add     r9, r5, #CAR_SPEED + 4
    stmia   r9, {r3, r6, r7, r12}
    mov     r12, r12, lsr #8
    mov     r12, r12, lsl #1
    ldrsh   r6, [r11, r12]
    add     r12, r12, #2048
    bic     r12, r12, #8192
    ldrsh   r7, [r11, r12]
    pop     {r4, r9-r11}
    ldr     pc, =.Lgwalls
    .pool

    .section .iwram, "ax", %progbits
    .arm
    .align 2
@ one substep: the cars from r11 up to r9. r10: how many substeps come after it; the frame is that of cars_go
cars_move:                              @ (a name for the profiler)
.Lgentry:
    ldr     r4, [r11], #4
    ldr     r8, [sp, #G_DT]
    mov     r1, r4, lsr #16
    and     r1, r1, #15
    tst     r4, #LIVE_TWICE
    movne   r8, r8, lsl #1
    cmp     r10, #0
    ldrne   pc, =.Lgnotlast
    cmp     r1, #1
    ldrne   pc, =.Lglast
    tst     r4, #LIVE_REST
    bne     .Lgresting
.Lgmove:                                @ one car, r8 ticks (move_car)
    and     r0, r4, #0xff
    ldr     r5, =cars
    add     r1, r0, r0, lsl #2
    add     r5, r5, r1, lsl #4
    tst     r4, #LIVE_ME
    bne     .Lgmyself
    ldmia   r5, {r0-r3, r6, r7, r12, lr}        @ x, y, speed, knock x, y, spin, heading, flags
    tst     lr, #0xff
    beq     .Lgnext
    orr     lr, r3, r6
    orrs    lr, lr, r7
    ldrne   pc, =.Lgkick
    cmp     r2, #0
    beq     .Lgnext
    ldr     lr, =sin_tab
    mov     r12, r12, lsl #12
    mov     r12, r12, lsr #20
    mov     r12, r12, lsl #1
    ldrsh   r6, [lr, r12]               @ sin
    add     r12, r12, #2048
    bic     r12, r12, #8192
    ldrsh   r7, [lr, r12]               @ cos
    cmp     r2, #0
    addlt   r2, r2, #63                 @ (the C divisions round toward zero)
    mov     r2, r2, asr #6
    muls    r3, r2, r8
    addmi   r3, r3, #255
    mov     r3, r3, asr #8              @ how far
    mul     r12, r7, r3
    add     r0, r0, r12, asr #14
    mul     r12, r6, r3
    add     r1, r1, r12, asr #14
    stmia   r5, {r0, r1}
.Lgwalls:                               @ r0, r1: where it is now, r6, r7: sin and cos of its heading
    mov     r0, r0, asr #8
    mov     r1, r1, asr #8
    tst     r4, #LIVE_NEAR
    beq     .Lgfar
    add     r2, r0, r1, lsl #16
    ldr     r3, =car_xy
    str     r2, [r3, r4, lsr #24]
.Lgbox:                                 @ the box round the car, as in car_vs_world
    ldrh    r2, [r5, #CAR_MODEL]
    ldr     r3, =SET_RCP
    mul     r12, r3, r2
    mov     r12, r12, lsr #22
    cmp     r12, #CAR_NSETS
    movhs   r12, #SEDAN_SET
    ldr     r3, =car_dims
    ldrb    r2, [r3, r12, lsl #1]!      @ half length
    ldrb    r3, [r3, #1]                @ and width
    cmp     r6, #0
    rsblt   r6, r6, #0
    cmp     r7, #0
    rsblt   r7, r7, #0
    mul     r12, r7, r2
    mla     r12, r6, r3, r12
    mul     lr, r6, r2
    mla     lr, r7, r3, lr
    mov     r12, r12, lsr #14
    add     r12, r12, #1
    mov     lr, lr, lsr #14
    add     lr, lr, #1
    sub     r2, r0, #160                @ near the edge of the map: no short cut
    cmp     r2, #0xBE00
    sublo   r2, r1, #160
    cmplo   r2, #0xBE00
    bhs     .Lgblocked
    @ anything solid in the 4 m cells it covers? (collision_flags)
    sub     r2, r0, r12
    add     r3, r0, r12
    sub     r6, r1, lr
    add     r7, r1, lr
    mov     r6, r6, lsr #6
    rsb     r7, r6, r7, lsr #6          @ rows - 1
    ldr     r12, =nm_blob + NM_OFF_COLLISION
    add     r6, r6, r6, lsl #1
    add     r12, r12, r6, lsl #6        @ 192 bytes a row
    mov     r2, r2, lsr #6
    rsb     r3, r2, r3, lsr #6          @ columns - 1
    mov     lr, r2, lsr #3
    add     r12, r12, lr, lsl #1        @ eight cells in a halfword
    and     r2, r2, #7
    add     r3, r3, r2                  @ the last column, counted from there
    mov     r6, #0
    cmp     r3, #8
    bhs     6f
5:  ldrh    lr, [r12], #192
    orr     r6, r6, lr
    subs    r7, r7, #1
    bpl     5b
    b       7f
6:  ldrh    lr, [r12, #2]
    orr     r6, r6, lr, lsl #16
    ldrh    lr, [r12], #192
    orr     r6, r6, lr
    subs    r7, r7, #1
    bpl     6b
7:  rsb     r3, r3, #15
    mov     r3, r3, lsl #1
    mov     r6, r6, lsl r3
    add     r2, r3, r2, lsl #1
    movs    r6, r6, lsr r2
    beq     .Lgnext
.Lgblocked:
    bl      .Lgaway
    bhi     .Lgnext
    mov     r0, r5
    mov     r1, r8
    ldr     r12, =car_walls
    mov     lr, pc
    bx      r12
.Lgmoved:                               @ C code has moved it
    tst     r4, #LIVE_NEAR
    beq     .Lgnext
    ldmia   r5, {r0, r1}
    mov     r0, r0, asr #8
    bic     r1, r1, #0xff
    add     r0, r0, r1, lsl #8
    ldr     r3, =car_xy
    str     r0, [r3, r4, lsr #24]
.Lgnext:
    cmp     r11, r9
    blo     .Lgentry
    ldr     pc, =.Lgall
.Lgresting:
    ldr     r0, [sp, #G_HIT]
    cmp     r0, #0
    bne     .Lgmove
    b       .Lgnext
.Lgmyself:
    mov     r0, r5
    mov     r1, r8
    ldr     r12, =move_player
    mov     lr, pc
    bx      r12
    b       .Lgmoved
.Lgfar:                                 @ traffic more than 80 m away stays in its lane
    bl      .Lgaway
    bhi     .Lgnext
    b       .Lgbox
.Lgaway:                                @ hi: it is
    ldrb    r2, [r5, #CAR_FLAGS + 1]
    cmp     r2, #1
    bne     8f
    ldr     r2, [sp, #G_PX]
    ldr     r3, [sp, #G_PY]
    subs    r2, r2, r0
    rsbmi   r2, r2, #0
    subs    r3, r3, r1
    rsbmi   r3, r3, #0
    cmp     r2, r3
    addgt   r2, r2, r3, lsr #1
    addle   r2, r3, r2, lsr #1
8:  cmp     r2, #80 * 16
    bx      lr

    .pool

@ ==== which cars touch? (car_car_collisions, once a substep)
@ All pairs of the cars near the player, by where they stood when the substep began (car_xy): two 16-bit positions in a
@ word, so one subtraction and one mask tell whether two are within 8 m along both axes. For the few that are: the
@ separating axis test of collide_pair, rounded so that it never misses a contact; collide_pair itself does the exact one.
@ r0 on return: how many times collide_pair was called. Changes r1-r9, r11 and r12.
    .equ K_SAVE,  36                    @ what a pair saves
car_contacts:
    push    {r10, lr}
    mov     r0, #0
    push    {r0}
    ldr     r10, =n_near
    ldr     r10, [r10]
    ldr     r11, =car_xy
    add     r10, r11, r10, lsl #2
    sub     r10, r10, #4                @ the last car's position
    cmp     r11, r10
    bhs     .Lcdone
    ldr     lr, =0xff00ff00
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
.Lcdone:
    pop     {r0, r10, lr}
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
    cmp     r0, r10                     @ (past the last car: whatever came after it)
    bls     .Lcpair
.Lcnot:
    subs    r7, r7, #1
    bne     .Lcone
    b       .Lcmore

.Lcpair:
    ldr     r3, =car_xy
    sub     r1, r11, #4
    sub     r1, r1, r3
    sub     r0, r0, r3
    ldr     r2, =near_cars
    ldrb    r1, [r2, r1, lsr #2]
    ldrb    r0, [r2, r0, lsr #2]
    ldr     r3, =cars
    add     r1, r1, r1, lsl #2
    add     r4, r3, r1, lsl #4          @ car a
    add     r0, r0, r0, lsl #2
    add     r5, r3, r0, lsl #4          @ car b
    push    {r4-r11, lr}
    ldr     r2, =SET_RCP
    ldr     r3, =car_dims
    ldrh    r0, [r4, #CAR_MODEL]
    ldrh    r1, [r5, #CAR_MODEL]
    mul     r7, r0, r2                  @ dims_of: half length and width by the car's set
    mul     r8, r1, r2
    mov     r7, r7, lsr #22
    mov     r8, r8, lsr #22
    cmp     r7, #CAR_NSETS
    movhs   r7, #SEDAN_SET               @ CAR_WRECK
    cmp     r8, #CAR_NSETS
    movhs   r8, #SEDAN_SET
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
    ldr     r0, [sp, #K_SAVE]
    add     r0, r0, #1
    str     r0, [sp, #K_SAVE]
    ldmia   sp, {r0, r1, r2}
    ldr     r12, =collide_pair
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

@ ==== ordinary traffic (v3.7): the turn of one car that keeps to its lane (game.c update_traffic, which stays for cars in
@ panic, the job's car and the carjacked one). It looks out for other cars, steers, looks out for people every fourth
@ turn, and drives on or brakes.
@ void car_traffic(int slot, int ticks, u32 e), from cars_go only: there r4 is that word of the list, r5 the car, r8 the
@ ticks, and r6 and r7 are free.
    .equ CAR_TX,    48
    .equ CAR_FLEE,  56
    .equ CAR_PSTOP, 58                  @ stopped for people
    .equ CAR_WAIT,  60                  @ how long it has stood; negative: creeping on after that
    .equ SLOT_MISSION, 57
    .equ PED_RUN,   34
    .equ S_FLEE,    1
    .equ S_IDLE,    3
    .equ T_ARGS,    0                   @ for obs_one: where shift and lead are
    .equ T_SHIFT,   8                   @ how far to the left, round a parked car
    .equ T_LEAD,    12                  @ the speed of the car to follow, -1 none
    .equ T_AIM,     16                  @ nav_aim: the place to steer to. In the loop: the next car
    .equ T_SIZE,    24
    .equ T_BLOCKED, 1                   @ r11
    .equ T_TURNS,   2
.Ltother:
    ldr     r12, =car_think
    bx      r12
    .global car_traffic
car_traffic:
    ldrsh   r3, [r5, #CAR_FLEE]
    ldr     r12, =crim_car
    ldr     r12, [r12]
    cmp     r3, #0
    bgt     .Ltother
    cmp     r0, #SLOT_MISSION
    cmpne   r0, r12
    beq     .Ltother
    push    {r4, r9-r11, lr}
    sub     sp, sp, #T_SIZE + 4
    add     r0, sp, #T_SHIFT
    add     r1, sp, #T_LEAD
    mov     r2, #0
    mvn     r3, #0
    stmia   sp, {r0-r3}
    mov     r11, #0
    ldmia   r5, {r6, r7}
    mov     r6, r6, asr #8
    mov     r7, r7, asr #8
    add     r12, r5, #CAR_TX
    ldmia   r12, {r0, r1}
    sub     r0, r0, r6
    sub     r1, r1, r7
    mul     r2, r0, r0
    mla     r2, r1, r1, r2
    cmp     r2, #48 * 48                @ within 3 m of the point it drives to: on to the next one
    bge     1f
    mov     r0, r5
    ldr     r12, =nav_advance
    mov     lr, pc
    bx      r12
1:  tst     r4, #LIVE_CLOSE
    beq     .Ltsteer

    @ ---- cars within 16 m, and the player on foot. r1 the next one, r2 where we are less 16 m, r9, r10 where we look
    ldr     r1, [r5, #CAR_HEAD]
    ldr     lr, =sin_tab
    mov     r1, r1, lsl #12
    mov     r1, r1, lsr #20
    mov     r1, r1, lsl #1
    ldrsh   r10, [lr, r1]
    add     r1, r1, #2048
    bic     r1, r1, #8192
    ldrsh   r9, [lr, r1]
    ldr     r0, =pl
    ldmia   r0, {r0, r1, r12}
    cmp     r0, #0
    bge     1f
    rsb     r1, r6, r1, asr #8
    rsb     r12, r7, r12, asr #8
    add     r0, r1, #256
    cmp     r0, #512
    addlo   r0, r12, #256
    cmplo   r0, #512
    bhs     1f
    mul     r0, r1, r9                  @ on foot: up to 11 m ahead,
    mla     r0, r12, r10, r0
    cmp     r0, #1 << 14
    blt     1f
    cmp     r0, #11 * 16 << 14
    bge     1f
    mul     r0, r1, r10                 @ and less than 1.5 m to either side
    mul     r2, r12, r9
    sub     r0, r0, r2
    add     r0, r0, #23 << 14
    cmp     r0, #47 << 14
    movlo   r11, #T_BLOCKED
    blo     .Ltsteer
1:  ldr     r1, =car_xy
.Ltcars:
    ldr     r12, =n_near
    ldr     r0, =car_xy
    ldr     r12, [r12]
    add     r2, r6, r7, lsl #16
    add     r12, r0, r12, lsl #2
    sub     r2, r2, #0x01000000
    ldr     r3, =0xfe00fe00
    sub     r2, r2, #0x100
    b       3f
2:  ldr     r0, [r1], #4
    sub     r0, r0, r2                  @ 16 m + how far it is from us, x and y in one word
    tst     r0, r3
    beq     .Ltnear
3:  cmp     r1, r12
    blo     2b
    b       .Ltsteer
.Ltnear:
    mov     lr, r0, lsr #16
    mov     r0, r0, lsl #16
    mov     r0, r0, lsr #16
    sub     r0, r0, #256
    sub     lr, lr, #256
    mul     r4, r0, r9
    mla     r4, lr, r10, r4             @ how far ahead
    cmp     r4, #1 << 14
    blt     4f
    cmp     r4, #11 * 16 << 14
    blt     5f
    cmp     r4, #18 * 16 << 14          @ from 18 m ahead until we are 5 m past it, only one that is parked matters,
    bge     3b
4:  cmn     r4, #79 << 14
    blt     3b
    mul     r4, r0, r10                 @ on our right
    mul     r0, lr, r9
    sub     r4, r4, r0
    cmp     r4, #1 << 14
    blt     3b
5:  ldr     r0, =car_xy + 4             @ which one is it?
    ldr     lr, =near_cars
    sub     r0, r1, r0
    ldrb    lr, [lr, r0, lsr #2]
    ldr     r0, =cars
    add     r4, lr, lr, lsl #2
    add     r4, r0, r4, lsl #4
    str     r1, [sp, #T_AIM]
    ldr     r3, [r1, #-4]
    mov     r1, lr                      @ (obs_one: car, the other one, dx, dy)
    sub     r2, r3, r2
    mov     r3, r2, lsr #16
    mov     r2, r2, lsl #16
    sub     r3, r3, #256
    mov     r2, r2, lsr #16
    sub     r2, r2, #256
    mov     r0, r5
    ldr     r12, =obs_one
    mov     lr, pc
    bx      r12
    cmp     r0, #0
    ldreq   r1, [sp, #T_AIM]
    beq     .Ltcars
    mov     r11, #T_BLOCKED

    @ ---- the wheel
.Ltsteer:
    ldr     r1, [sp, #T_SHIFT]
    cmp     r1, #0
    addeq   r12, r5, #CAR_TX
    beq     1f
    mov     r0, r5
    add     r2, sp, #T_AIM
    add     r3, sp, #T_AIM + 4
    ldr     r12, =nav_aim
    mov     lr, pc
    bx      r12
    add     r12, sp, #T_AIM
1:  ldmia   r12, {r0, r1}
    mov     r10, r11
    sub     r0, r0, r6
    sub     r1, r1, r7
    bl      direction
    mov     r11, r10
    ldr     r3, [r5, #CAR_HEAD]
    ldr     r10, [r5, #CAR_SPEED]
    sub     r0, r0, r3, asr #8
    mov     r0, r0, lsl #20
    mov     r0, r0, asr #20             @ how far to turn, -2048 to 2047
    add     r1, r0, #6
    cmp     r1, #12
    orrhi   r11, r11, #T_TURNS
    ldr     r1, =1100                   @ how much it can turn in this time
    mul     r2, r1, r8
    mov     r2, r2, lsr #14
    add     r2, r2, #1
    cmp     r0, r2
    movgt   r0, r2
    cmn     r0, r2
    rsblt   r0, r2, #0
    cmp     r10, #0
    rsblt   r0, r0, #0
    add     r3, r3, r0, lsl #8
    bic     r3, r3, #0xff000000
    bic     r3, r3, #0x00f00000
    str     r3, [r5, #CAR_HEAD]

    @ ---- people in the lane or about to step into it: every fourth turn
    ldr     r4, [sp, #T_SIZE + 4]
    ldr     r0, =frame_no
    ldr     r0, [r0]
    add     r0, r0, r4
    tst     r0, #3
    ldrbne  r0, [r5, #CAR_PSTOP]
    bne     .Ltpedal
    ands    r0, r4, #LIVE_CLOSE
    beq     .Ltlooked
    cmp     r10, #0
    movlt   r10, #0
    mov     r10, r10, asr #8
    add     r0, r10, r10, lsl #1        @ 13 / 16 of the speed
    add     r10, r0, r10, lsl #2
    add     r10, r10, r0, lsl #1
    mov     r4, r10, lsr #4
    add     r4, r4, #6 * 16             @ r4 how far ahead
    ldr     lr, =sin_tab
    mov     r1, r3, lsr #8
    mov     r1, r1, lsl #1
    ldrsh   r10, [lr, r1]               @ r9, r10 where we look
    add     r1, r1, #2048
    bic     r1, r1, #8192
    ldrsh   r9, [lr, r1]
    add     r3, r4, #2 * 16
    sub     r6, r6, r3                  @ r6, r7 the corner of the square to search, r3 how large it is
    sub     r7, r7, r3
    mov     r3, r3, lsl #1
    ldr     r1, =peds
    ldr     r12, =peds + 66 * PED_SIZE
1:  .rept 6
    ldr     r0, [r1], #PED_SIZE
    rsb     r0, r6, r0, asr #8
    cmp     r0, r3
    blls    .Ltped
    .endr
    cmp     r1, r12
    blo     1b
    mov     r0, #0
.Ltlooked:
    strb    r0, [r5, #CAR_PSTOP]

    @ ---- the pedals
.Ltpedal:
    ldrsh   r1, [r5, #CAR_WAIT]
    ldr     r6, [r5, #CAR_SPEED]
    ldr     r3, [sp, #T_SHIFT]
    mov     r2, #9 * 16 << 8            @ 9 m/s, in a bend or round a parked car 5
    cmp     r3, #0
    tsteq   r11, #T_TURNS
    movne   r2, #5 * 16 << 8
    tst     r11, #T_BLOCKED
    beq     1f
    cmp     r1, #0                      @ behind a car: stop. After a long wait creep on at 2.5 m/s
    movgt   r2, #0
    cmp     r2, #40 << 8
    movgt   r2, #40 << 8
    b       2f
1:  ldr     r3, [sp, #T_LEAD]
    cmp     r3, #0
    blt     2f
    cmp     r2, r3
    movgt   r2, r3
2:  cmp     r0, #0
    beq     3f
    orr     r11, r11, #T_BLOCKED
    cmp     r1, #0                      @ for people: 1.5 m/s
    movge   r2, #0
    movlt   r2, #24 << 8
3:  orrs    r3, r2, r6
    bne     4f
    add     r1, r1, #1
    cmp     r1, #50
    mvngt   r1, #39
    b       5f
4:  cmp     r1, #0
    addlt   r1, r1, #1
    moveq   r1, #1
5:  strh    r1, [r5, #CAR_WAIT]
    cmp     r6, r2
    bge     6f
    add     r6, r6, r8                  @ 4 m/s2 up
    cmp     r6, r2
    movgt   r6, r2
    b       7f
6:  tst     r11, #T_BLOCKED             @ 12 m/s2 down, or 18
    addeq   r3, r8, r8, lsl #1
    addne   r3, r8, r8, lsl #3
    movne   r3, r3, lsr #1
    sub     r6, r6, r3
    cmp     r6, r2
    movlt   r6, r2
7:  str     r6, [r5, #CAR_SPEED]
    add     sp, sp, #T_SIZE + 4
    pop     {r4, r9-r11, lr}
    bx      lr

@ Somebody at the right distance, x: r0 (from the corner of the square). r1 the next one. Returns, or goes to .Ltlooked.
.Ltped:
    ldr     r2, [r1, #4 - PED_SIZE]
    rsb     r2, r7, r2, asr #8
    cmp     r2, r3
    bxhi    lr
    push    {r3, r12, lr}
    ldr     r12, [r1, #8 - PED_SIZE]    @ in use | down << 8 | state << 16
    tst     r12, #0xff
    beq     9f
    tst     r12, #0xff00
    bne     9f
    sub     r0, r0, r3, lsr #1
    sub     r2, r2, r3, lsr #1
    mul     r3, r0, r9
    mla     r3, r2, r10, r3
    movs    r3, r3, asr #14             @ ahead
    ble     9f
    cmp     r3, r4
    bge     9f
    mul     r3, r0, r10
    mul     lr, r2, r9
    sub     r3, r3, lr
    mov     r3, r3, asr #14             @ to the side, now
    mov     r2, r3
    and     r12, r12, #0xff0000
    cmp     r12, #S_IDLE << 16
    beq     1f
    ldr     r0, [r1, #12 - PED_SIZE]    @ and soon: who walks 2 seconds on, who runs 1
    ldr     lr, =sin_tab
    mov     r0, r0, lsl #12
    mov     r0, r0, lsr #20
    mov     r0, r0, lsl #1
    ldrsh   r2, [lr, r0]
    add     r0, r0, #2048
    bic     r0, r0, #8192
    ldrsh   r0, [lr, r0]
    mul     lr, r0, r10
    mul     r0, r2, r9
    sub     lr, lr, r0
    ldrb    r0, [r1, #PED_RUN - PED_SIZE]
    mov     lr, lr, asr #14
    mov     r2, #44
    cmp     r0, #0
    movne   r2, #64
    cmp     r12, #S_FLEE << 16
    moveq   r2, #64
    mul     r0, lr, r2
    add     r2, r3, r0, asr #14
1:  cmp     r2, r3
    movlt   r0, r2
    movlt   r2, r3
    movlt   r3, r0
    cmn     r2, #25                     @ on both sides of the lane's edge, or in it (1.6 m)
    ble     9f
    cmp     r3, #25
    bge     9f
    ldr     lr, =pl + 4                 @ people more than 80 m from the player don't count
    ldmia   lr, {r0, r2}
    ldr     r3, [r1, #-PED_SIZE]
    ldr     r12, [r1, #4 - PED_SIZE]
    mov     r0, r0, asr #8
    mov     r2, r2, asr #8
    rsbs    r0, r0, r3, asr #8
    rsbmi   r0, r0, #0
    rsbs    r2, r2, r12, asr #8
    rsbmi   r2, r2, #0
    cmp     r0, r2
    addgt   r0, r0, r2, lsr #1
    addle   r0, r2, r0, lsr #1
    cmp     r0, #80 * 16
    bge     9f
    add     sp, sp, #12
    mov     r0, #1
    b       .Ltlooked
9:  pop     {r3, r12, lr}
    bx      lr
    .pool
