@ What stands on the street in this picture (v3.7): from the cars, the people and the props to the sorted list that
@ sprites.s draws. One step for each: seen, turned to the camera and put in its place. Before, everything was turned to
@ the camera twice (in game.c, and again to be sorted), and most of it was C.
@ The C versions in game.c and render.c (prepare_sprites) are the reference; the PC build runs them.
@
@ The loops and what they share are in IWRAM, what is done with each thing in view is in video memory (2 cycles an
@ instruction instead of 1). The two are too far apart for bl: "far" calls, ldr pc jumps.
@ Called from Thumb code: return with bx lr, never pop {.., pc}.
@
@ Registers in every routine here, loaded together from struct Scene scn (engine.h):
@   r4, r5  the camera's place, 1/16 m           r6, r7  where it looks: cosine and sine, 14 bits
@   r8      the last of the keys (skey_)         r9      the next free record (sprs)
@ and of one thing:
@   r0, r1  how far it is from the camera, x and y
@   r3      how far to the right of the view     r12     how far ahead

    .equ SC_LAST,   16                  @ r8, r9
    .equ SC_MODS,   24                  @ for the next sprite: paint, outfit
    .equ SC_LIMIT,  28                  @ view_dist: how far away is too far
    .equ SC_BOOM,   32                  @ how far the camera is from what it follows
    .equ SC_FOCUS,  36                  @ the number of that sprite, -1 none

    .equ SPRITES,   160                 @ MAX_SPRITES
    .equ MAX_CARS,  60
    .equ CAR_SIZE,  80
    .equ CAR_HEAD,  24 - CAR_SIZE       @ (the loops have stepped on already)
    .equ CAR_FLAGS, 28 - CAR_SIZE       @ in use | who drives << 8 | brake lights << 16 | how it leans << 24
    .equ CAR_MODEL, 36 - CAR_SIZE       @ model | mods << 16
    .equ CAR_BLUE,  59 - CAR_SIZE       @ police
    .equ CAR_DMG,   70 - CAR_SIZE
    .equ CAR_BURN,  76 - CAR_SIZE
    .equ MAX_PEDS,  66
    .equ PED_SIZE,  88
    .equ PED_FLAGS, 8 - PED_SIZE        @ in use | down << 8 | state << 16 | type << 24
    .equ PED_HEAD,  12 - PED_SIZE
    .equ PED_PHASE, 16 - PED_SIZE
    .equ PED_STUN,  32 - PED_SIZE       @ reeling | running << 16 | aiming << 24
    .equ PED_MODEL, 36 - PED_SIZE
    .equ PED_RAG,   76 - PED_SIZE
    .equ PED_CRIM,  79 - PED_SIZE
    .equ S_IDLE,    3
    .equ PROP_LIMIT, 320

    @ the stack frames
    .equ K_CHASE,   0                   @ cars: the one the camera follows: where its record ends (as r10 below), or 0
    .equ K_ANGLE,   4                   @ where the camera looks
    .equ K_LIGHTS,  8                   @ after dark
    .equ K_MINE,    12                  @ your own car
    .equ K_END,     16
    .equ K_H100,    20                  @ the camera's height over the middle of a car * 100
    .equ K_H1000,   24                  @ and * 1000
    .equ K_RED,     28                  @ the car with a red outline
    .equ K_BLUE,    32                  @ light bars on: 0 none, 1 every police car, or the one police car
    .equ K_SMOKE,   36                  @ the next place in smoking[]
    .equ K_BURNING, 40                  @ a wreck may be smouldering
    .equ K_AWAY,    44                  @ this car: how far away,
    .equ K_FLAGS,   48
    .equ K_VIEW,    52                  @ and in which direction
    .equ K_ON,      56                  @ paint and lamps
    .equ K_SIZE,    60

    .equ Q_END,     0                   @ people
    .equ Q_LOCK,    4                   @ the one you aim at, and a street criminal at work: red outlines
    .equ Q_CRIM,    8
    .equ Q_BREATH,  12
    .equ Q_AWAY,    16
    .equ Q_FLAGS,   20
    .equ Q_SIZE,    24

    .equ R_SECOND,  0                   @ props
    .equ R_BACK,    4
    .equ R_END,     8
    .equ R_LIGHTS,  12
    .equ R_WHAT,    16
    .equ R_X,       20
    .equ R_Y,       24
    .equ R_SIZE,    28

    .macro  c_call name                 @ C code: Thumb, or ARM in ROM
    ldr     r12, =\name
    mov     lr, pc
    bx      r12
    .endm
    .macro  far name                    @ from video memory to IWRAM and back
    mov     lr, pc
    ldr     pc, =\name
    .endm
    .macro  ahead                       @ r12 = how far ahead, 14 bits more
    mul     r12, r0, r6
    mla     r12, r1, r7, r12
    .endm
    .macro  across                      @ r3 = how far to the right
    mul     r3, r1, r6
    rsb     r3, r3, #0
    mla     r3, r0, r7, r3
    mov     r3, r3, asr #14
    .endm
    .macro  car_slot to, t              @ from r10; 80 * 205 = 2^14 + 16
    ldr     \t, =cars + CAR_SIZE
    sub     \t, r10, \t
    mov     \to, #205
    mul     \to, \t, \to
    mov     \to, \to, lsr #14
    .endm
    .macro  ped_slot to, t              @ 88 * 745 = 2^16 + 24
    ldr     \t, =peds + PED_SIZE
    sub     \t, r10, \t
    ldr     \to, =745
    mul     \to, \t, \to
    mov     \to, \to, lsr #16
    .endm
    .macro  scene_save                  @ before C code that adds sprites, and after
    ldr     r12, =scn + SC_LAST
    stmia   r12, {r8, r9}
    .endm
    .macro  scene_load
    ldr     r12, =scn + SC_LAST
    ldmia   r12, {r8, r9}
    .endm

    .section .iwram, "ax", %progbits
    .arm
    .align 2
