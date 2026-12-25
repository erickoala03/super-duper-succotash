// Processes and the scheduler.
// Locking rule: the kernel always runs with interrupts off (except the idle loop's hlt), so kernel
// code is never preempted. Only user code is. On one CPU that makes every syscall atomic, except where it sleeps.
#include "kernel.h"
struct proc procs[NPROC], *cur = &procs[0];
u32 switches;
static int nextpid = 1, rr;
struct proc *init;
extern void swtch(u32 **, u32 *);
extern char trapret[];

void proc_init(void) {
    cur->state = P_RUN;
    strlcpy(cur->name, "idle", 20);
    asm volatile("fxsave %0" : "=m"(cur->fx));
}

static struct proc *alloc(const char *name) {
    for (int i = 1; i < NPROC; i++) {
        struct proc *p = &procs[i];
        if (p->state != P_FREE) continue;
        memset(p, 0, sizeof *p);
        u32 pa = palloc_n(2);
        if (!pa) return NULL;
        p->kstack = P2V(pa);
        p->pid = nextpid++;
        p->state = P_SLEEP;
        p->parent = init;
        p->cwd = fs_root;
        strlcpy(p->name, name, 20);
        memcpy(p->fx, procs[0].fx, 512);  // clean FPU state
        p->tf = (struct regs *)(p->kstack + 2 * PGSIZE) - 1;
        u32 *s = (u32 *)p->tf;
        *--s = (u32)trapret;
        for (int k = 0; k < 4; k++)
            *--s = 0;  // what swtch() will pop
        p->ctx = s;
        return p;
    }
    return NULL;
}
static void freeproc(struct proc *p) {
    if (p->pgdir) vm_free(p->pgdir);
    pfree(V2P(p->kstack));
    pfree(V2P(p->kstack) + PGSIZE);
    p->state = P_FREE;
    p->pid = 0;
}
struct proc *kthread(const char *n, void (*fn)(void)) {
    struct proc *p = alloc(n);
    p->ctx[4] = (u32)fn;
    p->parent = NULL;
    p->state = P_RUN;
    return p;
}  // no parent: nobody may kill or wait for it

// Round robin, but a process that just woke from sleep goes first (keeps the UI snappy while
// the path tracer burns CPU). At most 8 boosts in a row, so CPU hogs cannot starve.
static struct proc *pick(void) {
    static int boosts;
    if (boosts < 8)
        for (int k = 1; k <= NPROC; k++) {
            struct proc *p = &procs[(rr + k) % NPROC];
            if (p != procs && p->state == P_RUN && p->boost) {
                p->boost = 0;
                boosts++;
                return p;
            }
        }
    boosts = 0;
    for (int k = 1; k <= NPROC; k++) {
        int i = (rr + k) % NPROC;
        struct proc *p = &procs[i];
        if (i && p->state == P_RUN) {
            rr = i;
            p->boost = 0;
            return p;
        }
    }
    return &procs[0];
}
void schedule(void) {
    struct proc *prev = cur, *next = pick();
    if (next == prev) return;
    switches++;
    asm volatile("fxsave %0" : "=m"(prev->fx));
    asm volatile("fxrstor %0" ::"m"(next->fx));
    cur = next;
    if (next->kstack) set_esp0((u32)next->kstack + 2 * PGSIZE);
    lcr3(next->pgdir ? V2P(next->pgdir) : V2P(kpgdir));
    swtch(&prev->ctx, next->ctx);  // returns when somebody switches back to prev
}
// Sleep until wakeup(chan), or for `t` ticks if t!=0. Returns -1 if we were killed meanwhile.
int sleep_on(void *chan, u32 t) {
    if (cur->killed) return -1;
    cur->chan = chan;
    cur->wake = t ? ticks + t : 0;
    cur->state = P_SLEEP;
    schedule();
    cur->chan = NULL;
    cur->wake = 0;
    return cur->killed ? -1 : 0;
}
static void ready(struct proc *p) {
    p->state = P_RUN;
    p->boost = 1;
}
void wakeup(void *c) {
    for (int i = 1; i < NPROC; i++)
        if (procs[i].state == P_SLEEP && procs[i].chan == c && c) ready(&procs[i]);
}
void wake_pollers(struct pipe *q) {
    for (int i = 1; i < NPROC; i++)
        if (procs[i].state == P_SLEEP && procs[i].poll == q) ready(&procs[i]);
}
void wake_timers(void) {
    for (int i = 1; i < NPROC; i++)
        if (procs[i].state == P_SLEEP && procs[i].wake && (s32)(ticks - procs[i].wake) >= 0) ready(&procs[i]);
}

