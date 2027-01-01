#include "sky.h"

struct layout on;
struct picture sky;
static struct picture night;                             // without the sun and the light it throws
static struct picture sun;
static void towns_make(void);

static float height_over(float x, float y) {             // above the edge of the planet; below it is negative
  float dx = x - on.w / 2.0f, dy = y - on.middle;
  return rootf(dx * dx + dy * dy) - on.radius;
}

struct point horizon_at(float x) {
  float dx = x - on.w / 2.0f;
  return (struct point){ x, on.middle - rootf(on.radius * on.radius - dx * dx) };
}

void sky_make(int w, int h) {
  on.w = w, on.h = h, on.upright = h > w;
  on.u = on.upright ? w / 600.0f : minf(w / 1024.0f, h / 768.0f);
  on.horizon = h - 92 * on.u;
  on.radius = maxf(w * 2.0f, 1500 * on.u);
  on.middle = on.horizon + on.radius;
  on.sun_from = 0.08f * w, on.sun_to = 0.92f * w;
  night = picture(w, h), sky = picture(w, h);
  float s = 1 / on.u;

  // Soft clouds of far stars. Worked out at every eighth point and smoothed in between.
  int cw = w / 8 + 2, ch = h / 8 + 2;
  i32 *haze = take(cw * ch * 4);
  for (int y = 0; y < ch; y++)
    for (int x = 0; x < cw; x++) {
      float u = x * 8 * s, v = y * 8 * s, band = absf(v - 430 + (u - 300) * 0.42f) / 260;      // the milky way, leaning
      float c = cloud(u / 210, v / 210, 4, 3), d = cloud(u / 90 + 9, v / 90, 3, 20);
      haze[y * cw + x] = smooth(0.34f, 0.85f, c) * expf(-band * band) * (0.45f + 0.75f * d) * 4000;
    }
  for (int y = 0; y < h; y++) {
    int fy = y & 7, r = 820 + 770 * y / h, g = 1280 + 1400 * y / h, b = 2820 + 3580 * y / h;       // 256 is one step of light
    const i32 *q = haze + (y >> 3) * cw;
    u32 *to = night.px + y * w;
    for (int x = 0; x < w; x += 8, q++) {
      int m = (q[0] * (8 - fy) + q[cw] * fy) >> 3, n = (q[1] * (8 - fy) + q[cw + 1] * fy) >> 3, step = (n - m) >> 3;
      for (int k = 0; k < 8 && x + k < w; k++, m += step) {
        u32 grain = random();                            // hides the steps between nearly equal darks
        to[x + k] = (u32)(r + m + (m >> 2) + (grain & 255)) >> 8 << 16 | (u32)(g + m + (m >> 2) + (grain >> 8 & 255)) >> 8 << 8
                    | (u32)(b + m * 2 + (m >> 2) + (grain >> 16 & 255)) >> 8;
      }
    }
  }
  give(haze);
  for (int i = 0, n = 420 * w * h / (1024 * 768); i < n; i++) {     // stars: many faint ones, a few bright
    float x = chance() * w, y = chance() * h, k = chance(), bright = 0.10f + 0.9f * k * k * k * k * k, tint = chance();
    u32 c = RGB((int)(200 + 55 * tint), (int)(215 + 15 * tint), (int)(255 - 60 * tint * tint));
    spark(night, x, y, dim(c, minf(1, bright * 1.5f)));
    if (bright > 0.55f) glow(night, area(0, 0, w, h), x, y, 5 * on.u * bright, dim(c, 0.45f));
  }
  for (int y = (int)on.horizon - 2; y < h; y++)          // the dark side of the planet
    for (int x = 0; x < w; x++) {
      float soft = clampf(0.5f - height_over(x + 0.5f, y + 0.5f), 0, 1);
      u32 *p = &night.px[y * w + x];
      if (soft > 0) *p = add(dim(*p, 1 - soft), (random() & 3) ? RGB(2, 3, 6) : RGB(3, 4, 8));
    }
  towns_make();

  int r = (int)(190 * on.u);
  static u8 burn[3][800];
  for (int i = 0; i < 800; i++) {
    float d = i / 4.0f, disc = smooth(12.5f, 10.5f, d), near = expf(-d / 11) * 0.95f, far = expf(-d / 46) * 0.34f * smooth(188, 40, d);
    burn[0][i] = (int)minf(255, 255 * disc + 255 * near + 255 * far);
    burn[1][i] = (int)minf(255, 246 * disc + 190 * near + 132 * far);
    burn[2][i] = (int)minf(255, 222 * disc + 96 * near + 52 * far);
  }
  sun = picture(2 * r, 2 * r);
  for (int y = 0; y < 2 * r; y++)
    for (int x = 0; x < 2 * r; x++) {
      float dx = x + 0.5f - r, dy = y + 0.5f - r;
      int d = min(799, (int)(rootf(dx * dx + dy * dy) * s * 4 + chance()));
      sun.px[y * 2 * r + x] = RGB(burn[0][d], burn[1][d], burn[2][d]);
    }
}

