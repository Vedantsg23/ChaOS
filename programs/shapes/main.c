// Shapes. Looks at a stroke and, if it was clearly meant to be a line, a circle,
// a triangle or a box, offers the neat one.
#include "../../lib/helper.h"

static struct { float x, y; } p[1200];
static int n;

static float far(int i, int a, int b) {                  // from point i to the line through a and b
  float dx = p[b].x - p[a].x, dy = p[b].y - p[a].y, len = rootf(dx * dx + dy * dy);
  if (len < 1) return rootf((p[i].x - p[a].x) * (p[i].x - p[a].x) + (p[i].y - p[a].y) * (p[i].y - p[a].y));
  return absf((p[i].x - p[a].x) * dy - (p[i].y - p[a].y) * dx) / len;
}

static int corners[40], corner_count;
static void find_corners(int a, int b, float loose, int depth) {
  float most = 0;
  int at = -1;
  for (int i = a + 1; i < b; i++) { float d = far(i, a, b); if (d > most) most = d, at = i; }
  if (most < loose || at < 0 || depth > 6) return;
  find_corners(a, at, loose, depth + 1);
  if (corner_count < 38) corners[corner_count++] = at;
  find_corners(at, b, loose, depth + 1);
}

static void point(struct answer *a, float x, float y) {
  float v[2] = { x, y };
  memcpy(a->data + a->size, v, 8), a->size += 8;
}

int helper_stroke(const struct asked_stroke *q, struct answer *a) {
  n = min(q->points, COUNT(p));
  if (n < 6) return 0;
  float x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9, way = 0;
  for (int i = 0; i < n; i++) {
    p[i].x = q->at[i].x, p[i].y = q->at[i].y;
    x0 = minf(x0, p[i].x), x1 = maxf(x1, p[i].x), y0 = minf(y0, p[i].y), y1 = maxf(y1, p[i].y);
    if (i) way += rootf((p[i].x - p[i - 1].x) * (p[i].x - p[i - 1].x) + (p[i].y - p[i - 1].y) * (p[i].y - p[i - 1].y));
  }
  float w = x1 - x0, h = y1 - y0, big = maxf(w, h);
  if (big < 70) return 0;                                 // too small; it's probably writing
  float gap = rootf((p[0].x - p[n - 1].x) * (p[0].x - p[n - 1].x) + (p[0].y - p[n - 1].y) * (p[0].y - p[n - 1].y));
  a->kind = OFFER_SHAPE;

  if (gap > way * 0.9f) {                                 // nearly the shortest way: a line
    float worst = 0;
    for (int i = 0; i < n; i++) worst = maxf(worst, far(i, 0, n - 1));
    if (worst > gap * 0.06f || gap < 90) return 0;
    float ax = p[0].x, ay = p[0].y, bx = p[n - 1].x, by = p[n - 1].y;
    if (absf(by - ay) < absf(bx - ax) * 0.09f) ay = by = (ay + by) / 2;
    if (absf(bx - ax) < absf(by - ay) * 0.09f) ax = bx = (ax + bx) / 2;
    format(a->text, sizeof a->text, "Make it a straight line");
    point(a, ax, ay), point(a, (ax + bx) / 2, (ay + by) / 2), point(a, bx, by);
    return 1;
  }
  if (gap > big * 0.3f) return 0;                         // not closed

  float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, off = 0;
  for (int i = 0; i < n; i++) {
    float u = (p[i].x - cx) / (w / 2), v = (p[i].y - cy) / (h / 2), r = rootf(u * u + v * v);
    off += absf(r - 1);
  }
  off /= n;
  corner_count = 0;
  int middle = 0;                                         // the point furthest from the start splits the loop in two
  float most = 0;
  for (int i = 0; i < n; i++) {
    float d = (p[i].x - p[0].x) * (p[i].x - p[0].x) + (p[i].y - p[0].y) * (p[i].y - p[0].y);
    if (d > most) most = d, middle = i;
  }
  corners[corner_count++] = 0;
  find_corners(0, middle, big * 0.11f, 0);
  corners[corner_count++] = middle;
  find_corners(middle, n - 1, big * 0.11f, 0);
  // the start is a corner only if the line bends there
  if (corner_count > 2 && far(0, corners[1], corners[corner_count - 1]) < big * 0.1f) {
    memmove(corners, corners + 1, (corner_count - 1) * sizeof *corners);
    corner_count--;
  }
  if (off < 0.085f && corner_count != 3) {
    int round = w > h * 0.8f && h > w * 0.8f;
    float rx = round ? (w + h) / 4 : w / 2, ry = round ? rx : h / 2;
    format(a->text, sizeof a->text, round ? "Make it a neat circle" : "Make it a neat oval");
    for (int i = 0; i <= 48; i++) point(a, cx + cosf(i * PI / 24) * rx, cy + sinf(i * PI / 24) * ry);
    return 1;
  }
  if (corner_count == 3) {
    format(a->text, sizeof a->text, "Make it a neat triangle");
    for (int c = 0; c <= 3; c++) for (int twice = 0; twice < 2; twice++) point(a, p[corners[c % 3]].x, p[corners[c % 3]].y);
    return 1;
  }
  if (corner_count == 4) {
    float inside = 0;
    for (int i = 0; i < n; i++) inside += minf(minf(p[i].x - x0, x1 - p[i].x) / w, minf(p[i].y - y0, y1 - p[i].y) / h);
    if (inside / n > 0.07f) return 0;
    int square = w > h * 0.88f && h > w * 0.88f;
    if (square) { float s = (w + h) / 4; x0 = cx - s, x1 = cx + s, y0 = cy - s, y1 = cy + s; }
    format(a->text, sizeof a->text, square ? "Make it a neat square" : "Make it a neat box");
    const float q4[5][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 }, { x0, y0 } };
    for (int c = 0; c < 5; c++) for (int twice = 0; twice < 2; twice++) point(a, q4[c][0], q4[c][1]);
    return 1;
  }
  return 0;
}

int helper_line(const struct asked_line *q, struct answer *a) { return 0; }
