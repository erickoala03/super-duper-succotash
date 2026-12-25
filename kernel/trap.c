// CPU tables (GDT, IDT, TSS), interrupt controller, and the one function every interrupt lands in.
#include "kernel.h"
extern u32 vectors[256];
volatile u32 ticks, idle_ticks, irqs, killed_count, syscalls;
static u64 gdt[6], idt[256];
static struct {
    u32 link, esp0, ss0, rest[22];
    u16 trap, iomap;
} __attribute__((packed)) tss;
static u64 seg(u32 base, u32 lim, u32 access, u32 fl) {
    return (lim & 0xFFFF) | ((u64)(base & 0xFFFFFF) << 16) | ((u64)access << 40) |
           ((u64)(lim >> 16 & 15) << 48) | ((u64)fl << 52) | ((u64)(base >> 24) << 56);
}
void set_esp0(u32 v) {
    tss.esp0 = v;
}  // the stack the CPU switches to when user code is interrupted
void trap_init(void) {
    gdt[1] = seg(0, 0xFFFFF, 0x9A, 0xC);
    gdt[2] = seg(0, 0xFFFFF, 0x92, 0xC);  // kernel code / data
    gdt[3] = seg(0, 0xFFFFF, 0xFA, 0xC);
    gdt[4] = seg(0, 0xFFFFF, 0xF2, 0xC);  // user code / data (ring 3)
    tss.ss0 = 0x10;
    tss.iomap = sizeof tss;
    gdt[5] = seg((u32)&tss, sizeof tss - 1, 0x89, 0);
    for (int i = 0; i < 256; i++) {
        u32 v = vectors[i];
        idt[i] =
            (v & 0xFFFF) | (0x08u << 16) | ((u64)(i == 0x80 ? 0xEE : 0x8E) << 40) | ((u64)(v >> 16) << 48);
    }
    struct {
        u16 l;
        u32 b;
    } __attribute__((packed)) g = {sizeof gdt - 1, (u32)gdt}, d = {sizeof idt - 1, (u32)idt};
    asm volatile("lgdt %0; ljmp $8,$1f; 1: mov %1,%%ds; mov %1,%%es; mov %1,%%fs; mov %1,%%gs; mov %1,%%ss; "
                 "lidt %2; ltr %w3" ::"m"(g),
                 "r"(0x10), "m"(d), "r"(0x28)
                 : "memory");
    // Legacy PICs: move IRQ 0-15 to vectors 32-47, unmask timer, keyboard, cascade, mouse.
    outb(0x20, 0x11);
    outb(0xA0, 0x11);
    outb(0x21, 32);
    outb(0xA1, 40);
    outb(0x21, 4);
    outb(0xA1, 2);
    outb(0x21, 1);
    outb(0xA1, 1);
    outb(0x21, 0xF8);
    outb(0xA1, 0xEF);
    u32 div = 1193182 / HZ;
    outb(0x43, 0x34);
    outb(0x40, div & 255);
    outb(0x40, div >> 8);
}
static const char *const names[] = {"divide error",
                                    "debug",
                                    "nmi",
                                    "breakpoint",
                                    "overflow",
                                    "bounds",
                                    "illegal instruction",
                                    "no fpu",
                                    "double fault",
                                    "",
                                    "bad tss",
                                    "bad segment",
                                    "bad stack",
                                    "general protection fault",
                                    "page fault",
                                    "",
                                    "fpu error",
                                    "alignment",
                                    "machine check",
                                    "simd error"};
void trap(struct regs *r) {
    int user = (r->cs & 3) == 3;
    if (r->vec == 0x80) {
        cur->tf = r;
        syscalls++;
        syscall(r);
    } else if (r->vec >= 32 && r->vec < 48) {
        int irq = r->vec - 32;
        irqs++;
        if (irq == 0) {
            ticks++;
            if (cur == procs)
                idle_ticks++;
            else
                cur->ticks++;
            wake_timers();
        }
        if (irq == 1) kbd_irq();
        if (irq == 12) mouse_irq();
        if (irq >= 8) outb(0xA0, 0x20);
        outb(0x20, 0x20);
        if (user && !cur->killed)
            schedule();  // preemption: every interrupt from user mode may switch process
    } else {
        u32 cr2 = rcr2();
        int fault = r->vec == 14 ? vm_fault(cur, cr2, r->err & 2) : -1, oom = fault == -2;
        if (oom && user && out_of_memory() == 0) {
            // somebody else is paying for it: return and let the instruction try again
        } else if (fault == 0 && (user || cur->pgdir)) {
            if (!user) return;
        } else if (oom && user && cur->killed) {
            // killed while waiting for memory: handled below
        } else {
            const char *n = oom ? "out of memory" : r->vec < 20 ? names[r->vec] : "unexpected interrupt";
            if (!user) panic("%s in kernel, eip=%x cr2=%x err=%x pid=%d", n, r->eip, cr2, r->err, cur->pid);
            printk("[kernel] pid %d (%s): %s at eip=%x, address %x. Process killed.\n", cur->pid, cur->name,
                   n, r->eip, r->vec == 14 ? cr2 : 0);
            killed_count++;
            if (oom) do_exit(EXIT_NOMEM);
            do_exit(r->vec == 14 ? EXIT_SEGFAULT : 128 + r->vec);
        }
    }
    if (user && cur->killed) do_exit(cur->killed);
}
