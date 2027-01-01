#include "draw.h"
#include <emmintrin.h>

struct area both(struct area a, struct area b) {
  return (struct area){ max(a.x0, b.x0), max(a.y0, b.y0), min(a.x1, b.x1), min(a.y1, b.y1) };
}

struct area around(struct area a, struct area b) {
  if (is_empty(a)) return b;
  if (is_empty(b)) return a;
  return (struct area){ min(a.x0, b.x0), min(a.y0, b.y0), max(a.x1, b.x1), max(a.y1, b.y1) };
}

struct picture picture(int w, int h) { return (struct picture){ take(w * h * 4), w, h }; }
void forget(struct picture *p) { give(p->px), p->px = NULL; }

void wipe(struct picture p, struct area a) {
  a = both(a, area(0, 0, p.w, p.h));
  for (int y = a.y0; y < a.y1; y++) memset(p.px + y * p.w + a.x0, 0, max(0, a.x1 - a.x0) * 4);
}

#define ONE(c) _mm_cvtsi32_si128(c)
#define OUT(v) ((u32)_mm_cvtsi128_si32(v))
#define AT(p) ((__m128i *)(p))
#define CAT(p) ((const __m128i *)(p))

u32 add(u32 a, u32 b) { return OUT(_mm_adds_epu8(ONE(a), ONE(b))); }

u32 dim(u32 c, float by) {
  u32 k = clamp((int)(by * 256), 0, 256);
  return ((c & 0xFF00FF) * k >> 8 & 0xFF00FF) | ((c & 0xFF00) * k >> 8 & 0xFF00);
}

void shine(struct picture to, const struct picture a, const struct picture b, const struct picture c, const struct picture d) {
  int n = to.w * to.h;
  for (int i = 0; i < n; i += 4) {
    __m128i v = _mm_adds_epu8(_mm_loadu_si128(CAT(a.px + i)), _mm_loadu_si128(CAT(b.px + i)));
    __m128i w = _mm_adds_epu8(_mm_loadu_si128(CAT(c.px + i)), _mm_loadu_si128(CAT(d.px + i)));
    _mm_storeu_si128(AT(to.px + i), _mm_adds_epu8(v, w));
  }
}

// Four points at once, each colour times a strength of 0..256.
static inline __m128i times(__m128i v, __m128i k) {
  __m128i zero = _mm_setzero_si128();
  __m128i lo = _mm_srli_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(v, zero), k), 8);
  __m128i hi = _mm_srli_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(v, zero), k), 8);
  return _mm_packus_epi16(lo, hi);
}

void shine_part(struct picture to, int x, int y, struct picture from, struct area clip, float strength) {
  struct area on = both(both(area(x, y, from.w, from.h), clip), area(0, 0, to.w, to.h));
  __m128i k = _mm_set1_epi16(clamp((int)(strength * 256), 0, 256));
  for (int r = on.y0; r < on.y1; r++) {
    u32 *d = to.px + r * to.w + on.x0;
    const u32 *s = from.px + (r - y) * from.w + on.x0 - x;
    int n = on.x1 - on.x0;
    if (strength >= 1) for (; n >= 4; n -= 4, d += 4, s += 4) _mm_storeu_si128(AT(d), _mm_adds_epu8(_mm_loadu_si128(CAT(d)), _mm_loadu_si128(CAT(s))));
    for (; n >= 4; n -= 4, d += 4, s += 4)
      _mm_storeu_si128(AT(d), _mm_adds_epu8(_mm_loadu_si128(CAT(d)), times(_mm_loadu_si128(CAT(s)), k)));
    for (; n > 0; n--, d++, s++) *d = OUT(_mm_adds_epu8(ONE(*d), times(ONE(*s), k)));
  }
}

void shine_fit(struct picture to, struct area where, struct picture from, struct area clip, float strength) {
  int w = where.x1 - where.x0, h = where.y1 - where.y0;
  if (w <= 0 || h <= 0) return;
  struct area on = both(both(where, clip), area(0, 0, to.w, to.h));
  u32 sx = ((u32)from.w << 16) / w, sy = ((u32)from.h << 16) / h;
  __m128i k = _mm_set1_epi16(clamp((int)(strength * 256), 0, 256));
  for (int y = on.y0; y < on.y1; y++) {
    u32 v = (y - where.y0) * sy + sy / 4;
    const u32 *r0 = from.px + min(v >> 16, from.h - 1) * from.w, *r1 = from.px + min((v + sy / 2) >> 16, from.h - 1) * from.w;
    u32 *d = to.px + y * to.w;
    for (int x = on.x0; x < on.x1; x++) {               // the brightest of four, so that thin light doesn't break up
      u32 u = (x - where.x0) * sx + sx / 4, a = min(u >> 16, from.w - 1), b = min((u + sx / 2) >> 16, from.w - 1);
      u32 any = r0[a] | r0[b] | r1[a] | r1[b];
      if (!any) continue;
      __m128i m = _mm_avg_epu8(_mm_avg_epu8(ONE(r0[a]), ONE(r0[b])), _mm_avg_epu8(ONE(r1[a]), ONE(r1[b])));
      m = _mm_avg_epu8(m, _mm_max_epu8(_mm_max_epu8(ONE(r0[a]), ONE(r0[b])), _mm_max_epu8(ONE(r1[a]), ONE(r1[b]))));
      d[x] = OUT(_mm_adds_epu8(ONE(d[x]), times(m, k)));
    }
  }
}

