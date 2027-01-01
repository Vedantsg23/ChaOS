// The log. ChaOS has no files. It has one long list of everything you did, in
// the order you did it, and it only ever adds to the end.
//
// - A sector that was written is never written again, so a power cut can only
//   lose the sectors that were on their way, never anything older.
// - Every sector says which number it is and carries a checksum. After a power
//   cut we read until the first sector that isn't right. That's where we were.
// - Every page you write on has its own key, and is locked with it. Throwing a
//   page away means destroying its key: what's left can't be read by anybody.
// - There are two halves. When one is nearly full, all that is still alive is
//   copied to the other one, and a single sector says "the other one, now".
#include "kernel.h"

#define DATA 492
#define SLOTS 1024
#define HALVES_AT (8 + SLOTS)
#define LONGEST 16000
#define CHUNKS 8192                                     // of 8 sectors: at most 32 MB in a half

struct page { u16 magic, session; u32 epoch, seq; u16 used, first; u8 data[DATA]; u32 crc; };
struct header { u16 size; u8 type, flags; u16 slot, gen; };
struct cover { u32 magic, epoch, half; u8 rest[496]; u32 crc; };
struct key { u32 magic, slot, gen; u8 key[32], rest[464]; u32 crc; };
_Static_assert(sizeof(struct page) == 512 && sizeof(struct cover) == 512 && sizeof(struct key) == 512, "a sector is 512 bytes");

struct half { u32 start, tail, epoch, session; u32 chunk[CHUNKS]; };
static struct half halves[2], *now = &halves[0];
static struct { u16 gen; u8 key[32]; } keys[SLOTS];
static u32 written, work, tidying, disk_bad;
u32 log_kept, log_sectors, log_tail;

// ---- checksum and cipher

static u32 crc_table[4][256];

static u32 crc(const void *at, u32 n) {
  const u32 *p = at;
  u32 c = ~0u;
  for (n /= 4; n--;) {
    c ^= *p++;
    c = crc_table[3][c & 255] ^ crc_table[2][c >> 8 & 255] ^ crc_table[1][c >> 16 & 255] ^ crc_table[0][c >> 24];
  }
  return ~c;
}

static void chacha(u32 out[16], const u8 key[32], u32 counter, u32 a, u32 b, u32 c) {
  u32 s[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 }, x[16];
  memcpy(s + 4, key, 32);
  s[12] = counter, s[13] = a, s[14] = b, s[15] = c;
  memcpy(x, s, 64);
#define ROL(v, n) ((v) << (n) | (v) >> (32 - (n)))
#define Q(a, b, c, d) \
  a += b, d ^= a, d = ROL(d, 16), c += d, b ^= c, b = ROL(b, 12), a += b, d ^= a, d = ROL(d, 8), c += d, b ^= c, b = ROL(b, 7)
  for (int i = 0; i < 10; i++) {
    Q(x[0], x[4], x[8], x[12]); Q(x[1], x[5], x[9], x[13]); Q(x[2], x[6], x[10], x[14]); Q(x[3], x[7], x[11], x[15]);
    Q(x[0], x[5], x[10], x[15]); Q(x[1], x[6], x[11], x[12]); Q(x[2], x[7], x[8], x[13]); Q(x[3], x[4], x[9], x[14]);
  }
  for (int i = 0; i < 16; i++) out[i] = x[i] + s[i];
}

static u8 pool[32];
static u32 drawn;
void random_stir(u32 something) {                       // the exact moment of every key and movement goes in
  u32 *p = (u32 *)pool, t = cycles();
  p[t & 7] ^= something * 0x9E3779B9 ^ t;
  p[(t >> 3) & 7] += ROL(t, 13);
}
void random_bytes(void *to, u32 n) {
  u32 block[16];
  random_stir(time_wall());
  for (u8 *at = to; n;) {
    chacha(block, pool, drawn++, cycles(), 1, 2);
    memcpy(pool, block, 32);                            // what was used before can't be worked out afterwards
    u32 k = min(n, 32);
    memcpy(at, block + 8, k);
    at += k, n -= k;
  }
}

