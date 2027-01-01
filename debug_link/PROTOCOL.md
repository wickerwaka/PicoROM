# Debug Link Protocol

This describes how a program uses the debug link. You only need it to support another CPU or to write your own version, otherwise start with the [README](README.md). The PicoROM's side of this is in [`firmware/comms.cpp`](../firmware/comms.cpp).

A ROM socket is read only, so the program does everything by reading. The PicoROM changes the contents of some addresses to give it data and status, and it watches for reads of some others. To send the byte `n`, the program reads address `300 + n` and ignores the result.

## Registers

The registers are 1KB of the PicoROM's image, at an address that the host chooses when it connects. It is a multiple of 0x400. These are offsets in the PicoROM, multiply them by 2 for a 16-bit bus with two ROMs.

| Offset | Name | |
|-|-|-|
| 000-003 | `magic` | `PICO` |
| 004 | `active` | 1 while the host is connected, otherwise 0 |
| 008 | `pending` | Not 0 if the host has sent something that has not been read. This is only a hint, use `in_seq` to check for a byte. |
| 00C | `in_seq` | Goes up by 1 when there is a new byte in `in_byte` |
| 010 | `out_seq` | Goes up by 1 when the PicoROM is ready for another byte |
| 200 | `in_byte` | The next byte from the host. **Reading this takes the byte.** |
| 300-3FF | `out` | **Reading offset 300 + n sends the byte n.** |

The PicoROM stores 32 bits for `active`, `pending`, `in_seq`, `out_seq` and `in_byte`, in little-endian order, but only the first byte of each matters. Both counts wrap from 255 to 0.

Until the first host connects, these addresses have whatever was uploaded. Fill them with FF, or anything else where `active` is not 1. After that the values stay, with `active` set to 0.

## Sending a byte

1. Check that `active` is 1.
2. Read `out_seq` and remember it.
3. Read `out` + the byte.
4. Wait until `out_seq` is different. Stop if `active` is not 1.

Do not skip the last step. The PicoROM needs a few microseconds to handle each byte, and it holds back the change to `out_seq` while its 32 byte buffer is full.

It is also possible to do the waiting at the start of the next byte, which is faster. The program then has to keep a count of the bytes that it has sent, and wait for `out_seq` to be equal to it. The C library does this.

## Receiving a byte

Keep a count of the bytes that have been taken, which wraps in the same way as `in_seq`.

1. Check that `active` is 1. If it is not then set the count to 0.
2. If `in_seq` is equal to the count then there is nothing to read.
3. If `in_seq` is the count + 1 then there is a byte. Add 1 to the count and read `in_byte` **once**.
4. If it is anything else then read it again, to be sure. If it is still wrong then a new session has started, so set the count to 0.

Never read `in_byte` unless `in_seq` shows that there is a byte. The PicoROM removes a byte from its buffer each time, even if the buffer is empty.

## Sessions

When the host connects, the PicoROM sets `active` to 0, resets everything, and then sets `active` to 1. Both counts start again from 0. When the host disconnects, `active` changes to 0.

A program that checks `active` often enough sees it change. One that does not can still tell from the counts that there is a new session, unless they happen to be the same as its own, for example after exactly 256 bytes.

## Details that matter

**The value of a register can change while the CPU is reading it.** The CPU can then get some bits of the old value and some of the new one. This is why the steps above only check if a count is equal to an expected value, and read it again before they decide that there is a new session. Do not use less than or greater than.

**Every read counts, so use the right size.** The registers have to be read as bytes, exactly once. In C that means `volatile`. On an 8-bit bus a 16-bit read becomes two reads, which would send two bytes.

**The PicoROM has to see each read separately.** It looks for the end of an access, when either its /CE or /OE pin goes high. Nearly all boards do that between two reads. It does not work in a socket where both are always low.

**Other reads also count.** Anything that reads offsets 200-3FF sends or takes data, whether or not it was meant to. CPUs that prefetch are not a problem as long as the program does not run code from just before those offsets, because 000-1FF are safe to read and are a large enough gap. On the Z80, do not point the `I` register at the registers if the board does not separate refresh from ROM reads.
