    .section .rodata.textures, "a"
    .global tex_pixels
    .align 2
tex_pixels:
    .incbin "build/textures.bin"
