    .section .rodata.textures, "a"
    .global tex_pixels
    .align 2
tex_pixels:
    .incbin "build/textures.bin"
    .align 2
    .global sky_turn
sky_turn:
    .incbin "build/skyturn.bin"
