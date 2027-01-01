# The first 512 bytes of the disk. A PC loads them to 0x7C00 and jumps there,
# and that's all the help we get. They fetch the loader that follows.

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
  ljmp $0, $1f
1:
  mov %dl, drive                # the disk we came from
  mov $packet, %si
  mov $0x42, %ah
  int $0x13
  jc failed
  mov drive, %dl
  ljmp $0, $0x8000
failed:
  mov $sorry, %si
2:
  lodsb
  test %al, %al
  jz 3f
  mov $0x0E, %ah
  xor %bx, %bx
  int $0x10
  jmp 2b
3:
  hlt
  jmp 3b

drive: .byte 0
.balign 4
packet: .byte 16, 0
  .word 16                      # sectors
  .word 0x8000, 0               # to here
  .long 1, 0                    # from sector 1
sorry: .asciz "ChaOS can't read this disk."
.org 446
.skip 64                        # the partition table; tools/image.py fills it in
.byte 0x55, 0xAA
