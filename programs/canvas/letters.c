// The typeface. Every letter is a few strokes of a pen, because here letters are
// written with light. It's all in the table below, and it's easy to change:
//
//   "0,50 0,0; 0,28 0,50,20 36,50,20 36,0"   is an n: first the stem, then the arch
//
// A stroke goes from point to point; ; lifts the pen. The line under the letters
// is 0, small letters are 50 high and capitals 70. A third number rounds the
// corner.
#include "letters.h"
#include <emmintrin.h>

static const struct { u8 c, wide; const char *way; } shapes[] = {
  { ' ', 14, "" },
  { 'a', 38, "38,25 38,50,20 0,50,20 0,0,20 38,0,20 38,25; 38,50 38,0" },
  { 'b', 38, "0,74 0,0; 0,25 0,50,20 38,50,20 38,0,20 0,0,20 0,25" },
  { 'c', 35, "35,39 35,50,14 0,50,20 0,0,20 35,0,14 35,11" },
  { 'd', 38, "38,25 38,50,20 0,50,20 0,0,20 38,0,20 38,25; 38,74 38,0" },
  { 'e', 38, "0,26 38,26 38,50,20 0,50,20 0,0,20 37,0,13 37,10" },
  { 'f', 25, "27,74 9,74,14 9,0; 0,48 25,48" },
  { 'g', 38, "38,25 38,50,20 0,50,20 0,0,20 38,0,20 38,25; 38,50 38,-21,17 3,-21" },
  { 'h', 36, "0,74 0,0; 0,28 0,50,20 36,50,20 36,0" },
  { 'i', 3, "1,50 1,0; 1,67 1,68" },
  { 'j', 12, "12,50 12,-21,14 -3,-21; 12,67 12,68" },
  { 'k', 33, "0,74 0,0; 32,50 0,20; 11,30 34,0" },
  { 'l', 10, "0,74 0,0,11 11,0" },
  { 'm', 60, "0,50 0,0; 0,28 0,50,18 30,50,18 30,0; 30,28 30,50,18 60,50,18 60,0" },
  { 'n', 36, "0,50 0,0; 0,28 0,50,20 36,50,20 36,0" },
  { 'o', 40, "20,50 0,50,20 0,0,20 40,0,20 40,50,20 20,50" },
  { 'p', 38, "0,50 0,-22; 0,25 0,50,20 38,50,20 38,0,20 0,0,20 0,25" },
  { 'q', 38, "38,25 38,50,20 0,50,20 0,0,20 38,0,20 38,25; 38,50 38,-22" },
  { 'r', 23, "0,50 0,0; 0,27 0,50,19 24,50" },
  { 's', 33, "31,43 31,50,8 0,50,13 0,26,12 33,26,12 33,0,13 0,0,9 0,8" },
  { 't', 26, "9,66 9,0,14 27,0; 0,50 25,50" },
  { 'u', 36, "0,50 0,0,20 36,0,20 36,24; 36,50 36,0" },
  { 'v', 36, "0,50 18,0,3 36,50" },
  { 'w', 54, "0,50 14,0,3 27,40,3 40,0,3 54,50" },
  { 'x', 33, "0,50 33,0; 33,50 0,0" },
  { 'y', 36, "0,50 0,0,20 36,0,20 36,24; 36,50 36,-21,17 2,-21" },
  { 'z', 32, "0,50 32,50,2 0,0,2 33,0" },
  { 'A', 50, "0,0 25,70,5 50,0; 8,23 42,23" },
  { 'B', 46, "0,0 0,70 41,70,17 41,37,16 2,37; 2,37 46,37,18 46,0,18 0,0" },
  { 'C', 47, "47,54 47,70,20 0,70,26 0,0,26 47,0,20 47,16" },
  { 'D', 48, "0,70 0,0 48,0,28 48,70,28 0,70" },
  { 'E', 40, "40,70 0,70 0,0 41,0; 0,36 35,36" },
  { 'F', 39, "40,70 0,70 0,0; 0,36 34,36" },
  { 'G', 49, "47,55 47,70,20 0,70,26 0,0,26 49,0,22 49,33 28,33" },
  { 'H', 47, "0,70 0,0; 47,70 47,0; 0,36 47,36" },
  { 'I', 20, "0,70 20,70; 10,70 10,0; 0,0 20,0" },
  { 'J', 34, "34,70 34,0,21 0,0,18 0,15" },
  { 'K', 44, "0,70 0,0; 43,70 0,27; 15,42 45,0" },
  { 'L', 37, "0,70 0,0 38,0" },
  { 'M', 57, "0,0 0,70 28,24,3 57,70 57,0" },
  { 'N', 47, "0,0 0,70 47,0 47,70" },
  { 'O', 51, "25,70 0,70,26 0,0,26 51,0,26 51,70,26 25,70" },
  { 'P', 44, "0,0 0,70 44,70,20 44,31,20 0,31" },
  { 'Q', 51, "25,70 0,70,26 0,0,26 51,0,26 51,70,26 25,70; 33,17 53,-6" },
  { 'R', 45, "0,0 0,70 44,70,20 44,33,20 0,33; 24,33 46,0" },
  { 'S', 46, "44,57 44,70,15 0,70,18 0,37,17 46,37,17 46,0,18 0,0,15 0,13" },
  { 'T', 47, "0,70 47,70; 23,70 23,0" },
  { 'U', 47, "0,70 0,0,26 47,0,26 47,70" },
  { 'V', 48, "0,70 24,0,4 48,70" },
  { 'W', 70, "0,70 18,0,3 35,58,3 52,0,3 70,70" },
  { 'X', 45, "0,70 45,0; 45,70 0,0" },
  { 'Y', 47, "0,70 23,33 47,70; 23,33 23,0" },
  { 'Z', 46, "0,70 46,70,2 0,0,2 47,0" },
  { '0', 42, "21,70 0,70,21 0,0,21 42,0,21 42,70,21 21,70; 21,34 21,36" },
  { '1', 42, "8,56 23,70 23,0; 9,0 37,0" },
  { '2', 42, "1,55 1,70,17 40,70,19 40,37,12 0,0 43,0" },
  { '3', 42, "1,58 1,70,14 40,70,17 40,37,15 16,37; 16,37 43,37,17 43,0,18 0,0,16 0,13" },
  { '4', 42, "30,70 0,20 44,20; 32,42 32,0" },
  { '5', 42, "38,70 5,70 2,39 42,46,21 42,0,21 0,0,16 0,12" },
  { '6', 42, "36,70 0,70,34 0,0,21 42,0,21 42,42,21 0,42,20 0,20" },
  { '7', 42, "0,70 42,70,2 14,0" },
  { '8', 42, "21,37 3,37,16 3,70,16 39,70,16 39,37,16 21,37 0,37,18 0,0,18 42,0,18 42,37,18 21,37" },
  { '9', 42, "6,0 42,0,34 42,70,21 0,70,21 0,28,21 42,28,20 42,50" },
  { '.', 3, "1,0 1,1" },
  { ',', 5, "3,1 -2,-12" },
  { ':', 3, "1,2 1,3; 1,38 1,39" },
  { ';', 5, "3,38 3,39; 3,1 -2,-12" },
  { '!', 3, "1,70 1,20; 1,0 1,1" },
  { '?', 36, "0,56 0,70,16 36,70,17 36,41,12 17,32,9 17,20; 17,0 17,1" },
  { '\'', 3, "1,72 1,58" },
  { '"', 13, "0,72 0,58; 13,72 13,58" },
  { '(', 13, "13,80 0,58,16 0,6,16 13,-16" },
  { ')', 13, "0,80 13,58,16 13,6,16 0,-16" },
  { '[', 12, "13,80 0,80 0,-14 13,-14" },
  { ']', 12, "0,80 13,80 13,-14 0,-14" },
  { '{', 16, "17,80 8,80,8 8,33,6 0,33; 0,33 8,33,6 8,-14,8 17,-14" },
  { '}', 16, "0,80 9,80,8 9,33,6 17,33; 17,33 9,33,6 9,-14,8 0,-14" },
  { '<', 34, "34,56 0,35,2 34,14" },
  { '>', 34, "0,56 34,35,2 0,14" },
  { '/', 30, "30,76 0,-8" },
  { '\\', 30, "0,76 30,-8" },
  { '|', 3, "1,80 1,-14" },
  { '+', 36, "0,35 36,35; 18,53 18,17" },
  { '-', 26, "0,33 26,33" },
  { '=', 36, "0,45 36,45; 0,25 36,25" },
  { '*', 28, "14,64 14,34; 1,56 27,42; 27,56 1,42" },
  { '%', 50, "9,70 0,70,9 0,50,9 19,50,9 19,70,9 9,70; 41,20 31,20,9 31,0,9 50,0,9 50,20,9 41,20; 44,70 6,0" },
  { '&', 48, "48,0 8,50,10 8,70,11 33,70,11 33,50,9 0,28,12 0,0,16 36,0,18 46,26" },
  { '@', 58, "40,33 40,46,12 17,46,13 17,20,13 40,20,12 40,33; 40,46 40,20,8 58,20,8 58,68,24 0,68,26 0,-8,26 48,-8" },
  { '#', 42, "14,66 8,4; 34,66 28,4; 0,46 42,46; 0,24 42,24" },
  { '$', 42, "40,54 40,62,12 0,62,16 0,35,15 42,35,15 42,8,16 0,8,12 0,16; 21,74 21,-4" },
  { '^', 30, "0,50 15,70 30,50" },
  { '_', 40, "0,-10 40,-10" },
  { '`', 10, "0,74 10,62" },
  { '~', 40, "0,30 0,40,7 20,40,7 20,30,7 40,30,7 40,42" },
  { TIMES, 32, "1,51 31,19; 31,51 1,19" },
  { DIVIDE, 36, "0,35 36,35; 18,54 18,55; 18,15 18,16" },
  { DEGREE, 18, "9,72 0,72,9 0,54,9 18,54,9 18,72,9 9,72" },
  { RUPEE, 42, "0,70 42,70; 0,51 42,51; 4,70 31,70,16 31,32,16 2,32 32,0" },
  { RIGHT, 46, "0,35 46,35; 30,51 46,35 30,19" },
  { LEFT, 46, "46,35 0,35; 16,51 0,35 16,19" },
  { TICK, 46, "0,34 15,14,2 46,60" },
  { ROOT, 30, "0,28 8,32 18,0 30,70" },
  { SQUARED, 22, "1,62 1,72,8 21,72,9 21,58,6 0,38 22,38" },
  { PAGES, 60, "24,50 0,50,9 0,0,9 44,0,9 44,50,9 24,50; 14,64 60,64,10 60,16" },
  { NEW_PAGE, 50, "25,66 0,66,9 0,2,9 50,2,9 50,66,9 25,66; 25,48 25,20; 11,34 39,34" },
  { BELL, 50, "0,13 8,24,5 8,62,25 42,62,25 42,24,5 50,13 0,13; 18,3 25,-2,5 32,3; 25,62 25,70" },
  { BIN, 44, "0,56 44,56; 6,56 10,0,6 34,0,6 38,56; 14,56 14,68,5 30,68,5 30,56" },
};

