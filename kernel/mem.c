// Physical pages, the kernel heap, and per-process virtual memory.
#include "kernel.h"
struct mbinfo {
    u32 flags, lo, hi, boot, cmd, modc, moda, sym[4], mlen, maddr;
};
struct mbmap {
    u32 size, base, base_hi, len, len_hi, type;
} __attribute__((packed));
extern char kernel_end[];
u32 pages_total, pages_free, cow_faults, demand_faults;
static u32 npages, hint;
static u16 *refs;  // how many mappings use each physical page (0 = free)
static u16 *run;   // for big kmallocs: length of the run starting at this page
static u8 *cls;    // for small kmallocs: size class of the objects in this page

void mem_init(struct mbinfo *mb) {
    u32 top = 0;
    if (mb->flags & 64)
        for (u32 a = mb->maddr; a < mb->maddr + mb->mlen;) {
            struct mbmap *m = P2V(a);
            a += m->size + 4;
            if (m->type == 1 && !m->base_hi && m->base <= 0x100000 && m->base + m->len > 0x100000)
                top = m->base + m->len;
        }
    if (!top) top = 0x100000 + mb->hi * 1024;
    if (top > MAXPHYS) top = MAXPHYS;
    npages = top / PGSIZE;
    u8 *p = (u8 *)PGUP(kernel_end);
    refs = (u16 *)p;
    p += npages * 2;
    run = (u16 *)p;
    p += npages * 2;
    cls = p;
    p += npages;
    memset(refs, 0, p - (u8 *)refs);
    u32 used = PGUP(V2P(p)) / PGSIZE;
    for (u32 i = 0; i < used; i++)
        refs[i] = 1;
    hint = used;
    pages_total = npages;
    pages_free = npages - used;
}
u32 palloc_n(u32 n) {  // n contiguous zeroed pages; returns physical address, 0 if none
    if (pages_free < n) return 0;
    for (u32 pass = 0, i = hint; pass < 2; pass++, i = 0)
        for (u32 len = 0; i < npages; i++) {
            len = refs[i] ? 0 : len + 1;
            if (len == n) {
                u32 s = i + 1 - n;
                for (u32 k = s; k <= i; k++)
                    refs[k] = 1;
                pages_free -= n;
                hint = i + 1;
                memset(P2V(s * PGSIZE), 0, n * PGSIZE);
                return s * PGSIZE;
            }
        }
    return 0;
}
u32 palloc(void) {
    return palloc_n(1);
}
void pref(u32 pa) {
    refs[pa / PGSIZE]++;
}
void pfree(u32 pa) {
    u32 i = pa / PGSIZE;
    if (!refs[i]) panic("double free of page %x", pa);
    if (!--refs[i]) pages_free++;
}

// kmalloc: power-of-two free lists up to 2048 bytes, whole page runs above that.
static void *freelist[12];
void *kmalloc(u32 n) {
    if (n > 2048) {
        u32 c = PGUP(n) / PGSIZE, pa = palloc_n(c);
        if (!pa) return NULL;
        run[pa / PGSIZE] = c;
        return P2V(pa);
    }
    int k = 5;
    while ((1u << k) < n)
        k++;
    if (!freelist[k]) {
        u32 pa = palloc();
        if (!pa) return NULL;
        cls[pa / PGSIZE] = k;
        for (u32 o = 0; o < PGSIZE; o += 1u << k) {
            void **q = P2V(pa + o);
            *q = freelist[k];
            freelist[k] = q;
        }
    }
    void **q = freelist[k];
    freelist[k] = *q;
    memset(q, 0, 1u << k);
    return q;
}
void kfree(void *v) {
    if (!v) return;
    u32 i = V2P(v) / PGSIZE;
    if (run[i]) {
        u32 c = run[i];
        run[i] = 0;
        while (c--)
            pfree(i++ * PGSIZE);
        return;
    }
    void **q = v;
    *q = freelist[cls[i]];
    freelist[cls[i]] = q;
}

