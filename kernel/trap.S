# Interrupt entry: 256 tiny stubs that funnel into one C function, trap(struct regs*).
.text
.altmacro
.macro stub n
v\n:
  .if (\n==8)||((\n>=10)&&(\n<=14))||(\n==17)
  .else
  push $0                                   # CPU gave no error code: push a dummy so the frame is uniform
  .endif
  push $\n
  jmp alltraps
.endm
.macro addr n
  .long v\n
.endm
.set i,0
.rept 256
  stub %i
  .set i,i+1
.endr

alltraps:
  pusha
  push %ds
  push %es
  push %fs
  push %gs
  mov $0x10, %eax                           # kernel data segment
  mov %eax, %ds
  mov %eax, %es
  cld
  push %esp
  call trap
  add $4, %esp
.globl trapret
trapret:                                    # a brand-new process "returns" from here into user mode
  pop %gs
  pop %fs
  pop %es
  pop %ds
  popa
  add $8, %esp                              # drop vec, err
  iret

# void swtch(u32 **save, u32 *load): the whole context switch.
# Save callee-saved registers on this stack, change stacks, restore from the other one.
.globl swtch
swtch:
  mov 4(%esp), %eax
  mov 8(%esp), %edx
  push %ebp
  push %ebx
  push %esi
  push %edi
  mov %esp, (%eax)
  mov %edx, %esp
  pop %edi
  pop %esi
  pop %ebx
  pop %ebp
  ret

.section .rodata
.globl vectors
vectors:
.set i,0
.rept 256
  addr %i
  .set i,i+1
.endr
.section .note.GNU-stack,"",@progbits
