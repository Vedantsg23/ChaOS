# The first instructions of ChaOS.
#
# A loader leaves us somewhere above 1 MB, in 32-bit mode, with paging off.
# We switch paging on so that the kernel sits at 0xC0100000 and the lower three
# quarters of memory are free for programs.

.set KBASE, 0xC0000000
.set MAGIC, 0x1BADB002
.set FLAGS, 3

.section .boot, "ax"
  jmp start                     # our own loaders jump to the very first byte
.balign 4
.long MAGIC, FLAGS, -(MAGIC + FLAGS)   # a multiboot loader looks for this instead

.global start
start:
  cli
  cld
  mov %eax, %esi                # which loader it was, and what it has to say
  mov %ebx, %ebp

  mov $(bss_start - KBASE), %edi
  mov $(bss_end - KBASE), %ecx
  sub %edi, %ecx
  shr $2, %ecx
  xor %eax, %eax
  rep stosl

  mov $(kernel_dir - KBASE), %edi
  mov $0x83, %eax               # present, writable, a 4 MB page
  mov $192, %ecx
1:
  mov %eax, 0xC00(%edi)         # 768 MB of memory, seen from KBASE
  add $0x400000, %eax
  add $4, %edi
  loop 1b
  mov $(kernel_dir - KBASE), %edi
  movl $0x000083, 0(%edi)       # and the first 16 MB where we stand now,
  movl $0x400083, 4(%edi)       # or the next instruction would be gone
  movl $0x800083, 8(%edi)
  movl $0xC00083, 12(%edi)

  mov %cr4, %eax
  or $0x610, %eax               # 4 MB pages; SSE may be used and is saved
  mov %eax, %cr4
  mov $(kernel_dir - KBASE), %eax
  mov %eax, %cr3
  mov %cr0, %eax
  and $0xFFFFFFF3, %eax
  or $0x80010022, %eax          # paging on, read-only means read-only for the kernel too
  mov %eax, %cr0
  mov $high, %eax
  jmp *%eax
high:
  mov $boot_stack_top, %esp
  xor %ebx, %ebx
  xchg %ebx, %ebp
  push %ebx
  push %esi
  call kernel_main
1:
  hlt
  jmp 1b

.section .bss
.balign 4096
.global kernel_dir, boot_stack_top
kernel_dir: .skip 4096
.skip 16384
boot_stack_top:
