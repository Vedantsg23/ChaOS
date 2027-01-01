// Keyboard, mouse, screen and serial line.
#include "kernel.h"

// ---- serial line: a diary for whoever is debugging, and a door for the website

#define COM 0x3F8
static int watched;

void serial_init(void) {
  out8(COM + 1, 0), out8(COM + 3, 0x80), out8(COM, 1), out8(COM + 1, 0);   // 115200 baud
  out8(COM + 3, 3), out8(COM + 2, 0xC7), out8(COM + 4, 0x0B), out8(COM + 1, 1);
}

void serial_write(const char *s, u32 n) {
  while (n--) {
    for (u32 i = 0; i < 100000 && !(in8(COM + 5) & 0x20); i++) ;
    out8(COM, *s++);
  }
}

void note(const char *pattern, ...) {
  char line[300];
  va_list args;
  u32 ms = time_ms();
  int n = format(line, sizeof line, "[%u.%03u] ", ms / 1000, ms % 1000);
  va_start(args, pattern);
  n += vformat(line + n, sizeof line - n - 1, pattern, args);
  va_end(args);
  n = min(n, sizeof line - 2);
  line[n] = '\n';
  serial_write(line, n + 1);
}

// Ten times a second, if somebody asked to look inside: one line for the machine
// and one for every program.
static void report(void) {
  extern u32 interrupts;
  char line[160];
  int n = format(line, sizeof line, "@m %u %u %u %u %u %u %u %u %u %u %u\n", time_ms(), memory_pages, free_pages, calls,
                 switches, interrupts, disk_reads, disk_writes, log_tail, log_sectors, log_kept);
  serial_write(line, n);
  for (int i = 0; i < PROGRAMS; i++) {
    struct process *p = &processes[i];
    if (p->state == NOBODY || p->state == GONE) continue;
    n = format(line, sizeof line, "@p %d %s %u %u %u %u %u %u %u\n", i, p->name, p->pid, p->state, micros(p->cycles), p->pages,
               p->letters_total, p->restarts, p->level);
    serial_write(line, n);
  }
}

void serial_irq(void) {
  static char line[1024];
  static u32 n;
  while (in8(COM + 5) & 1) {
    char c = in8(COM);
    if (c != '\n') {
      if (n < sizeof line - 1) line[n++] = c;
      continue;
    }
    line[n] = 0;
    if (!strncmp(line, "watch ", 6)) watched = line[6] == '1';
    else if (!strncmp(line, "crash ", 6)) {              // send a program to a place where there is nothing
      struct process *p = process_named(line + 6);
      if (p && p->frame) {
        ((struct frame *)VIRT(p->kstack + 2 * PAGE) - 1)->eip = 0;
        if (p->state == ASLEEP) p->state = READY;
      }
    } else if (!strncmp(line, "jam ", 4)) {              // or into a loop that never ends
      struct process *p = process_named(line + 4);
      if (p) process_send(p, 0, MSG_TOLD, "jam", 4);
    } else {
      struct process *canvas = process_named("canvas");
      if (canvas) process_send(canvas, 0, MSG_TOLD, line, n + 1);
    }
    n = 0;
  }
}

// ---- keyboard and mouse

static int ps2_wait(int for_reading) {
  for (u32 i = 0; i < 100000; i++) {
    u8 s = in8(0x64);
    if (for_reading ? s & 1 : !(s & 2)) return 1;
  }
  return 0;
}
static void ps2_tell(u8 v) { ps2_wait(0), out8(0x64, v); }
static void ps2_put(u8 v) { ps2_wait(0), out8(0x60, v); }
static int ps2_get(void) { return ps2_wait(1) ? in8(0x60) : -1; }
static int mouse_tell(u8 v) { ps2_tell(0xD4), ps2_put(v); return ps2_get(); }

// Inside a virtual machine the mouse can say exactly where it is, instead of how
// far it has moved. The question is asked through a port no real machine uses.
static int exact;
static u32 vm(u32 command, u32 arg, u32 *b, u32 *c, u32 *d) {
  u32 a = 0x564D5868, port = 0x5658;
  __asm__ volatile("inl %%dx, %%eax" : "+a"(a), "+b"(arg), "+c"(command), "+d"(port));
  if (b) *b = arg;
  if (c) *c = command;
  if (d) *d = port;
  return a;
}

static void exact_on(void) {
  u32 b = 0;
  exact = 0;
  if (vm(10, ~0u, &b, 0, 0) == ~0u || b != 0x564D5868) return;
  vm(41, 0x45414552, 0, 0, 0);
  if (!(vm(40, 0, 0, 0, 0) & 0xFFFF)) return;
  if (vm(39, 1, 0, 0, 0) != 0x3442554A) return;
  vm(41, 0x53424152, 0, 0, 0);
  exact = 1;
}

