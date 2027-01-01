#!/usr/bin/env python3
"""Run the debug link examples on emulated CPUs, connected to a model of the PicoROM firmware.

Build the examples first. This needs: pip install z80 machine68k unicorn"""
import argparse
import pathlib
import random
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HELLO = b"PicoROM debug link example\n> "


class PicoROM:
    """The debug link part of the firmware (firmware/comms.cpp), and a host that is connected to it.

    The CPU calls read() for each byte that it reads from the ROM. What the firmware does in response
    is delayed by a few reads, and a register that has just changed can be read as a mix of the old and
    new values."""

    def __init__(self, image, addr, seed=1):
        self.rom = bytearray(image)
        self.addr = addr
        self.rnd = random.Random(seed)
        self.detecting = False
        self.events = []            # [reads until the interrupt, address]
        self.torn = {}              # offset: previous value
        self.to_host = bytearray()  # what the host has received
        self.to_target = bytearray()
        self.host_reads = True
        self.fill = image[addr:addr + 0x400]
        assert self.fill == b"\xff" * 0x400, "the registers overlap the program"

    def reg(self, offset, value):
        self.torn[offset] = self.rom[self.addr + offset]
        self.rom[self.addr + offset] = value & 0xff

    def begin(self):
        self.detecting = False
        self.out_fifo, self.in_fifo = bytearray(), bytearray()
        self.to_host.clear()
        self.to_target.clear()
        self.events.clear()
        self.in_empty = True
        self.out_deferred = 0
        for offset in (0x04, 0x08, 0x0c, 0x10):
            self.reg(offset, 0)
        self.rom[self.addr:self.addr + 4] = b"PICO"
        self.detecting = True
        self.reg(0x04, 1)

    def end(self):
        self.detecting = False
        self.reg(0x04, 0)

    def inc(self, offset):
        self.reg(offset, self.rom[self.addr + offset] + 1)

    def interrupt(self, offset):
        if offset >= 0x300:
            assert len(self.out_fifo) < 32, "sent without waiting for out_seq"
            self.out_fifo.append(offset & 0xff)
            if len(self.out_fifo) == 32:
                self.out_deferred += 1
            else:
                self.inc(0x10)
        elif offset == 0x200:
            assert self.in_fifo, "in_byte was read when there was nothing to read"
            del self.in_fifo[0]
            if self.in_fifo:
                self.reg(0x200, self.in_fifo[0])
                self.inc(0x0c)
            else:
                self.in_empty = True
                self.reg(0x08, 0)
        else:
            raise AssertionError(f"read of unused register {offset:x}")

    def main_loop(self):
        if self.out_fifo and self.host_reads and self.rnd.random() < 0.2:
            self.to_host += self.out_fifo[:36]
            del self.out_fifo[:36]
        while self.out_deferred and len(self.out_fifo) < 32:
            self.inc(0x10)
            self.out_deferred -= 1
        if self.to_target and len(self.in_fifo) < 32:
            self.reg(0x08, 1)
            self.in_fifo.append(self.to_target.pop(0))
            if self.in_empty:
                self.in_empty = False
                self.reg(0x200, self.in_fifo[0])
                self.inc(0x0c)

    def read(self, addr):
        offset = addr - self.addr
        value = self.rom[addr]
        if 0 <= offset < 0x400:
            old = self.torn.get(offset)
            if old is not None and self.rnd.random() < 0.5:
                mask = self.rnd.randrange(256)
                value = (old & mask) | (value & ~mask)
            if self.detecting and offset >= 0x200:
                self.events.append([self.rnd.randrange(1, 12), offset])
        self.torn.clear()           # only a read at the same time as the change is affected
        if self.detecting:
            for event in self.events:
                event[0] -= 1
            while self.events and self.events[0][0] <= 0:
                self.interrupt(self.events.pop(0)[1])
            self.main_loop()
        return value


class Z80:
    def __init__(self, image, pico, _stride):
        import z80
        self.cpu = z80.Z80Machine()
        self.cpu.set_memory_block(0, bytes(image))
        # Only the registers are passed to the model, so the rest of the ROM reads do not delay it
        for addr in range(pico.addr, pico.addr + 0x400):
            self.cpu.mark_addr(addr, self.cpu.READ_MARK)
        self.cpu.set_read_callback(pico.read)

    def run(self):
        self.cpu.ticks_to_stop = 20000
        self.cpu.run()


