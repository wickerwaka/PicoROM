# Debug link examples for the 68000. This needs GCC for the 68000. CROSS=m68k-linux-gnu- selects the one
# that Debian and Ubuntu have, but its libgcc is for the 68020 so these do not use libgcc.

CROSS ?= m68k-elf-

# The memory map of the board. There are two ROMs at address 0, this is the size of both of them.
# The defaults are for S.C.I., with two 128KB ROMs.
ROM_SIZE ?= 0x40000
RAM_ADDR ?= 0x100000
RAM_SIZE ?= 0x8000

# The last 1KB of each ROM, as the CPU sees it. The PicoROM is the ROM for the even bytes, D8-D15.
DEBUG_LINK_ADDR ?= $(shell printf '0x%x' $$(($(ROM_SIZE) - 0x800)))

# The same address in the PicoROM
DEVICE_ADDR = $(shell printf '0x%x' $$(($(DEBUG_LINK_ADDR) / 2)))

CC = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy

CFLAGS = -march=68000 -ffreestanding -fno-pic -O2 -std=c11 -Wall -I../c \
	-DDEBUG_LINK_ADDR=$(DEBUG_LINK_ADDR) -DDEBUG_LINK_STRIDE=2
ASFLAGS = -march=68000 -Wa,--defsym,DL_ADDR=$(DEBUG_LINK_ADDR) \
	-Wa,--defsym,RAM_ADDR=$(RAM_ADDR),--defsym,RAM_SIZE=$(RAM_SIZE)
LDFLAGS = -march=68000 -static -nostdlib -Wl,--build-id=none
LDSYMS = -Wl,--defsym,DEBUG_LINK_ADDR=$(DEBUG_LINK_ADDR) \
	-Wl,--defsym,RAM_ADDR=$(RAM_ADDR),--defsym,RAM_SIZE=$(RAM_SIZE)

C_OBJS = $(addprefix build/, crt0.o example.o debug_link.o debug_link_printf.o)

all: $(foreach x, example_c example_asm, build/$(x).even.bin build/$(x).odd.bin)
	@echo "Connect with: picorom console <name of the even ROM> $(DEVICE_ADDR)"

build/%.o: ../c/%.c ../c/debug_link.h Makefile | build
	$(CC) $(CFLAGS) -o $@ -c $<

build/%.o: %.s debug_link.s Makefile | build
	$(CC) $(ASFLAGS) -o $@ -c $<

build/example_c.elf: $(C_OBJS) link.ld
	$(CC) $(LDFLAGS) $(LDSYMS) -T link.ld -o $@ $(C_OBJS)

build/example_asm.o: example.s debug_link.s Makefile | build
	$(CC) $(ASFLAGS) -o $@ -c $<

build/example_asm.elf: build/example_asm.o
	$(CC) $(LDFLAGS) -Wl,-Ttext=0,-e,start -o $@ $<

# Fill the whole ROM, so that the registers start as ff
build/%.bin: build/%.elf
	$(OBJCOPY) -O binary --gap-fill 0xff --pad-to $(ROM_SIZE) $< $@

build/%.even.bin: build/%.bin
	$(OBJCOPY) -I binary -O binary -i 2 -b 0 $< $@

build/%.odd.bin: build/%.bin
	$(OBJCOPY) -I binary -O binary -i 2 -b 1 $< $@

build:
	mkdir -p $@

.PHONY: all
.SECONDARY:
