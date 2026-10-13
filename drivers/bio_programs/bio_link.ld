/*
 * bio_link.ld  -  Linker script for BIO micro-programs.
 *
 * BIO IMEM: 4 KB at address 0x00000000 (each core's IMEM is mapped here
 * from the core's own perspective; ARM loads the binary at the physical
 * BIO_IMEM0/1/2/3 base address via HAL_BIO_LoadCode).
 *
 * There is no RAM, no stack, no .data/.bss (BIO programs are ROM-only).
 * The entire program must fit in 4096 bytes (1024 x 32-bit instructions).
 */

ENTRY(_start)

MEMORY
{
    IMEM (rx) : ORIGIN = 0x00000000, LENGTH = 4K
}

SECTIONS
{
    .text 0x00000000 :
    {
        /* Entry point first */
        *(.text.start)
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > IMEM

    /* Reject anything that would spill into RAM sections */
    /DISCARD/ :
    {
        *(.data*)
        *(.bss*)
        *(.comment)
        *(.riscv.attributes)
    }
}

/* Enforce 4 KB limit */
ASSERT(. <= 0x1000, "BIO program exceeds 4 KB IMEM limit")
