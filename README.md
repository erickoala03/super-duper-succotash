# StuntOS

A 32-bit x86 operating system written from scratch: kernel, C library, shell, window system and apps.
It boots in QEMU and, unchanged, in a browser tab. Written with Claude, December 2026.

**Kernel:** paging with copy-on-write `fork` and on-demand memory, preemptive scheduling, ring 3 isolation,
32 system calls, pipes, an in-memory filesystem, drivers for keyboard, mouse, timer, serial and
framebuffer, and a compositing window manager.

**Programs:** terminal, shell with pipes and redirection, about 20 small commands, path tracer, chess engine,
handwritten digit recogniser, CHIP-8 emulator with its own game, Pong, system monitor.

## Run it

On Ubuntu or Debian (or WSL):

```bash
sudo apt install build-essential gcc-multilib qemu-system-x86 python3 gdb
```
```bash
make run
```

`make test` runs 36 kernel tests plus chess move-generator checks against published node counts.
`make web` builds the browser version into `build/web`. `make debug` waits for gdb on port 1234.

## Where things are

| Path | What |
|---|---|
| `kernel/boot.S`, `trap.S` | first instructions, interrupt entry, context switch |
| `kernel/mem.c` | physical pages, heap, page tables, page faults |
| `kernel/proc.c` | fork, exec, wait, scheduler |
| `kernel/trap.c`, `sys.c` | interrupts and system calls |
| `kernel/fs.c`, `dev.c`, `win.c` | files and pipes, drivers, windows |
| `include/abi.h` | the contract between kernel and programs |
| `user/` | C library and every program |
| `docs/LEARN.md` | **start here to understand it** |

## What it does not do

Needs 16 MB of RAM. No disk driver (files vanish on reboot), no network, one CPU, no signals, users or permissions.
Tested in QEMU and v86 only, never on a physical PC; it needs a Bochs-compatible graphics card.

## Not ours

v86 emulator (BSD), SeaBIOS and its VGA BIOS (LGPL, https://www.seabios.org), used only by the browser
version. JetBrains Mono (OFL) and DejaVu Sans glyphs (Bitstream Vera), rasterised into headers. The digit
network is trained on "Optical Recognition of Handwritten Digits" by E. Alpaydin and C. Kaynak (UCI Machine
Learning Repository, CC BY 4.0). Licence texts are in `docs/licenses`.
