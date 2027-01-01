# Every interrupt, fault and call comes in through here. Registers are saved as
# a struct frame, C takes over, and trap_return puts everything back.

.altmacro
.macro TRAP n
trap\n:
  .if !(\n == 8 || (\n >= 10 && \n <= 14) || \n == 17)
  push $0                       # the processor pushes an error number for some; make them all alike
  .endif
  push $\n
  jmp common
.endm
.macro ADDRESS n
  .long trap\n
.endm

.text
.set i, 0
.rept 48
  TRAP %i
  .set i, i + 1
.endr
TRAP 128

common:
  pusha
  push %ds
  push %es
  push %fs
  push %gs
  mov $0x10, %eax
  mov %eax, %ds
  mov %eax, %es
  cld
  push %esp
  call trap
  add $4, %esp
.global trap_return
trap_return:
  pop %gs
  pop %fs
  pop %es
  pop %ds
  popa
  add $8, %esp
  iret

# switch_to(u32 *save_old, u32 new): leave one kernel stack, continue on another
.global switch_to
switch_to:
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
.global trap_table
trap_table:
.set i, 0
.rept 48
  ADDRESS %i
  .set i, i + 1
.endr
.long trap128
