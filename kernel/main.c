#include "kernel.h"
void kmain(u32 magic, u32 mbpa) {
    serial_init();
    printk("\nStuntOS booting\n");
    if (magic != 0x2BADB002) panic("not started by a multiboot loader");
    struct {
        u32 flags, lo, hi, boot, cmd;
    } *mb = P2V(mbpa);
    int test = (mb->flags & 4) && strstr(P2V(mb->cmd), "test") != NULL;
    mem_init((void *)mb);
    printk("mem: %d MB, %d KB used by the kernel\n", pages_total / 256, (pages_total - pages_free) * 4);
    proc_init();
    fs_init();
    fb_init();
    trap_init();
    for (int i = 0; i < 768; i++)
        kpgdir[i] = 0;  // drop the temporary low mapping: null pointers now fault
    lcr3(V2P(kpgdir));
    dev_init();
    user_init(test ? "/bin/tests" : "/bin/init");
    win_init();
    printk("up: entering user mode\n");
    for (;;) {
        schedule();
        asm volatile("sti; hlt; cli");
    }  // the idle process
}
