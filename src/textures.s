    .section .rodata.textures, "a"
    .global tex_pixels
    .align 2
tex_pixels:
    .incbin "build/textures.bin"
    .global tex_pairs
    .set tex_pairs, tex_pixels + (. - tex_pixels) / 3
