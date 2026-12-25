# First instructions of the OS. The bootloader leaves us in 32-bit protected mode with paging off,
# at physical 1 MB. We turn paging on and jump to our real address, 3 GB higher.
#define KBASE 0xC0000000
.section .boot,"ax"
.align 4
.long 0x1BADB002, 3, -(0x1BADB002+3)        # multiboot header: magic, flags(align,meminfo), checksum
.globl _start
_start:
  cli
  mov %eax, %esi                            # magic; ebx = multiboot info. Keep both.
  # Fill the page directory with 4 MB pages: physical 0-512 MB appears at 0 (temporarily) and at KBASE.
  mov $(kpgdir-KBASE), %edi
  mov $0x83, %eax                           # present | writable | 4 MB page
  mov $128, %ecx
1: mov %eax, (%edi)
  mov %eax, 3072(%edi)                      # entry 768 = 0xC0000000 >> 22
  add $0x400000, %eax
  add $4, %edi
  loop 1b
  mov %cr4, %eax
  or  $0x610, %eax                          # PSE (4 MB pages) + OSFXSR|OSXMMEXCPT (let programs use SSE)
  mov %eax, %cr4
  mov $(kpgdir-KBASE), %eax
  mov %eax, %cr3
  mov %cr0, %eax
  and $~0x4, %eax                           # clear EM: there is a real FPU
  or  $0x80010022, %eax                     # PG | WP (kernel respects read-only pages) | NE | MP
  mov %eax, %cr0
  mov $high, %eax
  jmp *%eax                                 # leave the low mapping
.text
high:
  mov $bootstack_top, %esp
  fninit
  push %ebx
  push %esi
  call kmain
2: hlt
  jmp 2b

.section .rodata
.globl initrd, initrd_end
.align 16
initrd: .incbin "build/initrd.tar"
initrd_end:

.bss
.align 4096
.globl kpgdir
kpgdir: .skip 4096
.skip 8192
.globl bootstack_top
bootstack_top:
.section .note.GNU-stack,"",@progbits