static void pointer(struct pointer_event e) {
  static u8 buttons;
  struct process *canvas = process_named("canvas");
  random_stir(e.x ^ e.y << 16);
  if (!canvas) return;
  e.at = time_ms();
  struct letter *l = canvas->last;
  if (canvas->letters > 100 && l && l->type == MSG_POINTER && l->from == 0 && e.buttons == buttons && e.absolute && !e.wheel) {
    memcpy(l->data, &e, sizeof e);                      // too many unread: only the newest place matters
    return;
  }
  buttons = e.buttons;
  process_send(canvas, 0, MSG_POINTER, &e, sizeof e);
}

void input_poll(void) {
  static u32 reported;
  if (watched && ticks - reported >= TICKS / 10) reported = ticks, report();
  if (!exact) return;
  for (int most = 0; most < 64; most++) {
    u32 s = vm(40, 0, 0, 0, 0), x, y, z;
    if (s >> 16 == 0xFFFF) { exact_on(); return; }
    if ((s & 0xFFFF) < 4) return;
    s = vm(39, 4, &x, &y, &z);
    u8 buttons = (s & 0x20 ? 1 : 0) | (s & 0x10 ? 2 : 0) | (s & 8 ? 4 : 0);
    pointer((struct pointer_event){ x, y, !(s & 0x10000), buttons, (i8)z, 0, 0 });
  }
}

static int wheel;
void input_init(void) {
  ps2_tell(0xAD), ps2_tell(0xA7);
  for (int i = 0; i < 32 && (in8(0x64) & 1); i++) in8(0x60);
  ps2_tell(0x20);
  int config = ps2_get();
  ps2_tell(0x60), ps2_put(((config < 0 ? 0x40 : config) | 0x43) & ~0x30);
  ps2_tell(0xAE), ps2_tell(0xA8);
  ps2_put(0xF6), ps2_get();                             // keyboard: as it came from the factory,
  ps2_put(0xF4), ps2_get();                             // and please speak up
  mouse_tell(0xF6);
  mouse_tell(0xF3), mouse_tell(200), mouse_tell(0xF3), mouse_tell(100), mouse_tell(0xF3), mouse_tell(80);
  mouse_tell(0xF2);                                     // after this odd sequence, a mouse with a wheel admits it
  wheel = ps2_get() == 3;
  mouse_tell(0xF3), mouse_tell(100);
  mouse_tell(0xF4);
  exact_on();
  irq_on(1), irq_on(4), irq_on(12);
  note("mouse: %s%s", exact ? "exact" : "steps", wheel ? ", with a wheel" : "");
}

void keyboard_irq(void) {
  static int extended;
  if (!(in8(0x64) & 1)) return;
  u8 c = in8(0x60);
  random_stir(c);
  if (c == 0xE0 || c == 0xE1) { extended = 1; return; }
  struct key_event e = { c & 0x7F, extended, !(c & 0x80), 0 };
  extended = 0;
  struct process *canvas = process_named("canvas");
  if (canvas) process_send(canvas, 0, MSG_KEY, &e, sizeof e);
}

void mouse_irq(void) {
  static u8 p[4], n;
  if (!(in8(0x64) & 1)) return;
  u8 c = in8(0x60);
  if (n == 0 && !(c & 8)) return;                       // out of step: wait for a first byte
  p[n++] = c;
  if (n < (wheel ? 4 : 3)) return;
  n = 0;
  if (exact || (p[0] & 0xC0)) return;
  int dx = p[1] - ((p[0] << 4) & 0x100), dy = p[2] - ((p[0] << 3) & 0x100);
  i8 turn = wheel ? (i8)(p[3] << 4) >> 4 : 0;
  pointer((struct pointer_event){ dx, -dy, 0, p[0] & 7, turn, 0, 0 });
}

// ---- screen

u32 pci_find(u32 klass, u32 *bar0) {
  for (u32 at = 0; at < 0x10000; at++) {                // bus, device and function in one number
    u32 a = 0x80000000u | at << 8;
    out32(0xCF8, a);
    if ((in32(0xCFC) & 0xFFFF) == 0xFFFF) { if (!(at & 7)) at |= 7; continue; }
    out32(0xCF8, a | 8);
    if (in32(0xCFC) >> 16 != klass) continue;
    out32(0xCF8, a | 0x10);
    if (bar0) *bar0 = in32(0xCFC);
    return a;
  }
  return 0;
}

static u16 vga(u16 index, int value) {
  out16(0x1CE, index);
  if (value >= 0) out16(0x1CF, value);
  return in16(0x1CF);
}

void screen_init(void) {
  if (boot.fb) return;                                  // the loader has done it
  u32 bar = 0;
  if ((vga(0, -1) & 0xFFF0) != 0xB0C0 || !pci_find(0x0300, &bar)) panic("no screen I can draw on");
  boot.width = clamp(boot_number("w", 1024), 320, 2560) & ~7;
  boot.height = clamp(boot_number("h", 768), 320, 1600);
  vga(4, 0), vga(1, boot.width), vga(2, boot.height), vga(3, 32), vga(4, 0x41);
  boot.pitch = vga(6, -1) * 4;
  if (boot.pitch < boot.width * 4) boot.pitch = boot.width * 4;
  boot.fb = bar & ~15u;
}
