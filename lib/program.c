#include "program.h"

int main(void);
void _start(void) __attribute__((naked));
void _start(void) {
  __asm__("call main\n mov %eax, %ebx\n xor %eax, %eax\n int $0x80");    // CALL_EXIT
}

void say(const char *pattern, ...) {
  char line[190];
  va_list args;
  va_start(args, pattern);
  int n = vformat(line, sizeof line, pattern, args);
  va_end(args);
  ask(CALL_SAY, (u32)line, min(n, sizeof line - 1), 0, 0);
}

// Memory in sizes of 16, 24, 32, 48, 64, 96… Each piece has its size in front.
struct piece { u32 kind; struct piece *next; };
static struct piece *spare[56];
static u8 *fresh, *fresh_end;

static u32 size_of(int kind) { return (kind & 1 ? 24u : 16u) << (kind >> 1); }

void *take(u32 bytes) {
  int kind = 0;
  while (size_of(kind) < bytes + 8) kind++;
  u32 size = size_of(kind);
  struct piece *p = spare[kind];
  if (p) spare[kind] = p->next;
  else {
    if (fresh_end - fresh < (int)size) {
      u32 pages = (max(size, 65536) + 4095) / 4096;
      u8 *more = (u8 *)ask(CALL_MEMORY, pages, 0, 0, 0);
      if (!more) { say("out of memory, %u bytes wanted", bytes); ask(CALL_EXIT, 99, 0, 0, 0); }
      if (more != fresh_end) fresh = more;              // usually the new piece follows the old one
      fresh_end = more + pages * 4096;
    }
    p = (struct piece *)fresh;
    fresh += size;
  }
  p->kind = kind;
  memset((u8 *)p + 8, 0, size - 8);
  return (u8 *)p + 8;
}

void give(void *at) {
  if (!at) return;
  struct piece *p = (struct piece *)((u8 *)at - 8);
  p->next = spare[p->kind];
  spare[p->kind] = p;
}

u32 root(u32 v) {
  u32 r = 0;
  for (u32 bit = 1u << 30; bit; bit >>= 2) {
    if (v >= r + bit) v -= r + bit, r = (r >> 1) + bit;
    else r >>= 1;
  }
  return r;
}

int sine(int turn) {
  // A parabola through the right points, bent a little towards the real curve.
  turn &= 1023;
  int half = turn & 511, y = half * (512 - half) >> 4;            // 0..4096
  y = (y * (3174 + (922 * y >> 12))) >> 12;
  return turn & 512 ? -y : y;
}

int angle(int dy, int dx) {
  int x = dx < 0 ? -dx : dx, y = dy < 0 ? -dy : dy;
  if (!x && !y) return 0;
  while (x > 30000 || y > 30000) x >>= 1, y >>= 1;
  int lo = min(x, y), hi = max(x, y), t = lo * 4096 / hi;         // 0..1 as 0..4096
  int a = (t * 128 + (t * (4096 - t) >> 12) * 44) >> 12;          // an eighth of a turn is 128
  if (y > x) a = 256 - a;
  if (dx < 0) a = 512 - a;
  if (dy < 0) a = 1024 - a;
  return a & 1023;
}

u32 random(void) {
  static u32 s;
  if (!s) { u64 t; __asm__ volatile("rdtsc" : "=A"(t)); s = t | 1; }
  s ^= s << 13, s ^= s >> 17, s ^= s << 5;
  return s;
}
