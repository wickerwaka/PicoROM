# Debug link examples for the V30, 8086, V20 and 8088. The assembly example needs NASM, the C example
# also needs the ia16-elf port of GCC (https://github.com/tkchia/gcc-ia16).

CROSS ?= ia16-elf-

# The memory map of the board. The ROM is at the end of the address space because the CPU starts at
# FFFF0. STRIDE is 2 for a 16-bit bus, where ROM_SIZE is the size of two ROMs, and 1 for an 8-bit bus.
# The RAM needs to be at least 2KB, and its first 1KB is left for the interrupt vectors.
STRIDE   ?= 2
ROM_SIZE ?= 0x10000
RAM_SEG  ?= 0x0000
RAM_SIZE ?= 0x4000

# The code has one segment, which is the last 64KB of a larger ROM
SEG_SIZE = $(shell printf '0x%x' $$(($(ROM_SIZE) > 0x10000 ? 0x10000 : $(ROM_SIZE))))
ROM_SEG  = $(shell printf '0x%x' $$(((0x100000 - $(SEG_SIZE)) >> 4)))

# The reset vector is in the last 1KB of the PicoROM, so the registers are the 1KB before that. The
# code goes before them.
CODE_SIZE   = $(shell printf '0x%x' $$(($(SEG_SIZE) - 0x800 * $(STRIDE))))
DL_SEG      = $(shell printf '0x%x' $$(($(ROM_SEG) + ($(CODE_SIZE) >> 4))))
DEVICE_ADDR = $(shell printf '0x%x' $$(($(ROM_SIZE) / $(STRIDE) - 0x800)))

CC = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
NASM = nasm

# ss and ds are the same, and everything in the small memory model is near apart from the registers
CFLAGS = -march=i8086 -mcmodel=small -ffreestanding -Os -std=gnu11 -Wall -I../c \
	-DDEBUG_LINK_STRIDE=$(STRIDE) \
	'-DDEBUG_LINK_READ(x)=(*(const volatile uint8_t __far *)(($(DL_SEG)UL << 16) | ((uint16_t)(x) * DEBUG_LINK_STRIDE)))'
LDFLAGS = -mcmodel=small -nostdlib -Wl,--no-check-sections -T link.ld \
	$(foreach x, CODE_SIZE RAM_SEG RAM_SIZE, -Wl,--defsym,$(x)=$($(x)))
NASMFLAGS = -f bin $(foreach x, SEG_SIZE CODE_SIZE ROM_SEG DL_SEG RAM_SEG RAM_SIZE, -D$(x)=$($(x))) \
	-DDL_STRIDE=$(STRIDE)

C_OBJS = $(addprefix build/, crt0.o example.o debug_link.o debug_link_printf.o)

ifeq ($(STRIDE),2)
SUFFIXES = .even.bin .odd.bin
else
SUFFIXES = .bin
endif

all: c asm
	@echo "Connect with: picorom console <name of the ROM, or the even one of two> $(DEVICE_ADDR)"

c: $(addprefix build/example_c, $(SUFFIXES))
asm: $(addprefix build/example_asm, $(SUFFIXES))

build/%.o: ../c/%.c ../c/debug_link.h Makefile | build
	$(CC) $(CFLAGS) -o $@ -c $<

build/%.o: %.s | build
	$(CC) -march=i8086 -o $@ -c $<

build/example_c.elf: $(C_OBJS) link.ld
	$(CC) $(LDFLAGS) -o $@ $(C_OBJS)

build/example_c.code: build/example_c.elf
	$(OBJCOPY) -O binary --gap-fill 0xff --pad-to $(CODE_SIZE) $< $@

build/example_asm.code: example.asm debug_link.inc Makefile | build
	$(NASM) $(NASMFLAGS) -o $@ $<

build/reset.code: reset.asm Makefile | build
	$(NASM) $(NASMFLAGS) -o $@ $<

build/%.bin: build/%.code build/reset.code
	head -c $$(($(ROM_SIZE) - $(SEG_SIZE))) /dev/zero | tr '\000' '\377' | cat - $^ > $@

# This is the objcopy of any target, so that the assembly example does not need ia16-elf
build/%.even.bin: build/%.bin
	objcopy -I binary -O binary -i 2 -b 0 $< $@

build/%.odd.bin: build/%.bin
	objcopy -I binary -O binary -i 2 -b 1 $< $@

build:
	mkdir -p $@

.PHONY: all c asm
.SECONDARY:
