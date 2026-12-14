OUTPUT_ARCH(arm)
ENTRY(_start)
MEMORY {
    ROM   (rx)  : ORIGIN = 0x08000000, LENGTH = 32M
    IWRAM (rwx) : ORIGIN = 0x03000000, LENGTH = 0x7A00
    /* Mode 4 has 0x9600 visible bytes per 0xA000-byte page.
       Keep direct VRAM calls within each bank. mGBA 0.10.5 caches
       the instruction bank until execution leaves VRAM. GAP0 holds
       independent routines, GAP1 and GAP2 share the upper bank.
       OBJ tiles 260..383 are between the HUD art and portraits. */
    GAP0 (rx) : ORIGIN = 0x06009600, LENGTH = 0xA00
    GAP1 (rx) : ORIGIN = 0x06013600, LENGTH = 0xA00
    GAP2 (rx) : ORIGIN = 0x06016080, LENGTH = 0xF80
    /* OBJ tiles 896..1023: the portrait tiles, unused while SHOW_PORTRAITS is 0 */
    GAP3 (rx) : ORIGIN = 0x06017000, LENGTH = 0x1000
    EWRAM (rwx) : ORIGIN = 0x02000000, LENGTH = 256K
}
SECTIONS {
    .text : {
        KEEP(*(.crt0))
        *(.romcode)
        *(EXCLUDE_FILE(*render.o *divmod.o *collide.o *sound.o) .text .text.*)
        *(EXCLUDE_FILE(*render.o *collide.o) .rodata .rodata.*)
        . = ALIGN(4);
    } > ROM
    /* Map an absolute byte-texture pointer to its paired halfword. */
    tex_pair_bias = ABSOLUTE(tex_pairs) - 2 * ABSOLUTE(tex_pixels);
    .iwram : {
        __iwram_start = .;
        *render.o(.text .text.* .rodata .rodata.*)
        *collide.o(.text .text.* .rodata .rodata.*)
        *sound.o(.text .text.*)
        *(.iwram .iwram.*)
        *(.data .data.*)
        . = ALIGN(4);
        __iwram_end = .;
    } > IWRAM AT > ROM
    __iwram_lma = LOADADDR(.iwram);
    .fast0 : {
        __fast0_start = .;
        *(.fast0)
        . = ALIGN(4);
        __fast0_end = .;
    } > GAP0 AT > ROM
    __fast0_lma = LOADADDR(.fast0);
    .fast1 : {
        __fast1_start = .;
        *(.fast1)
        . = ALIGN(4);
        __fast1_end = .;
    } > GAP1 AT > ROM
    __fast1_lma = LOADADDR(.fast1);
    .fast2 : {
        __fast2_start = .;
        *(.fast2)
        . = ALIGN(4);
        __fast2_end = .;
    } > GAP2 AT > ROM
    __fast2_lma = LOADADDR(.fast2);
    .fast3 : {
        __fast3_start = .;
        *(.fast3)
        . = ALIGN(4);
        __fast3_end = .;
    } > GAP3 AT > ROM
    __fast3_lma = LOADADDR(.fast3);
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > IWRAM
    .ewram (NOLOAD) : {
        __ewbss_start = .;
        *(.ewram .ewram.*)
        . = ALIGN(4);
        __ewbss_end = .;
    } > EWRAM
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*) }
}
