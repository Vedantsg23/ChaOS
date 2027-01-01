// Where it all begins.
#include "kernel.h"

struct boot boot;

struct multiboot {
  u32 flags, low, high, device, words, mods, modules, syms[4], map_size, map;
};

// Loaders describe the machine in their own ways. Ours hands over a struct boot;
// a multiboot loader gets its answers copied into one.
void boot_read(u32 magic, u32 info) {
  if (magic == BOOT_MAGIC) { memcpy(&boot, VIRT(info), sizeof boot); return; }
  boot.magic = magic;
  if (magic != 0x2BADB002) panic("started by a stranger (%x)", magic);
  const struct multiboot *m = VIRT(info);
  if (m->flags & 4) {
    const char *w = VIRT(m->words);
    for (int i = 0; i < 255 && w[i]; i++) boot.words[i] = w[i];
  }
  if (m->flags & 64) {
    for (u32 at = m->map; at < m->map + m->map_size && boot.regions < 32;) {
      const u32 *e = VIRT(at);
      if (e[5] == 1 && !e[2]) {
        boot.region[boot.regions].base = e[1];
        boot.region[boot.regions++].size = e[4] || e[1] + e[3] < e[1] ? ~0u - e[1] : e[3];
      }
      at += e[0] + 4;
    }
  } else if (m->flags & 1) {
    boot.region[0].base = 0x100000, boot.region[0].size = m->high * 1024;
    boot.regions = 1;
  }
}

u32 boot_number(const char *name, u32 otherwise) {
  u32 n = strlen(name);
  for (const char *w = boot.words; *w; w++) {
    if ((w != boot.words && w[-1] != ' ') || strncmp(w, name, n) || w[n] != '=') continue;
    w += n + 1;
    int minus = *w == '-', v = 0;
    for (w += minus; *w >= '0' && *w <= '9'; w++) v = v * 10 + *w - '0';
    return minus ? -v : v;
  }
  return otherwise;
}

void kernel_main(u32 magic, u32 info) {
  serial_init();
  cpu_init();
  boot_read(magic, info);
  memory_init();
  time_init();
  note("ChaOS is waking up, %u MB of memory", memory_pages / 256);
  process_init();
  screen_init();
  disk_init();
  log_init();
  process_thread("log", log_writer);
  if (!process_start("canvas")) panic("the canvas doesn't start");
  input_init();
  note("ready, screen %u x %u", boot.width, boot.height);
  idle();
}
