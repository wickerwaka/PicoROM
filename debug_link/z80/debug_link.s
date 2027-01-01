; Debug link for the Z80, in the syntax of SDCC's assembler. See ../PROTOCOL.md
;
; Include this file, with these defined:
;   DL_ADDR     address of the registers, a multiple of 0x400 that is in ROM
;   dl_idle     a macro that is used in every loop that waits, this can reset a watchdog. It can't
;               change any registers other than a and f.
; and one byte of RAM for dl_in_seq, which starts as 0.
;
; These wait for the host if they have to, but only while it is connected. They return with carry
; set if it is not.

DL_ACTIVE   .equ    DL_ADDR + 0x004
DL_IN_SEQ   .equ    DL_ADDR + 0x00c
DL_OUT_SEQ  .equ    DL_ADDR + 0x010
DL_IN_BYTE  .equ    DL_ADDR + 0x200     ; reading this takes the byte
DL_OUT      .equ    DL_ADDR + 0x300     ; reading DL_OUT + n sends n

; Check if the host is connected
; out:   carry set if it is not
; uses:  a
dl_active:
    ld      a, (DL_ACTIVE)
    cp      #1
    ret     z                   ; carry is clear
    xor     a
    ld      (dl_in_seq), a      ; the next session starts from 0
    scf
    ret

; Send one byte
; in:    a byte
; out:   carry set if it was not sent
; uses:  a, bc, hl
dl_putc:
    ld      l, a
    ld      h, #>DL_OUT
    call    dl_active
    ret     c
    ld      a, (DL_OUT_SEQ)
    ld      b, a
    ld      c, (hl)             ; send it
1$: dl_idle
    call    dl_active
    ret     c
    ld      a, (DL_OUT_SEQ)     ; this changes once there is space for another
    cp      b
    jr      z, 1$
    or      a                   ; clear carry
    ret

; Send a string that ends with a zero
; in:    hl string
; out:   carry set if it was not sent
; uses:  a, bc, hl
dl_puts:
    ld      a, (hl)
    or      a
    ret     z
    push    hl
    call    dl_putc
    pop     hl
    ret     c
    inc     hl
    jr      dl_puts

; Receive one byte
; out:   a byte, carry set if the host disconnected
; uses:  a, bc
dl_getc:
    dl_idle
    call    dl_active
    ret     c
    ld      a, (dl_in_seq)
    ld      b, a                ; b is the count of bytes taken
    inc     a
    ld      c, a                ; c is what in_seq will be when there is another
    ld      a, (DL_IN_SEQ)
    cp      c
    jr      z, 1$
    cp      b
    jr      z, dl_getc

    ; It is neither. It could have changed while it was being read, so check it again.
    ld      a, (DL_IN_SEQ)
    cp      c
    jr      z, 1$
    cp      b
    jr      z, dl_getc
    xor     a                   ; there is a new session
    ld      (dl_in_seq), a
    jr      dl_getc

1$: ld      (dl_in_seq), a
    ld      a, (DL_IN_BYTE)     ; take it
    or      a                   ; clear carry
    ret

; Receive a line. The \n or \r\n at the end is removed and a zero is added. If the line does not fit
; then the next call returns the rest of it.
; in:    hl buffer, e size of the buffer
; out:   d length, carry set if the host disconnected before the end of the line
; uses:  a, bc, de, hl
dl_gets:
    ld      d, #0
1$: dec     e
    jr      z, 3$
    call    dl_getc
    ret     c
    cp      #0x0a
    jr      z, 2$
    ld      (hl), a
    inc     hl
    inc     d
    jr      1$

2$: ld      a, d                ; remove a \r
    or      a
    jr      z, 3$
    dec     hl
    dec     d
    ld      a, (hl)
    cp      #0x0d
    jr      z, 3$
    inc     hl
    inc     d
3$: ld      (hl), #0
    or      a                   ; clear carry
    ret

; Send a byte as two hex digits
; in:    a byte
; out:   carry set if it was not sent
; uses:  a, bc, hl
dl_puthex:
    push    af
    rrca
    rrca
    rrca
    rrca
    call    1$
    pop     bc
    ret     c
    ld      a, b
1$: and     #0x0f
    add     a, #'0'
    cp      #'9' + 1
    jr      c, 2$
    add     a, #'a' - '0' - 10
2$: jp      dl_putc
