AS = nasm
CC = gcc
LD = gcc

# We use -m32 to compile a 32-bit OS on a 64-bit Linux host.
# -fno-pie and -fno-stack-protector are crucial for bare-metal code!
CFLAGS = -m32 -std=gnu11 -ffreestanding -O2 -Wall -Wextra -fno-pie -fno-pic -fno-stack-protector -Iinclude
LDFLAGS = -m32 -T link.ld -ffreestanding -O2 -nostdlib -no-pie

# Automatically find all C files
C_SOURCES = $(wildcard kernel/*.c libc/*.c drivers/*.c gui/*.c gui/apps/*.c net/*.c)
# Manually specify ASM files to ensure boot.asm is compiled correctly
ASM_SOURCES = boot/boot.asm kernel/gdt_flush.asm kernel/idt_flush.asm kernel/isr.asm

ASM_OBJECTS = $(ASM_SOURCES:.asm=_asm.o)
C_OBJECTS = $(C_SOURCES:.c=.o)

OBJECTS = $(ASM_OBJECTS) $(C_OBJECTS)

all: devos.iso

devos.iso: devos.elf
	@echo "=> Building ISO image..."
	mkdir -p isodir/boot/grub
	cp devos.elf isodir/boot/devos.elf
	cp grub.cfg isodir/boot/grub/grub.cfg
	grub-mkrescue -o devos.iso isodir
	@echo "=> Done! You can run it with: make run"

devos.elf: $(OBJECTS)
	@echo "=> Linking kernel..."
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)

%_asm.o: %.asm
	@echo "  ASM $<"
	$(AS) -f elf32 $< -o $@

%.o: %.c
	@echo "  CC  $<"
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	@echo "=> Cleaning up..."
	rm -f $(OBJECTS) devos.elf devos.iso
	rm -rf isodir

run: devos.iso
	@echo "=> Starting DevOS Search Proxy in the background..."
	@python3 proxy.py > proxy.log 2>&1 & echo $$! > proxy.pid
	@echo "=> Starting QEMU with RTL8139 networking..."
	@sh -c "qemu-system-i386 \
	  -cdrom devos.iso \
	  -m 256M \
	  -vga std \
	  -serial stdio \
	  -netdev user,id=n0 \
	  -device rtl8139,netdev=n0" ; \
	  echo "=> Shutting down DevOS Proxy..." ; \
	  kill `cat proxy.pid` 2>/dev/null || true ; \
	  rm -f proxy.pid

.PHONY: all clean run