#define MOST_POINTS 5200
static struct point pen[MOST_POINTS];
static u8 lifted[MOST_POINTS];                           // the pen comes down here
static struct { u16 first, count; float way; } ways[256];
static u8 wide_of[256];

static int number(const char **s) {
  int minus = **s == '-', v = 0;
  for (*s += minus; **s >= '0' && **s <= '9'; (*s)++) v = v * 10 + **s - '0';
  return minus ? -v : v;
}

void letters_make(void) {
  int n = 0;
  for (int i = 0; i < COUNT(shapes); i++) {
    const char *s = shapes[i].way;
    u8 c = shapes[i].c;
    wide_of[c] = shapes[i].wide;
    ways[c].first = n;
    while (*s) {
      struct { float x, y, r; } v[24];
      int m = 0;
      for (; *s && *s != ';'; m++) {
        while (*s == ' ') s++;
        v[m].x = number(&s), s++, v[m].y = number(&s), v[m].r = 0;
        if (*s == ',') s++, v[m].r = number(&s);
      }
      if (*s) s++;
      for (int k = 0; k < m; k++) {
        lifted[n] = !k;
        if (!k || k == m - 1 || !v[k].r) { pen[n++] = (struct point){ v[k].x / 100, v[k].y / 100 }; continue; }
        float ax = v[k - 1].x - v[k].x, ay = v[k - 1].y - v[k].y, bx = v[k + 1].x - v[k].x, by = v[k + 1].y - v[k].y;
        float a = v[k].r / maxf(rootf(ax * ax + ay * ay), 1), b = v[k].r / maxf(rootf(bx * bx + by * by), 1);
        for (int q = 0; q <= 7; q++) {                   // a corner, bent between the two sides
          float t = q / 7.0f, u = 1 - t, p0 = u * u, p1 = 2 * u * t, p2 = t * t;
          // halfway between a circle and the sharper curve that a screen likes
          pen[n].x = (p0 * (v[k].x + ax * a) + p1 * v[k].x + p2 * (v[k].x + bx * b)) / 100;
          pen[n].y = (p0 * (v[k].y + ay * a) + p1 * v[k].y + p2 * (v[k].y + by * b)) / 100;
          lifted[n++] = 0;
        }
      }
    }
    ways[c].count = n - ways[c].first;
    for (int k = ways[c].first + 1; k < n; k++)
      if (!lifted[k]) ways[c].way += rootf((pen[k].x - pen[k - 1].x) * (pen[k].x - pen[k - 1].x) + (pen[k].y - pen[k - 1].y) * (pen[k].y - pen[k - 1].y));
  }
  if (n > MOST_POINTS) say("too many points in the letters: %d", n);
}