// ---- pages

static struct page *page_at(struct half *h, u32 seq, int make) {
  if (seq >= log_sectors) return NULL;
  u32 *c = &h->chunk[seq / 8];
  if (!*c && make) *c = pages_get(1);
  return *c ? (struct page *)VIRT(*c) + (seq & 7) : NULL;
}

static struct page *begin_page(struct half *h, u32 seq) {
  struct page *p = page_at(h, seq, 1);
  if (!p) return NULL;
  memset(p, 0, sizeof *p);
  p->magic = 0x6843, p->session = h->session, p->epoch = h->epoch, p->seq = seq, p->first = 0xFFFF;
  return p;
}

static void finish_page(struct half *h) {
  struct page *p = page_at(h, h->tail, 0);
  p->crc = crc(p, 508);
  h->tail++;
  if (h == now) log_tail = h->tail;
}

static int good(const struct page *p, const struct half *h, u32 seq) {
  return p->magic == 0x6843 && p->epoch == h->epoch && p->seq == seq && p->used <= DATA && p->crc == crc(p, 508);
}

// ---- adding

static int add(struct half *h, struct keep *k, u32 gen) {
  const u8 *from = k->data;
  if (h->tail + k->size / DATA + 4 >= log_sectors) return -2;
  for (u32 s = h->tail; s <= h->tail + k->size / DATA + 1; s++)
    if (!page_at(h, s, 1)) return -2;                   // all the memory first, so that nothing stops halfway
  struct page *p = page_at(h, h->tail, 1);
  if (!p->magic) p = begin_page(h, h->tail);
  if (DATA - p->used < (int)sizeof(struct header)) finish_page(h), p = begin_page(h, h->tail);
  struct header head = { k->size, k->type, k->flags, k->slot, gen };
  k->at = h->tail << 9 | p->used;
  if (p->first == 0xFFFF) p->first = p->used;
  memcpy(p->data + p->used, &head, sizeof head);
  p->used += sizeof head;
  u32 block[16];
  for (u32 i = 0; i < k->size;) {
    if (p->used == DATA) finish_page(h), p = begin_page(h, h->tail);
    u32 n = min(min(k->size - i, DATA - p->used), 64 - (i & 63));
    if (!(i & 63)) chacha(block, keys[k->slot].key, i / 64, h->epoch, k->at, k->slot);
    const u8 *b = (const u8 *)block + (i & 63);
    for (u32 j = 0; j < n; j++) p->data[p->used + j] = from[i + j] ^ b[j];
    p->used += n, i += n;
  }
  return 0;
}

int log_add(struct keep *k) {
  while (tidying) sleep_on(&tidying, 0);
  if (k->size > LONGEST || k->slot >= SLOTS || !keys[k->slot].gen) return -1;
  int ok = add(now, k, keys[k->slot].gen);
  log_tail = now->tail;
  wake(&work);
  return ok;
}

// ---- reading

// Finds the first living record at or after r->at.
static int find(struct half *h, struct reading *r) {
  u32 seq = r->at >> 9, off = r->at & 511, block[16];
  for (;;) {
    struct page *p = seq <= h->tail ? page_at(h, seq, 0) : NULL;
    if (!p || !p->magic) return 0;
    if (p->used < off + sizeof(struct header)) {
      if (++seq > h->tail || !(p = page_at(h, seq, 0)) || !p->magic) return 0;
      off = p->first == 0xFFFF ? DATA : p->first;
      continue;
    }
    struct header head;
    memcpy(&head, p->data + off, sizeof head);
    u32 at = seq << 9 | off, left = head.size, done = 0;
    int alive = head.slot < SLOTS && keys[head.slot].gen == head.gen, cut = 0;
    off += sizeof head;
    while (left) {
      if (off >= p->used) {
        p = ++seq <= h->tail ? page_at(h, seq, 0) : NULL;
        off = 0;
        if (!p || !p->magic || !p->first) { cut = 1; break; }   // the power went while this was being written
      }
      u32 n = min(min(left, p->used - off), 64 - (done & 63));
      if (alive && done < r->size) {
        if (!(done & 63)) chacha(block, keys[head.slot].key, done / 64, h->epoch, at, head.slot);
        for (u32 j = 0; j < n && done + j < r->size; j++)
          ((u8 *)r->data)[done + j] = p->data[off + j] ^ ((u8 *)block)[(done & 63) + j];
      }
      done += n, left -= n, off += n;
    }
    if (cut || !alive) continue;
    *r = (struct reading){ at, r->data, head.size, head.slot, head.type, head.flags, seq << 9 | off };
    return 1;
  }
}

