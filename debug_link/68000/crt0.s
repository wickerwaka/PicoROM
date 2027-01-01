| Startup code for the C example

    .section .vectors, "ax"
    .long   _stack
    .long   start
    .rept   254
    .long   exception
    .endr

    .globl  start
    .text
exception:
    bra.s   exception

start:
    move.w  #0x2700, %sr

    lea     _sbss, %a0              | clear .bss
    lea     _ebss, %a1
1:  cmpa.l  %a1, %a0
    bcc.s   2f
    clr.w   (%a0)+
    bra.s   1b

2:  lea     _sdata_rom, %a0         | copy .data
    lea     _sdata, %a1
    lea     _edata, %a2
3:  cmpa.l  %a2, %a1
    bcc.s   4f
    move.w  (%a0)+, (%a1)+
    bra.s   3b

4:  jsr     main
5:  bra.s   5b

    .section .note.GNU-stack, "", @progbits
