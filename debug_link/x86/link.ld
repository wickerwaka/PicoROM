/* CODE_SIZE and RAM_SIZE come from the Makefile. The code ends before the registers, so the linker
   reports an error instead of using them.

   The addresses are offsets in cs for .text and offsets in ds for everything else. The constants are
   read through ds, so they are copied to RAM with the initialized variables. */

ENTRY(start)

MEMORY
{
    rom (rx)  : ORIGIN = 0, LENGTH = CODE_SIZE
    ram (rwx) : ORIGIN = 0x400, LENGTH = RAM_SIZE - 0x400
}

SECTIONS
{
    .text :
    {
        KEEP(*(.startup))
        *(.text .text.*)
        . = ALIGN(2);
    } > rom

    .data :
    {
        _sdata = .;
        *(.rodata .rodata.* .data .data.*)
        . = ALIGN(2);
        _edata = .;
    } > ram AT > rom
    _sdata_rom = LOADADDR(.data);
    _data_size = SIZEOF(.data);

    .bss (NOLOAD) :
    {
        _sbss = .;
        *(.bss .bss.* COMMON)
        _ebss = .;
    } > ram
    _bss_size = SIZEOF(.bss);

    /DISCARD/ : { *(.comment) *(.note.*) *(.eh_frame*) }
}
