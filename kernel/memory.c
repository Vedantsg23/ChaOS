// Memory: which pages are free, who sees which page, and small pieces for the
// kernel itself.
#include "kernel.h"

#define MOST 0x30000000u                      // 768 MB is as far as the kernel looks
u32 memory_pages, free_pages;
static u32 used[MOST / PAGE / 32];            // one bit for every page
static u32 look_from;
extern u8 image_start[], bss_end[];

static void mark(u32 from, u32 to, int in_use) {
  for (u32 p = from; p < to; p++) {
    u32 bit = 1u << (p & 31), *word = &used[p >> 5];
    if (in_use && !(*word & bit)) *word |= bit, free_pages--;
    if (!in_use && (*word & bit)) *word &= ~bit, free_pages++;
  }
}

void memory_init(void) {
  memset(used, 0xFF, sizeof used);
  for (u32 i = 0; i < boot.regions; i++) {
    u32 base = boot.region[i].base, size = boot.region[i].size;
    if (base >= MOST) continue;
    if (size > MOST - base) size = MOST - base;
    mark((base + PAGE - 1) / PAGE, (base + size) / PAGE, 0);
  }
  mark(0, 256, 1);                            // the first megabyte belongs to the machine
  mark(PHYS(image_start) / PAGE, (PHYS(bss_end) + PAGE - 1) / PAGE, 1);
  memory_pages = free_pages;
  kernel_dir[0] = kernel_dir[1] = kernel_dir[2] = kernel_dir[3] = 0;   // from now on address 0 is nowhere
  __asm__ volatile("mov %%cr3, %%eax; mov %%eax, %%cr3" ::: "eax");
  must(free_pages > 1024);
}

u32 pages_get(u32 n) {
  for (int again = 0; again < 2; again++, look_from = 0) {
    u32 run = 0;
    for (u32 p = look_from; p < MOST / PAGE; p++) {
      if (!run && !(p & 31) && used[p >> 5] == 0xFFFFFFFF) { p += 31; continue; }
      run = used[p >> 5] >> (p & 31) & 1 ? 0 : run + 1;
      if (run < n) continue;
      u32 first = p + 1 - n;
      mark(first, p + 1, 1);
      look_from = p + 1;
      memset(VIRT(first * PAGE), 0, n * PAGE);
      return first * PAGE;
    }
  }
  return 0;
}

void pages_put(u32 at, u32 n) {
  must(at && !(at & (PAGE - 1)) && at < MOST);
  mark(at / PAGE, at / PAGE + n, 0);
  if (at / PAGE < look_from) look_from = at / PAGE;
}

// Small pieces come in powers of two. Each has a few bytes in front that say how
// big it is, and that it's really one of ours.
struct piece { u32 kind, mark; struct piece *next; };
static struct piece *free_piece[12];

void *get(u32 size) {
  u32 kind = 5;
  size += 8;
  while (kind < 12 && 1u << kind < size) kind++;
  struct piece *p;
  if (kind == 12) {
    u32 n = (size + PAGE - 1) / PAGE, at = pages_get(n);
    if (!at) return NULL;
    p = VIRT(at);
    p->kind = 100 + n;
  } else {
    if (!free_piece[kind]) {
      u32 at = pages_get(1);
      if (!at) return NULL;
      for (u32 o = 0; o < PAGE; o += 1u << kind) {
        p = VIRT(at + o);
        p->kind = kind, p->next = free_piece[kind], free_piece[kind] = p;
      }
    }
    p = free_piece[kind];
    free_piece[kind] = p->next;
  }
  p->mark = 0x5A5A5A5A;
  return (u8 *)p + 8;
}

void put(void *at) {
  if (!at) return;
  struct piece *p = (void *)((u8 *)at - 8);
  must(p->mark == 0x5A5A5A5A);
  p->mark = 0;
  if (p->kind >= 100) pages_put(PHYS(p), p->kind - 100);
  else p->next = free_piece[p->kind], free_piece[p->kind] = p;
}

// ---- address spaces

u32 space_new(void) {
  u32 dir = pages_get(1);
  if (dir) memcpy((u32 *)VIRT(dir) + 768, kernel_dir + 768, 1024);
  return dir;
}

u32 *space_entry(u32 dir, u32 virt, int make) {
  u32 *d = (u32 *)VIRT(dir) + (virt >> 22);
  if (!(*d & PRESENT)) {
    u32 table = make ? pages_get(1) : 0;
    if (!table) return NULL;
    *d = table | PRESENT | WRITE | USER;
  }
  return (u32 *)VIRT(*d & ~4095u) + (virt >> 12 & 1023);
}

int space_map(u32 dir, u32 virt, u32 phys, u32 flags) {
  u32 *e = space_entry(dir, virt, 1);
  if (!e) return 0;
  *e = phys | flags | PRESENT;
  __asm__ volatile("invlpg (%0)" :: "r"(virt) : "memory");
  return 1;
}

void space_free(u32 dir) {
  u32 *d = VIRT(dir);
  for (int i = 0; i < 768; i++) {
    if (!(d[i] & PRESENT)) continue;
    u32 *t = VIRT(d[i] & ~4095u);
    for (int k = 0; k < 1024; k++)
      if ((t[k] & PRESENT) && !(t[k] & BORROWED)) pages_put(t[k] & ~4095u, 1);
    pages_put(d[i] & ~4095u, 1);
  }
  pages_put(dir, 1);
}

// Is this piece of memory really the program's own? Nothing a program says about
// addresses is believed without asking here first.
int user_ok(u32 dir, u32 at, u32 size, int write) {
  if (!size) return 1;
  if (at >= KBASE || size > KBASE - at) return 0;
  for (u32 p = at & ~4095u; p < at + size; p += PAGE) {
    u32 *e = space_entry(dir, p, 0);
    u32 need = PRESENT | USER | (write ? WRITE : 0);
    if (!e || (*e & need) != need) {
      if (!process_grow_stack(p)) return 0;
    }
  }
  return 1;
}
