// Device drivers: serial port, framebuffer, keyboard, mouse, clock.
#include "kernel.h"
#define COM1 0x3F8
u32 *fb;
void serial_init(void) {
    outb(COM1 + 1, 0);
    outb(COM1 + 3, 0x80);
    outb(COM1, 1);
    outb(COM1 + 1, 0);
    outb(COM1 + 3, 3);
    outb(COM1 + 2, 0xC7);
}
void serial_write(const char *s, u32 n) {
    while (n--) {
        for (int k = 0; k < 100000 && !(inb(COM1 + 5) & 0x20); k++)
            ;
        outb(COM1, *s++);
    }
}
void printk(const char *f, ...) {
    char b[256];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(b, 256, f, a);
    va_end(a);
    serial_write(b, n > 255 ? 255 : n);
}
void draw_text(u32 *px, int stride, int x, int y, const char *s, u32 col);
void panic(const char *f, ...) {
    char b[256];
    va_list a;
    va_start(a, f);
    vsnprintf(b, 256, f, a);
    va_end(a);
    asm volatile("cli");
    printk("KERNEL PANIC: %s\n", b);
    if (fb) {
        for (int i = 0; i < SCREEN_W * 120; i++)
            fb[i] = 0x9B1C31;
        draw_text(fb, SCREEN_W, 24, 32, "Kernel panic. This one is our own bug.", 0xFFFFFF);
        draw_text(fb, SCREEN_W, 24, 60, b, 0xFFFFFF);
    }
    outb(0xF4, 1);
    for (;;)
        asm volatile("hlt");
}
void poweroff(void) {
    outw(0x604, 0x2000);
    outb(0xF4, 0);
    asm volatile("cli");
    for (;;)
        asm volatile("hlt");
}

// ---- graphics: ask the (emulated) Bochs VGA card for 1024x768x32, find its memory via PCI ----
static u32 pci(u32 bus, u32 dev, u32 fn, u32 reg) {
    outl(0xCF8, 0x80000000 | bus << 16 | dev << 11 | fn << 8 | reg);
    return inl(0xCFC);
}
static void vbe(u16 i, u16 v) {
    outw(0x1CE, i);
    outw(0x1CF, v);
}
void fb_init(void) {
    u32 pa = 0;
    for (u32 d = 0; d < 32 && !pa; d++)
        if (pci(0, d, 0, 0) != 0xFFFFFFFF && pci(0, d, 0, 8) >> 24 == 3) pa = pci(0, d, 0, 0x10) & ~15;
    if (!pa) panic("no graphics card found");
    for (u32 i = 0; i < 4; i++)
        kpgdir[(FBVIRT >> 22) + i] = ((pa & ~0x3FFFFF) + i * 0x400000) | PTE_P | PTE_W | PTE_PS;
    vbe(4, 0);
    vbe(1, SCREEN_W);
    vbe(2, SCREEN_H);
    vbe(3, 32);
    vbe(6, SCREEN_W);
    vbe(8, 0);
    vbe(9, 0);
    vbe(4, 0x41);
    fb = (u32 *)(FBVIRT + (pa & 0x3FFFFF));
    printk("fb: %dx%d at physical %x\n", SCREEN_W, SCREEN_H, pa);
}

// ---- keyboard ----
static const char lower[] = "\0\033"
                            "1234567890-=\b\tqwertyuiop[]\n\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
static const char upper[] = "\0\033"
                            "!@#$%^&*()_+\b\tQWERTYUIOP{}\n\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
