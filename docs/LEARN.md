# Learning StuntOS

Having this repo impresses nobody for long. Being able to change it, and explain it at a whiteboard, does.
Work through the stages in order. Each has something to read, something to break and something to build.
Run `make test` after every change.

## 1. Boot and interrupts

**Read:** `kernel/boot.S`, `kernel/main.c`, `kernel/trap.S`, `trap()` in `kernel/trap.c`.

**Explain out loud:** why must paging map the kernel at two addresses for a moment? What does the CPU push on
the stack when a timer fires in user mode, and how does it know which stack to use?

**Break it:** in `trap.c`, delete the line that writes `0x20` to port `0x20`. Predict what stops working, then boot.

**Build:** a `SYS_random` system call. You will touch `abi.h`, `sys.c` and `libc.h`.

## 2. Memory

**Read:** `kernel/mem.c`, above all `vm_fork` and `vm_fault`.

**Explain:** walk address `0x00401234` through the two table levels by hand. Why does `vm_fork` reload `cr3`?

**Break it:** remove the last `lcr3(V2P(src))` line in `vm_fork` and run the tests. Whether anything fails depends on what the
TLB still holds. Work out why that makes this class of bug nasty.

**Build:** a guard so a program can ask how many of its pages are shared copy-on-write, shown as a `ps` column.

## 3. Processes

**Read:** `kernel/proc.c`. `swtch` in `trap.S` is 13 instructions and is the heart of the system.

**Explain:** `schedule()` is called by one process and returns in another. How? Where does a brand-new
process "return" to? Why can a process not free its own kernel stack?

**Break it:** set the boost limit in `pick()` from 8 to 1000000, then write a program
that starves the path tracer: two processes bouncing one byte between two pipes will do it.

**Build:** priorities. Add a `nice` command and make the monitor show the effect on CPU share.

**A real bug from building this:** the compositor thread was once a child of `init`. Killing init's children marked
it killed, `sleep_on` then returned at once for ever, and the machine hung inside the kernel. Read `kthread()`
and `sleep_on()` and trace why. It is a good interview story because you can show the one-line fix.

## Interlude: how a one-byte write took down the kernel

All 25 of the original tests passed while this bug was in `file_write` (`kernel/fs.c`). Files from the boot image
have a size but no capacity, because their bytes are borrowed from the kernel image. The first write made a buffer
big enough for the *write*, then copied the whole *old file* into it. Writing one byte to `/bin/ray` overran the
kernel heap and panicked the machine.

Find the `while (cap < ...)` loop, undo the fix, and run `make test` to see which test catches it. The lesson is that
tests check what you thought of; this was found by someone setting out to attack the kernel.

## 4. Files and pipes

**Read:** `kernel/fs.c`, then `run()` and `child()` in `user/sh.c`.

**Explain:** in `a | b`, what goes wrong if the shell forgets to close its copy of the write end?

**Break it:** do exactly that, and watch `cat /readme | wc` hang.

**Build (hard):** a disk. Write an ATA PIO driver, give QEMU a `-drive`, and make files survive a reboot.
This is the biggest missing piece, and the best one to be able to call your own.

## 5. Windows and apps

**Read:** `damage()`, `compose()` and `win_mouse()` in `kernel/win.c`, then `user/pong.c`.

**Build:** Snake or Tetris. `pong.c` is the template. Add your program's name to `PROGS` in
the Makefile so it gets built, and run it by name from the terminal. Then write a CHIP-8 game in
`assets/` and copy its ROM next to `catch.ch8` in the Makefile's `initrd.tar` rule.

## Bigger projects from here

1. The disk driver and a real on-disk filesystem.
2. Networking: an RTL8139 or virtio driver, then ARP, IP, UDP, and `ping`.
3. Multiple CPUs. The "kernel runs with interrupts off" rule stops being enough, so you will need locks.
4. Moving the window manager out of the kernel into a normal process.

## Good companions

*Operating Systems: Three Easy Pieces* (free online), MIT's xv6 book and source (the closest cousin to this
kernel), and the OSDev wiki.

## Talking about it honestly

Say it was built with Claude. Then describe the parts you changed: "I added a disk driver, and here is the bug
that took me two days" beats any claim to have typed every line, and it survives follow-up questions.