class M68000:
    def __init__(self, image, pico, stride):
        from machine68k import Machine, CPUType
        self.machine = Machine(CPUType.M68000, 2048)
        mem = self.machine.mem
        mem.w_block(0, bytes(image))
        base = pico.addr * stride

        def read8(addr):
            return pico.read(addr // 2) if addr % 2 == 0 else 0xff

        def read16(addr):
            return read8(addr) << 8 | 0xff

        def read32(addr):
            return read16(addr) << 16 | read16(addr + 2)

        page = base & ~0xffff       # special ranges are whole 64KB pages

        def paged(read, size):
            def f(addr):
                if base <= addr < base + 0x800:
                    return read(addr)
                return int.from_bytes(image[addr:addr + size], "big")
            return f

        mem.set_special_range_read_funcs(page, 1, paged(read8, 1), paged(read16, 2), paged(read32, 4))
        self.machine.cpu.pulse_reset()

    def run(self):
        self.machine.cpu.execute(20000)

    def __del__(self):
        self.machine.cleanup()      # there can only be one


class X86:
    def __init__(self, image, pico, stride):
        import unicorn
        from unicorn import x86_const
        self.uc = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_16)
        self.const = x86_const
        rom_base = 0x100000 - len(image)
        base = rom_base + pico.addr * stride
        self.uc.mem_map(0, 0x10000)
        self.uc.mem_map(rom_base, len(image))
        self.uc.mem_write(rom_base, bytes(image))

        def read(uc, _access, addr, size, _value, _data):
            assert size == 1, "the registers have to be read as bytes"
            if (addr - rom_base) % stride == 0:
                uc.mem_write(addr, bytes([pico.read((addr - rom_base) // stride)]))

        self.uc.hook_add(unicorn.UC_HOOK_MEM_READ, read, begin=base, end=base + 0x400 * stride - 1)
        self.uc.reg_write(x86_const.UC_X86_REG_CS, 0xf000)
        self.pc = 0xffff0

    def run(self):
        self.uc.emu_start(self.pc, 0, count=3000)
        self.pc = self.uc.reg_read(self.const.UC_X86_REG_CS) * 16 + self.uc.reg_read(self.const.UC_X86_REG_IP)


class Test:
    def __init__(self, cpu, image, device_addr, stride, name):
        self.pico = PicoROM(image[::stride], device_addr)
        self.cpu = cpu(image, self.pico, stride)
        self.name = name

    def run_until(self, done, limit=3000):
        for _ in range(limit):
            if done():
                return
            self.cpu.run()
        raise AssertionError(f"{self.name}: timeout, received {bytes(self.pico.to_host)[-200:]}")

    def expect(self, data):
        self.run_until(lambda: len(self.pico.to_host) >= len(data))
        for _ in range(3):
            self.cpu.run()
        got = bytes(self.pico.to_host)
        assert got == data, f"{self.name}: received {got}, expected {data}"
        self.pico.to_host.clear()

    def line(self, line, reply):
        self.pico.to_target += line
        self.expect(reply + b"> ")

    def connect(self):
        self.pico.begin()
        self.expect(HELLO)

    def test(self, reply):
        for _ in range(5):          # nothing should happen without a host
            self.cpu.run()
        self.connect()

        rnd = random.Random(2)
        for line in (b"", b"a", b"hello", b"\r", b"x" * 62):
            self.line(line + b"\n", reply(line))
        self.line(b"hello\r\n", reply(b"hello"))
        for _ in range(60):         # more than 256 bytes, so that the counts wrap
            line = bytes(rnd.choice(b"abcdefghijklmnopqrstuvwxyz0123456789") for _ in range(rnd.randrange(1, 60)))
            self.line(line + b"\n", reply(line))

        # The host does not read for a while
        self.pico.host_reads = False
        self.pico.to_target += b"z" * 50 + b"\n"
        for _ in range(20):
            self.cpu.run()
        self.pico.host_reads = True
        self.expect(reply(b"z" * 50) + b"> ")

        # Disconnect while the program waits for the rest of a line, or to send
        for i in range(20):
            self.pico.to_target += b"abc" * (i % 3)
            if i % 2:
                self.pico.to_target += b"\n" + b"q" * 40 + b"\n"
                self.pico.host_reads = False
            for _ in range(rnd.randrange(3)):
                self.cpu.run()
            self.pico.end()
            for _ in range(3):
                self.cpu.run()
            self.pico.host_reads = True
            self.connect()
            self.line(b"again\n", reply(b"again"))
        print(f"PASS  {self.name}")


def reply_c(line):
    line = line.rstrip(b"\r")
    if line == b"":
        return b""
    if line == b"hello":
        return b"Hello world!\n"
    return b"Unknown command '%s', try 'help'\n" % line


def reply_asm(line):
    line = line.rstrip(b"\r")
    return b"%02x bytes: %s\n" % (len(line), line)


def test_commands(test):
    for line, reply in ((b"hello PicoROM", b"Hello PicoROM!\n"),
                        (b"add 1000000 -1", b"1000000 + -1 = 999999 (0x000f423f)\n"),
                        (b"add -5 3", b"-5 + 3 = -2 (0xfffffffe)\n"),
                        (b"help", b"hello NAME\nadd A B\nhelp\n")):
        test.line(line + b"\n", reply)


CPUS = {"z80": (Z80, 1, lambda size: size - 0x400),
        "68000": (M68000, 2, lambda size: size // 2 - 0x400),
        "x86": (X86, 2, lambda size: size // 2 - 0x800)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cpu", nargs="*", default=list(CPUS), help="default: " + " ".join(CPUS))
    parser.add_argument("--x86-stride", type=int, default=2, help="what STRIDE was when it was built")
    args = parser.parse_args()

    for name in args.cpu:
        cpu, stride, device_addr = CPUS[name]
        if name == "x86" and args.x86_stride == 1:
            stride, device_addr = 1, lambda size: size - 0x800
        for kind, reply in (("asm", reply_asm), ("c", reply_c)):
            image = (ROOT / name / "build" / f"example_{kind}.bin").read_bytes()
            test = Test(cpu, image, device_addr(len(image)), stride, f"{name} {kind}")
            test.test(reply)
            if kind == "c":
                test_commands(test)
            del test


if __name__ == "__main__":
    sys.exit(main())