struct picture shrunk(struct picture from, int w, int h) {
  struct picture p = picture(w, h);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      int x0 = x * from.w / w, x1 = max(x0 + 1, (x + 1) * from.w / w), y0 = y * from.h / h, y1 = max(y0 + 1, (y + 1) * from.h / h);
      u32 r = 0, g = 0, b = 0, n = (x1 - x0) * (y1 - y0), most = 0;
      for (int v = y0; v < y1; v++)
        for (int u = x0; u < x1; u++) {
          u32 c = from.px[v * from.w + u];
          r += c >> 16 & 255, g += c >> 8 & 255, b += c & 255, most |= c;
        }
      if (!most) continue;
      p.px[y * w + x] = RGB(min(r * 2 / n, 255), min(g * 2 / n, 255), min(b * 2 / n, 255));   // thin lines need some help
    }
  return p;
}

// ---- light. Near the middle it's white hot, further out it has its colour, and
// then it fades into the dark.

const u32 hue_colour[HUES] = { RGB(255, 196, 92), RGB(255, 112, 140), RGB(150, 232, 120), RGB(196, 130, 255), RGB(72, 178, 255), RGB(50, 104, 160) };
static const u32 hue_core[HUES] = { RGB(255, 247, 226), RGB(255, 226, 226), RGB(238, 255, 226), RGB(242, 226, 255), RGB(214, 242, 255), RGB(140, 186, 226) };

#define STEPS 8                                          // of distance, in every point
#define REACH 22
struct ramp { float thick; int reach; u32 at[REACH * STEPS + 2]; };

static const struct ramp *ramp(float thick, int hue) {
  static struct ramp kept[HUES][6];
  static u8 next[HUES];
  for (int i = 0; i < 6; i++)
    if (kept[hue][i].thick == thick) return &kept[hue][i];
  struct ramp *r = &kept[hue][next[hue]++ % 6];
  float half = thick / 2, fade = 2.2f + thick * 0.55f, glowing = hue == DIM ? 0.3f : 0.5f;
  r->thick = thick;
  r->reach = min(REACH, up(half + fade * 4.2f));
  for (int i = 0; i <= REACH * STEPS + 1; i++) {
    float d = (float)i / STEPS, core = clampf(half + 0.5f - d, 0, 1), hot = core * smooth(half * 1.15f, half * 0.35f, d);
    float q = maxf(0, d - half), halo = glowing * expf(-q / fade) * smooth(r->reach, r->reach * 0.5f, d);
    float c[3];
    for (int k = 0; k < 3; k++) {
      float warm = hue_colour[hue] >> (16 - 8 * k) & 255, white = hue_core[hue] >> (16 - 8 * k) & 255;
      float deep = warm * warm / 255;                    // light that is far from its source is redder, or bluer
      c[k] = maxf(mixf(warm, white, maxf(hot, core * 0.55f)) * core, mixf(deep, warm, halo) * halo * (1 - core * 0.5f));
    }
    r->at[i] = RGB((int)c[0], (int)c[1], (int)c[2]);
  }
  return r;
}

struct area line(struct picture p, struct point a, struct point b, float thick, int hue) {
  const struct ramp *ra = ramp(thick, hue);
  float reach = ra->reach, dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy, per = len2 > 0 ? 1 / len2 : 0;
  struct area on = { down(minf(a.x, b.x) - reach), down(minf(a.y, b.y) - reach), up(maxf(a.x, b.x) + reach), up(maxf(a.y, b.y) + reach) };
  on = both(on, area(0, 0, p.w, p.h));
  float slant = absf(dy) > 1 ? rootf(len2) / absf(dy) : 0;
  const __m128 zero = _mm_setzero_ps(), one = _mm_set1_ps(1), most = _mm_set1_ps(reach * reach), steps = _mm_set1_ps(STEPS);
  const __m128 vdx = _mm_set1_ps(dx), vdy = _mm_set1_ps(dy), vper = _mm_set1_ps(per), quad = _mm_setr_ps(0.5f, 1.5f, 2.5f, 3.5f);
  for (int y = on.y0; y < on.y1; y++) {
    float py = y + 0.5f - a.y;
    int x0 = on.x0, x1 = on.x1;
    if (slant > 0 && slant < 8) {                        // only the part of the row that the light can reach
      float middle = a.x + dx * clampf(py / dy, -reach / absf(dy), 1 + reach / absf(dy));
      x0 = max(x0, down(middle - reach * (slant + 0.5f))), x1 = min(x1, up(middle + reach * (slant + 0.5f)));
    }
    u32 *d = p.px + y * p.w;
    const __m128 vy = _mm_set1_ps(py), along = _mm_mul_ps(vy, vdy);
    for (int x = x0; x < x1; x += 4) {                   // four points at a time: how far is each from the line?
      __m128 px = _mm_add_ps(_mm_set1_ps(x - a.x), quad);
      __m128 t = _mm_min_ps(_mm_max_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(px, vdx), along), vper), zero), one);
      __m128 ex = _mm_sub_ps(px, _mm_mul_ps(t, vdx)), ey = _mm_sub_ps(vy, _mm_mul_ps(t, vdy));
      __m128 d2 = _mm_add_ps(_mm_mul_ps(ex, ex), _mm_mul_ps(ey, ey));
      int hit = _mm_movemask_ps(_mm_cmplt_ps(d2, most));
      if (!hit) continue;
      int step[4] __attribute__((aligned(16)));
      _mm_store_si128(AT(step), _mm_cvtps_epi32(_mm_mul_ps(_mm_sqrt_ps(_mm_min_ps(d2, most)), steps)));
      for (int k = 0; k < 4 && x + k < x1; k++)
        if (hit >> k & 1) d[x + k] = OUT(_mm_max_epu8(ONE(d[x + k]), ONE(ra->at[step[k]])));
    }
  }
  return on;
}