float letter_wide(u8 c) { return ((wide_of[c] ? wide_of[c] : 30) + 15) * 0.01f; }
float letter_way(u8 c) { return ways[c].way; }

float text_wide(const char *s, int n, float size) {
  float w = 0;
  for (int i = 0; i < n && s[i]; i++) w += letter_wide(s[i]);
  return w * size;
}

// ---- letters are drawn once for every size and colour, and kept

struct stamp { u32 key; i16 x, y, w, h; u32 *px; };
#define KEPT 1024
static struct stamp kept[KEPT];
static u32 kept_bytes;

static const struct stamp *stamp(u8 c, float size, int hue, int half) {
  u32 key = 1u << 31 | (u32)nearest(size * 8) << 12 | half << 11 | hue << 8 | c, i = key * 0x9E3779B1 >> 22;
  for (int tries = 0; kept[i].key && kept[i].key != key; i = (i + 1) % KEPT)
    if (++tries > 40 || kept_bytes > 12000000) {         // too crowded: start again with an empty shelf
      for (int k = 0; k < KEPT; k++) give(kept[k].px), kept[k] = (struct stamp){ 0 };
      kept_bytes = 0;
      break;
    }
  if (kept[i].key == key) return &kept[i];
  struct stamp m = { key, 0, 0, 0, 0, NULL };
  if (ways[c].count) {
    float x0 = 9, x1 = -9, y0 = 9, y1 = -9;
    for (int k = ways[c].first; k < ways[c].first + ways[c].count; k++) {
      x0 = minf(x0, pen[k].x), x1 = maxf(x1, pen[k].x), y0 = minf(y0, pen[k].y), y1 = maxf(y1, pen[k].y);
    }
    int edge = min(20, up(pen_for(size) * 3 + 10));
    m.x = down(x0 * size) - edge, m.y = down(-y1 * size) - edge;
    m.w = up(x1 * size) + edge + 1 - m.x, m.h = up(-y0 * size) + edge + 1 - m.y;
    struct picture p = { take(m.w * m.h * 4), m.w, m.h };
    letter_part(p, half * 0.5f - m.x, -m.y, size, c, hue, 0, 99, NULL);
    m.px = p.px;
    kept_bytes += m.w * m.h * 4;
  }
  kept[i] = m;
  return &kept[i];
}

