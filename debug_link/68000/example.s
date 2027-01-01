| Debug link example in assembly: reads lines from the host and sends them back
|
| DL_ADDR, RAM_ADDR and RAM_SIZE come from the Makefile

    .macro  DL_IDLE                 | reset the watchdog here if there is one
    .endm

    .equ    LINE_SIZE, 64

    .equ    dl_in_seq, RAM_ADDR
    .equ    line, RAM_ADDR + 2

    .globl  start
    .text
    .long   RAM_ADDR + RAM_SIZE
    .long   start
    .rept   254
    .long   exception
    .endr

exception:
    bra.s   exception

start:
    move.w  #0x2700, %sr
    clr.b   dl_in_seq

main:
    DL_IDLE
    bsr.w   dl_active
    bcs.s   main                    | wait for the host to connect

    lea     text_hello(%pc), %a1
    bsr.w   dl_puts

prompt:
    lea     text_prompt(%pc), %a1
    bsr.w   dl_puts
    lea     line, %a1
    move.w  #LINE_SIZE, %d2
    bsr.w   dl_gets
    bcs.s   main                    | it disconnected

    move.b  %d2, %d0
    bsr.w   dl_puthex
    lea     text_bytes(%pc), %a1
    bsr.w   dl_puts
    lea     line, %a1
    bsr.w   dl_puts
    moveq   #'\n', %d0
    bsr.w   dl_putc
    bra.s   prompt

text_hello:
    .asciz  "PicoROM debug link example\n"
text_prompt:
    .asciz  "> "
text_bytes:
    .asciz  " bytes: "
    .align  2

    .include "debug_link.s"
