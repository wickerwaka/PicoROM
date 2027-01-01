/* DEBUG_LINK_ADDR, RAM_ADDR and RAM_SIZE come from the Makefile. The code ends before the registers, so
   the linker reports an error instead of using them. */

ENTRY(start)

MEMORY
{
    rom (rx)  : ORIGIN = 0, LENGTH = DEBUG_LINK_ADDR
    ram (rwx) : ORIGIN = RAM_ADDR, LENGTH = RAM_SIZE
}

SECTIONS
{
    .text :
    {
        KEEP(*(.vectors))
        *(.text .text.* .rodata .rodata.*)
        . = ALIGN(2);
    } > rom

    .data :
    {
        _sdata = .;
        *(.data .data.*)
        . = ALIGN(2);
        _edata = .;
    } > ram AT > rom
    _sdata_rom = LOADADDR(.data);

    .bss (NOLOAD) :
    {
        . = ALIGN(2);
        _sbss = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(2);
        _ebss = .;
    } > ram

    _stack = RAM_ADDR + RAM_SIZE;

    /DISCARD/ : { *(.comment) *(.note.*) *(.eh_frame*) }
}
