/* Symbols used by WCH's startup_ch32v20x_D6.S. */
ENTRY(_start)
/* ai_v1: loader [0,12K), application [12K,32K-16), manifest [32K-16,32K).
 * Both reserve the last 16 bytes of SRAM for a one-shot reset request. */
app_slot = DEFINED(__app_slot);
loader = DEFINED(__loader);
MEMORY
{
    FLASH (rx)  : ORIGIN = app_slot ? 0x3000 : 0, LENGTH = app_slot ? 20464 : (loader ? 12K : 32K)
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = (loader || app_slot) ? 10224 : 10K
}
__stack_size = 2048;

SECTIONS
{
    .init : { KEEP(*(.init)) } > FLASH
    .image_id 4 + ORIGIN(FLASH) : { KEEP(*(.image_id)) } > FLASH
    .vector ALIGN(64) : { KEEP(*(.vector)) } > FLASH
    .text :
    {
        *(.text .text.*)
        *(.rodata .rodata.* .srodata .srodata.*)
        . = ALIGN(4);
    } > FLASH

    .data :
    {
        . = ALIGN(4);
        _data_vma = .;
        *(.ramfunc)
        *(.data .data.*)
        __global_pointer$ = . + 0x800;
        *(.sdata .sdata.*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT> FLASH
    _data_lma = LOADADDR(.data);
    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.sbss .sbss.* .bss .bss.* COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM
    __mailbox = 0x200027F0;
    _end = _ebss;
    _eusrstack = ORIGIN(RAM) + LENGTH(RAM);
    _susrstack = _eusrstack - __stack_size;
    ASSERT(_ebss <= _susrstack, "RAM overflow: not enough space for stack")
    ASSERT((_eusrstack & 15) == 0, "Stack must be 16-byte aligned")
    ASSERT(_start == ORIGIN(FLASH), "Reset entry must start at zero")
}