int log_read(struct reading *r) {
  while (tidying) sleep_on(&tidying, 0);
  return find(now, r);
}

// ---- keys

static int write_key(u32 slot, int destroy) {
  static struct key k;
  memset(&k, 0, sizeof k);
  if (!destroy) {
    k.magic = 0x59454B43, k.slot = slot, k.gen = keys[slot].gen;
    memcpy(k.key, keys[slot].key, 32);
    k.crc = crc(&k, 508);
  }
  if (!disk_size) return 1;
  int ok = disk_write(8 + slot, &k, 1) && disk_settle();
  memset(&k, 0, sizeof k);
  return ok;
}

int log_key(u32 slot, u32 action) {
  while (tidying) sleep_on(&tidying, 0);
  if (action == KEY_EXISTS) return slot < SLOTS && keys[slot].gen && !(keys[slot].gen & 0x8000);
  if (action == KEY_NEW) {
    static u16 gens[SLOTS];
    for (u32 i = 1; i < SLOTS; i++) {
      slot = i;
      if (keys[slot].gen) continue;
      random_bytes(keys[slot].key, 32);
      random_bytes(&gens[slot], 2);
      keys[slot].gen = (gens[slot] & 0x7FFF) | 1;       // a new number, so that old leftovers don't look like ours
      if (write_key(slot, 0)) return slot;
      keys[slot].gen = 0;
      return -1;
    }
    return -2;
  }
  if (action == KEY_DESTROY && slot > 0 && slot < SLOTS) {
    memset(&keys[slot], 0, sizeof keys[slot]);
    return write_key(slot, 1) ? 0 : -1;
  }
  return -1;
}

// ---- carrying it to the disk

static int carry(struct half *h, u32 from, u32 to) {
  while (from < to) {
    u32 n = min(8 - (from & 7), to - from);             // pages in one chunk lie side by side
    if (!disk_write(h->start + from, page_at(h, from, 0), n)) return 0;
    from += n;
  }
  return disk_settle();
}

static int write_cover(struct half *h) {
  static struct cover c;
  memset(&c, 0, sizeof c);
  c.magic = 0x4F414843, c.epoch = h->epoch, c.half = h - halves;
  c.crc = crc(&c, 508);
  return disk_write(h->epoch & 1, &c, 1) && disk_settle();   // the other copy stays as it was
}

static void drop_chunks(struct half *h) {
  for (int i = 0; i < CHUNKS; i++)
    if (h->chunk[i]) pages_put(h->chunk[i], 1), h->chunk[i] = 0;
}

static void tidy(void) {
  struct half *to = &halves[now == &halves[0]];
  static u8 data[LONGEST];
  drop_chunks(to);
  to->tail = 0, to->epoch = now->epoch + 1, to->session = 1;
  struct reading r = { 0, data, sizeof data, 0, 0, 0, 0 };
  u32 before = now->tail;
  while (find(now, &r)) {
    struct keep k = { r.slot, r.type, r.flags, data, r.size, 0 };
    if (add(to, &k, keys[r.slot].gen)) { drop_chunks(to); return; }
    r.at = r.next, r.size = sizeof data;
  }
  if (page_at(to, to->tail, 0) && page_at(to, to->tail, 0)->used) finish_page(to);
  if (disk_size && (!carry(to, 0, to->tail) || !write_cover(to))) { drop_chunks(to); return; }
  struct half *old = now;
  now = to;
  log_tail = written = now->tail;
  log_kept = written << 9;
  drop_chunks(old);
  note("log: tidied, %u sectors became %u", before, now->tail);
}

