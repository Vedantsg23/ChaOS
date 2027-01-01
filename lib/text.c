#include "text.h"

void *memcpy(void *to, const void *from, u32 n) {
  void *start = to;
  u32 words = n >> 2, rest = n & 3;
  __asm__ volatile("rep movsl" : "+D"(to), "+S"(from), "+c"(words) :: "memory");
  __asm__ volatile("rep movsb" : "+D"(to), "+S"(from), "+c"(rest) :: "memory");
  return start;
}

void *memmove(void *to, const void *from, u32 n) {
  u8 *d = to;
  const u8 *s = from;
  if (d <= s || d >= s + n) return memcpy(to, from, n);
  while (n--) d[n] = s[n];
  return to;
}

void *memset(void *to, int value, u32 n) {
  void *start = to;
  u32 words = n >> 2, rest = n & 3, v = (u8)value * 0x01010101u;
  __asm__ volatile("rep stosl" : "+D"(to), "+c"(words) : "a"(v) : "memory");
  __asm__ volatile("rep stosb" : "+D"(to), "+c"(rest) : "a"(v) : "memory");
  return start;
}

int memcmp(const void *a, const void *b, u32 n) {
  const u8 *x = a, *y = b;
  for (; n; n--, x++, y++)
    if (*x != *y) return *x - *y;
  return 0;
}

u32 strlen(const char *s) {
  u32 n = 0;
  while (s[n]) n++;
  return n;
}

int strcmp(const char *a, const char *b) {
  while (*a && *a == *b) a++, b++;
  return (u8)*a - (u8)*b;
}

int strncmp(const char *a, const char *b, u32 n) {
  while (n && *a && *a == *b) a++, b++, n--;
  return n ? (u8)*a - (u8)*b : 0;
}

int vformat(char *out, int size, const char *p, va_list args) {
  int n = 0;
#define PUT(ch) do { if (n < size - 1) out[n] = (ch); n++; } while (0)
  for (; *p; p++) {
    if (*p != '%') { PUT(*p); continue; }
    char pad = ' ';
    int width = 0;
    if (*++p == '0') pad = '0', p++;
    while (*p >= '0' && *p <= '9') width = width * 10 + *p++ - '0';
    char digits[12];
    const char *s = digits;
    int len = 0, minus = 0;
    if (*p == 'd' || *p == 'u' || *p == 'x') {
      u32 v = va_arg(args, u32), base = *p == 'x' ? 16 : 10;
      if (*p == 'd' && (i32)v < 0) minus = 1, v = -v;
      char *d = digits + sizeof digits;
      do *--d = "0123456789abcdef"[v % base], len++; while (v /= base);
      if (minus) *--d = '-', len++;
      s = d;
    } else if (*p == 's') {
      s = va_arg(args, const char *);
      if (!s) s = "(nothing)";
      len = strlen(s);
    } else if (*p == 'c') {
      digits[0] = va_arg(args, int);
      len = 1;
    } else if (*p == '%') {
      digits[0] = '%';
      len = 1;
    } else break;
    for (int i = len; i < width; i++) PUT(pad);
    for (int i = 0; i < len; i++) PUT(s[i]);
  }
#undef PUT
  if (size > 0) out[n < size ? n : size - 1] = 0;
  return n;
}

int format(char *out, int size, const char *pattern, ...) {
  va_list args;
  va_start(args, pattern);
  int n = vformat(out, size, pattern, args);
  va_end(args);
  return n;
}
