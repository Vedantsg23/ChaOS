// What a program outside the kernel can use.
#pragma once
#include "text.h"
#include "talk.h"

static inline int ask(u32 number, u32 a, u32 b, u32 c, u32 d) {
  int r;
  __asm__ volatile("int $0x80" : "=a"(r) : "a"(number), "b"(a), "c"(b), "d"(c), "S"(d) : "memory");
  return r;
}

static inline int next_message(void *m, u32 room, u32 ms) { return ask(CALL_WAIT, (u32)m, room, ms, 0); }
static inline int send(u32 to, u32 type, const void *data, u32 size) { return ask(CALL_SEND, to, type, (u32)data, size); }
static inline u32 now_ms(void) { struct now n; ask(CALL_NOW, (u32)&n, 0, 0, 0); return n.ms; }
static inline u32 now_wall(void) { struct now n; ask(CALL_NOW, (u32)&n, 0, 0, 0); return n.seconds; }
#define FOREVER 0xFFFFFFFFu

void say(const char *pattern, ...);          // for the diary on the serial line
void *take(u32 bytes);                       // memory, wiped clean; the program ends if there is none
void give(void *p);

u32 root(u32 v);                             // whole square root
int sine(int turn);                          // a full turn is 1024; the answer is -4096..4096
static inline int cosine(int turn) { return sine(turn + 256); }
int angle(int dy, int dx);                   // the other way round: 0..1023
u32 random(void);
