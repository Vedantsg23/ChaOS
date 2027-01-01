// Time: a tick 250 times a second, and the little battery clock that
// knows the date.
#include "kernel.h"

volatile u32 ticks;
static u32 wall, wall_read_at, cycles_per_micro = 1000;
static i32 wall_shift;                         // from the battery clock to what the owner calls the time

static u8 cmos(u8 reg) { return out8(0x70, 0x80 | reg), in8(0x71); }

static u32 days_since_1970(u32 y, u32 m, u32 d) {
  y -= m <= 2;
  u32 era = y / 400, yoe = y % 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

static u32 battery_clock(void) {
  u8 now[7], before[7] = { 0 };
  static const u8 regs[7] = { 0, 2, 4, 7, 8, 9, 0x32 };
  for (int tries = 0; tries < 5; tries++) {    // read until two readings agree
    for (u32 i = 0; i < 100000 && (cmos(0x0A) & 0x80); i++) ;
    for (int i = 0; i < 7; i++) now[i] = cmos(regs[i]);
    if (!memcmp(now, before, 7)) break;
    memcpy(before, now, 7);
  }
  u8 kind = cmos(0x0B), pm = now[2] & 0x80;
  now[2] &= 0x7F;
  if (!(kind & 4)) for (int i = 0; i < 7; i++) now[i] = (now[i] >> 4) * 10 + (now[i] & 15);
  u32 hour = now[2];
  if (!(kind & 2)) hour = hour % 12 + (pm ? 12 : 0);
  u32 century = now[6] >= 19 && now[6] <= 29 ? now[6] : 20;
  return days_since_1970(century * 100 + now[5], now[4], now[3]) * 86400 + hour * 3600 + now[1] * 60 + now[0];
}

void time_init(void) {
  u32 by = 1193182 / TICKS;
  out8(0x43, 0x34), out8(0x40, by), out8(0x40, by >> 8);
  irq_on(0);
  // How fast is this processor? Count its cycles during one tick.
  out8(0x61, (in8(0x61) & ~2) | 1);
  out8(0x43, 0xB0), out8(0x42, by), out8(0x42, by >> 8);
  u64 from = cycles();
  for (u32 i = 0; i < 2000000 && !(in8(0x61) & 0x20); i++) ;
  u32 took = cycles() - from;
  cycles_per_micro = max(1, took / (1000000 / TICKS));
  out8(0x61, in8(0x61) & ~3);
  wall = battery_clock();
  wall_shift = (i32)boot_number("tz", 0) * 60;
}

u32 time_ms(void) { return ticks * (1000 / TICKS); }

u32 time_wall(void) {
  if (ticks - wall_read_at >= TICKS) wall = battery_clock(), wall_read_at = ticks;
  return wall + wall_shift;
}

void time_set(u32 seconds) { wall_shift = seconds - battery_clock(); }

u32 micros(u64 c) { return c / cycles_per_micro; }

void tone(u32 hertz) {
  if (!hertz) { out8(0x61, in8(0x61) & ~3); return; }
  u32 by = 1193182 / clamp(hertz, 40, 15000);
  out8(0x43, 0xB6), out8(0x42, by), out8(0x42, by >> 8);
  out8(0x61, in8(0x61) | 3);
}