// Towns on the dark side, seen from orbit. They are points on the ground that
// pass slowly below us, the near ones faster.
#define TOWNS 5000
static struct { float u, v; u32 colour; } towns[TOWNS];
#define AROUND 3000.0f

static void towns_make(void) {
  for (int i = 0, tries = 0; i < TOWNS && tries < 90000; tries++) {
    float u = chance() * AROUND, v = chance();
    float land = noise(u / 90, v * 2.2f, 61), town = cloud(u / 21, v * 6, 2, 77);
    if (chance() > smooth(0.5f, 0.8f, town) * smooth(0.3f, 0.6f, land)) continue;
    float k = 0.25f + 0.75f * chance() * chance();
    towns[i].u = u, towns[i].v = v;
    towns[i++].colour = chance() < 0.86f ? RGB((int)(255 * k), (int)(188 * k), (int)(108 * k)) : RGB((int)(225 * k), (int)(232 * k), (int)(255 * k));
  }
}

void towns_show(struct picture p, float t) {
  for (int i = 0; i < TOWNS; i++) {
    float v = towns[i].v, near = 0.55f + 1.5f * v, x = towns[i].u - t * 2.2f;
    x = (x - down(x / AROUND) * AROUND - AROUND / 2) * near * 0.62f * on.u + on.w / 2;
    if (x < 1 || x >= on.w - 1) continue;
    float deep = (2.5f + 96 * v * v) * on.u, y = horizon_at(x).y + deep;
    if (y >= on.h) continue;
    spark(p, x, y, dim(towns[i].colour, minf(1, 0.6f + v * 0.6f)));
  }
}

void sky_light(float at, float strength) {
  float sx = sun_x(at), s = 1 / on.u;
  int top = (int)(on.horizon - 190 * on.u);
  memcpy(sky.px, night.px, on.w * on.h * 4);
  // How the air glows at every height, and how much of it each column gets from the sun.
  static i32 blue[1024][3], red[1024][3];
  for (int i = 0; i < 1024; i++) {
    float a = i * 0.2f, line = expf(-a / 1.6f), low = expf(-a / 7.5f), high = expf(-a / 30), end = smooth(200, 110, a);
    static const float cb[3][3] = { { 165, 52, 11 }, { 205, 122, 42 }, { 235, 215, 104 } }, cr[3][3] = { { 235, 205, 92 }, { 150, 104, 34 }, { 70, 40, 12 } };
    for (int c = 0; c < 3; c++) {
      blue[i][c] = (cb[c][0] * line + cb[c][1] * low + cb[c][2] * high) * end;
      red[i][c] = (cr[c][0] * line + cr[c][1] * low + cr[c][2] * high) * end;
    }
  }
  for (int x = 0; x < on.w; x++) {
    float d = (x - sx) * s, day = (0.15f + 0.85f * expf(-d * d / 90000)) * strength, warm = expf(-d * d / 9800) * strength;
    int kb = day * 1024, kr = warm * 920;
    float edge = horizon_at(x + 0.5f).y, lean = (on.middle - edge) / on.radius;
    for (int y = max(0, top); y < on.h; y++) {
      float a = (edge - y - 0.5f) * lean * s;            // how high above the ground, straight up
      const i32 *b, *r;
      int k1 = kb, k2 = kr, k = (int)(a * 5);
      if (k >= 1023) continue;
      float air = a * on.u + 0.5f;                       // the edge itself runs through the middle of a point
      if (air > 0) {
        b = blue[max(k, 0)], r = red[max(k, 0)];
        if (air < 1) k1 = k1 * air, k2 = k2 * air;
      } else {
        float fall = expf(a / 5.5f) * 0.5f;              // a little of it falls on the ground
        if (fall < 0.01f) break;
        b = blue[16], r = red[24], k1 = kb * fall * 0.5f, k2 = kr * fall;
      }
      u32 grain = random();                              // hides the steps between nearly equal lights
      int lr = min((b[0] * k1 + r[0] * k2 + (grain & 1023)) >> 10, 255), lg = min((b[1] * k1 + r[1] * k2 + (grain >> 10 & 1023)) >> 10, 255);
      int lb = min((b[2] * k1 + r[2] * k2 + (grain >> 20 & 1023)) >> 10, 255);
      u32 *p = &sky.px[y * on.w + x];
      *p = add(*p, RGB(lr, lg, lb));
    }
  }
  struct point p = horizon_at(sx);
  shine_part(sky, (int)sx - sun.w / 2, (int)p.y - sun.h / 2, sun, area(0, 0, on.w, on.h), strength);
}

