    .section .rodata.newmap, "a"
    .global nm_blob
    .align 2
nm_blob:
    .incbin "build/newmap/newmap.bin"
