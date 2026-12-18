    .section .rodata.newmap, "a"
    .global nm_blob
    .align 2
nm_blob:
    .incbin "build/newmap/newmap.bin"

    .global nm_zones
    .align 2
nm_zones:
    .incbin "build/newmap/zones.bin"
