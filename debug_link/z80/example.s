; Debug link example in assembly: reads lines from the host and sends them back

    .include "build/config.inc"     ; DL_ADDR, RAM_ADDR and RAM_SIZE, from the Makefile

    .macro  dl_idle                 ; reset the watchdog here if there is one
    .endm

LINE_SIZE   .equ    64

    .area   RAM (ABS)
    .org    RAM_ADDR
dl_in_seq:  .ds     1
line:       .ds     LINE_SIZE

    .area   ROM (ABS)
    .org    0x0000
    di
    im      1
    ld      sp, #RAM_ADDR + RAM_SIZE
    xor     a
    ld      (dl_in_seq), a
    jp      main

    .org    0x0038
    reti

    .org    0x0066
    retn

    .org    0x0100
main:
    dl_idle
    call    dl_active
    jr      c, main             ; wait for the host to connect

    ld      hl, #text_hello
    call    dl_puts

prompt:
    ld      hl, #text_prompt
    call    dl_puts
    ld      hl, #line
    ld      e, #LINE_SIZE
    call    dl_gets
    jr      c, main             ; it disconnected

    ld      a, d
    call    dl_puthex
    ld      hl, #text_bytes
    call    dl_puts
    ld      hl, #line
    call    dl_puts
    ld      a, #0x0a
    call    dl_putc
    jr      prompt

text_hello:
    .ascii  "PicoROM debug link example"
    .db     0x0a, 0
text_prompt:
    .asciz  "> "
text_bytes:
    .asciz  " bytes: "

    .include "debug_link.s"
