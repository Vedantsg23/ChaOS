// 64-bit division. A 32-bit processor has no instruction for it, and there is
// no standard library here to borrow one from.
#include "types.h"

u64 __udivmoddi4(u64 n, u64 d, u64 *rest) {
  u32 hi = n >> 32, lo = n;
  if (!(d >> 32) && d) {                              // the divisor is small: two steps
    u32 by = d, q1 = hi / by, r = hi % by, q0;
    __asm__("divl %4" : "=a"(q0), "=d"(r) : "a"(lo), "d"(r), "r"(by));
    if (rest) *rest = r;
    return (u64)q1 << 32 | q0;
  }
  u64 q = 0, r = 0;
  for (int i = 63; i >= 0; i--) {                     // otherwise, by hand, a bit at a time
    r = r << 1 | (n >> i & 1);
    if (r >= d) r -= d, q |= 1ull << i;
  }
  if (rest) *rest = r;
  return q;
}

u64 __udivdi3(u64 n, u64 d) { return __udivmoddi4(n, d, 0); }

u64 __umoddi3(u64 n, u64 d) {
  u64 r;
  __udivmoddi4(n, d, &r);
  return r;
}

i64 __divdi3(i64 n, i64 d) {
  u64 q = __udivmoddi4(n < 0 ? -(u64)n : n, d < 0 ? -(u64)d : d, 0);
  return (n < 0) != (d < 0) ? -q : q;
}

i64 __moddi3(i64 n, i64 d) {
  u64 r;
  __udivmoddi4(n < 0 ? -(u64)n : n, d < 0 ? -(u64)d : d, &r);
  return n < 0 ? -r : r;
}
