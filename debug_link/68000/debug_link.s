| Debug link for the 68000, in the syntax of the GNU assembler. See ../PROTOCOL.md
|
| Include this file, with these defined:
|   DL_ADDR     address of the registers. An even address if the PicoROM is the ROM for D8-D15, and
|               an odd address if it is the one for D0-D7.
|   DL_IDLE     a macro that is used in every loop that waits, this can reset a watchdog. It can't
|               change any registers.
| and one byte of RAM for dl_in_seq, which starts as 0.
|
| These wait for the host if they have to, but only while it is connected. They return with carry
| set if it is not.

| The PicoROM only has every other byte, so these are twice the offset in the PicoROM
    .equ DL_ACTIVE,  DL_ADDR + 0x004 * 2
    .equ DL_IN_SEQ,  DL_ADDR + 0x00c * 2
    .equ DL_OUT_SEQ, DL_ADDR + 0x010 * 2
    .equ DL_IN_BYTE, DL_ADDR + 0x200 * 2    | reading this takes the byte
    .equ DL_OUT,     DL_ADDR + 0x300 * 2    | reading DL_OUT + n * 2 sends n

| Check if the host is connected
| out:   carry set if it is not
dl_active:
    cmp.b   #1, DL_ACTIVE
    bne.s   1f
    rts                             | carry is clear
1:  clr.b   dl_in_seq               | the next session starts from 0
    ori.b   #1, %ccr
    rts

| Send one byte
| in:    d0.b byte
| out:   carry set if it was not sent
| uses:  d0, d1, a0
dl_putc:
    bsr.s   dl_active
    bcs.s   2f
    andi.w  #0xff, %d0
    add.w   %d0, %d0
    lea     DL_OUT, %a0
    move.b  DL_OUT_SEQ, %d1
    tst.b   (%a0, %d0.w)            | send it
1:  DL_IDLE
    bsr.s   dl_active
    bcs.s   2f
    cmp.b   DL_OUT_SEQ, %d1         | this changes once there is space for another
    beq.s   1b
    andi.b  #0xfe, %ccr
2:  rts

| Send a string that ends with a zero
| in:    a1 string
| out:   carry set if it was not sent
| uses:  d0, d1, a0, a1
dl_puts:
    move.b  (%a1)+, %d0
    beq.s   1f
    bsr.s   dl_putc
    bcc.s   dl_puts
1:  rts

| Receive one byte
| out:   d0.b byte, carry set if the host disconnected
| uses:  d0, d1
dl_getc:
    DL_IDLE
    bsr.s   dl_active
    bcs.s   2f
    move.b  dl_in_seq, %d0          | count of bytes taken
    move.b  %d0, %d1
    addq.b  #1, %d1                 | what in_seq will be when there is another
    cmp.b   DL_IN_SEQ, %d1
    beq.s   1f
    cmp.b   DL_IN_SEQ, %d0
    beq.s   dl_getc

    | It is neither. It could have changed while it was being read, so check it again.
    cmp.b   DL_IN_SEQ, %d1
    beq.s   1f
    cmp.b   DL_IN_SEQ, %d0
    beq.s   dl_getc
    clr.b   dl_in_seq               | there is a new session
    bra.s   dl_getc

1:  move.b  %d1, dl_in_seq
    move.b  DL_IN_BYTE, %d0         | take it, this also clears carry
2:  rts

| Receive a line. The \n or \r\n at the end is removed and a zero is added. If the line does not fit
| then the next call returns the rest of it.
| in:    a1 buffer, d2.w size of the buffer
| out:   d2.w length, carry set if the host disconnected before the end of the line
| uses:  d0, d1, d2, a0, a1
dl_gets:
    movea.l %a1, %a0
    lea     -1(%a1, %d2.w), %a1     | the last byte, for the zero
    move.l  %a1, %d2
    movea.l %a0, %a1
1:  cmp.l   %a1, %d2
    beq.s   2f
    bsr.s   dl_getc
    bcs.s   4f
    cmp.b   #'\n', %d0
    beq.s   3f
    move.b  %d0, (%a1)+
    bra.s   1b

3:  cmpa.l  %a0, %a1                | remove a \r
    beq.s   2f
    cmp.b   #'\r', -1(%a1)
    bne.s   2f
    subq.l  #1, %a1
2:  clr.b   (%a1)
    move.l  %a1, %d2
    sub.l   %a0, %d2
    andi.b  #0xfe, %ccr
4:  rts

| Send a byte as two hex digits
| in:    d0.b byte
| out:   carry set if it was not sent
| uses:  d0, d1, d2, a0
dl_puthex:
    move.b  %d0, %d2
    lsr.b   #4, %d0
    bsr.s   1f
    bcs.s   3f
    move.b  %d2, %d0
1:  andi.b  #0x0f, %d0
    addi.b  #'0', %d0
    cmpi.b  #'9', %d0
    bls.s   2f
    addi.b  #'a' - '0' - 10, %d0
2:  bra.w   dl_putc
3:  rts