int do_fork(void) {
    struct proc *c = alloc(cur->name);
    if (!c) return -1;
    if (!(c->pgdir = vm_fork(cur->pgdir))) {
        freeproc(c);
        return -1;
    }
    *c->tf = *cur->tf;
    c->tf->eax = 0;  // the child sees fork() return 0
    asm volatile("fxsave %0" : "=m"(c->fx));
    c->heap = cur->heap;
    c->brk = cur->brk;
    c->cwd = cur->cwd;
    c->cwd->refs++;
    c->parent = cur;
    for (int i = 0; i < NFD; i++)
        if (cur->fd[i]) c->fd[i] = file_dup(cur->fd[i]);
    c->state = P_RUN;
    return c->pid;
}
struct ehdr {
    u32 magic;
    u8 id[12];
    u16 type, mach;
    u32 ver, entry, phoff, shoff, flags;
    u16 ehsz, phsz, phn;
};
struct phdr {
    u32 type, off, va, pa, filesz, memsz, flags, align;
};
int do_exec(const char *path, int argc, char *args, u32 len) {
    struct inode *in = fs_lookup(cur->cwd, path);
    if (!in || in->type != T_FILE || in->size < sizeof(struct ehdr)) return -1;
    struct ehdr *eh = (void *)in->data;
    if (eh->magic != 0x464C457F || eh->mach != 3 || eh->phoff > in->size || eh->phn > 16 ||
        eh->phoff + eh->phn * sizeof(struct phdr) > in->size)
        return -1;
    u32 *pd = vm_new();
    if (!pd) return -1;
    u32 end = 0;
    struct phdr *ph = (void *)(in->data + eh->phoff);
    for (int i = 0; i < eh->phn; i++, ph++) {
        if (ph->type != 1 || !ph->memsz) continue;
        if (ph->va < 0x400000 || ph->va >= UWIN || ph->memsz > UWIN - ph->va || ph->memsz > 0x4000000 ||
            ph->filesz > ph->memsz || ph->off > in->size || ph->filesz > in->size - ph->off)
            goto bad;
        for (u32 va = PGDOWN(ph->va); va < ph->va + ph->memsz; va += PGSIZE) {
            if (va < end) goto bad;  // our linker script page-aligns segments
            u32 pa = palloc();
            if (!pa) goto bad;
            if (vm_map(pd, va, pa, PTE_U | (ph->flags & 2 ? PTE_W : 0)) < 0) {
                pfree(pa);
                goto bad;
            }
            u32 a = va < ph->va ? ph->va : va, e = va + PGSIZE;
            if (e > ph->va + ph->filesz) e = ph->va + ph->filesz;
            if (a < e) memcpy((u8 *)P2V(pa) + (a - va), in->data + ph->off + (a - ph->va), e - a);
        }
        end = PGUP(ph->va + ph->memsz);
    }
    // Stack: [argc][argv]...[argv pointers][strings]
    u32 pa = palloc();
    if (!pa) goto bad;
    if (vm_map(pd, USTACK - PGSIZE, pa, PTE_W | PTE_U) < 0) {
        pfree(pa);
        goto bad;
    }
    u32 str = (USTACK - len) & ~15, argv = str - 4 * (argc + 1), sp = (argv & ~15) - 16;
#define K(u) ((char *)P2V(pa) + ((u) - (USTACK - PGSIZE)))
    memcpy(K(str), args, len);
    for (int i = 0; i < argc; i++) {
        ((u32 *)K(argv))[i] = str;
        str += strlen(K(str)) + 1;
    }
    ((u32 *)K(sp))[0] = argc;
    ((u32 *)K(sp))[1] = argv;
    u32 *old = cur->pgdir;
    cur->pgdir = pd;
    lcr3(V2P(pd));
    if (old) vm_free(old);
    win_exit(cur);
    cur->heap = cur->brk = end;
    const char *b = argc ? args : path;
    for (const char *c = b; *c; c++)
        if (*c == '/') b = c + 1;
    strlcpy(cur->name, b, 20);
    struct regs *r = cur->tf;
    memset(r, 0, sizeof *r);
    r->cs = 0x1B;
    r->ds = r->es = r->fs = r->gs = r->ss = 0x23;
    r->eip = eh->entry;
    r->esp = sp;
    r->eflags = 0x202;
    asm volatile("fxrstor %0" ::"m"(procs[0].fx));
    return 0;
bad:
    vm_free(pd);
    return -1;
}
void do_exit(int st) {
    if (cur == init) panic("init died with status %d", st);
    for (int i = 0; i < NFD; i++)
        if (cur->fd[i]) file_close(cur->fd[i]), cur->fd[i] = NULL;
    win_exit(cur);
    cur->cwd->refs--;
    for (int i = 1; i < NPROC; i++)
        if (procs[i].state != P_FREE && procs[i].parent == cur) procs[i].parent = init;
    if (cur->pgdir) {  // give the memory back now: our parent may never call wait()
        u32 *pd = cur->pgdir;
        cur->pgdir = NULL;
        lcr3(V2P(kpgdir));
        vm_free(pd);
    }
    cur->status = st;
    cur->state = P_ZOMBIE;
    wakeup(init);
    wakeup(cur->parent);
    schedule();
    panic("zombie ran");
}
int do_wait(int *st) {
    for (;;) {
        int kids = 0;
        for (int i = 1; i < NPROC; i++) {
            struct proc *p = &procs[i];
            if (p->state == P_FREE || p->parent != cur || p == cur) continue;
            kids++;
            if (p->state == P_ZOMBIE) {
                int pid = p->pid;
                *st = p->status;
                freeproc(p);
                return pid;
            }
        }
        if (!kids || sleep_on(cur, 0) < 0) return -1;
    }
}
static void kill1(struct proc *p) {
    if (!p->killed) p->killed = EXIT_KILLED;  // doubles as the exit status
    if (p->state == P_SLEEP) ready(p);
}
// RAM is gone. Kill whoever uses most of it, which may not be the process that asked for one page too many.
// Returns once there is something to wait for; the caller retries. Returns -1 if the caller is the hog.
int out_of_memory(void) {
    struct proc *big = NULL;
    u32 most = 0;
    for (int i = 1; i < NPROC; i++) {
        struct proc *p = &procs[i];
        if (p->state == P_FREE || p->state == P_ZOMBIE || !p->pgdir || p == init) continue;
        if (p->killed && p != cur) return sleep_on(NULL, 1);  // one is already on its way out
        u32 n = vm_count(p->pgdir);
        if (n > most || (n == most && p == cur)) most = n, big = p;
    }
    if (!big || big == cur) return -1;
    printk("[kernel] out of memory: killing pid %d (%s), %d KB\n", big->pid, big->name, most * 4);
    kill1(big);
    big->killed = EXIT_NOMEM;
    return sleep_on(NULL, 1);
}
int do_kill(int pid) {
    for (int i = 1; i < NPROC; i++)
        if (procs[i].pid == pid && procs[i].state != P_FREE && procs[i].pgdir && &procs[i] != init &&
            procs[i].state != P_ZOMBIE) {
            kill1(&procs[i]);
            return 0;
        }
    return -1;
}
int do_killtree(int pid) {  // every descendant of pid, but not pid itself (that's Ctrl-C)
    int n = 0;
    for (int i = 1; i < NPROC; i++) {
        struct proc *p = &procs[i];
        if (p->state == P_FREE || p->state == P_ZOMBIE) continue;
        for (struct proc *q = p->parent; q; q = q->parent)
            if (q->pid == pid) {
                kill1(p);
                n++;
                break;
            }
    }
    return n;
}
static void first(void) {  // pid 1 starts life as a kernel thread, then execs itself into user mode
    extern const char *init_path;
    char a[32];
    strlcpy(a, init_path, 32);
    struct file *f = fs_open(fs_root, "/dev/console", O_READ | O_WRITE);
    cur->fd[0] = f;
    cur->fd[1] = file_dup(f);
    cur->fd[2] = file_dup(f);
    if (do_exec(init_path, 1, a, strlen(a) + 1) < 0) panic("cannot start %s", init_path);
    asm volatile("mov %0,%%esp; jmp trapret" ::"r"(cur->tf));
    __builtin_unreachable();
}
void user_init(const char *path) {
    extern const char *init_path;
    init_path = path;
    init = kthread("init", first);
    init->parent = NULL;
    init->cwd->refs++;
}
const char *init_path;
