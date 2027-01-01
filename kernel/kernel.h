// What the parts of the kernel know about each other.
#pragma once
#include "../lib/text.h"
#include "../lib/talk.h"

#define KBASE 0xC0000000u                    // the kernel lives in the top quarter of every program's memory
#define PHYS(v) ((u32)(v) - KBASE)
#define VIRT(p) ((void *)((u32)(p) + KBASE))
#define PAGE 4096u

static inline void out8(u16 port, u8 v) { __asm__ volatile("outb %0, %1" :: "a"(v), "Nd"(port)); }
static inline void out16(u16 port, u16 v) { __asm__ volatile("outw %0, %1" :: "a"(v), "Nd"(port)); }
static inline void out32(u16 port, u32 v) { __asm__ volatile("outl %0, %1" :: "a"(v), "Nd"(port)); }
static inline u8 in8(u16 port) { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline u16 in16(u16 port) { u16 v; __asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline u32 in32(u16 port) { u32 v; __asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline u64 cycles(void) { u64 v; __asm__ volatile("rdtsc" : "=A"(v)); return v; }

// ---- boot: what every loader hands over
#define BOOT_MAGIC 0x4F414843u               // "CHAO"
struct boot {
  u32 magic;
  u32 fb, width, height, pitch, bits, swap;  // the screen, if the loader has set one up
  u32 regions;
  struct { u32 base, size; } region[32];     // memory that may be used
  char words[256];                           // settings, such as "w=1024 h=768 tz=330"
};
extern struct boot boot;
void boot_read(u32 magic, u32 info);
u32 boot_number(const char *name, u32 otherwise);

// ---- cpu
struct frame {                               // a program's registers, as they are saved on the way in
  u32 gs, fs, es, ds, edi, esi, ebp, unused, ebx, edx, ecx, eax;
  u32 number, error, eip, cs, flags, esp, ss;
};
enum { KCODE = 0x08, KDATA = 0x10, UCODE = 0x1B, UDATA = 0x23, TASK = 0x28 };
void cpu_init(void);
void cpu_kernel_stack(u32 top);
void irq_on(int line);
void panic(const char *why, ...) __attribute__((noreturn));
#define must(x) do { if (!(x)) panic("%s:%d: %s", __FILE__, __LINE__, #x); } while (0)

// ---- memory
extern u32 memory_pages, free_pages;
extern u32 kernel_dir[1024];
void memory_init(void);
u32 pages_get(u32 n);                        // n pages side by side, wiped clean; a physical address, or 0
void pages_put(u32 at, u32 n);
void *get(u32 size);                         // small pieces for the kernel itself
void put(void *p);
u32 space_new(void);                         // a new, empty address space
void space_free(u32 dir);
int space_map(u32 dir, u32 virt, u32 phys, u32 flags);
u32 *space_entry(u32 dir, u32 virt, int make);
int user_ok(u32 dir, u32 at, u32 size, int write);
enum { PRESENT = 1, WRITE = 2, USER = 4, WRITE_THROUGH = 8, BORROWED = 0x200 };  // BORROWED: not ours to free

// ---- processes
#define STACK_TOP 0xC0000000u
#define STACK_MOST 0x00080000u               // a program's stack may grow to half a megabyte
#define HEAP_START 0x10000000u
#define SCREEN_AT 0x80000000u
enum { NOBODY, READY, ASLEEP, GONE };
struct letter { struct letter *next; u32 size, type, from; u8 data[]; };
struct process {
  u32 pid, state, level, dir, kstack, context;
  struct frame *frame;
  u32 heap, wake_at, ready_at, pages;         // ready_at: since when it has been waiting for its turn
  void *waiting_for;
  struct letter *first, *last;
  u32 letters, letter_bytes, letters_total;
  u64 cycles;
  u32 restarts, files;
  const struct program *program;
  char name[12];
  u8 fpu[512] __attribute__((aligned(16)));
};
struct program { char name[12]; u32 level, may_draw, size; const u8 *image; };
extern struct process *me, processes[PROGRAMS];
extern u32 switches, calls;
void process_init(void);
int process_start(const char *name);
int process_thread(const char *name, void (*run)(void));
void process_end(struct process *p, u32 why) ;
struct process *process_named(const char *name);
int process_send(struct process *to, u32 from, u32 type, const void *data, u32 size);
void process_tick(void);
int process_grow_stack(u32 at);
void schedule(void);
void sleep_on(void *what, u32 ms);           // 0 ms: until somebody calls wake(what)
void wake(void *what);
void call_handle(struct frame *f);
void idle(void) __attribute__((noreturn));
extern int running;                          // programs are running, so waiting means sleeping

// ---- time
#define TICKS 250                            // timer interrupts in a second
extern volatile u32 ticks;
void time_init(void);
u32 time_ms(void);
u32 time_wall(void);
void time_set(u32 seconds);
u32 micros(u64 c);
void tone(u32 hertz);

// ---- devices
void input_init(void);
void input_poll(void);
void keyboard_irq(void);
void mouse_irq(void);
void serial_init(void);
void serial_irq(void);
void serial_write(const char *s, u32 n);
void note(const char *pattern, ...);         // a line on the serial port
void screen_init(void);
u32 pci_find(u32 klass, u32 *bar0);
int disk_init(void);                         // finds the disk that belongs to ChaOS, if there is one
int disk_read(u32 sector, void *to, u32 n);
int disk_write(u32 sector, const void *from, u32 n);
int disk_settle(void);                       // returns once everything written is really on the disk
void disk_irq(void);
extern u32 disk_start, disk_size, disk_reads, disk_writes;

// ---- the log: everything you ever did, in the order you did it
void log_init(void);
int log_add(struct keep *k);
int log_read(struct reading *r);
int log_key(u32 slot, u32 action);
void log_writer(void);                       // the program that carries the log to the disk
extern u32 log_kept, log_sectors, log_tail;
void random_stir(u32 something);
void random_bytes(void *to, u32 n);
