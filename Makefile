# StuntOS. `make run` to boot it, `make test` to check it, `make web` for the browser version.
.DEFAULT_GOAL=build/stuntos.elf
CC=gcc
BASE=-m32 -g -std=gnu11 -Os -Wall -Wextra -Wno-misleading-indentation -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -fcf-protection=none -fno-tree-loop-distribute-patterns -Iinclude -MMD
KFLAGS=$(BASE) -march=i686 -mgeneral-regs-only
UFLAGS=$(BASE) -O2 -march=pentium4 -mfpmath=sse -mstackrealign -ffunction-sections -fdata-sections
LD=ld -m elf_i386
PROGS=init dock term sh box ray pong chip8 chess digits sysmon tests
KOBJ=$(addprefix build/k/,boot.o trap_s.o main.o mem.o proc.o trap.o sys.o fs.o dev.o win.o lib.o)
QEMU=qemu-system-i386 -m 128 -kernel build/stuntos.elf -vga std -no-reboot

build/stuntos.elf: $(KOBJ) kernel/kernel.ld
	$(LD) -T kernel/kernel.ld -o $@ $(KOBJ)
build/k/boot.o: kernel/boot.S build/initrd.tar | build/k
	$(CC) -m32 -c $< -o $@
build/k/trap_s.o: kernel/trap.S | build/k
	$(CC) -m32 -c $< -o $@
build/k/lib.o: include/lib.c | build/k
	$(CC) $(KFLAGS) -c $< -o $@
build/k/%.o: kernel/%.c | build/k
	$(CC) $(KFLAGS) -c $< -o $@
build/u/lib.o: include/lib.c | build/u
	$(CC) $(UFLAGS) -c $< -o $@
build/u/%.o: user/%.c | build/u
	$(CC) $(UFLAGS) -c $< -o $@
build/root/bin/%: build/u/%.o build/u/libc.o build/u/lib.o user/user.ld | build/root/bin
	$(LD) --gc-sections -z max-page-size=4096 -s -T user/user.ld -o $@ $< build/u/libc.o build/u/lib.o
build/initrd.tar: $(addprefix build/root/bin/,$(PROGS)) assets/readme.txt assets/catch.ch8
	mkdir -p build/root/roms build/root/tmp; cp assets/readme.txt build/root/readme; cp assets/catch.ch8 assets/catch.asm build/root/roms/
	tar --format=ustar --owner=0 --group=0 --mtime=@0 --sort=name -cf $@ -C build/root .
assets/catch.ch8: assets/catch.asm tools/chip8asm.py
	python3 tools/chip8asm.py $< $@
build/k build/u build/root/bin:
	mkdir -p $@
run: build/stuntos.elf
	$(QEMU) -serial stdio
debug: build/stuntos.elf   # then: gdb build/stuntos.elf -ex 'target remote :1234'
	$(QEMU) -serial stdio -s -S
test: build/stuntos.elf build/perft
	build/perft
	timeout 40 $(QEMU) -display none -serial stdio -append test -device isa-debug-exit,iobase=0xf4,iosize=4 | tee build/test.log; grep -q 'RESULT: PASS' build/test.log
build/perft: tools/perft.c user/engine.h
	gcc -O2 -o $@ $<
clean:
	rm -rf build
# Browser version: the same kernel image inside the v86 emulator. Binaries travel as base64 text.
web: build/stuntos.elf
	mkdir -p build/web; cp web/index.html web/libv86.js build/web/
	strip -o build/kernel.bin build/stuntos.elf
	for f in build/kernel.bin web/v86.wasm web/seabios.bin web/vgabios.bin; do base64 -w0 $$f > build/web/$$(basename $$f).txt; done
	python3 tools/webfigs.py
	@echo "serve it with: python3 -m http.server -d build/web"
.PHONY: run debug test clean web
.SECONDARY:
-include $(wildcard build/*/*.d)
