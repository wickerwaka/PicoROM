# Debug link examples for the Z80. This needs SDCC 4.

# The memory map of the board, the PicoROM is at address 0
ROM_SIZE ?= 0x8000
RAM_ADDR ?= 0x8000
RAM_SIZE ?= 0x0800

# The last 1KB of the ROM. The CPU sees every byte of the PicoROM and it is at address 0, so this is
# also the address for "picorom console".
DEBUG_LINK_ADDR ?= $(shell printf '0x%04x' $$(($(ROM_SIZE) - 0x400)))

CC = sdcc
AS = sdasz80
LD = sdldz80
MAKEBIN = makebin

CFLAGS  = -mz80 --std-c11 --opt-code-size -I../c -DDEBUG_LINK_ADDR=$(DEBUG_LINK_ADDR)
LDFLAGS = -mz80 --no-std-crt0 --code-loc 0x0100 --data-loc $(RAM_ADDR)

C_OBJS = $(addprefix build/, crt0.rel example.rel debug_link.rel debug_link_printf.rel)

all: build/example_c.bin build/example_asm.bin
	@echo "Connect with: picorom console <name> $(DEBUG_LINK_ADDR)"

build/config.inc: Makefile | build
	printf 'DL_ADDR .equ %s\nRAM_ADDR .equ %s\nRAM_SIZE .equ %s\n' \
		$(DEBUG_LINK_ADDR) $(RAM_ADDR) $(RAM_SIZE) > $@

build/%.rel: ../c/%.c ../c/debug_link.h Makefile | build
	$(CC) $(CFLAGS) -o $@ -c $<

build/crt0.rel: crt0.s build/config.inc
	$(AS) -Ibuild -o $@ $<

build/example_c.ihx: $(C_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

build/example_asm.ihx: example.s debug_link.s build/config.inc
	$(AS) -o build/example_asm.rel example.s
	$(LD) -i build/example_asm.ihx build/example_asm.rel

build/%.bin: build/%.ihx
	$(MAKEBIN) -s $$(($(ROM_SIZE))) $< $@
	@# The registers have to be unused, makebin fills that with ff
	@test -z "$$(dd if=$@ bs=1 skip=$$(($(DEBUG_LINK_ADDR))) count=1024 2>/dev/null | tr -d '\377')" \
		|| { mv $@ $@.bad; echo "$< overlaps the debug link registers"; exit 1; }

build:
	mkdir -p $@

.PHONY: all
.SECONDARY:
