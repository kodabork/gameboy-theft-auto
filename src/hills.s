@ Hills: ARM code in IWRAM for render.c hill_prep (not linked in -DNO_HILLS builds, see build.sh).
@ Hills (render.c hill_prep; the C versions there are used by the PC build, and _Static_asserts pin the constants).
@ void hill_sample(s16 *out, int x16, int y16, int dx, int dy): out[i] = ground_h(x16 >> 4, y16 >> 4) for 18 steps
@ (bilinear on terrain_hc: 8 m cells of 180 x 180 from TMAP_ORIGIN -1024, (height + 1 m) * 4 -> units)
.ifdef NEWMAP
    .equ HMW, 384                       @ new map: 384 x 384 cells from 0 (render.c checks)
    .equ HMORG, 0
.else
    .equ HMW, 180
    .equ HMORG, 1024                    @ -TMAP_ORIGIN
.endif
    .section .iwram, "ax", %progbits
    .arm
    .align 2
    .global hill_sample, hill_march
hill_sample:
    stmfd   sp!, {r4-r11, lr}
    ldr     r12, [sp, #36]              @ dy
    ldr     r4, =hill_map               @ render.c: the height map (terrain_hc, or the new map's)
    ldr     r4, [r4]
    ldr     r7, =(HMW - 1) * 128 - 1
    mov     r6, #18
1:  mov     r8, r1, asr #4
    add     r8, r8, #HMORG              @ u = x - origin, clamped to 0..hi
    cmp     r8, #0
    movlt   r8, #0
    cmp     r8, r7
    movgt   r8, r7
    mov     r9, r2, asr #4
    add     r9, r9, #HMORG
    cmp     r9, #0
    movlt   r9, #0
    cmp     r9, r7
    movgt   r9, r7
    and     r10, r8, #127               @ fx
    and     r11, r9, #127               @ fy
    mov     r8, r8, lsr #7
    mov     r9, r9, lsr #7
    mov     lr, #HMW
    mla     r8, r9, lr, r8
    add     r8, r4, r8                  @ p
    ldrb    r9, [r8]
    ldrb    lr, [r8, #1]
    sub     lr, lr, r9
    mul     lr, r10, lr
    add     r9, lr, r9, lsl #7          @ a = (p[0] << 7) + (p[1] - p[0]) * fx
    ldrb    lr, [r8, #HMW]
    ldrb    r8, [r8, #HMW + 1]
    sub     r8, r8, lr
    mul     r8, r10, r8
    add     lr, r8, lr, lsl #7          @ b
    sub     lr, lr, r9
    mul     lr, r11, lr
    add     r9, lr, r9, lsl #7
    mov     r9, r9, asr #12
    sub     r9, r9, #16
    strh    r9, [r0], #2
    add     r1, r1, r3
    add     r2, r2, r12
    subs    r6, r6, #1
    bne     1b
    ldmfd   sp!, {r4-r11, lr}
    bx      lr

@ u32 hill_march(int camh, s32 yp16, s16 *row_z): walk the NHZ depths of hill_t (render.c HillT: hp at 0, z at 36,
@ r at 96, y at 216); a sample that shows above every row so far owns the rows it passes (row_z gets their depths).
@ Returns ycur (s16) | k << 16.
hill_march:
    stmfd   sp!, {r4-r11, lr}
    ldr     r4, =hill_t
    mov     r5, #0                      @ k
    mov     r6, #159                    @ ycur = SCR_H - 1
    mov     r7, #8                      @ zp = NEARZ
    ldr     lr, =1400
1:  add     r8, r6, #1
    add     r9, r4, #216
    strb    r8, [r9, r5]                @ y[k] = ycur + 1
    add     r9, r4, #36
    mov     r10, r5, lsl #1
    ldrh    r8, [r9, r10]               @ z = z[k]
    mov     r9, r8, lsr #8
    mov     r9, r9, lsl #1
    ldrsh   r10, [r4, r9]               @ hp[z >> 8]
    add     r9, r9, #2
    ldrsh   r11, [r4, r9]
    sub     r11, r11, r10
    and     r12, r8, #255
    mul     r11, r12, r11
    add     r10, r10, r11, asr #8       @ height at z
    sub     r10, r0, r10                @ dh, clamped to +-1400
    cmp     r10, lr
    movgt   r10, lr
    cmn     r10, lr
    rsblt   r10, lr, #0
    add     r9, r4, #96
    ldr     r11, [r9, r5, lsl #2]
    mul     r12, r10, r11
    add     r12, r12, #0x500000         @ y16 = (HORIZON << 16) + dh * r[k]
    add     r5, r5, #1
    add     r9, r12, #0x8000
    sub     r9, r9, #1
    movs    r9, r9, asr #16             @ ynew
    movmi   r9, #0
    cmp     r9, r6
    bgt     3f
    cmp     r1, r12
    ble     3f
    sub     r10, r1, r12
    movs    r10, r10, lsr #8            @ dyr
    moveq   r10, #1
    mov     r11, #0
2:  cmp     r10, #512
    movhs   r10, r10, lsr #1
    addhs   r11, r11, #1
    bhs     2b
    ldr     r3, =rcp24
    ldr     r10, [r3, r10, lsl #2]
    mov     r10, r10, lsr r11           @ inv = 2^24 / (rows * 256)
    sub     r11, r7, r8                 @ ez = zp - z
    mov     r7, r8                      @ zp = z
    mov     r3, r6, lsl #16
    add     r3, r3, #0x8000
    sub     r3, r3, r12
    mov     r3, r3, asr #8
    mul     r3, r10, r3
    mov     r3, r3, lsr #8              @ t
    cmp     r3, #0x10000
    movhi   r3, #0x10000
    mul     r3, r11, r3
    add     r3, r3, r8, lsl #16         @ zz = (z << 16) + ez * t
    mul     r10, r11, r10               @ dz = ez * inv
    add     r11, r2, r6, lsl #1         @ &row_z[ycur]
    sub     r8, r6, r9                  @ rows ycur .. ynew
4:  mov     r6, r3, asr #16
    strh    r6, [r11], #-2
    sub     r3, r3, r10
    subs    r8, r8, #1
    bpl     4b
    sub     r6, r9, #1                  @ ycur = ynew - 1
    b       5f
3:  mov     r7, r8                      @ zp = z
5:  mov     r1, r12                     @ yp16 = y16
    cmp     r5, #30                     @ NHZ
    bhs     6f
    cmp     r6, #0
    bge     1b
6:  mov     r0, r6, lsl #16
    mov     r0, r0, lsr #16
    orr     r0, r0, r5, lsl #16
    ldmfd   sp!, {r4-r11, lr}
    bx      lr
    .pool