struct area letter_part(struct picture p, float x, float y, float size, u8 c, int hue, float from, float to, struct point *tip) {
  struct area on = { 0, 0, 0, 0 };
  float way = 0, thick = pen_for(size);
  for (int k = ways[c].first; k < ways[c].first + ways[c].count; k++) {
    struct point b = { x + pen[k].x * size, y - pen[k].y * size };
    if (lifted[k]) {
      if (tip && way <= to) *tip = b;
      continue;
    }
    struct point a = { x + pen[k - 1].x * size, y - pen[k - 1].y * size };
    float far = rootf((pen[k].x - pen[k - 1].x) * (pen[k].x - pen[k - 1].x) + (pen[k].y - pen[k - 1].y) * (pen[k].y - pen[k - 1].y));
    float next = way + far;
    if (next >= from && way <= to && far > 0) {
      if (next > to) { float t = (to - way) / far; b.x = mixf(a.x, b.x, t), b.y = mixf(a.y, b.y, t); }
      on = around(on, line(p, a, b, thick, hue));
      if (tip) *tip = b;
    }
    way = next;
  }
  return on;
}

struct point letter_point(u8 c, float to) {
  float way = 0;
  struct point last = { 0, 0 };
  for (int k = ways[c].first; k < ways[c].first + ways[c].count; k++) {
    if (!lifted[k]) {
      float dx = pen[k].x - last.x, dy = pen[k].y - last.y, far = rootf(dx * dx + dy * dy);
      if (way + far >= to && far > 0) { float t = (to - way) / far; return (struct point){ last.x + dx * t, last.y + dy * t }; }
      way += far;
    }
    last = pen[k];
  }
  return last;
}