// ---- sparks

#define MOST 4200
static struct { float x, y, vx, vy, life, all; u32 colour; } sparks[MOST];
static int living;

void spark_add(float x, float y, float vx, float vy, float life, u32 colour) {
  int i = living < MOST ? living++ : random() % MOST;
  sparks[i].x = x, sparks[i].y = y, sparks[i].vx = vx, sparks[i].vy = vy;
  sparks[i].life = sparks[i].all = life, sparks[i].colour = colour;
}

void spark_burst(float x, float y, int n, float speed, u32 colour) {
  while (n--) {
    float a = chance() * 2 * PI, v = speed * (0.25f + chance());
    spark_add(x, y, cosf(a) * v, sinf(a) * v, 0.35f + 0.7f * chance(), colour);
  }
}

void sparks_move(float dt) {
  float drag = expf(-2.4f * dt), fall = 46 * on.u * dt;
  for (int i = 0; i < living;) {
    if ((sparks[i].life -= dt) <= 0) { sparks[i] = sparks[--living]; continue; }
    // A breath of wind that's different everywhere, so that they don't fly like bullets.
    float wx = noise(sparks[i].x * 0.013f, sparks[i].y * 0.013f, 5) - 0.5f, wy = noise(sparks[i].x * 0.013f, sparks[i].y * 0.013f, 6) - 0.5f;
    sparks[i].vx = sparks[i].vx * drag + wx * 420 * on.u * dt, sparks[i].vy = sparks[i].vy * drag + wy * 420 * on.u * dt + fall;
    sparks[i].x += sparks[i].vx * dt, sparks[i].y += sparks[i].vy * dt;
    i++;
  }
}

int sparks_alive(void) { return living; }

void sparks_show(struct picture p) {
  for (int i = 0; i < living; i++) {
    float k = sparks[i].life / sparks[i].all;
    u32 c = dim(sparks[i].colour, minf(1, k * 1.6f));
    if (k > 0.55f) c = add(c, dim(RGB(255, 255, 255), (k - 0.55f) * 0.9f));
    spark(p, sparks[i].x, sparks[i].y, c);
    spark(p, sparks[i].x - sparks[i].vx * 0.008f, sparks[i].y - sparks[i].vy * 0.008f, dim(c, 0.5f));
  }
}

// Dust in the foreground. It drifts, and moves a little against the pointer, so
// that the sky has some depth.
void dust_show(struct picture p, float t, float px, float py) {
  static struct { float x, y, z, twinkle; } dust[150];
  if (!dust[0].z)
    for (int i = 0; i < COUNT(dust); i++) {
      dust[i].x = chance(), dust[i].y = chance(), dust[i].z = 0.15f + 0.85f * chance() * chance(), dust[i].twinkle = chance() * 7;
    }
  for (int i = 0; i < COUNT(dust); i++) {
    float z = dust[i].z, x = dust[i].x + t * 0.0045f * z - px * 0.035f * z, y = dust[i].y - t * 0.0016f * z - py * 0.03f * z;
    x -= down(x), y -= down(y);
    y *= 0.9f;
    float k = (0.10f + 0.5f * z) * (0.65f + 0.35f * sinf(t * (0.6f + z) + dust[i].twinkle));
    spark(p, x * on.w, y * on.h, dim(RGB(190, 214, 255), k));
  }
}

// ---- the beginning
//
// Each spark follows the equations Edward Lorenz wrote down in 1963, the first
// picture of chaos: two sparks that start side by side soon have nothing to do
// with each other. Then every spark remembers where it belongs.

#define SWARM 3000
static struct { float x, y, z; struct point word, place, was; float late; } *swarm;
#define WORD "ChaOS"

