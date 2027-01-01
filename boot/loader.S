# The loader. It asks the BIOS for the things only the BIOS knows: how much
# memory there is, and which pictures the screen can show. Then it loads the
# kernel to 1 MB, switches to 32-bit mode and never looks back.

.set BOOT, 0x6000               # struct boot, see kernel/kernel.h
.set FB, BOOT + 4
.set WIDTH, BOOT + 8
.set HEIGHT, BOOT + 12
.set PITCH, BOOT + 16
.set BITS, BOOT + 20
.set REGIONS, BOOT + 28
.set REGION, BOOT + 32
.set VINFO, 0x5000              # answers of the screen BIOS
.set MINFO, 0x5200
.set ENTRY, 0x5400              # one entry of the memory map
.set KERNEL_AT, 64              # the sector where the kernel starts

.code16
.global _start
_start:
  cli
  xor %ax, %ax
  mov %ax, %ds
  mov %ax, %es
  mov %ax, %ss
  mov $0x7C00, %sp
  sti
  cld
  mov %dl, drive

  mov $BOOT, %di                # start with an empty struct
  mov $300, %cx
  xor %ax, %ax
  rep stosw
  movl $0x4F414843, BOOT

  mov $0x2401, %ax              # memory above 1 MB, please
  int $0x15
  in $0x92, %al
  or $2, %al
  and $0xFE, %al
  out %al, $0x92

# ---- the memory map
  xor %ebx, %ebx
  mov $REGION, %bp
map:
  mov $0xE820, %eax
  mov $0x534D4150, %edx
  mov $24, %ecx
  mov $ENTRY, %di
  int $0x15
  jc mapped
  cmp $0x534D4150, %eax
  jne mapped
  cmpl $1, ENTRY + 16           # only what may be used
  jne 2f
  cmpl $0, ENTRY + 4            # and only below 4 GB
  jne 2f
  cmpl $32, REGIONS
  jae mapped
  mov ENTRY, %eax
  mov %eax, (%bp)
  mov ENTRY + 8, %eax
  cmpl $0, ENTRY + 12
  jne 1f
  mov ENTRY, %ecx
  add %eax, %ecx
  jnc 3f
1:
  xor %eax, %eax                # it goes on past 4 GB; stop there
  dec %eax
  sub ENTRY, %eax
3:
  mov %eax, 4(%bp)
  add $8, %bp
  incl REGIONS
2:
  test %ebx, %ebx
  jnz map
mapped:

# ---- the kernel, 32 KB at a time, by way of 0x10000
  mov kernel_sectors, %ecx
  movl $0x100000, target
load:
  push %ecx
  mov $64, %eax
  cmp %eax, %ecx
  jae 1f
  mov %ecx, %eax
1:
  mov %ax, packet + 2
  mov $packet, %si
  mov drive, %dl
  mov $0x42, %ah
  int $0x13
  jc failed
  call lift
  pop %ecx
  addl $64, packet + 8
  addl $0x8000, target
  sub $64, %ecx
  ja load

# ---- the screen: 32 bits for a point, and as close to 1024 x 768 as it gets
  movl $0x32454256, VINFO       # "VBE2"
  mov $0x4F00, %ax
  mov $VINFO, %di
  int $0x10
  cmp $0x004F, %ax
  jne no_screen
  mov VINFO + 14, %si           # the list of modes: an address in two parts
  mov VINFO + 16, %ax
  mov %ax, %fs
  movl $0x7FFFFFFF, best
next_mode:
  mov %fs:(%si), %cx
  add $2, %si
  cmp $0xFFFF, %cx
  je chosen
  push %si
  push %cx
  mov $0x4F01, %ax
  mov $MINFO, %di
  int $0x10
  pop %cx
  pop %si
  cmp $0x004F, %ax
  jne next_mode
  testw $0x80, MINFO            # a plain piece of memory to draw in
  jz next_mode
  testw $1, MINFO
  jz next_mode
  cmpb $32, MINFO + 25
  jne next_mode
  movzwl MINFO + 18, %eax       # how far from what we'd like?
  cmp $640, %eax
  jb next_mode
  sub $1024, %eax
  jns 1f
  neg %eax
1:
  movzwl MINFO + 20, %edx
  sub $768, %edx
  jns 1f
  neg %edx
1:
  add %edx, %eax
  cmp best, %eax
  jae next_mode
  mov %eax, best
  mov %cx, mode
  movzwl MINFO + 18, %eax
  mov %eax, WIDTH
  movzwl MINFO + 20, %eax
  mov %eax, HEIGHT
  movzwl MINFO + 16, %eax
  cmpw $0x0300, VINFO + 4
  jb 1f
  cmpw $0, MINFO + 50           # newer cards say it separately for this kind of mode
  je 1f
  movzwl MINFO + 50, %eax
1:
  mov %eax, PITCH
  mov MINFO + 40, %eax
  mov %eax, FB
  movl $32, BITS
  xor %eax, %eax
  cmpb $0, MINFO + 32           # red at the bottom? then red and blue change places
  sete %al
  mov %eax, BOOT + 24
  jmp next_mode
chosen:
  mov mode, %bx
  test %bx, %bx
  jz no_screen
  or $0x4000, %bx
  mov $0x4F02, %ax
  int $0x10
  cmp $0x004F, %ax
  jne no_screen

# ---- goodbye, 1981
  cli
  lgdt table
  mov %cr0, %eax
  or $1, %eax
  mov %eax, %cr0
  ljmp $8, $far
.code32
far:
  mov $16, %ax
  mov %ax, %ds
  mov %ax, %es
  mov %ax, %ss
  mov $0x7C00, %esp
  mov $0x4F414843, %eax
  mov $BOOT, %ebx
  mov $0x100000, %ecx
  jmp *%ecx
.code16

# Copies 32 KB from 0x10000 to target. For a moment we go to 32-bit mode, which
# leaves the data registers able to reach all memory.
lift:
  cli
  push %ds
  push %es
  lgdt table
  mov %cr0, %eax
  or $1, %al
  mov %eax, %cr0
  jmp 1f
1:
  mov $16, %bx
  mov %bx, %ds
  mov %bx, %es
  and $0xFE, %al
  mov %eax, %cr0
  jmp 1f
1:
  pop %es
  pop %ds
  xor %ax, %ax
  mov %ax, %ds
  mov %ax, %es
  mov $0x10000, %esi
  mov target, %edi
  mov $0x2000, %ecx
  .byte 0x67, 0x66, 0xF3, 0xA5  # rep movsl, with 32-bit addresses
  sti
  ret

no_screen:
  mov $screen_sorry, %si
  jmp complain
failed:
  mov $disk_sorry, %si
complain:
  lodsb
  test %al, %al
  jz 1f
  mov $0x0E, %ah
  xor %bx, %bx
  int $0x10
  jmp complain
1:
  hlt
  jmp 1b

.balign 8
gdt:
  .quad 0
  .quad 0x00CF9A000000FFFF
  .quad 0x00CF92000000FFFF
table:
  .word 23
  .long gdt
.balign 4
packet: .byte 16, 0
  .word 0
  .word 0, 0x1000
  .long KERNEL_AT, 0
best: .long 0
target: .long 0
mode: .word 0
drive: .byte 0
disk_sorry: .asciz "ChaOS can't read its disk."
screen_sorry: .asciz "ChaOS needs a screen with 32-bit colour."
.balign 4
.global kernel_sectors
.org 8188
kernel_sectors: .long 0         # tools/image.py fills this in
