TARGET  ?= x86_64-elf
CC      := $(TARGET)-gcc
LD      := $(TARGET)-ld
NASM    := nasm
QEMU    := qemu-system-x86_64
GRUB_MKRESCUE := grub-mkrescue
GRUB_PLATFORM_DIR ?=
MFORMAT ?= mformat
MCOPY   ?= mcopy

CFLAGS  := -ffreestanding -O2 -Wall -Wextra -mno-red-zone \
           -mno-mmx -mno-sse -mno-sse2 -mno-avx \
           -nostdlib -nostdinc -fno-builtin \
           -fno-stack-protector -fno-pic -mcmodel=large \
           -I./include -I./user/libc -std=c17 -g

LDFLAGS := -nostdlib -n -T linker.ld
NASMFLAGS := -f elf64 -F dwarf -g

KERNEL_OBJS := \
    boot/boot.o \
    acpi/acpi.o \
    arch/x86_64/apic.o arch/x86_64/apic_timer.o \
    arch/x86_64/context_switch.o \
    arch/x86_64/gdt.o arch/x86_64/idt.o arch/x86_64/idt_asm.o \
    arch/x86_64/ioapic.o \
    arch/x86_64/pic.o arch/x86_64/stack_asm.o \
    arch/x86_64/syscall.o arch/x86_64/syscall_asm.o \
    arch/x86_64/tss.o arch/x86_64/user_asm.o \
    arch/x86_64/smp.o arch/x86_64/smp_trampoline_bin.o \
    drivers/keyboard.o \
    fs/vfs.o fs/ramfs.o fs/pipe.o \
    kernel/elf.o kernel/init.o kernel/multiboot.o \
    kernel/panic.o kernel/printk.o kernel/process.o \
    kernel/device.o kernel/buf.o kernel/mutex.o \
    mm/pmm.o mm/slab.o mm/vmm.o mm/swap.o \
    sched/sched.o sched/thread.o \
    time/timer.o \
    lib/string.o lib/gfx3d.o \
    kernel/pci.o \
    kernel/block.o \
    drivers/ahci.o \
    fs/fat32.o fs/ext2.o \
    net/net.o net/tcp.o \
    drivers/net/rtl8139.o \
    drivers/net/e1000.o \
    video/fb.o video/gfx.o video/wm.o video/term.o \
    drivers/input/mouse.o \
    drivers/usb/uhci.o drivers/usb/usb.o drivers/usb/hid.o drivers/usb/storage.o \
    drivers/storage/nvme.o \
    drivers/audio/hda.o \
    kernel/pty.o kernel/tty.o \
    crypto/aes.o crypto/sha256.o \
    fs/cache.o kernel/compat.o \
    arch/x86_64/tlb.o \
    net/socket.o

USER_OBJS := \
    user/libc/syscall.o \
    user/libc/stdio.o \
    user/libc/string.o \
    user/libc/stdlib.o \
    user/sh/main.o \
    user/ls.o user/cat.o user/dashboard.o user/sh/cc.o user/cube3d.o user/matrix.o user/top.o user/dmesg.o user/sysinfo.o user/install.o

.PHONY: all clean iso run debug

all: aegis64.bin init.elf ls.elf cat.elf dashboard.elf cc.elf cube3d.elf matrix.elf top.elf dmesg.elf sysinfo.elf install.elf

aegis64.bin: $(KERNEL_OBJS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJS)

init.elf: $(USER_OBJS) user/user.ld
	$(LD) -nostdlib -n -T user/user.ld -o $@ user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o user/sh/main.o

ls.elf: user/ls.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

cat.elf: user/cat.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

dashboard.elf: user/dashboard.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

cc.elf: user/sh/cc.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

cube3d.elf: user/cube3d.o lib/gfx3d.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

matrix.elf: user/matrix.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

top.elf: user/top.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

dmesg.elf: user/dmesg.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

sysinfo.elf: user/sysinfo.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

install.elf: user/install.o user/libc/syscall.o user/libc/stdio.o user/libc/string.o user/libc/stdlib.o
	$(LD) -nostdlib -n -T user/user.ld -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.asm
	$(NASM) $(NASMFLAGS) $< -o $@

arch/x86_64/smp_trampoline.bin: arch/x86_64/smp_trampoline.asm
	$(NASM) -f bin $< -o $@

arch/x86_64/smp_trampoline_bin.o: arch/x86_64/smp_trampoline_bin.asm arch/x86_64/smp_trampoline.bin
	$(NASM) $(NASMFLAGS) $< -o $@

iso: aegis64.bin init.elf grub.cfg
	mkdir -p iso/boot/grub
	cp aegis64.bin iso/boot/aegis64.bin
	cp init.elf iso/boot/init.elf
	cp grub.cfg iso/boot/grub/grub.cfg
	if [ -n "$(GRUB_PLATFORM_DIR)" ]; then \
		$(GRUB_MKRESCUE) -d "$(GRUB_PLATFORM_DIR)" -o aegis64.iso iso; \
	else \
		$(GRUB_MKRESCUE) -o aegis64.iso iso; \
	fi

disk.img: init.elf ls.elf cat.elf dashboard.elf cc.elf matrix.elf top.elf dmesg.elf sysinfo.elf install.elf
	@command -v $(MFORMAT) >/dev/null 2>&1 || { echo "error: mtools is required for disk.img (missing $(MFORMAT)); install it with: sudo apt install mtools"; exit 127; }
	@command -v $(MCOPY) >/dev/null 2>&1 || { echo "error: mtools is required for disk.img (missing $(MCOPY)); install it with: sudo apt install mtools"; exit 127; }
	dd if=/dev/zero of=disk.img bs=1M count=64
	$(MFORMAT) -i disk.img -F -v AEGIS64 ::
	$(MCOPY) -i disk.img init.elf ::/INIT.ELF
	$(MCOPY) -i disk.img ls.elf ::/LS.ELF
	$(MCOPY) -i disk.img cat.elf ::/CAT.ELF
	$(MCOPY) -i disk.img dashboard.elf ::/DASH.ELF
	$(MCOPY) -i disk.img cc.elf ::/CC.ELF
	$(MCOPY) -i disk.img matrix.elf ::/MATRIX.ELF
	$(MCOPY) -i disk.img top.elf ::/TOP.ELF
	$(MCOPY) -i disk.img dmesg.elf ::/DMESG.ELF
	$(MCOPY) -i disk.img sysinfo.elf ::/INFO.ELF
	$(MCOPY) -i disk.img install.elf ::/INSTALL.ELF

run: iso disk.img
	$(QEMU) -cdrom aegis64.iso \
		-drive id=disk,file=disk.img,format=raw,if=none \
		-device ahci,id=ahci \
		-device ide-hd,drive=disk,bus=ahci.0 \
		-m 2G -smp 4 -serial stdio -display none

debug: iso disk.img
	$(QEMU) -cdrom aegis64.iso \
		-drive id=disk,file=disk.img,format=raw,if=none \
		-device ahci,id=ahci \
		-device ide-hd,drive=disk,bus=ahci.0 \
		-m 2G -smp 4 -serial stdio -s -S

clean:
	rm -rf $(KERNEL_OBJS) $(USER_OBJS) aegis64.bin init.elf aegis64.iso iso disk.img arch/x86_64/smp_trampoline.bin
