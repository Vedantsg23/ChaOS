// The whole conversation between the programs and the kernel: every call a
// program can make, and every message it can get.
#pragma once
#include "types.h"

// ---- calls (int 0x80: number in eax, arguments in ebx, ecx, edx, esi)
enum {
  CALL_EXIT,       // (code)                    I'm done
  CALL_WAIT,       // (buffer, size, ms)        sleep until a message comes or the time is up
  CALL_SEND,       // (pid, type, data, size)   send a message to another program
  CALL_MEMORY,     // (pages)                   give me more memory
  CALL_NOW,        // (struct now *)            what time is it
  CALL_SAY,        // (text, size)              write on the serial line, for whoever is debugging
  CALL_START,      // (name)                    start a helper        (canvas only, from here on)
  CALL_STOP,       // (pid)                     stop a helper
  CALL_SCREEN,     // (struct screen *)         let me draw on the screen
  CALL_KEEP,       // (struct keep *)           write this down for good
  CALL_READ,       // (struct reading *)        read what was written down
  CALL_KEY,        // (slot, action)            make or destroy the key of a page
  CALL_TONE,       // (hertz)                   sound the speaker; 0 is silence
  CALL_LOOK,       // (struct look *)           how is the machine doing
  CALL_CLOCK,      // (seconds since 1970)      set the clock
  CALLS
};

// ---- messages
#define MESSAGE_MAX 32768
struct message {
  u32 type;
  u32 from;                // pid of the sender; 0 is the kernel
  u32 size;                // bytes in data
  u8 data[];
};

enum {                     // from the kernel
  MSG_KEY = 1,             // struct key_event
  MSG_POINTER,             // struct pointer_event
  MSG_KEPT,                // u32: everything up to this place is on the disk
  MSG_DIED,                // struct died
  MSG_TOLD,                // text that came in on the serial line
  MSG_FIRST = 100          // programs number their own messages from here
};

struct key_event { u8 code, extended, down, pad; };       // scan code set 1
struct pointer_event {
  i32 x, y;                // 0..65535 across the screen, or steps if it's an ordinary mouse
  u8 absolute, buttons;
  i8 wheel;
  u8 pad;
  u32 at;                  // milliseconds
};
struct died { u32 pid, why; char name[12]; };

// ---- structures the calls fill in
struct now {
  u32 ms;                  // since the machine was switched on
  u32 seconds;             // since 1970, local time
};
struct screen { u32 *pixels; u32 width, height, pitch, swap; char words[256]; };
struct keep { u16 slot; u8 type, flags; const void *data; u32 size; u32 at; };        // at: filled in
struct reading { u32 at; void *data; u32 size; u16 slot; u8 type, flags; u32 next; };  // the rest: filled in
enum { KEY_NEW, KEY_DESTROY, KEY_EXISTS };

#define PROGRAMS 16
struct look {
  u32 ms, memory_pages, free_pages, calls, switches, interrupts;
  u32 disk_reads, disk_writes, log_used, log_size, kept, disk;
  struct { char name[12]; u32 pid, state, micros, pages, messages, restarts; } program[PROGRAMS];
};