@ ==== in view?
@ gt: out of the picture, or nearer than 2 m: |x| * 43 > z * 45, or > z * 31 + 64 * 43 (the widest picture is 60 units to a
@ side). r2 changes.
.Lnarrow:
    rsbs    r2, r12, #32
    bxgt    lr
    movs    r2, r3
    rsbmi   r2, r2, #0
    add     r2, r2, r2, lsl #2
    add     r2, r2, r2, lsl #3          @ 45
    subpl   r2, r2, r3, lsl #1
    addmi   r2, r2, r3, lsl #1          @ 43
    sub     r2, r2, r12, lsl #5
    add     r2, r2, r12
    cmp     r2, #2752
    addle   r2, r2, r12, lsl #1
    cmple   r2, r12, lsl #4
    bx      lr
@ r2 how far away it is, about; r3 to the right; r12 ahead (it comes with 14 bits more). gt: further away than r11, or well out
@ of the picture: |x| * 86 > z * 95 + 48 * 86 (cars about to come into view, smoke and lamps beside it count). r11 changes.
.Lwide:
    movs    r2, r0
    rsbmi   r2, r2, #0
    movs    r3, r1
    rsbmi   r3, r3, #0
    cmp     r2, r3
    addgt   r2, r2, r3, lsr #1
    addle   r2, r3, r2, lsr #1
    cmp     r2, r11
    bxgt    lr
    across
    mov     r12, r12, asr #14
    movs    r11, r3
    rsbmi   r11, r11, #0
    add     r11, r11, r11, lsl #2
    add     r11, r11, r11, lsl #4       @ 85
    addpl   r11, r11, r3
    submi   r11, r11, r3                @ 86
    sub     r11, r11, r12, lsl #6
    sub     r11, r11, r12, lsl #5
    add     r11, r11, r12
    sub     r11, r11, #4096
    cmp     r11, #32
    bx      lr

