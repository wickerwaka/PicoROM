; The end of the ROM, from the debug link registers to the reset vector. ROM_SEG, CODE_SIZE and
; SEG_SIZE come from the Makefile

    cpu     8086
    bits    16
    org     CODE_SIZE

    times   SEG_SIZE - 16 - CODE_SIZE db 0xff
    jmp     ROM_SEG:0               ; the CPU starts here, at FFFF0
    times   SEG_SIZE - CODE_SIZE - ($ - $$) db 0xff
