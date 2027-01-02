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

    .align 2
    .global cover_data
cover_data:
    .incbin "build/cover.bin"

    .align 2
    .global door_data
door_data:
    .incbin "build/doors.bin"
    .balign 4
    .global dent_data
dent_data:
    .incbin "build/dents.bin"
    .balign 4
    .global parts_data
parts_data:
    .incbin "build/parts.bin"
    .balign 4
    .global hull_data
hull_data:
    .incbin "build/hulls.bin"

    .align 2
    .global vehicle_credits
vehicle_credits:
    .incbin "art/fleet/CREDITS.md"
    .byte 10
    .incbin "art/borough/CREDITS.md"
    .byte 0