void log_writer(void) {
  for (;;) {
    struct page *p = page_at(now, now->tail, 0);
    int some = p && p->magic && p->used;
    if (written == now->tail && !some) { sleep_on(&work, 0); continue; }
    sleep_on(NULL, 20);                                 // a moment, so that a few records can share a sector
    if (!disk_size || disk_bad) { written = now->tail; sleep_on(&work, 0); continue; }
    p = page_at(now, now->tail, 0);
    if (p && p->magic && p->used) finish_page(now);
    u32 to = now->tail;
    int ok = 0;
    for (int tries = 0; tries < 3 && !ok; tries++) ok = carry(now, written, to);
    if (!ok) { disk_bad = 1, note("log: the disk doesn't take it"); }
    else written = to, log_kept = to << 9;
    struct process *canvas = process_named("canvas");
    u32 kept = ok ? log_kept : ~0u;
    if (canvas) process_send(canvas, 0, MSG_KEPT, &kept, 4);
    if (now->tail > log_sectors - log_sectors / 10) {
      u32 full = now->tail;
      tidying = 1;
      tidy();                                           // places change, so the canvas has to look again
      if (now->tail < full && (canvas = process_named("canvas"))) process_end(canvas, 0);
      tidying = 0, wake(&tidying);
    }
  }
}

// ---- finding out where we were

static void recover(void) {
  u32 seq = 0, session = 0;
  for (;; seq++) {
    if (!(seq & 7)) {
      if (!page_at(now, seq, 1)) break;
      if (!disk_read(now->start + seq, page_at(now, seq, 0), min(8, log_sectors - seq))) break;
    }
    struct page *p = page_at(now, seq, 0);
    if (!p || !good(p, now, seq) || p->session < session) break;
    session = p->session;
  }
  now->session = session + 1;
  now->tail = seq;
  for (u32 s = seq; !(s & 7) ? s == seq : 1; s++) {     // whatever lies behind the end is not ours
    struct page *p = page_at(now, s, 0);
    if (!p) break;
    memset(p, 0, sizeof *p);
  }
}

void log_init(void) {
  for (u32 i = 0; i < 256; i++) {
    u32 c = i;
    for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0);
    crc_table[0][i] = c;
  }
  for (u32 i = 0; i < 256; i++)
    for (int t = 1; t < 4; t++) crc_table[t][i] = crc_table[t - 1][i] >> 8 ^ crc_table[0][crc_table[t - 1][i] & 255];
  for (int i = 0; i < 64; i++) random_stir(i);
  keys[0].gen = 0x8001;                                 // slot 0 is the machine's own, and not a secret

  log_sectors = disk_size ? min((disk_size - HALVES_AT) / 2, CHUNKS * 8) : 16384;
  halves[0].start = HALVES_AT, halves[1].start = HALVES_AT + log_sectors;
  halves[0].epoch = halves[0].session = 1;
  if (!disk_size) return;

  static struct cover c[2];
  disk_read(0, c, 2);
  int best = -1;
  for (int i = 0; i < 2; i++)
    if (c[i].magic == 0x4F414843 && c[i].crc == crc(&c[i], 508) && (best < 0 || c[i].epoch > c[best].epoch)) best = i;
  if (best < 0) {
    note("log: a new disk");
    if (!write_cover(now)) disk_bad = 1;
  } else {
    now = &halves[c[best].half & 1];
    now->epoch = c[best].epoch;
    static struct key k[32];
    for (u32 s = 0; s < SLOTS; s += 32) {
      disk_read(8 + s, k, 32);
      for (u32 i = 0; i < 32; i++)
        if (k[i].magic == 0x59454B43 && k[i].slot == s + i && k[i].crc == crc(&k[i], 508))
          keys[s + i].gen = k[i].gen, memcpy(keys[s + i].key, k[i].key, 32);
    }
    memset(k, 0, sizeof k);
    recover();
  }
  log_tail = written = now->tail;
  log_kept = written << 9;
  note("log: %u of %u sectors used", now->tail, log_sectors);
}
