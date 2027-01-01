# Debug Link

The debug link is a two-way byte stream between a program running on the target and a PC, through a PicoROM and its USB cable. It works like a serial port, but the only thing that the target needs is a ROM socket. Use it to print messages, to run commands while you experiment with hardware, or to automate tests.

This directory has:

| | |
|-|-|
| [`c/`](c) | The debug link library in C, with a serial port style interface, and an example program. These are the same for every CPU. |
| [`z80/`](z80) | Z80: assembly library and example, and the startup code and makefile for the C example. |
| [`68000/`](68000) | The same for the 68000. |
| [`x86/`](x86) | The same for the V30, 8086, V20 and 8088. |
| [`test/`](test) | A test that runs the examples on emulated CPUs. |
| [`PROTOCOL.md`](PROTOCOL.md) | The registers and how to use them, for a different CPU or a protocol of your own. |

The PicoROM needs firmware 2.1 or later, and the `picorom` tool needs to be one that has the `console` command.

## Quick start

This is for a Z80 board with a 32KB program ROM at address 0 and RAM at 8000. It uses a PicoROM named `cpu`.

1. Install [SDCC](https://sdcc.sourceforge.net/), then build the examples:
    ```console
    foo:debug_link $ make -C z80 RAM_ADDR=0x8000 RAM_SIZE=0x800
    ...
    Connect with: picorom console <name> 0x7c00
    ```
2. Upload one of them and reset the board:
    ```console
    foo:debug_link $ picorom upload cpu z80/build/example_c.bin 256KBit
    ```
3. Connect to it:
    ```console
    foo:debug_link $ picorom console cpu 0x7c00
    Connected to 'cpu', Ctrl-C to exit.
    PicoROM debug link example
    > hello PicoROM
    Hello PicoROM!
    > add 2 3
    2 + 3 = 5 (0x00000005)
    >
    ```

The memory map is set by variables at the top of each makefile. **If the board has a watchdog** then the program also has to reset it: define `DEBUG_LINK_IDLE()` for C, or fill in the `dl_idle` macro in the assembly examples.

## Choosing an address

The PicoROM replaces 1KB of its ROM image with the debug link's registers while `picorom console` is connected. That 1KB has to be somewhere that the program does not use for anything else, and it has to start at a multiple of 0x400 in the PicoROM.

There are two addresses to keep track of, the **device address** in the PicoROM, which is given to `picorom console`, and the **CPU address** that the program reads from:

| Bus | ROM | CPU address |
|-|-|-|
| 8-bit | One ROM | ROM base + device address |
| 16-bit | Two 8-bit ROMs, PicoROM has the even bytes | ROM base + device address × 2 |
| 16-bit | Two 8-bit ROMs, PicoROM has the odd bytes | ROM base + device address × 2 + 1 |

On a 16-bit bus the registers are in every other byte, so the PicoROM has 1KB of them but they take up 2KB of the CPU's address space. Which ROM has the even bytes depends on the CPU. It is the one for D8-D15 on the 68000, and the one for D0-D7 on the V30 and 8086. Either of them can be used for the debug link.

These are the defaults of the examples:

| | ROM | Device address | CPU address |
|-|-|-|-|
| `z80` | 32KB at 0000 | 0x7c00 | 7C00 |
| `68000` | 2 × 128KB at 000000 | 0x1fc00 | 03F800 |
| `x86` | 2 × 32KB at F0000 | 0x7800 | FF000 |

The Z80 and 68000 examples use the last 1KB of the ROM. The x86 reset vector is in there, so that example uses the 1KB before it.

Things to watch out for:

- **Reading some of the registers has side effects**, because that is how data is sent. A program that calculates a checksum of its ROM, or a debugger that shows the memory, has to skip them.
- The registers stay in the ROM image after you disconnect. Upload the image again if you gave the wrong address. A copy that is stored in flash is not changed, unless you `picorom commit` after connecting.
- If the PicoROM emulates a ROM that is smaller than the socket then the registers are also visible at the mirrors of it.

## The console command

```
picorom console <NAME> <ADDR> [--idle-exit <SECONDS>]
```

This connects standard input and output to the program. Nothing is added or changed, so it works with binary data as well as text. Messages from the tool itself go to standard error.

In a terminal, input is sent when you press Enter and the terminal shows what you type, so the program should not echo it. Press Ctrl-C to exit.

It can also be used in a script. `--idle-exit` makes it exit once the input has ended and nothing has been received for that long:

```console
foo:~ $ echo "add 2 3" | picorom console cpu 0x7c00 --idle-exit 0.5
PicoROM debug link example
> 2 + 3 = 5 (0x00000005)
>
```

Without `--idle-exit` it continues to show output until Ctrl-C, for example to record a log: `picorom console cpu 0x7c00 < /dev/null > log.txt`

While it is connected, other `picorom` commands can't use that PicoROM. That includes `picorom reset`, so reset the board before you connect.

## C

Add [`c/debug_link.c`](c/debug_link.c) to your program, and [`c/debug_link_printf.c`](c/debug_link_printf.c) if you want its small `printf`. They need a C99 compiler with `_Static_assert` and no standard library. Configure them on the command line of the compiler:

| | |
|-|-|
| `DEBUG_LINK_ADDR` | CPU address of the registers |
| `DEBUG_LINK_STRIDE` | 1 for an 8-bit bus (default), 2 for a 16-bit bus |
| `DEBUG_LINK_IDLE()` | Called while waiting, to reset a watchdog |
| `DEBUG_LINK_READ(offset)` | Use this instead of `DEBUG_LINK_ADDR` when a normal pointer can't reach the registers. See [`x86/Makefile`](x86/Makefile), which uses a far pointer. |
| `DEBUG_LINK_IN_FIFO_SIZE`, `DEBUG_LINK_OUT_FIFO_SIZE` | Size of the buffers in RAM, 64 and 256 bytes by default |

The interface follows the one of C's standard library. [`c/debug_link.h`](c/debug_link.h) has the details.

| | |
|-|-|
| `debug_link_getc`, `debug_link_read`, `debug_link_readline` | Wait for input |
| `debug_link_putc`, `debug_link_puts`, `debug_link_write`, `debug_link_printf` | Write output |
| `debug_link_available` | Number of bytes that can be read without waiting |
| `debug_link_flush` | Wait for the output to be sent |
| `debug_link_update` | Move data between the buffers and the PicoROM, without waiting |
| `debug_link_session` | Changes each time that a host connects |

Output is buffered. It is only sent while one of these functions is running, so call `debug_link_update` from your main loop, and `debug_link_flush` before something that might crash.

**If there is no host then nothing waits.** Output is thrown away and reads return `DEBUG_LINK_EOF`, so a program with debug output still runs normally on its own. It also means that output from before you connect is lost. Print it when `debug_link_session` changes, as [`c/example.c`](c/example.c) does, if you need to see it.

To use your compiler's own `printf` and `getchar`, connect them to these functions. For SDCC:

```c
int putchar(int c) { return debug_link_putc(c); }
int getchar(void) { return debug_link_getc(); }
```

With newlib, implement its `write` and `read` system calls with `debug_link_write` and `debug_link_read`.

## Assembly

Each CPU has one file to include, with the same set of routines:

| | Z80 | 68000 | x86 |
|-|-|-|-|
| File | [`debug_link.s`](z80/debug_link.s) | [`debug_link.s`](68000/debug_link.s) | [`debug_link.inc`](x86/debug_link.inc) |
| Assembler | SDCC (`sdasz80`) | GNU | NASM |
| `dl_active`: is the host connected | | | |
| `dl_putc`: send a byte | `a` | `d0.b` | `al` |
| `dl_puts`: send a string | `hl` | `a1` | `ds:si` |
| `dl_puthex`: send a byte as hex | `a` | `d0.b` | `al` |
| `dl_getc`: receive a byte | `a` | `d0.b` | `al` |
| `dl_gets`: receive a line | `hl`, size `e` | `a1`, size `d2.w` | `ds:di`, size `cx` |

They all return with carry set if the host is not connected. The comments in the files list the registers that they change.

These are simpler than the C library. There are no buffers, so `dl_putc` waits for the PicoROM to accept each byte, and the only RAM that they use is the stack and one byte for `dl_in_seq`. Sending does not need `dl_in_seq` either, so it is easy to turn `dl_putc` into a routine that works before the RAM has been tested.

## Building

| | Needs | Command |
|-|-|-|
| Z80 | [SDCC](https://sdcc.sourceforge.net/) 4 | `make -C z80` |
| 68000 | GCC for the 68000 | `make -C 68000` or `make -C 68000 CROSS=m68k-linux-gnu-` |
| x86, assembly | [NASM](https://www.nasm.us/) | `make -C x86 asm` |
| x86, C | NASM and [ia16-elf-gcc](https://github.com/tkchia/gcc-ia16) | `make -C x86` |

The results are in the `build` directory of each, `example_c` and `example_asm`. For a 16-bit bus there is a file for each ROM, `.even.bin` and `.odd.bin`. Upload both of them, and connect to the PicoROM that has the even one:

```console
foo:debug_link $ picorom upload cpu_even 68000/build/example_c.even.bin 1MBit
foo:debug_link $ picorom upload cpu_odd 68000/build/example_c.odd.bin 1MBit
foo:debug_link $ picorom console cpu_even 0x1fc00
```

[`test/test_examples.py`](test/test_examples.py) runs what you have built on emulated CPUs, with a model of the PicoROM's firmware. It is a quick way to check a change, but it does not replace a test on real hardware.

## Using your own protocol

The link carries any bytes, it does not have to be text. `debug_link_read` and `debug_link_write` are all that a program needs for messages of its own, and the first read after a new host connects fails, so that a message never has parts from two sessions.

On the PC, use the [`pypicorom`](../host/pypicorom) Python module:

```python
import pypicorom

rom = pypicorom.open("cpu")
rom.start_comms(0x7c00)             # the device address
rom.write(b"add 2 3\n")
print(bytes(rom.read_exact(8, 1.0)))  # 8 bytes, or an exception after 1 second
rom.end_comms()
```

The PicoROM can hold 32 bytes that the program has not read. If you write more than that while the program is busy then the PicoROM waits for space, and it does not send any output or respond to USB in the meantime. `write` fails after one second of this, and the PicoROM drops the data after five. So have the program reply to each message and wait for the reply before you send another, or keep less than 32 bytes waiting. `picorom console` takes care of this by itself.
