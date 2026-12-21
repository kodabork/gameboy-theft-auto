    .section .rodata.sprpack, "a"
    .global spr_pack
    .align 2
spr_pack:
    .incbin "build/sprpack.bin"

    .align 2
    .global mod_data
mod_data:
    .incbin "build/mods.bin"

    .align 2
    .global chase_data
chase_data:
    .incbin "build/chase.bin"