@ ==== one sprite into the list
@ r0 picture | height << 16, r1 mods, r3 to the right, r12 ahead: the record, and the key in its place. .Lshow: if it is in the
@ picture. r0 to r3 and r12 change.
.Lshow:
    str     lr, [sp, #-4]!
    bl      .Lnarrow
    ldr     lr, [sp], #4
    bxgt    lr
.Lput:
    ldr     r2, =sprs
    orr     r1, r1, r3, lsl #16
    sub     r2, r9, r2                  @ its number * 8
    mov     r12, r12, lsl #8
    orr     r12, r12, r2, lsr #3
    cmp     r2, #64 * 8
    bhs     .Lmany
    stmia   r9!, {r0, r1}
.Linsert:
    mov     r2, r8
1:  ldmda   r2, {r1, r3}                @ two keys move up at a time; two zeros end the list
    cmp     r1, r12
    stmiahi r2, {r1, r3}
    subhi   r2, r2, #8
    bhi     1b
    cmp     r3, r12
    strhi   r3, [r2, #4]
    strhi   r12, [r2]
    strls   r12, [r2, #4]
    add     r8, r8, #4
    bx      lr
.Lmany:                                 @ 64 already, and no more are drawn: it takes the place of the furthest, or none
    ldr     r3, [r8]
    cmp     r2, #SPRITES * 8
    cmplo   r12, r3
    bxhs    lr
    stmia   r9!, {r0, r1}
    sub     r8, r8, #4
    b       .Linsert

@ ==== directions
@ int iatan2(int y, int x): 0 to 4095 (4096 = once round)
    .global iatan2
iatan2:
    push    {r11, lr}
    mov     r2, r0
    mov     r0, r1
    mov     r1, r2
    bl      .Latan
    mov     r0, r0, lsl #20
    mov     r0, r0, lsr #20
    pop     {r11, lr}
    bx      lr
@ r0 = the direction of r0, r1 (x, y), -2048 to 2048; r1, r2 and r11 change
    .global direction
direction:
.Latan:
    eor     r2, r0, r0, asr #31
    sub     r2, r2, r0, asr #31
    eor     r11, r1, r1, asr #31
    sub     r11, r11, r1, asr #31
    and     r0, r0, #0x80000000         @ which eighth of the circle: bit 31 x < 0, bit 0 y < 0, bit 1 steep
    orr     r0, r0, r1, lsr #31
    cmp     r2, r11
    movlo   r1, r2
    movlo   r2, r11
    movlo   r11, r1
    orrlo   r0, r0, #2
1:  cmp     r2, #512
    movhs   r2, r2, lsr #1
    movhs   r11, r11, lsr #1
    bhs     1b
    ldr     r1, =recip_atan
    ldr     r2, [r1, r2, lsl #2]
    mul     r1, r2, r11
    ldr     r2, =atan_tab
    mov     r1, r1, lsr #16             @ the shorter side / the longer one, 0 to 256
    add     r2, r2, r1, lsl #1
    ldrh    r1, [r2]
    tst     r0, #2
    rsbne   r1, r1, #1024
    cmp     r0, #0
    rsblt   r1, r1, #2048
    tst     r0, #1
    moveq   r0, r1
    rsbne   r0, r1, #0
    bx      lr

@ ==== the loops
@ Cars: 1 m ahead or more, up to 110 m away. r10 the end of this one's record, r11 of the last one's.
.Lcar:
    ldmia   r10, {r0, r1}
    add     r10, r10, #CAR_SIZE
    rsb     r0, r4, r0, asr #8
    rsb     r1, r5, r1, asr #8
    ahead
    cmp     r12, #1 << 18
    cmplt   r10, r11
    blt     .Lcar
    cmp     r12, #1 << 18
    blt     1f
    mov     r11, #110 * 16
    bl      .Lwide
    bgt     .Lcarnext
    ldr     lr, [r10, #CAR_FLAGS]
    tst     lr, #0xff
    beq     .Lcarnext
    str     r2, [sp, #K_AWAY]
    str     lr, [sp, #K_FLAGS]
    bl      .Latan
    ldr     pc, =.Lcarseen
.Lcarnext:
    ldr     r11, [sp, #K_END]
    cmp     r10, r11
    blo     .Lcar
1:  ldr     pc, =.Lcarsdone

@ People: up to 50 m away
.Lped:
    ldmia   r10, {r0, r1}
    add     r10, r10, #PED_SIZE
    rsb     r0, r4, r0, asr #8
    rsb     r1, r5, r1, asr #8
    ahead
    cmp     r12, #1 << 18
    cmplt   r10, r11
    blt     .Lped
    cmp     r12, #1 << 18
    blt     1f
    mov     r11, #50 * 16
    bl      .Lwide
    bgt     .Lpednext
    ldr     lr, [r10, #PED_FLAGS]
    tst     lr, #0xff
    beq     .Lpednext
    str     r2, [sp, #Q_AWAY]
    str     lr, [sp, #Q_FLAGS]
    bl      .Latan
    ldr     pc, =.Lpedseen
.Lpednext:
    ldr     r11, [sp, #Q_END]
    cmp     r10, r11
    blo     .Lped
1:  ldr     pc, =.Lpedsdone

@ Trees, lamps, water towers, street furniture from the list prop_near (game.c props_gather), two places at a time. Kinds: 0 the
@ same picture from everywhere, 1 lamp (its heading), 2 water tower (its building), 4 furniture (heading | which << 12)
.Lprops:
    ldmia   r10!, {r0, r2}              @ x | y << 16
    rsb     r1, r5, r0, lsr #16
    mov     r0, r0, lsl #16
    rsb     r0, r4, r0, lsr #16
    ahead
    cmp     r12, #2 << 18               @ 2 m ahead or more?
    blge    .Lfirst
    rsb     r1, r5, r2, lsr #16
    mov     r0, r2, lsl #16
    rsb     r0, r4, r0, lsr #16
    ahead
    cmp     r12, #2 << 18
    blge    .Lsecond
    cmp     r10, r11
    blo     .Lprops
    ldr     pc, =.Lpropsdone
.Lfirst:
    str     lr, [sp, #R_BACK]
    str     r2, [sp, #R_SECOND]
    ldr     lr, [r10, #PROP_LIMIT * 4 - 8]      @ which one | how far away it is drawn, in m << 16 | kind << 24
    b       1f
.Lsecond:
    str     lr, [sp, #R_BACK]
    ldr     lr, [r10, #PROP_LIMIT * 4 - 4]
1:  movs    r2, r0
    rsbmi   r2, r2, #0
    movs    r3, r1
    rsbmi   r3, r3, #0
    cmp     r2, r3
    addgt   r2, r2, r3, lsr #1
    addle   r2, r3, r2, lsr #1
    and     r3, lr, #0xff0000
    cmp     r2, r3, lsr #12
    bgt     .Lpropdone
    str     lr, [sp, #R_WHAT]
    across
    mov     r12, r12, asr #14
    tst     lr, #1 << 24
    ldrne   pc, =.Llamp
    bl      .Lnarrow
    ldrle   lr, [sp, #R_WHAT]
    bgt     .Lpropdone
    movs    r2, lr, lsr #24
    bne     2f
    mov     r0, lr, lsl #16             @ a tree and the like: ready
    mov     r0, r0, lsr #16
.Lpropput:
    mov     r1, #0
    bl      .Lput
.Lpropdone:
    ldr     r2, [sp, #R_SECOND]
    ldr     pc, [sp, #R_BACK]
2:  cmp     r2, #2                      @ a water tower: sprites.s stands it on its building
    ldrne   pc, =.Lfurniture
    ldr     r0, =PROP_WATERTOWER
    orr     r0, r0, lr, lsl #16
    b       .Lpropput
    .pool

    .section .fast2, "ax", %progbits
    .arm
    .align 2
@ ==== for the C code
@ void push_h(int x, int y, int picture, int height), void push_decal(int x, int y, int picture): flat on the ground, sorted
@ 3 m further away so that it lies under what stands on it
    .global push_decal
    .global push_h
push_decal:
    mov     r3, #48
    b       1f
push_h:
    orr     r2, r2, r3, lsl #16
    mov     r3, #0
1:  push    {r4-r10, lr}
    ldr     r10, =scn
    ldmia   r10, {r4-r9}
    sub     r0, r0, r4
    sub     r1, r1, r5
    ldr     r10, [r10, #SC_MODS]
    bl      .Lplace
    scene_save
    pop     {r4-r10, lr}
    bx      lr
@ Something at r0, r1 from the camera: r2 picture | height << 16, r10 mods, r3 added to its depth when it is sorted
.Lplace:
    ahead
    mov     r12, r12, asr #14
    cmp     r12, #4000                  @ 250 m
    bxgt    lr
    push    {r2, r3, lr}
    across
    far     .Lnarrow
    pop     {r0, r2, lr}
    bxgt    lr
    add     r12, r12, r2
    mov     r1, r10
    ldr     pc, =.Lput

@ void push_subject(int picture, int height): what the camera follows, straight ahead of it at the boom's length
    .global push_subject
push_subject:
    push    {r8, r9, lr}
    orr     r0, r0, r1, lsl #16
    scene_load
    bl      .Lsubject
    ldr     r1, =scn
    ldr     r1, [r1, #SC_MODS]
    far     .Lshow
    scene_save
    pop     {r8, r9, lr}
    bx      lr
.Lsubject:                              @ r12 its depth, r3 0; its number is noted if it is far enough away to be drawn
    ldr     r1, =scn
    ldr     r2, =sprs
    ldr     r12, [r1, #SC_BOOM]
    sub     r2, r9, r2
    mov     r2, r2, lsr #3
    cmp     r12, #32
    strge   r2, [r1, #SC_FOCUS]
    mov     r3, #0
    bx      lr

@ int view_dist(int x, int y, int *angle): how far away a place is; -1: too far, or well out of the picture
    .global view_dist
view_dist:
    push    {r2, r4-r8, r11, lr}
    ldr     r12, =scn
    ldmia   r12, {r4-r7}
    ldr     r11, [r12, #SC_LIMIT]
    sub     r0, r0, r4
    sub     r1, r1, r5
    ahead
    mvn     r8, #0
    cmp     r12, #1 << 18               @ 1 m
    blt     1f
    far     .Lwide
    bgt     1f
    mov     r8, r2
    ldr     r3, [sp]
    cmp     r3, #0
    beq     1f
    far     .Latan
    mov     r0, r0, lsl #20
    mov     r0, r0, lsr #20
    str     r0, [r3]
1:  mov     r0, r8
    pop     {r2, r4-r8, r11, lr}
    bx      lr
    .pool

@ ==== cars
@ int scene_cars(int chase, int angle, int lights): the cars in view, their lamps and light bars; how many of them smoke
@ (their slots are in smoking[]). chase: the camera follows your car, and looks along angle; lights: after dark
    .global scene_cars
scene_cars:
    push    {r4-r11, lr}
    sub     sp, sp, #K_SIZE
    ldr     r10, =cars
    add     r11, r10, #MAX_CARS * CAR_SIZE
    ldr     r3, =pl                     @ in_car: -1 on foot
    ldr     r3, [r3]
    add     r3, r3, r3, lsl #2
    add     r3, r10, r3, lsl #4
    add     r3, r3, #CAR_SIZE
    cmp     r0, #0
    movne   r0, r3
    stmia   sp, {r0-r3, r11}
    ldr     r4, =cam_rel_h
    ldr     r4, [r4]
    sub     r4, r4, #8                  @ M(0.55)
    mov     r5, #100
    mul     r4, r5, r4
    add     r5, r4, r4, lsl #2
    mov     r5, r5, lsl #1
    ldr     r6, =frame_no
    ldr     r6, [r6]
    tst     r6, #8
    mov     r6, #0
    ldrne   r7, =crim_car
    ldrne   r7, [r7]
    addne   r7, r7, r7, lsl #2
    addne   r6, r10, r7, lsl #4
    addne   r6, r6, #CAR_SIZE
    ldr     r7, =wanted
    ldr     r7, [r7]
    cmp     r7, #0
    movgt   r7, #1
    bgt     1f
    ldr     r7, =crim_police
    ldr     r7, [r7]
    adds    r7, r7, #1
    addne   r7, r7, r7, lsl #2
    addne   r7, r10, r7, lsl #4
1:  ldr     r8, =smoking
    ldr     r9, =burning
    ldrb    r9, [r9]
    add     r12, sp, #K_H100
    stmia   r12, {r4-r9}
    ldr     r12, =scn
    ldmia   r12, {r4-r9}
    ldr     pc, =.Lcar
.Lcarsdone:
    scene_save
    ldr     r0, [sp, #K_SMOKE]
    ldr     r1, =smoking
    sub     r0, r0, r1
    add     sp, sp, #K_SIZE
    pop     {r4-r11, lr}
    bx      lr

.Lcarseen:                              @ r0 its direction
    ldr     r2, [sp, #K_AWAY]
    cmp     r2, #50 * 16                @ smoke shows up to 50 m
    bgt     1f
    ldrsh   lr, [r10, #CAR_DMG]
    cmp     lr, #640
    ldrlt   lr, [sp, #K_BURNING]
    cmplt   lr, #1
    bge     .Lsmoke
1:  ldrb    lr, [sp, #K_FLAGS + 3]
    cmp     lr, #0x80                   @ it has tipped over: void tip_scene(int slot, int distance)
    ldreq   pc, =.Ltipped
    ldr     lr, [sp, #K_CHASE]
    cmp     r10, lr
    beq     .Lfollowed
2:  str     r0, [sp, #K_VIEW]
    ldr     lr, [r10, #CAR_HEAD]
    ldr     r1, [sp, #K_H100]
    rsb     r0, r0, lr, asr #8          @ its heading as seen from here
    @ how far from above: 16, 11, 7 or 4 degrees (elev_level), and the picture (car_frame)
    add     lr, r2, r2, lsl #1
    mov     r11, #0
    cmp     r1, lr, lsl #3              @ height * 100 > distance * 24
    bgt     3f
    ldr     r1, [sp, #K_H1000]
    add     r11, r2, r2, lsl #2
    mov     r11, r11, lsl #5
    sub     r11, r11, r2, lsl #1
    cmp     r1, r11                     @ height * 1000 > distance * 158
    mov     r11, #33
    bgt     3f
    cmp     r1, lr, lsl #5              @ > distance * 96
    movgt   r11, #66
    movle   r11, #83
    add     r0, r0, #64                 @ 32 views all round, the left ones mirrored
    mov     r0, r0, lsl #20
    mov     r0, r0, lsr #27
    cmp     r0, #16
    rsbhi   r0, r0, #32
    orrhi   r11, r11, #0x8000
    b       4f
3:  add     r0, r0, #32                 @ 64
    mov     r0, r0, lsl #20
    mov     r0, r0, lsr #26
    cmp     r0, #32
    rsbhi   r0, r0, #64
    orrhi   r11, r11, #0x8000
4:  ldr     r1, [r10, #CAR_MODEL]
    add     r0, r0, r11
    add     r0, r0, r1                  @ picture | mods << 16
    ldr     r1, [sp, #K_MINE]
    cmp     r10, r1
    bne     5f
    mov     r1, r0, lsl #17             @ yours: ready-made (render.c chase_pose), or bent (dent_view_now)
    mov     r1, r1, lsr #17
    sub     r1, r1, #33
    cmp     r1, #3
    blo     .Lshown
    ldr     r1, =dent_at
    ldr     r1, [r1]
    add     r1, r1, #CAR_SIZE
    cmp     r1, r10
    beq     .Lshown
5:  car_slot r11, r1
    ldr     r1, =car_shown
    add     r1, r1, r11, lsl #1
    ldrh    r1, [r1]
    mov     r2, r0, lsl #16
    cmp     r1, r2, lsr #16
    bne     .Lnewview
.Lshown:
    ldr     r2, [sp, #K_RED]
    mov     r1, r0, lsr #16
    mov     r0, r0, lsl #16
    mov     r0, r0, lsr #16
    cmp     r10, r2
    orreq   r0, r0, #0x4000             @ the carjacker's
    bl      .Lon
    str     r1, [sp, #K_ON]
    ldr     r2, =dent_at
    ldr     r2, [r2]
    add     r2, r2, #CAR_SIZE           @ (r10 is at the next one already)
    cmp     r2, r10
    bne     .Lnodents
    orr     r1, r1, #0x2000             @ SPR_DENT: this one has dents,
.Lnodents:
    ldrb    r2, [sp, #K_FLAGS + 3]      @ and how far it leans (rock.inc)
    orr     r1, r1, r2, lsl #8
    far     .Lshow
    ldr     r1, [sp, #K_ON]
    cmp     r1, #0x800
    bhs     .Llamps
.Llampsdone:
    ldr     r1, [sp, #K_BLUE]
    cmp     r1, #0
    ldreq   pc, =.Lcarnext
.Lbeacon:                               @ void car_beacon(int slot, int distance)
    cmp     r1, #1
    cmpne   r1, r10
    ldrne   pc, =.Lcarnext
    ldrb    r1, [r10, #CAR_BLUE]
    cmp     r1, #0
    ldreq   pc, =.Lcarnext
    ldr     r1, [sp, #K_AWAY]
    cmp     r1, #90 * 16
    ldrge   pc, =.Lcarnext
    scene_save
    car_slot r0, r2
    c_call  car_beacon
    scene_load
    ldr     pc, =.Lcarnext

.Lfollowed:                             @ the camera follows this one: its own angle, and exactly the boom's length
    bl      .Lsubject
    mov     r2, r12
    str     r2, [sp, #K_AWAY]
    ldr     r0, [sp, #K_ANGLE]
    b       2b

.Lsmoke:                                @ badly damaged, or a wreck that still smoulders
    ldrsh   lr, [r10, #CAR_DMG]
    sub     lr, lr, #10
    cmp     lr, #640                    @ CAR_SMOKE is 650
    bge     5f
    ldrb    lr, [r10, #CAR_MODEL + 2]
    and     lr, lr, #63
    cmp     lr, #15                     @ WRECK_PAINT
    bne     1b
    ldr     lr, [r10, #CAR_BURN]
    cmp     lr, #0
    ble     1b
5:  car_slot lr, r1
    ldr     r1, [sp, #K_SMOKE]
    strb    lr, [r1], #1
    str     r1, [sp, #K_SMOKE]
    b       1b

.Lnewview:                              @ it has turned: int car_view(int slot, int picture, unsigned mods)
    mov     r1, r0, lsr #16
    bl      .Lon
    push    {r0, r3, r12}
    mov     r2, r1
    mov     r1, r0, lsl #16
    mov     r1, r1, lsr #16
    mov     r0, r11
    c_call  car_view
    pop     {r1, r3, r12}
    mov     r1, r1, lsr #16
    orr     r0, r0, r1, lsl #16
    b       .Lshown

.Lon:                                   @ r1 mods: what shows of the garage's work, and its lamps (SPR_LIT, SPR_BRAKE); r2 and lr change
    and     r1, r1, #0xff
    ldr     r2, [sp, #K_MINE]
    cmp     r2, r10
    ldr     r2, [sp, #K_FLAGS]
    beq     8f
    tst     r2, #0xff00                 @ somebody at the wheel, or yours?
    bxeq    lr
8:  tst     r2, #0x7f0000               @ braking?
    ldr     r2, [sp, #K_LIGHTS]
    orrne   r1, r1, #0x1000
    cmp     r2, #0
    orrne   r1, r1, #0x800
    bx      lr

.Llamps:                                @ void car_lights(int slot, int distance, int angle, int lights)
    ldr     r1, [sp, #K_AWAY]
    cmp     r1, #90 * 16
    bge     .Llampsdone
    ldr     r3, [sp, #K_LIGHTS]
    scene_save
    car_slot r0, r2
    ldr     r2, [sp, #K_VIEW]
    c_call  car_lights
    scene_load
    b       .Llampsdone
    .pool

@ ==== people
@ void scene_peds(void)
    .global scene_peds
scene_peds:
    push    {r4-r11, lr}
    sub     sp, sp, #Q_SIZE
    ldr     r10, =peds
    ldr     r11, =peds + MAX_PEDS * PED_SIZE
    mov     r3, #PED_SIZE
    ldr     r0, =lock_i
    ldr     r0, [r0]
    add     r0, r0, #1
    mla     r1, r3, r0, r10             @ (none: where the first record starts, and r10 is always further)
    ldr     r0, =frame_no
    ldr     r0, [r0]
    mov     r2, #0
    tst     r0, #8
    beq     1f
    ldr     r0, =crim_ped
    ldr     r0, [r0]
    adds    r0, r0, #1
    beq     1f
    mla     r2, r3, r0, r10
    ldrb    r0, [r2, #PED_CRIM]
    cmp     r0, #0
    moveq   r2, #0
1:  ldr     r0, =frame_time
    ldr     r3, [r0]
    mov     r3, r3, lsr #13
    mov     r0, r11
    stmia   sp, {r0-r3}
    ldr     r12, =scn
    ldmia   r12, {r4-r9}
    ldr     pc, =.Lped
.Lpedsdone:
    scene_save
    add     sp, sp, #Q_SIZE
    pop     {r4-r11, lr}
    bx      lr

.Lpedseen:                              @ r0 the direction they are in
    ldr     lr, [sp, #Q_FLAGS]
    ldrb    r1, [r10, #PED_RAG]
    ldr     r11, [r10, #PED_STUN]
    tst     lr, #0xff00
    cmpeq   r1, #0
    bne     .Lfallen                    @ down, or flying
    movs    r2, r11, lsl #16
    bgt     .Lfallen                    @ reeling from a hit
    far     .Lnarrow
    ldrgt   pc, =.Lpednext
    ldr     r1, [r10, #PED_HEAD]
    ldr     r2, [r10, #PED_PHASE]
    ldr     lr, [sp, #Q_FLAGS]
    rsb     r0, r0, r1, asr #8
    add     r0, r0, #128                @ 16 directions, 0 to 8 stored and the others mirrored (ped_frame)
    mov     r0, r0, lsl #20
    mov     r0, r0, lsr #28
    mov     r2, r2, lsl #23             @ one of the 16 steps,
    mov     r2, r2, lsr #28
    tst     r11, #0xff0000
    addne   r2, r2, #PED_IDLE + PED_CYCLE       @ running,
    bne     1f
    and     lr, lr, #0xff0000
    cmp     lr, #S_IDLE << 16
    addne   r2, r2, #PED_IDLE           @ walking,
    bne     1f
    ped_slot r2, r1
    ldr     r1, [sp, #Q_BREATH]
    add     r2, r2, r1
    and     r2, r2, #PED_IDLE - 1       @ breathing,
1:  tst     r11, #0xff000000
    movne   r2, #PED_IDLE + 2 * PED_CYCLE       @ or aiming
    cmp     r0, #8
    rsbhi   r0, r0, #16
    add     r1, r0, r0, lsl #3
    add     r1, r0, r1, lsl #2          @ * PED_DIR_FRAMES, 37
    add     r2, r2, r1
    orrhi   r2, r2, #0x8000
    ldrh    r1, [r10, #PED_MODEL]
    ldr     r11, [sp, #Q_AWAY]
    add     r0, r2, r1
    ldr     r2, =PED_BOHDAN             @ the smaller set; not for Roman, Dee and Marta: the player's faster runs and what
    sub     lr, r1, r2                  @ he shows on the move with a gun have taken the numbers of their distant pictures
    ldr     r2, =4 * PED_BLOCK          @ (near_sprites.py run)
    cmp     lr, r2
    movls   r11, #0
    cmp     r11, #13 * 16
    addgt   r0, r0, #PED_BLOCK & 0xff
    addgt   r0, r0, #PED_BLOCK & 0xff00
    ldr     r1, [sp, #Q_LOCK]
    ldr     r2, [sp, #Q_CRIM]
    cmp     r10, r1
    cmpne   r10, r2
    orreq   r0, r0, #0x4000
    mov     r1, #0
    ldr     lr, =.Lpednext
    ldr     pc, =.Lput

.Lfallen:                               @ void scene_fallen(int slot, int distance, int angle)
    mov     r3, r0
    scene_save
    ped_slot r0, r2
    ldr     r1, [sp, #Q_AWAY]
    mov     r2, r3
    c_call  scene_fallen
    scene_load
    ldr     pc, =.Lpednext
    .pool

@ ==== trees, lamps, water towers, street furniture
@ void scene_props(int n, int lights): n is even
    .global scene_props
scene_props:
    cmp     r0, #0
    bxeq    lr
    push    {r4-r11, lr}
    sub     sp, sp, #R_SIZE
    ldr     r12, =scn
    ldmia   r12, {r4-r9}
    ldr     r10, =prop_near
    add     r11, r10, r0, lsl #2
    str     r11, [sp, #R_END]
    str     r1, [sp, #R_LIGHTS]
    ldr     pc, =.Lprops
.Lpropsdone:
    scene_save
    add     sp, sp, #R_SIZE
    pop     {r4-r11, lr}
    bx      lr

.Lfurniture:                            @ with several views (furn_frame)
    far     .Latan
    ldr     lr, [sp, #R_WHAT]
    ldr     r2, =furn_kind
    and     r1, lr, #0xf000
    ldr     r2, [r2, r1, lsr #10]       @ picture | views << 16
    sub     r0, lr, r0
    and     r11, r2, #0xff0000
    cmp     r11, #3 << 16               @ back, side and front,
    addeq   r0, r0, #512
    addne   r0, r0, #256
    mov     r0, r0, lsl #20
    moveq   r0, r0, lsr #30
    movne   r0, r0, lsr #29
    cmp     r11, #5 << 16
    bhi     2f                          @ all eight,
    beq     1f
    and     r0, r0, #3                  @ or the same from behind
    cmp     r0, #3
    moveq   r0, #1
    orreq   r0, r0, #0x8000
    b       2f
1:  cmp     r0, #4                      @ half the circle, the rest mirrored
    rsbhi   r0, r0, #8
    orrhi   r0, r0, #0x8000
2:  mov     r2, r2, lsl #16
    add     r0, r0, r2, lsr #16
    ldr     r11, [sp, #R_END]
    ldr     pc, =.Lpropput

.Llamp:                                 @ a street lamp: its heading
    ldr     r2, [sp, #R_LIGHTS]
    cmp     r2, #0
    bne     .Llit
    far     .Lnarrow
    ldrgt   pc, =.Lpropdone
    bl      .Lpole
    ldr     pc, =.Lpropput
.Lpole:                                 @ r0 its picture
    push    {lr}
    far     .Latan
    ldr     lr, [sp, #R_WHAT + 4]
    ldr     r11, [sp, #R_END + 4]
    sub     r0, lr, r0
    add     r0, r0, #256
    mov     r0, r0, lsl #20
    mov     r0, r0, lsr #29
    ldr     r1, =LAMP
    add     r0, r0, r1
    mov     r1, #0
    pop     {lr}
    bx      lr
.Llit:                                  @ after dark: the light under its head too, 1.85 m from the pole and 6.72 m up
    str     r0, [sp, #R_X]
    str     r1, [sp, #R_Y]
    far     .Lnarrow
    bgt     1f
    bl      .Lpole
    far     .Lput
1:  ldr     r0, [sp, #R_WHAT]
    ldr     r2, =sin_tab
    mov     r0, r0, lsl #20
    mov     r0, r0, lsr #19
    ldrsh   r1, [r2, r0]
    add     r0, r0, #1024 * 2
    bic     r0, r0, #4096 * 2
    ldrsh   r0, [r2, r0]
    mov     r2, #29
    mul     r3, r0, r2
    ldr     r0, [sp, #R_X]
    add     r0, r0, r3, asr #14
    mul     r3, r1, r2
    ldr     r1, [sp, #R_Y]
    add     r1, r1, r3, asr #14
    ldr     r2, =0x7FF2 + (107 << 16)
    mov     r3, #0
    str     r10, [sp, #R_WHAT]
    mov     r10, #0
    bl      .Lplace
    ldr     r10, [sp, #R_WHAT]
    ldr     pc, =.Lpropdone
    .pool

@ ==== which props are near enough
@ int props_pick(const u8 *first, const u8 *end, int n, const struct Pick *): the props of one kind in a row of chunks
@ (places in ROM): those that can come into view before the list is made again go to prop_near from number n on; the new n.
@ In view: at most 35.8 degrees to a side, and 52 units more. Until the next list the camera moves up to 192 units along
@ x and y (272 in all) and turns up to 15 degrees, and a lamp's light hangs 30 units from its pole: so 51.3 degrees (z * 5/4)
@ and 354 units more (568 along x).
    .section .fast3, "ax", %progbits
    .arm
    .align 2
    .equ P_KIND,    0
    .global props_pick
props_pick:
    push    {r4-r11, lr}
    ldr     r12, =prop_near
    add     r2, r12, r2, lsl #2
    ldmia   r3, {r4-r7, r10-r12}        @ the camera, how far, the size of a record, which kind
    str     r12, [sp, #-4]!
.Lpick:
    cmp     r0, r1
    bhs     .Lpicked
1:  ldr     r3, [r0], r11               @ x | y << 16
    rsb     lr, r5, r3, lsr #16
    mov     r12, r3, lsl #16
    rsb     r12, r4, r12, lsr #16
    mul     r8, r12, r6
    mla     r8, lr, r7, r8              @ how far ahead
    cmn     r8, #456 << 14
    cmplt   r0, r1
    blt     1b
    cmn     r8, #456 << 14
    blt     .Lpicked
    mul     r9, lr, r6
    rsb     r9, r9, #0
    mla     r9, r12, r7, r9             @ and to the right
    cmp     r9, #0
    rsblt   r9, r9, #0
    add     r8, r8, r8, asr #2
    add     r8, r8, #568 << 14
    cmp     r9, r8
    bgt     .Lpick
    cmp     r12, #0
    rsblt   r12, r12, #0
    cmp     lr, #0
    rsblt   lr, lr, #0
    cmp     r12, lr
    addgt   r8, r12, lr, lsr #1
    addle   r8, lr, r12, lsr #1
    cmp     r8, r10
    bgt     .Lpick
    ldr     r12, [sp, #P_KIND]
    ldrh    r9, [r0, #-4]               @ a lamp's heading
    cmp     r12, #1
    blo     .Ltree
    orreq   r9, r9, #70 << 16
    orreq   r9, r9, #1 << 24
    beq     .Lkeep
    cmp     r12, #2
    bne     .Lfurn
    ldrh    r9, [r0, #-2]               @ a tower's building
    orr     r9, r9, #170 << 16
    orr     r9, r9, #2 << 24
.Lkeep:
    str     r9, [r2, #PROP_LIMIT * 4]
    str     r3, [r2], #4
    ldr     r12, =prop_near + (PROP_LIMIT - 1) * 4      @ (one more to make the number even; at most 212 were ever seen)
    cmp     r2, r12
    blo     .Lpick
.Lpicked:
    ldr     r12, =prop_near
    sub     r0, r2, r12
    mov     r0, r0, lsr #2
    add     sp, sp, #4
    pop     {r4-r11, lr}
    bx      lr
.Ltree:
    ldr     r12, =nm_blob + NM_OFF_TREES + 4
    sub     r12, r0, r12
    ldr     lr, =nm_blob + NM_OFF_TREE_KIND
    ldrb    r12, [lr, r12, lsr #2]
    cmp     r12, #1
    ldrne   r9, =TREE + (120 << 16)
    bne     .Lkeep
    ldr     r9, =PROP_STREETTREE + (55 << 16)
    cmp     r8, #55 * 16 + 288          @ street trees are left out sooner
    ble     .Lkeep
    b       .Lpick
.Lfurn:
    ldrh    r12, [r0, #-2]              @ which one
    ldr     lr, =furn_kind
    ldr     lr, [lr, r12, lsl #2]       @ picture | views << 16 | how far, in m << 24
    sub     r8, r8, #288
    cmp     r8, lr, lsr #20
    bgt     .Lpick
    mov     r9, r9, lsl #20
    mov     r9, r9, lsr #20
    orr     r9, r9, r12, lsl #12
    orr     r9, r9, #4 << 24
    tst     lr, #0xfe0000               @ one view only: the picture
    moveq   r9, lr, lsl #16
    moveq   r9, r9, lsr #16
    and     r8, lr, #0xff000000
    orr     r9, r9, r8, lsr #8
    b       .Lkeep
    .pool

@ a car that has tipped over (scene_cars)
    .section .romcode, "ax", %progbits
    .arm
    .align 2
.Ltipped:
    scene_save
    car_slot r0, r1
    ldr     r1, [sp, #K_AWAY]
    c_call  tip_scene
    scene_load
    ldr     pc, =.Lcarnext
    .ltorg
