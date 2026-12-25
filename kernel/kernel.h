#pragma once
#include "lib.h"
// ---- memory layout -------------------------------------------------------
// 0x00400000  user program (ELF), heap grows up after it
// 0x40000000  shared window pixel buffers (one 4 MB slot per window)
// 0xB0000000  top of the user stack, grows down on demand
// 0xC0000000  all physical memory, direct-mapped (kernel lives at +1 MB)
// 0xE0000000  the graphics card's framebuffer
#define KBASE 0xC0000000u
#define FBVIRT 0xE0000000u
#define MAXPHYS 0x20000000u
#define UWIN 0x40000000u
#define USTACK 0xB0000000u
#define USTACK_MAX 0x100000u
#define PGSIZE 4096u
#define PGUP(x) (((u32)(x) + PGSIZE - 1) & ~(PGSIZE - 1))
#define PGDOWN(x) ((u32)(x) & ~(PGSIZE - 1))
#define P2V(p) ((void *)((u32)(p) + KBASE))
#define V2P(v) ((u32)(v) - KBASE)
// page table entry bits; the CPU ignores bits 9-11, so we use them for our own notes
enum { PTE_P = 1, PTE_W = 2, PTE_U = 4, PTE_PS = 0x80, PTE_SHARED = 0x200, PTE_COW = 0x400 };

static inline void outb(u16 p, u8 v) {
    asm volatile("outb %0,%1" ::"a"(v), "Nd"(p));
}
static inline void outw(u16 p, u16 v) {
    asm volatile("outw %0,%1" ::"a"(v), "Nd"(p));
}
static inline void outl(u16 p, u32 v) {
    asm volatile("outl %0,%1" ::"a"(v), "Nd"(p));
}
static inline u8 inb(u16 p) {
    u8 v;
    asm volatile("inb %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}
static inline u32 inl(u16 p) {
    u32 v;
    asm volatile("inl %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}
static inline void lcr3(u32 v) {
    asm volatile("mov %0,%%cr3" ::"r"(v) : "memory");
}
static inline u32 rcr2(void) {
    u32 v;
    asm volatile("mov %%cr2,%0" : "=r"(v));
    return v;
}
static inline void invlpg(u32 v) {
    asm volatile("invlpg (%0)" ::"r"(v) : "memory");
}

// What trap.S leaves on the kernel stack: every register of the interrupted code.
struct regs {
    u32 gs, fs, es, ds, edi, esi, ebp, esp0, ebx, edx, ecx, eax, vec, err, eip, cs, eflags, esp, ss;
};

// ---- mem.c ----
struct mbinfo;
void mem_init(struct mbinfo *);
u32 palloc(void);
u32 palloc_n(u32 n);
void pfree(u32 pa);
void pref(u32 pa);
void *kmalloc(u32 n);
void kfree(void *);
extern u32 pages_total, pages_free, cow_faults, demand_faults;
extern u32 kpgdir[];
struct proc;
u32 *vm_new(void);
void vm_free(u32 *);
u32 *vm_fork(u32 *);
int vm_map(u32 *pd, u32 va, u32 pa, u32 fl);
int vm_fault(struct proc *, u32 va, int write);
u32 vm_count(u32 *);
int user_ok(u32 addr, u32 len, int write);  // validate + fault in a user buffer
int user_str(char *dst, u32 uaddr, u32 cap);

// ---- fs.c ----
struct inode {
    char name[28];
    u32 type, size, cap;
    u8 *data;
    int refs, linked, borrowed;
    struct inode *parent, *child, *next;
};
struct pipe {
    u8 buf[2048];
    u32 r, w;
    int readers, writers, eof;  // eof: a zero-byte write, i.e. Ctrl-D
};
struct file {
    int refs, flags;
    u32 off;
    struct inode *ino;
    struct pipe *pipe;
};
void fs_init(void);
struct inode *fs_lookup(struct inode *cwd, const char *path);
struct file *fs_open(struct inode *cwd, const char *path, int fl);
struct file *file_dup(struct file *);
void file_close(struct file *);
int file_read(struct file *, u8 *, u32);
int file_write(struct file *, const u8 *, u32);
int file_ready(struct file *);
int pipe_new(struct file **r, struct file **w);
int fs_mkdir(struct inode *, const char *);
int fs_unlink(struct inode *, const char *);
extern struct inode *fs_root;

// ---- proc.c ----
#define NPROC 64
#define NFD 16
struct proc {
    u8 fx[512];
    int pid, state, killed, status;
    struct proc *parent;
    u32 *pgdir;
    u8 *kstack;
    u32 *ctx;
    struct regs *tf;
    u32 heap, brk, ticks, wake;
    void *chan;
    struct pipe *poll;  // pipe watched by win_wait(), if any
    int boost;
    struct file *fd[NFD];
    struct inode *cwd;
    char name[20];
} __attribute__((aligned(16)));
extern struct proc procs[NPROC], *cur, *init;
extern u32 switches;
void proc_init(void);
struct proc *kthread(const char *, void (*)(void));
void user_init(const char *path);
void schedule(void);
int sleep_on(void *chan, u32 ticks);
void wakeup(void *chan);
void wake_pollers(struct pipe *);  // processes in win_wait() on this pipe
void wake_timers(void);
int do_fork(void);
int do_exec(const char *path, int argc, char *args, u32 len);
int do_wait(int *st);
void do_exit(int st) __attribute__((noreturn));
int do_kill(int pid);
int out_of_memory(void);
int do_killtree(int pid);

// ---- trap.c / sys.c ----
extern volatile u32 ticks, idle_ticks, irqs, killed_count, syscalls;
void trap_init(void);
void set_esp0(u32);
void syscall(struct regs *);

// ---- dev.c ----
void serial_init(void);
void printk(const char *, ...) __attribute__((format(printf, 1, 2)));
void serial_write(const char *, u32);
void panic(const char *, ...) __attribute__((noreturn));
void dev_init(void);
void fb_init(void);
void kbd_irq(void);
void mouse_irq(void);
void read_rtc(struct rtc *);
void poweroff(void);
extern u32 *fb;

// ---- win.c ----
void win_init(void);
int win_create(int w, int h, int x, int y, int flags, const char *title, u32 *uaddr);
int win_present(int id, int x, int y, int w, int h);
int win_poll(int id, struct event *);
int win_pending(struct proc *);
void win_exit(struct proc *);
void win_key(int key, int down);
void win_mouse(int x, int y, int buttons);
void win_mouse_rel(int dx, int dy, int b);
