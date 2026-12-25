// The contract between kernel and user programs. Both sides include this file.
#pragma once
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed char s8;
typedef short s16;
typedef int s32;
typedef unsigned long long u64;
#define NULL ((void *)0)

// System calls: int $0x80, number in eax, args in ebx ecx edx esi edi, result in eax (<0 = error).
enum {
    SYS_exit = 1,
    SYS_fork,
    SYS_exec,
    SYS_wait,
    SYS_getpid,
    SYS_kill,
    SYS_killtree,
    SYS_detach,
    SYS_yield,
    SYS_sleep,
    SYS_ticks,
    SYS_time,
    SYS_sbrk,
    SYS_open,
    SYS_close,
    SYS_read,
    SYS_write,
    SYS_seek,
    SYS_pipe,
    SYS_dup2,
    SYS_readdir,
    SYS_unlink,
    SYS_mkdir,
    SYS_chdir,
    SYS_ps,
    SYS_sysinfo,
    SYS_win_create,
    SYS_win_present,
    SYS_win_poll,
    SYS_win_wait,
    SYS_poweroff,
    SYS_ready,
    SYS_max
};

// Window calls pack pairs of numbers: win_create(w | h << 16, x | y << 16, flags, title, &pixels),
// win_present(id, x | y << 16, w | h << 16).
// Exit status: 0-127 from exit(), 128 + n for CPU exception n, and these:
enum { EXIT_KILLED = 137, EXIT_SEGFAULT = 139, EXIT_NOMEM = 150 };

#define HZ 100  // timer interrupts per second
enum { O_READ = 1, O_WRITE = 2, O_CREATE = 4, O_TRUNC = 8, O_APPEND = 16 };
enum { T_FILE = 1, T_DIR, T_NULL, T_CONSOLE };

struct dirent {
    char name[28];
    u32 type, size;
};
struct pinfo {
    int pid, ppid, state;
    u32 ticks, pages;
    char name[20];
};
struct sysinfo {
    u32 ticks, idle, mem_total, mem_free, switches, syscalls, cow_faults, demand_faults, irqs, killed;
};
struct rtc {
    int hour, min, sec;
};

enum { P_FREE, P_RUN, P_SLEEP, P_ZOMBIE };

enum { EV_KEYDOWN = 1, EV_KEYUP, EV_MOVE, EV_DOWN, EV_UP, EV_CLOSE };
struct event {
    u8 type, btn;
    u16 key;
    s16 x, y;
};
enum { KEY_UP = 0x80, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_DEL, KEY_PGUP, KEY_PGDN };
enum { WIN_DOCK = 1 };  // borderless, always on top, never takes focus

#define SCREEN_W 1024
#define SCREEN_H 768
