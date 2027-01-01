    .section .rodata.sound, "a"
    .align 2
    .global say_data, fx_data, mus_data, eng_data
fx_data:
    .incbin "art/sound/effects.bin"
    .align 2
eng_data:
    .incbin "art/sound/engines.bin"
    .align 2
mus_data:
    .incbin "build/music.bin"
    .align 2
say_data:
    .incbin "art/sound/voices.bin"
    .align 2
