    .section .rodata.sound, "a"
    .align 2
    .global fx_data, mus_data, eng_data
fx_data:
    .incbin "art/sound/effects.bin"
    .align 2
eng_data:
    .incbin "art/sound/engines.bin"
    .align 2
mus_data:
    .incbin "build/music.bin"
    .align 2