struct area rub(struct picture p, struct point a, struct point b, float wide) {
  float reach = wide / 2, dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy, per = len2 > 0 ? 1 / len2 : 0;
  struct area on = { down(minf(a.x, b.x) - reach), down(minf(a.y, b.y) - reach), up(maxf(a.x, b.x) + reach), up(maxf(a.y, b.y) + reach) };
  on = both(on, area(0, 0, p.w, p.h));
  for (int y = on.y0; y < on.y1; y++)
    for (int x = on.x0; x < on.x1; x++) {
      u32 *d = p.px + y * p.w + x;
      if (!*d) continue;
      float px = x + 0.5f - a.x, py = y + 0.5f - a.y, t = clampf((px * dx + py * dy) * per, 0, 1), ex = px - t * dx, ey = py - t * dy;
      float far = rootf(ex * ex + ey * ey);
      if (far < reach) *d = dim(*d, smooth(reach * 0.72f, reach, far) * 0.98f);
    }
  return on;
}

void glow(struct picture p, struct area clip, float x, float y, float r, u32 colour) {
  struct area on = both(both((struct area){ down(x - r), down(y - r), up(x + r), up(y + r) }, clip), area(0, 0, p.w, p.h));
  float per = 1 / (r * r);
  for (int v = on.y0; v < on.y1; v++)
    for (int u = on.x0; u < on.x1; u++) {
      float ex = u + 0.5f - x, ey = v + 0.5f - y, t = 1 - (ex * ex + ey * ey) * per;
      if (t > 0) p.px[v * p.w + u] = add(p.px[v * p.w + u], dim(colour, t * t * t));
    }
}

void spark(struct picture p, float x, float y, u32 colour) {
  x -= 0.5f, y -= 0.5f;
  int ix = down(x), iy = down(y);
  if (ix < 0 || iy < 0 || ix + 1 >= p.w || iy + 1 >= p.h) return;
  float fx = x - ix, fy = y - iy;
  u32 *d = p.px + iy * p.w + ix;
  d[0] = add(d[0], dim(colour, (1 - fx) * (1 - fy))), d[1] = add(d[1], dim(colour, fx * (1 - fy)));
  d[p.w] = add(d[p.w], dim(colour, (1 - fx) * fy)), d[p.w + 1] = add(d[p.w + 1], dim(colour, fx * fy));
}

// ---- noise

static inline u32 scramble(u32 x, u32 y, u32 seed) {
  u32 h = x * 0x8DA6B343 ^ y * 0xD8163841 ^ seed * 0xCB1AB31F;
  h = (h ^ h >> 15) * 0x2C1B3C6D;
  h = (h ^ h >> 12) * 0x297A2D39;
  return h ^ h >> 15;
}

float noise(float x, float y, u32 seed) {
  int ix = down(x), iy = down(y);
  float fx = x - ix, fy = y - iy;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
  float a = scramble(ix, iy, seed) & 0xFFFF, b = scramble(ix + 1, iy, seed) & 0xFFFF;
  float c = scramble(ix, iy + 1, seed) & 0xFFFF, d = scramble(ix + 1, iy + 1, seed) & 0xFFFF;
  return mixf(mixf(a, b, fx), mixf(c, d, fx), fy) * (1 / 65535.0f);
}

float cloud(float x, float y, int layers, u32 seed) {
  float sum = 0, size = 0.5f, most = 0;
  for (int i = 0; i < layers; i++) {
    sum += noise(x, y, seed + i) * size, most += size;
    x = x * 2.03f + 17, y = y * 2.03f + 31, size *= 0.5f;
  }
  return sum / most;
}
