// An in-memory filesystem, filled at boot from a tar archive baked into the kernel, plus pipes.
#include "kernel.h"
struct inode *fs_root;
extern u8 initrd[], initrd_end[];
static struct inode *mk(struct inode *dir, const char *name, u32 type) {
    struct inode *i = kmalloc(sizeof *i);
    if (!i) return NULL;
    strlcpy(i->name, name, 28);
    i->type = type;
    i->linked = 1;
    i->parent = dir ? dir : i;
    if (dir) {
        struct inode **p = &dir->child;
        while (*p && strcmp((*p)->name, name) < 0)
            p = &(*p)->next;
        i->next = *p;
        *p = i;
    }
    return i;
}
// Walk a path. If `last` is given, stop at the parent directory and return the final component there.
static struct inode *namei(struct inode *n, const char *p, char *last) {
    if (*p == '/') n = fs_root;
    for (;;) {
        while (*p == '/')
            p++;
        if (!*p) return last ? NULL : n;
        char c[28];
        int k = 0;
        while (*p && *p != '/') {
            if (k == 27) return NULL;
            c[k++] = *p++;
        }
        c[k] = 0;
        const char *q = p;
        while (*q == '/')
            q++;
        if (last && !*q) {
            strlcpy(last, c, 28);
            return n->type == T_DIR && strcmp(c, ".") && strcmp(c, "..") ? n : NULL;
        }
        if (n->type != T_DIR) return NULL;
        if (!strcmp(c, ".")) continue;
        if (!strcmp(c, "..")) {
            n = n->parent;
            continue;
        }
        for (n = n->child; n && strcmp(n->name, c); n = n->next)
            ;
        if (!n) return NULL;
    }
}
struct inode *fs_lookup(struct inode *c, const char *p) {
    return namei(c, p, NULL);
}
static void drop(struct inode *i) {
    if (!i->linked && !i->refs) {
        if (!i->borrowed) kfree(i->data);
        kfree(i);
    }
}
int fs_mkdir(struct inode *c, const char *p) {
    char l[28];
    if (namei(c, p, NULL)) return -1;
    struct inode *d = namei(c, p, l);
    return d && d->linked && mk(d, l, T_DIR) ? 0 : -1;
}
int fs_unlink(struct inode *c, const char *p) {
    struct inode *i = namei(c, p, NULL);
    if (!i || i == fs_root || i->child || i->type > T_DIR || (i->type == T_DIR && i->refs)) return -1;
    struct inode **q = &i->parent->child;
    while (*q != i)
        q = &(*q)->next;
    *q = i->next;
    i->linked = 0;
    drop(i);
    return 0;
}
struct file *fs_open(struct inode *c, const char *p, int fl) {
    struct inode *i = namei(c, p, NULL);
    if (!i && (fl & O_CREATE)) {
        char l[28];
        struct inode *d = namei(c, p, l);
        if (d && d->linked) i = mk(d, l, T_FILE);
    }
    if (!i || (i->type == T_DIR && (fl & O_WRITE))) return NULL;
    struct file *f = kmalloc(sizeof *f);
    if (!f) return NULL;
    if ((fl & O_TRUNC) && i->type == T_FILE) {
        if (!i->borrowed) kfree(i->data);
        i->data = NULL;
        i->size = i->cap = 0;
        i->borrowed = 0;
    }
    f->refs = 1;
    f->flags = fl;
    f->ino = i;
    i->refs++;
    return f;
}
struct file *file_dup(struct file *f) {
    f->refs++;
    return f;
}
void file_close(struct file *f) {
    if (--f->refs) return;
    if (f->ino) {
        f->ino->refs--;
        drop(f->ino);
    }
    struct pipe *p = f->pipe;
    if (p) {
        if (f->flags & O_WRITE)
            p->writers--;
        else
            p->readers--;
        wakeup(p);
        wake_pollers(p);
        if (!p->readers && !p->writers) kfree(p);
    }
    kfree(f);
}
int pipe_new(struct file **r, struct file **w) {
    struct pipe *p = kmalloc(sizeof *p);
    struct file *a = kmalloc(sizeof *a), *b = kmalloc(sizeof *b);
    if (!p || !a || !b) {
        kfree(p);
        kfree(a);
        kfree(b);
        return -1;
    }
    p->readers = p->writers = 1;
    a->refs = b->refs = 1;
    a->flags = O_READ;
    b->flags = O_WRITE;
    a->pipe = b->pipe = p;
    *r = a;
    *w = b;
    return 0;
}
int file_ready(struct file *f) {
    return !f->pipe || f->pipe->r != f->pipe->w || f->pipe->eof || !f->pipe->writers;
}
int file_read(struct file *f, u8 *b, u32 n) {
    if (!(f->flags & O_READ)) return -1;
    struct pipe *p = f->pipe;
    if (p) {
        if (!n) return 0;
        while (p->r == p->w) {
            if (!p->writers) return 0;
            if (p->eof) return p->eof = 0;  // one end-of-file, then the pipe carries on
            if (sleep_on(p, 0) < 0) return -1;
        }
        u32 k = 0;
        while (k < n && p->r != p->w)
            b[k++] = p->buf[p->r++ % sizeof p->buf];
        wakeup(p);
        return k;
    }
    struct inode *i = f->ino;
    if (i->type != T_FILE) return i->type == T_DIR ? -1 : 0;
    if (f->off >= i->size) return 0;
    if (n > i->size - f->off) n = i->size - f->off;
    memcpy(b, i->data + f->off, n);
    f->off += n;
    return n;
}
int file_write(struct file *f, const u8 *b, u32 n) {
    if (!(f->flags & O_WRITE)) return -1;
    struct pipe *p = f->pipe;
    if (p) {
        u32 k = 0;
        if (!n) {
            p->eof = 1;
            wakeup(p);
            wake_pollers(p);
        }
        while (k < n) {
            if (!p->readers) return -1;
            if (p->w - p->r == sizeof p->buf) {
                if (sleep_on(p, 0) < 0) return -1;
                continue;
            }
            while (k < n && p->w - p->r < sizeof p->buf)
                p->buf[p->w++ % sizeof p->buf] = b[k++];
            wakeup(p);
            wake_pollers(p);
        }
        return n;
    }
    struct inode *i = f->ino;
    if (i->type == T_NULL) return n;
    if (i->type == T_CONSOLE) {
        if (n > 4096) n = 4096;  // the port is slow and interrupts are off: take a bite, report how much
        serial_write((const char *)b, n);
        return n;
    }
    if (f->flags & O_APPEND) f->off = i->size;
    u32 end = f->off + n;
    if (end < n || end > 0x1000000) return -1;
    if (i->borrowed || end > i->cap) {  // grow (or stop borrowing the read-only tar image)
        u32 cap = i->cap ? i->cap : 64;
        while (cap < end || cap < i->size)
            cap *= 2;
        u8 *d = kmalloc(cap);
        if (!d) return -1;
        memcpy(d, i->data, i->size);
        if (!i->borrowed) kfree(i->data);
        i->data = d;
        i->cap = cap;
        i->borrowed = 0;
    }
    if (f->off > i->size) memset(i->data + i->size, 0, f->off - i->size);
    memcpy(i->data + f->off, b, n);
    f->off = end;
    if (end > i->size) i->size = end;
    return n;
}
static u32 oct(const char *s) {
    u32 v = 0;
    while (*s >= '0' && *s <= '7')
        v = v * 8 + *s++ - '0';
    return v;
}
void fs_init(void) {
    fs_root = mk(NULL, "", T_DIR);
    struct inode *dev = mk(fs_root, "dev", T_DIR);
    mk(dev, "null", T_NULL);
    mk(dev, "console", T_CONSOLE);
    int files = 0;
    for (u8 *t = initrd; t + 512 <= initrd_end && *t;) {  // ustar: 512-byte header, then data
        char *name = (char *)t;
        u32 size = oct(name + 124);
        char l[28];
        if (!strncmp(name, "./", 2)) name += 2;
        if (*name) {
            u32 n = strlen(name);
            if (name[n - 1] == '/') name[n - 1] = 0;
            if (name[156 - (name - (char *)t)] == '5')
                fs_mkdir(fs_root, name);
            else {
                struct inode *d = namei(fs_root, name, l), *i = d ? mk(d, l, T_FILE) : NULL;
                if (i) {
                    i->data = t + 512;
                    i->size = size;
                    i->borrowed = 1;
                    files++;
                }
            }
        }
        t += 512 + ((size + 511) & ~511);
    }
    printk("fs: %d files unpacked from the boot image\n", files);
}
