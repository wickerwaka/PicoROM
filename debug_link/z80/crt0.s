; Startup code for the C example

    .include "config.inc"           ; RAM_ADDR and RAM_SIZE, from the Makefile

    .module crt0
    .globl  _main
    .globl  l__INITIALIZER
    .globl  s__INITIALIZER
    .globl  s__INITIALIZED

    .area   _HEADER (ABS)
    .org    0x0000
    di
    im      1
    ld      sp, #RAM_ADDR + RAM_SIZE
    jp      start

    .org    0x0038
    reti

    .org    0x0066
    retn

    ; The order of the areas
    .area   _CODE
    .area   _HOME
    .area   _INITIALIZER
    .area   _GSINIT
    .area   _GSFINAL
    .area   _DATA
    .area   _INITIALIZED
    .area   _BSEG
    .area   _BSS
    .area   _HEAP

    .area   _CODE
start:
    ld      hl, #RAM_ADDR           ; clear the RAM
    ld      de, #RAM_ADDR + 1
    ld      bc, #RAM_SIZE - 1
    ld      (hl), #0
    ldir

    ld      bc, #l__INITIALIZER     ; copy the initialized variables
    ld      a, b
    or      c
    jr      z, 1$
    ld      hl, #s__INITIALIZER
    ld      de, #s__INITIALIZED
    ldir
1$: call    gsinit
    call    _main
2$: jr      2$

    .area   _GSINIT
gsinit:
    .area   _GSFINAL
    ret
