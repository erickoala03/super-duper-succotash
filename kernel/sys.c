// System call table. Every argument comes from an untrusted program, so every pointer is checked.
#include "kernel.h"
static int newfd(struct file *f) {
    if (!f) return -1;
    for (int i = 0; i < NFD; i++)
        if (!cur->fd[i]) {
            cur->fd[i] = f;
            return i;
        }
    file_close(f);
    return -1;
}
static struct file *getfd(u32 n) {
    return n < NFD ? cur->fd[n] : NULL;
}
static int sys_exec(u32 upath, u32 uargv) {
    char path[128];
    if (user_str(path, upath, 128) < 0) return -1;
    char *args = kmalloc(2048);
    if (!args) return -1;
    int argc = 0, r = -1;
    u32 len = 0;
    for (; argc <= 32; argc++) {
        if (!user_ok(uargv + argc * 4, 4, 0)) goto out;
        u32 s = *(u32 *)(uargv + argc * 4);
        if (!s) break;
        int n = user_str(args + len, s, 2048 - len);
        if (n < 0 || argc == 32) goto out;
        len += n + 1;
    }
    r = do_exec(path, argc, args, len);
out:
    kfree(args);
    return r;
}
static int dispatch(u32 n, u32 a, u32 b, u32 c, u32 d, u32 e) {
    char path[128];
    struct file *f;
    switch (n) {
    case SYS_exit: do_exit(a & 255);
    case SYS_fork: return do_fork();
    case SYS_exec: return sys_exec(a, b);
    case SYS_wait: {
        int st = 0;
        if (a && !user_ok(a, 4, 1)) return -1;
        int p = do_wait(&st);
        if (p > 0 && a) *(int *)a = st;
        return p;
    }
    case SYS_getpid: return cur->pid;
    case SYS_kill: return do_kill(a);
    case SYS_killtree: return do_killtree(a);
    case SYS_detach: {
        struct proc *was = cur->parent;
        if (cur == init) return -1;
        cur->parent = init;
        wakeup(was);  // it may be in wait() with nobody left to wait for
        return 0;
    }
    case SYS_yield: schedule(); return 0;
    case SYS_sleep: return sleep_on(NULL, a / (1000 / HZ) + 1);
    case SYS_ticks: return ticks;
    case SYS_time:
        if (!user_ok(a, sizeof(struct rtc), 1)) return -1;
        read_rtc((void *)a);
        return 0;
    case SYS_sbrk: {
        u32 old = cur->brk;
        if ((s32)a < 0 || a > 0x10000000 || old + a > UWIN) return -1;
        cur->brk += a;
        return old;
    }  // no pages yet: vm_fault() supplies them
    case SYS_open:
        if (user_str(path, a, 128) < 0) return -1;
        return newfd(fs_open(cur->cwd, path, b));
    case SYS_close:
        if (!(f = getfd(a))) return -1;
        cur->fd[a] = NULL;
        file_close(f);
        return 0;
    case SYS_read:
        if (!(f = getfd(a)) || !user_ok(b, c, 1)) return -1;
        return file_read(f, (u8 *)b, c);
    case SYS_write:
        if (!(f = getfd(a)) || !user_ok(b, c, 0)) return -1;
        return file_write(f, (u8 *)b, c);
    case SYS_seek:
        if (!(f = getfd(a)) || !f->ino) return -1;
        return f->off = b;
    case SYS_pipe: {
        struct file *r, *w;
        if (!user_ok(a, 8, 1) || pipe_new(&r, &w) < 0) return -1;
        int x = newfd(r);
        if (x < 0) {
            file_close(w);
            return -1;
        }
        int y = newfd(w);
        if (y < 0) {
            cur->fd[x] = NULL;
            file_close(r);
            return -1;
        }
        ((int *)a)[0] = x;
        ((int *)a)[1] = y;
        return 0;
    }
    case SYS_dup2:
        if (!(f = getfd(a)) || b >= NFD) return -1;
        if (a == b) return b;
        if (cur->fd[b]) file_close(cur->fd[b]);
        cur->fd[b] = file_dup(f);
        return b;
    case SYS_readdir: {
        struct dirent *o = (void *)b;
        if (user_str(path, a, 128) < 0 || c > 1024 || !user_ok(b, c * sizeof *o, 1)) return -1;
        struct inode *i = fs_lookup(cur->cwd, path);
        if (!i || i->type != T_DIR) return -1;
        u32 k = 0;
        for (i = i->child; i && k < c; i = i->next, k++) {
            strlcpy(o[k].name, i->name, 28);
            o[k].type = i->type;
            o[k].size = i->size;
        }
        return k;
    }
    case SYS_unlink:
        if (user_str(path, a, 128) < 0) return -1;
        return fs_unlink(cur->cwd, path);
    case SYS_mkdir:
        if (user_str(path, a, 128) < 0) return -1;
        return fs_mkdir(cur->cwd, path);
    case SYS_chdir: {
        if (user_str(path, a, 128) < 0) return -1;
        struct inode *i = fs_lookup(cur->cwd, path);
        if (!i || i->type != T_DIR) return -1;
        cur->cwd->refs--;
        i->refs++;
        cur->cwd = i;
        return 0;
    }
    case SYS_ps: {
        struct pinfo *o = (void *)a;
        if (b > NPROC || !user_ok(a, b * sizeof *o, 1)) return -1;
        u32 k = 0;
        for (int i = 0; i < NPROC && k < b; i++) {
            struct proc *p = &procs[i];
            if (p->state == P_FREE) continue;
            o[k].pid = p->pid;
            o[k].ppid = p->parent ? p->parent->pid : 0;
            o[k].state = p->state;
            o[k].ticks = i ? p->ticks : idle_ticks;
            o[k].pages = p->pgdir ? vm_count(p->pgdir) : 0;
            strlcpy(o[k].name, p->name, 20);
            k++;
        }
        return k;
    }
    case SYS_sysinfo: {
        struct sysinfo s = {ticks,    idle_ticks, pages_total,   pages_free, switches,
                            syscalls, cow_faults, demand_faults, irqs,       killed_count};
        if (!user_ok(a, sizeof s, 1)) return -1;
        *(struct sysinfo *)a = s;
        return 0;
    }
    case SYS_win_create: {  // a=w|h<<16, b=x|y<<16, c=flags, d=title, e=&pixels
        if (user_str(path, d, 32) < 0 || !user_ok(e, 4, 1)) return -1;
        u32 ua;
        int id = win_create(a & 0xFFFF, a >> 16, (s16)b, (s16)(b >> 16), c, path, &ua);
        if (id >= 0) *(u32 *)e = ua;
        return id;
    }
    case SYS_win_present: return win_present(a, (s16)b, (s16)(b >> 16), c & 0xFFFF, c >> 16);
    case SYS_win_poll:
        if (!user_ok(b, sizeof(struct event), 1)) return -1;
        return win_poll(a, (void *)b);
    case SYS_win_wait:  // wait for any window event, for fd `a` to become readable (a<0: none), or b ms
        f = getfd(a);
        if (win_pending(cur) || (f && file_ready(f))) return 1;
        if (f) cur->poll = f->pipe;
        n = sleep_on(cur, b ? b / (1000 / HZ) + 1 : 0);
        cur->poll = NULL;
        return n;
    case SYS_ready: return (f = getfd(a)) ? file_ready(f) : -1;
    case SYS_poweroff: poweroff(); return -1;
    }
    return -1;
}
void syscall(struct regs *r) {
    r->eax = dispatch(r->eax, r->ebx, r->ecx, r->edx, r->esi, r->edi);
}