void beginning_make(void) {
  swarm = take(SWARM * sizeof *swarm);
  float size = minf(190 * on.u, on.w * 0.27f), wide = text_wide(WORD, 9, size), all = 0;
  for (const char *c = WORD; *c; c++) all += letter_way(*c);
  for (int i = 0; i < SWARM; i++) {
    swarm[i].x = (chance() - 0.5f) * 30, swarm[i].y = (chance() - 0.5f) * 30, swarm[i].z = 10 + chance() * 30;
    for (int k = 0; k < 90; k++) {                       // let it run for a while, until it's really chaos
      float x = swarm[i].x, y = swarm[i].y, z = swarm[i].z;
      swarm[i].x += 10 * (y - x) * 0.01f, swarm[i].y += (x * (28 - z) - y) * 0.01f, swarm[i].z += (x * y - 2.667f * z) * 0.01f;
    }
    float way = (i + 0.5f) / SWARM * all, at = (on.w - wide) / 2 + 0.05f * size;
    const char *c = WORD;
    while (c[1] && way > letter_way(*c)) way -= letter_way(*c), at += letter_wide(*c) * size, c++;
    struct point q = letter_point(*c, way);
    float a = chance() * 2 * PI, off = chance() * chance() * size * 0.03f;
    swarm[i].word = (struct point){ at + q.x * size + cosf(a) * off, on.h * 0.47f - q.y * size + size * 0.35f + sinf(a) * off };
    swarm[i].place = horizon_at(chance() * on.w);
    if (i % 3) swarm[i].place = (struct point){ chance() * on.w, chance() * on.horizon };
    swarm[i].late = chance();
  }
}

int beginning_show(struct picture p, float t) {
  const float chaos = 1.25f, gather = 0.95f, stay = 0.55f, leave = 0.9f, all = chaos + gather + stay + leave;
  if (!swarm) return 0;
  if (t >= all) { give(swarm), swarm = NULL; return 0; }
  float turn = t * 0.3f - 0.5f, ct = cosf(turn), st = sinf(turn), zoom = on.h / 50.0f * (on.upright ? 0.6f : 1);
  float in = smooth(0, 0.35f, t);
  for (int i = 0; i < SWARM; i++) {
    for (int k = 0; k < 2 && t < chaos + gather; k++) {
      float x = swarm[i].x, y = swarm[i].y, z = swarm[i].z, dt = 0.0055f;
      swarm[i].x += 10 * (y - x) * dt, swarm[i].y += (x * (28 - z) - y) * dt, swarm[i].z += (x * y - 2.667f * z) * dt;
    }
    float rx = swarm[i].x * ct - swarm[i].y * st, ry = swarm[i].x * st + swarm[i].y * ct, far = 1 / (1 + ry * 0.014f);
    struct point q = { on.w / 2 + rx * zoom * far, on.h * 0.45f - (swarm[i].z - 25) * zoom * far };
    float g = smooth(0, 1, clampf((t - chaos - swarm[i].late * 0.35f) / (gather - 0.35f), 0, 1));
    float l = clampf((t - chaos - gather - stay - swarm[i].late * 0.25f) / (leave - 0.25f), 0, 1);
    l = l * l * (3 - 2 * l);
    struct point to = swarm[i].word;
    q.x = mixf(q.x, to.x, g), q.y = mixf(q.y, to.y, g);
    float swirl = sinf(g * PI) * 70 * on.u;
    q.x += swirl * sinf(swarm[i].late * 40), q.y += swirl * cosf(swarm[i].late * 40);
    q.x = mixf(q.x, swarm[i].place.x, l), q.y = mixf(q.y, swarm[i].place.y, l) - sinf(l * PI) * 40 * on.u * (swarm[i].late - 0.5f);
    u32 wild = i % 3 ? RGB(84, 156, 255) : RGB(255, 178, 92), calm = RGB(255, 222, 160);
    u32 c = dim(add(dim(wild, (1 - g) * 0.8f * far * far), dim(calm, g * 0.8f * (1 - l * l))), in);
    if (swarm[i].was.x) {                                // where it just was, so that you see it fly
      float dx = q.x - swarm[i].was.x, dy = q.y - swarm[i].was.y;
      for (int k = 1; k < 6; k++) spark(p, q.x - dx * k * 0.7f, q.y - dy * k * 0.7f, dim(c, 0.5f - k * 0.08f));
    }
    swarm[i].was = q;
    spark(p, q.x, q.y, c), spark(p, q.x + 0.6f, q.y + 0.5f, dim(c, 0.6f));
  }
  return 1;
}
