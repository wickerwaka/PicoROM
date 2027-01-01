; Debug link example in assembly: reads lines from the host and sends them back
;
; CODE_SIZE, DL_SEG, DL_STRIDE, RAM_SEG and RAM_SIZE come from the Makefile

    cpu     8086
    bits    16

%macro DL_IDLE 0                    ; reset the watchdog here if there is one
%endmacro

LINE_SIZE   equ 64

; The first 1KB is the interrupt vectors if RAM_SEG is 0
dl_in_seq   equ 0x400
line        equ 0x402

    org     0                       ; the ROM starts at offset 0 of cs

start:
    cli
    cld
    mov     ax, RAM_SEG
    mov     ss, ax
    mov     sp, RAM_SIZE
    mov     ds, ax
    mov     byte [dl_in_seq], 0

main:
    DL_IDLE
    call    dl_active
    jc      main                    ; wait for the host to connect

    mov     si, text_hello
    call    puts_rom

prompt:
    mov     si, text_prompt
    call    puts_rom
    mov     di, line
    mov     cx, LINE_SIZE
    call    dl_gets
    jc      main                    ; it disconnected

    mov     al, cl
    call    dl_puthex
    mov     si, text_bytes
    call    puts_rom
    mov     si, line
    call    dl_puts
    mov     al, 10
    call    dl_putc
    jmp     prompt

; dl_puts reads from ds, which is the RAM. This is the same for a string in the ROM.
puts_rom:
    mov     al, [cs:si]
    inc     si
    or      al, al
    jz      .ret
    call    dl_putc
    jnc     puts_rom
.ret:
    ret

text_hello:
    db      "PicoROM debug link example", 10, 0
text_prompt:
    db      "> ", 0
text_bytes:
    db      " bytes: ", 0

%include "debug_link.inc"

    ; This is an error if the code is too large. It also fills the registers with ff.
    times   CODE_SIZE - ($ - $$) db 0xff