void kbd_irq(void) {
    static int ext, shift, ctrl, caps;
    static u8 held[256];
    u8 st = inb(0x64);
    if (!(st & 1) || (st & 0x20)) return;
    u8 c = inb(0x60);
    if (c == 0xE0) {
        ext = 1;
        return;
    }
    int down = !(c & 0x80), k = 0;
    c &= 0x7F;
    if (ext) {
        switch (c) {
        case 0x48: k = KEY_UP; break;
        case 0x50: k = KEY_DOWN; break;
        case 0x4B: k = KEY_LEFT; break;
        case 0x4D: k = KEY_RIGHT; break;
        case 0x47: k = KEY_HOME; break;
        case 0x4F: k = KEY_END; break;
        case 0x53: k = KEY_DEL; break;
        case 0x49: k = KEY_PGUP; break;
        case 0x51: k = KEY_PGDN; break;
        case 0x1C: k = '\n'; break;
        case 0x35: k = '/'; break;
        case 0x1D: ctrl = down; break;
        }
        ext = 0;
        if (k) win_key(k, down);
        return;
    }
    if (c == 0x2A || c == 0x36) {
        shift = down;
        return;
    }
    if (c == 0x1D) {
        ctrl = down;
        return;
    }
    if (c == 0x3A) {
        if (down) caps ^= 1;
        return;
    }
    if (c >= sizeof lower) return;
    if (!down) {
        if (held[c]) win_key(held[c], 0);
        held[c] = 0;
        return;
    }  // release whatever this key produced when pressed
    k = shift ? upper[c] : lower[c];
    if (caps && ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z'))) k ^= 32;
    if (ctrl && k >= 'a' && k <= 'z') k -= 96;
    if (k) {
        held[c] = k;
        win_key(k, 1);
    }
}

// ---- mouse: PS/2, plus the VMware "absolute pointer" port that QEMU and v86 both emulate ----
static int absmouse;
static u32 vmw(u32 cmd, u32 *b, u32 *c) {
    u32 a = 0x564D5868, d = 0x5658;
    asm volatile("inl %%dx,%%eax" : "+a"(a), "+b"(*b), "+c"(cmd), "+d"(d));
    *c = cmd;
    return a;
}
static void w8042(u8 c) {
    for (int i = 0; i < 100000 && (inb(0x64) & 2); i++)
        ;
    outb(0x64, c);
}
static void d8042(u8 c) {
    for (int i = 0; i < 100000 && (inb(0x64) & 2); i++)
        ;
    outb(0x60, c);
}
static u8 r8042(void) {
    for (int i = 0; i < 100000 && !(inb(0x64) & 1); i++)
        ;
    return inb(0x60);
}
void dev_init(void) {
    while (inb(0x64) & 1)
        inb(0x60);
    w8042(0xA8);
    w8042(0x20);
    u8 cfg = r8042();
    w8042(0x60);
    d8042((cfg | 3) & ~0x30);
    w8042(0xD4);
    d8042(0xF6);
    r8042();
    w8042(0xD4);
    d8042(0xF4);
    r8042();
    u32 b = 0, c;
    b = ~0u;
    vmw(10, &b, &c);
    if (b == 0x564D5868) {
        b = 0x45414552;
        vmw(41, &b, &c);
        b = 0;
        u32 s = vmw(40, &b, &c);
        if ((s & 0xFFFF) && (s >> 16) != 0xFFFF) {
            b = 1;
            if (vmw(39, &b, &c) == 0x3442554A) {
                b = 0x53424152;
                vmw(41, &b, &c);
                absmouse = 1;
            }
        }
    }
    printk("mouse: %s\n", absmouse ? "absolute (vmware port)" : "ps/2");
}
void mouse_irq(void) {
    static u8 pk[3];
    static int n;
    u8 st = inb(0x64);
    if ((st & 0x21) != 0x21) return;
    u8 v = inb(0x60);
    if (absmouse) {
        for (int k = 0; k < 32; k++) {
            u32 b = 0, c, d;
            u32 s = vmw(40, &b, &c);
            if ((s >> 16) == 0xFFFF || (s & 0xFFFF) < 4) return;
            u32 a = 0x564D5868;
            b = 4;
            c = 39;
            d = 0x5658;
            asm volatile("inl %%dx,%%eax" : "+a"(a), "+b"(b), "+c"(c), "+d"(d));
            int bt = (a & 0x20 ? 1 : 0) | (a & 0x10 ? 2 : 0);
            if (a & 0x10000)
                win_mouse_rel((s32)b, -(s32)c, bt);
            else
                win_mouse((b & 0xFFFF) * SCREEN_W >> 16, (c & 0xFFFF) * SCREEN_H >> 16, bt);
        }
        return;
    }
    if (n == 0 && !(v & 8)) return;  // lost sync: first byte always has bit 3 set
    pk[n++] = v;
    if (n < 3) return;
    n = 0;
    int dx = pk[1] - ((pk[0] & 0x10) ? 256 : 0), dy = pk[2] - ((pk[0] & 0x20) ? 256 : 0);
    win_mouse_rel(dx, -dy, pk[0] & 3);
}
static u8 cmos(u8 r) {
    outb(0x70, r);
    return inb(0x71);
}
void read_rtc(struct rtc *t) {
    u8 s = cmos(0), m = cmos(2), h = cmos(4), b = cmos(11);
    int pm = h & 0x80;
    h &= 0x7F;
    if (!(b & 4)) {
        s = (s & 15) + (s >> 4) * 10;
        m = (m & 15) + (m >> 4) * 10;
        h = (h & 15) + (h >> 4) * 10;
    }
    if (!(b & 2)) {
        h %= 12;
        if (pm) h += 12;
    }
    t->sec = s;
    t->min = m;
    t->hour = h;
}
