// The processor: its tables, and what happens when it's interrupted.
#include "kernel.h"

static u64 gdt[6];
static struct { u32 a, b; } idt[256];
static u32 task[26];                          // only the kernel stack in here is used
extern u32 trap_table[];
extern u32 interrupts;
u32 interrupts;

static u64 segment(u32 access, u32 flags) {
  return 0x000F00000000FFFFull | (u64)access << 40 | (u64)flags << 52;
}

static void gate(int n, u32 to, u32 kind) {
  idt[n].a = KCODE << 16 | (to & 0xFFFF);
  idt[n].b = (to & 0xFFFF0000) | kind << 8;
}

void cpu_init(void) {
  u32 t = (u32)task;
  task[2] = KDATA;
  task[25] = sizeof task << 16;               // no program may touch a port by itself
  gdt[1] = segment(0x9A, 0xC);
  gdt[2] = segment(0x92, 0xC);
  gdt[3] = segment(0xFA, 0xC);
  gdt[4] = segment(0xF2, 0xC);
  gdt[5] = (sizeof task - 1) | (u64)(t & 0xFFFFFF) << 16 | (u64)0x89 << 40 | (u64)(t >> 24) << 56;
  struct { u16 size; u32 at; } __attribute__((packed)) g = { sizeof gdt - 1, (u32)gdt }, i = { sizeof idt - 1, (u32)idt };
  __asm__ volatile("lgdt %0; ljmp %1, $1f; 1: mov %2, %%ds; mov %2, %%es; mov %2, %%ss; mov %2, %%fs; mov %2, %%gs"
                   :: "m"(g), "i"(KCODE), "r"(KDATA) : "memory");
  __asm__ volatile("ltr %w0" :: "r"(TASK));

  for (int n = 0; n < 48; n++) gate(n, trap_table[n], 0x8E);
  gate(128, trap_table[48], 0xEE);            // the one door programs may knock on
  __asm__ volatile("lidt %0" :: "m"(i));

  out8(0x20, 0x11), out8(0xA0, 0x11);         // move the device interrupts out of the way of the faults
  out8(0x21, 32), out8(0xA1, 40);
  out8(0x21, 4), out8(0xA1, 2);
  out8(0x21, 1), out8(0xA1, 1);
  out8(0x21, 0xFB), out8(0xA1, 0xFF);         // all off but the link to the second chip
}

void cpu_kernel_stack(u32 top) { task[1] = top; }

void irq_on(int line) {
  u16 port = line < 8 ? 0x21 : 0xA1;
  out8(port, in8(port) & ~(1 << (line & 7)));
}

static const char *const faults[] = {
  "divided by zero", "debug", "nmi", "breakpoint", "overflow", "out of bounds", "not an instruction", "no fpu",
  "double fault", "fpu segment", "bad task", "no segment", "bad stack", "not allowed", "no memory there", "",
  "fpu", "misaligned", "machine check", "sse"
};

void trap(struct frame *f) {
  int from_program = (f->cs & 3) == 3;
  interrupts++;
  if (f->number >= 32 && f->number < 48) {
    int line = f->number - 32;
    if (line == 7 || line == 15) {            // these two lines sometimes ring when nobody is at the door
      out8(line == 7 ? 0x20 : 0xA0, 0x0B);
      if (!(in8(line == 7 ? 0x20 : 0xA0) & 0x80)) {
        if (line == 15) out8(0x20, 0x20);
        return;
      }
    }
    if (line >= 8) out8(0xA0, 0x20);
    out8(0x20, 0x20);
    switch (line) {
      case 0: ticks++, process_tick(), input_poll(); break;
      case 1: keyboard_irq(); break;
      case 4: serial_irq(); break;
      case 12: mouse_irq(); break;
      case 14: case 15: disk_irq(); break;
    }
  } else if (f->number == 128) {
    me->frame = f;
    call_handle(f);
  } else {
    u32 at = 0;
    if (f->number == 14) __asm__("mov %%cr2, %0" : "=r"(at));
    if (from_program && f->number == 14 && process_grow_stack(at)) return;
    const char *why = f->number < COUNT(faults) ? faults[f->number] : "unknown";
    if (!from_program) panic("%s at %x (address %x, error %x)", why, f->eip, at, f->error);
    note("%s: %s at %x (address %x)", me->name, why, f->eip, at);
    process_end(me, f->number + 1);
  }
  if (from_program) schedule();               // somebody more important may be ready now
}

void panic(const char *pattern, ...) {
  char line[256];
  va_list args;
  __asm__ volatile("cli");
  va_start(args, pattern);
  vformat(line, sizeof line, pattern, args);
  va_end(args);
  note("PANIC: %s", line);
  // What was kept is safe on the disk, so the kindest thing is to start again.
  for (u64 until = cycles() + 2000000000ull; cycles() < until;) ;
  out8(0x64, 0xFE);
  for (;;) __asm__ volatile("cli; hlt");
}
