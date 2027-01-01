; Debug link for the 8086, V30 and later in real mode, in the syntax of NASM. See ../PROTOCOL.md
;
; %include this file, with these defined:
;   DL_SEG      segment of the registers, they start at offset 0 of it
;   DL_STRIDE   2 for a 16-bit bus with two ROMs, 1 for an 8-bit bus (8088 and V20)
;   DL_IDLE     a macro that is used in every loop that waits, this can reset a watchdog. It can't
;               change any registers apart from the flags.
; and one byte of RAM for dl_in_seq, which starts as 0 and is addressed with ds.
;
; These wait for the host if they have to, but only while it is connected. They return with carry
; set if it is not. They only use 8086 instructions.

; If there are two ROMs then the PicoROM only has every other byte
%define DL_ACTIVE   (0x004 * DL_STRIDE)
%define DL_IN_SEQ   (0x00c * DL_STRIDE)
%define DL_OUT_SEQ  (0x010 * DL_STRIDE)
%define DL_IN_BYTE  (0x200 * DL_STRIDE) ; reading this takes the byte
%define DL_OUT      (0x300 * DL_STRIDE) ; reading DL_OUT + n * DL_STRIDE sends n

; Check if the host is connected
; out:   carry set if it is not
dl_active:
    push    es
    push    ax
    mov     ax, DL_SEG
    mov     es, ax
    cmp     byte [es:DL_ACTIVE], 1
    je      .done                   ; carry is clear
    mov     byte [dl_in_seq], 0     ; the next session starts from 0
    stc
.done:
    pop     ax
    pop     es
    ret

; Send one byte
; in:    al byte
; out:   carry set if it was not sent
; uses:  ax, bx
dl_putc:
    call    dl_active
    jc      .ret
    push    es
    mov     bx, DL_SEG
    mov     es, bx
    mov     bl, al
    xor     bh, bh
%if DL_STRIDE = 2
    shl     bx, 1
%endif
    mov     ah, [es:DL_OUT_SEQ]
    mov     al, [es:DL_OUT + bx]    ; send it
.wait:
    DL_IDLE
    call    dl_active
    jc      .done
    cmp     ah, [es:DL_OUT_SEQ]     ; this changes once there is space for another
    je      .wait
    clc
.done:
    pop     es
.ret:
    ret

; Send a string that ends with a zero
; in:    ds:si string
; out:   carry set if it was not sent
; uses:  ax, bx, si
dl_puts:
    mov     al, [si]
    inc     si
    or      al, al
    jz      .ret                    ; carry is clear
    call    dl_putc
    jnc     dl_puts
.ret:
    ret

; Receive one byte
; out:   al byte, carry set if the host disconnected
; uses:  ax, bx
dl_getc:
    push    es
    mov     bx, DL_SEG
    mov     es, bx
.wait:
    DL_IDLE
    call    dl_active
    jc      .done
    mov     bl, [dl_in_seq]         ; count of bytes taken
    mov     bh, bl
    inc     bh                      ; what in_seq will be when there is another
    mov     al, [es:DL_IN_SEQ]
    cmp     al, bh
    je      .take
    cmp     al, bl
    je      .wait

    ; It is neither. It could have changed while it was being read, so check it again.
    mov     al, [es:DL_IN_SEQ]
    cmp     al, bh
    je      .take
    cmp     al, bl
    je      .wait
    mov     byte [dl_in_seq], 0     ; there is a new session
    jmp     .wait

.take:
    mov     [dl_in_seq], bh
    mov     al, [es:DL_IN_BYTE]
    clc
.done:
    pop     es
    ret

; Receive a line. The \n or \r\n at the end is removed and a zero is added. If the line does not fit
; then the next call returns the rest of it.
; in:    ds:di buffer, cx size of the buffer
; out:   cx length, carry set if the host disconnected before the end of the line
; uses:  ax, bx, cx, di
dl_gets:
    push    dx
    mov     dx, di
.next:
    dec     cx
    jz      .end
    call    dl_getc
    jc      .done
    cmp     al, 10
    je      .newline
    mov     [di], al
    inc     di
    jmp     .next

.newline:
    cmp     di, dx                  ; remove a \r
    je      .end
    cmp     byte [di - 1], 13
    jne     .end
    dec     di
.end:
    mov     byte [di], 0
    mov     cx, di
    sub     cx, dx
    clc
.done:
    pop     dx
    ret

; Send a byte as two hex digits
; in:    al byte
; out:   carry set if it was not sent
; uses:  ax, bx, cx
dl_puthex:
    mov     ch, al
    mov     cl, 4
    shr     al, cl
    call    .digit
    jc      .ret
    mov     al, ch
.digit:
    and     al, 0x0f
    add     al, '0'
    cmp     al, '9'
    jbe     .send
    add     al, 'a' - '0' - 10
.send:
    jmp     dl_putc
.ret:
    ret
