    .section .rodata.sprspan, "a"
    .global spr_span
    .align 2
spr_span:
    .incbin "build/sprspan.bin"
