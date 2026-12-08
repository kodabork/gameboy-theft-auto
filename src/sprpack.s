    .section .rodata.sprpack, "a"
    .global spr_pack
    .align 2
spr_pack:
    .incbin "build/sprpack.bin"
