# Startup code for the C example. cs is the ROM, ds, es and ss are all the RAM.

    .code16
    .arch   i8086, jumps
    .intel_syntax noprefix

    .section .startup, "ax"
    .globl  start
start:
    cli
    cld
    mov     ax, offset RAM_SEG
    mov     ss, ax
    mov     sp, offset RAM_SIZE
    mov     es, ax

    mov     ax, cs                  # copy the constants and initialized variables
    mov     ds, ax
    mov     si, offset _sdata_rom
    mov     di, offset _sdata
    mov     cx, offset _data_size
    rep movsb

    mov     ax, es
    mov     ds, ax
    mov     di, offset _sbss        # clear .bss
    mov     cx, offset _bss_size
    xor     al, al
    rep stosb

    call    main
1:  jmp     1b
