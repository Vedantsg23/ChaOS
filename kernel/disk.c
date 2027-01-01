// The disk, one sector of 512 bytes at a time, in the oldest way every machine
// still understands.
//
// ChaOS only ever touches a part of a disk that carries its own mark. If there
// is no such part it works from memory, and leaves every disk alone.
#include "kernel.h"

u32 disk_start, disk_size, disk_reads, disk_writes;
static u16 io, control;
static u8 unit;
static int in_use, rang;

static int ready(int want_data) {
  u32 began = ticks;
  for (u32 spins = 0;; spins++) {
    u8 s = in8(io + 7);
    if (!(s & 0x80)) {
      if (s & 0x21) return 0;
      if (!want_data || (s & 8)) return 1;
    }
    if (running && spins > 100) sleep_on(&rang, 10);    // the interrupt or the clock will wake us
    if (running ? ticks - began > 5 * TICKS : spins > 5000000) return 0;
  }
}

static int command(u8 what, u32 lba, u32 n) {
  out8(io + 6, unit | (lba >> 24 & 15));
  for (int i = 0; i < 4; i++) in8(control);
  if (!ready(0)) return 0;
  out8(io + 2, n), out8(io + 3, lba), out8(io + 4, lba >> 8), out8(io + 5, lba >> 16);
  out8(io + 7, what);
  for (int i = 0; i < 4; i++) in8(control);
  return 1;
}

static void lock(void) {
  while (in_use) sleep_on(&in_use, 0);
  in_use = 1;
}
static void unlock(void) { in_use = 0, wake(&in_use); }

static int transfer(u32 lba, void *at, u32 n, int write) {
  lock();
  int ok = command(write ? 0x30 : 0x20, lba, n);
  for (u32 i = 0; ok && i < n; i++) {
    if (!(ok = ready(1))) break;
    u32 words = 256;
    u16 port = io;
    if (write) __asm__ volatile("rep outsw" : "+S"(at), "+c"(words) : "d"(port) : "memory");
    else __asm__ volatile("rep insw" : "+D"(at), "+c"(words) : "d"(port) : "memory");
  }
  if (ok && write) ok = ready(0);
  if (!ok) note("disk: %s failed at %u", write ? "writing" : "reading", lba);
  unlock();
  return ok;
}

int disk_read(u32 sector, void *to, u32 n) {
  must(sector + n <= disk_size);
  for (; n; ) {
    u32 k = min(n, 128);
    if (!transfer(disk_start + sector, to, k, 0)) return 0;
    disk_reads += k, sector += k, n -= k, to = (u8 *)to + k * 512;
  }
  return 1;
}

int disk_write(u32 sector, const void *from, u32 n) {
  must(sector + n <= disk_size);                        // never a sector that isn't ours
  for (; n; ) {
    u32 k = min(n, 128);
    if (!transfer(disk_start + sector, (void *)from, k, 1)) return 0;
    disk_writes += k, sector += k, n -= k, from = (const u8 *)from + k * 512;
  }
  return 1;
}

int disk_settle(void) {
  lock();
  int ok = command(0xE7, 0, 0) && ready(0);
  unlock();
  return ok;
}

void disk_irq(void) {
  in8(io + 7);
  wake(&rang);
}

int disk_init(void) {
  static u16 data[256];
  for (int i = 0; i < 4; i++) {
    io = i < 2 ? 0x1F0 : 0x170, control = i < 2 ? 0x3F6 : 0x376, unit = i & 1 ? 0xF0 : 0xE0;
    out8(io + 6, unit);
    for (int k = 0; k < 4; k++) in8(control);
    u8 s = in8(io + 7);
    if (s == 0xFF || !s) continue;
    out8(io + 2, 0), out8(io + 3, 0), out8(io + 4, 0), out8(io + 5, 0);
    out8(io + 7, 0xEC);
    if (!in8(io + 7) || !ready(1) || in8(io + 4) || in8(io + 5)) continue;
    u32 words = 256;
    void *at = data;
    __asm__ volatile("rep insw" : "+D"(at), "+c"(words) : "d"(io) : "memory");
    u32 sectors = data[60] | data[61] << 16;
    if (!transfer(0, data, 1, 0) || data[255] != 0xAA55) continue;
    for (int p = 0; p < 4; p++) {
      const u8 *e = (const u8 *)data + 446 + 16 * p;
      u32 start, size;
      memcpy(&start, e + 8, 4), memcpy(&size, e + 12, 4);
      if (e[4] != 0xDA || !start || start >= sectors || size > sectors - start || size < 8192) continue;
      static char mark[512];
      if (!transfer(start + 2, mark, 1, 0) || strncmp(mark, "This part of the disk belongs to ChaOS.", 39)) continue;
      disk_start = start, disk_size = size;
      irq_on(i < 2 ? 14 : 15);
      out8(control, 0);
      note("disk: %u MB of it are ours", size / 2048);
      return 1;
    }
  }
  note("disk: none that belongs to ChaOS, working from memory");
  return 0;
}