// ---- virtual memory: two-level page tables, 1024 x 1024 x 4 KB ----
static u32 *walk(u32 *pd, u32 va, int create) {
    u32 *e = &pd[va >> 22];
    if (!(*e & PTE_P)) {
        if (!create) return NULL;
        u32 pt = palloc();
        if (!pt) return NULL;
        *e = pt | PTE_P | PTE_W | PTE_U;
    }
    return (u32 *)P2V(*e & ~0xFFF) + ((va >> 12) & 1023);
}
u32 *vm_new(void) {
    u32 pa = palloc();
    if (!pa) return NULL;
    u32 *pd = P2V(pa);
    memcpy(pd + 768, kpgdir + 768, 1024);
    return pd;
}
int vm_map(u32 *pd, u32 va, u32 pa, u32 fl) {
    u32 *e = walk(pd, va, 1);
    if (!e) return -1;
    if (*e & PTE_P) {  // replacing a page, e.g. a window inherited from a dead parent
        pfree(*e & ~0xFFF);
        invlpg(va);
    }
    *e = pa | fl | PTE_P;
    return 0;
}
#define EACH_PAGE(pd, e, va)                                                                                 \
    for (u32 _i = 0; _i < 768; _i++)                                                                         \
        if ((pd)[_i] & PTE_P)                                                                                \
            for (u32 _j = 0, *e = P2V((pd)[_i] & ~0xFFF), va = _i << 22; _j < 1024; _j++, e++, va += PGSIZE) \
                if (*e & PTE_P)
void vm_free(u32 *pd) {
    EACH_PAGE(pd, e, va) {
        (void)va;
        pfree(*e & ~0xFFF);
    }
    for (int i = 0; i < 768; i++)
        if (pd[i] & PTE_P) pfree(pd[i] & ~0xFFF);
    pfree(V2P(pd));
}
u32 vm_count(u32 *pd) {
    u32 n = 0;
    EACH_PAGE(pd, e, va) {
        (void)va;
        n++;
    }
    return n;
}
// fork() copies no memory: both processes get the same pages, read-only. The first write to one
// faults, and vm_fault() makes the private copy then ("copy on write").
u32 *vm_fork(u32 *src) {
    u32 *pd = vm_new();
    if (!pd) return NULL;
    EACH_PAGE(src, e, va) {
        if ((*e & PTE_W) && !(*e & PTE_SHARED)) *e = (*e & ~PTE_W) | PTE_COW;
        if (vm_map(pd, va, *e & ~0xFFF, *e & 0xFFF) < 0) {
            vm_free(pd);
            lcr3(V2P(src));
            return NULL;
        }
        pref(*e & ~0xFFF);
    }
    lcr3(V2P(src));  // drop stale writable entries from the TLB
    return pd;
}
int vm_fault(struct proc *p, u32 va, int write) {
    if (va >= KBASE || !p->pgdir) return -1;
    u32 *e = walk(p->pgdir, va, 0);
    if (e && (*e & PTE_P)) {
        if (!write || (*e & PTE_W)) return 0;
        if (!(*e & PTE_COW)) return -1;
        u32 old = *e & ~0xFFF;
        if (refs[old / PGSIZE] > 1) {
            u32 pa = palloc();
            if (!pa) return -2;  // out of memory
            memcpy(P2V(pa), P2V(old), PGSIZE);
            pfree(old);
            old = pa;
            cow_faults++;
        }
        *e = old | PTE_P | PTE_W | PTE_U;
        invlpg(va);
        return 0;
    }
    // Heap and stack pages exist only as a promise until somebody touches them.
    if ((va >= p->heap && va < p->brk) || (va >= USTACK - USTACK_MAX && va < USTACK)) {
        u32 pa = palloc();
        if (!pa) return -2;  // out of memory
        if (vm_map(p->pgdir, PGDOWN(va), pa, PTE_W | PTE_U) < 0) {
            pfree(pa);
            return -2;
        }
        demand_faults++;
        return 0;
    }
    return -1;
}
int user_ok(u32 a, u32 len, int write) {
    if (a >= KBASE || len > KBASE - a) return 0;
    if (!len) return 1;
    for (u32 v = PGDOWN(a); v < a + len; v += PGSIZE)
        if (vm_fault(cur, v, write) < 0) return 0;
    return 1;
}
int user_str(char *d, u32 a, u32 cap) {
    for (u32 i = 0; i < cap; i++, a++) {
        if ((!i || !(a & 0xFFF)) && !user_ok(a, 1, 0)) return -1;
        if (!(d[i] = *(char *)a)) return i;
    }
    return -1;
}