// Puts one more letter on the shelf, the likely ones first, so that nobody who
// writes has to wait for a letter. Answers 0 when they're all there.
int letter_ahead(float size, int hue) {
  static const char likely[] = "etaoinshrdlucmfwypvbgkjqxz0123456789.,=+-ETAOINSHRDLUCMFWYPVBGKJQXZ?!'/*:()\"%";
  static u32 at, is_for;
  u32 want = (u32)nearest(size * 8) << 3 | hue;
  if (want != is_for) is_for = want, at = 0;
  for (; at < 2 * (sizeof likely - 1); at++) {
    u32 before = kept_bytes;
    stamp(likely[at / 2], size, hue, at & 1);
    if (kept_bytes != before) return 1;
  }
  return 0;
}

struct area letter_draw(struct picture p, float x, float y, float size, u8 c, int hue) {
  int ix = down(x), half = x - ix >= 0.5f;
  const struct stamp *m = stamp(c, size, hue, half);
  if (!m->px) return (struct area){ 0, 0, 0, 0 };
  int ox = ix + m->x, oy = nearest(y) + m->y;
  struct area on = both(area(ox, oy, m->w, m->h), area(0, 0, p.w, p.h));
  for (int r = on.y0; r < on.y1; r++) {
    u32 *d = p.px + r * p.w + on.x0;
    const u32 *s = m->px + (r - oy) * m->w + on.x0 - ox;
    int n = on.x1 - on.x0;
    for (; n >= 4; n -= 4, d += 4, s += 4)
      _mm_storeu_si128((__m128i *)d, _mm_max_epu8(_mm_loadu_si128((const __m128i *)d), _mm_loadu_si128((const __m128i *)s)));
    for (; n > 0; n--, d++, s++) *d = _mm_cvtsi128_si32(_mm_max_epu8(_mm_cvtsi32_si128(*d), _mm_cvtsi32_si128(*s)));
  }
  return on;
}

struct area text_draw(struct picture p, float x, float y, float size, const char *s, int n, int hue) {
  struct area on = { 0, 0, 0, 0 };
  for (int i = 0; i < n && s[i]; i++) {
    on = around(on, letter_draw(p, x, y, size, s[i], hue));
    x += letter_wide(s[i]) * size;
  }
  return on;
}
