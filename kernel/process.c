// Programs: each has its own memory, and they take turns on the processor.
//
// There are four levels. Whoever is ready on the most important level runs; on
// the same level they take turns, a few hundredths of a second each. The canvas,
// the program you see, comes before its helpers, so it stays quick however busy
// they are. But nobody waits for ever: after a twentieth of a second without a
// turn, even the least important gets a short one.
#include "kernel.h"

struct process *me, processes[PROGRAMS];
u32 switches, calls;
int running;
static u32 next_pid = 1, turn_ends;
static u64 since;
static struct process *nobody = &processes[0];          // runs when there's nothing to do
extern void switch_to(u32 *save, u32 to), trap_return(void);
extern const u8 bundle[], bundle_end[];
static struct program programs[PROGRAMS];
static int program_count;

void process_init(void) {
  // The programs are packed behind the kernel: a name, a level, a size, the program.
  for (const u8 *p = bundle; p < bundle_end && program_count < PROGRAMS;) {
    struct program *g = &programs[program_count++];
    memcpy(g->name, p, 12);
    g->level = p[12], g->may_draw = p[13];
    g->size = *(const u32 *)(p + 16);
    g->image = p + 20;
    p += 20 + ((g->size + 3) & ~3u);
  }
  me = nobody;
  me->state = READY, me->level = 9;
  me->dir = PHYS(kernel_dir);
  memcpy(me->name, "nobody", 7);
  __asm__ volatile("fninit; fxsave %0" : "=m"(me->fpu));
  since = cycles();
}

struct process *process_named(const char *name) {
  for (int i = 1; i < PROGRAMS; i++)
    if (processes[i].state != NOBODY && processes[i].state != GONE && !strncmp(processes[i].name, name, 12)) return &processes[i];
  return NULL;
}

static void clean_up(struct process *p) {               // what's left of one that has ended
  for (struct letter *l = p->first, *next; l; l = next) next = l->next, put(l);
  p->first = p->last = NULL;
  p->letters = p->letter_bytes = 0;
  if (p->dir != PHYS(kernel_dir)) space_free(p->dir);
  pages_put(p->kstack, 2);
  p->state = NOBODY;
}

static struct process *make(const char *name) {
  struct process *p = NULL, *old = NULL;
  for (int i = PROGRAMS - 1; i > 0; i--) {
    if (processes[i].state == GONE && &processes[i] != me) clean_up(&processes[i]);
    if (processes[i].state == NOBODY) {
      p = &processes[i];
      if (!strncmp(p->name, name, 12)) old = p;         // the same seat as last time, if it's free
    }
  }
  if (old) p = old;
  if (!p) return NULL;
  u32 restarts = old ? old->restarts + 1 : 0, kstack = pages_get(2);
  if (!kstack) return NULL;
  memset(p, 0, sizeof *p);
  p->restarts = restarts;
  p->pid = next_pid++;
  p->kstack = kstack;
  for (int i = 0; i < 11 && name[i]; i++) p->name[i] = name[i];
  memcpy(p->fpu, nobody->fpu, 512);
  return p;
}

static u32 enter(struct process *p, u32 *top, void (*at)(void)) {
  *--top = (u32)at;                                     // what switch_to will pop and return to
  for (int i = 0; i < 4; i++) *--top = 0;
  (void)p;
  return (u32)top;
}

int process_thread(const char *name, void (*run)(void)) {
  struct process *p = make(name);
  if (!p) return 0;
  p->dir = PHYS(kernel_dir);
  p->level = 0;
  p->pages = 2;
  p->context = enter(p, (u32 *)VIRT(p->kstack + 2 * PAGE) - 1, run);
  p->ready_at = ticks, p->state = READY;
  return p->pid;
}

struct elf { u32 magic, x[5], entry, phoff, y[2]; u16 z, phsize, phnum; } __attribute__((packed));
struct elf_part { u32 type, offset, virt, phys, filesize, memsize, flags, align; };

int process_start(const char *name) {
  const struct program *g = NULL;
  for (int i = 0; i < program_count; i++)
    if (!strncmp(programs[i].name, name, 12)) g = &programs[i];
  if (!g) return 0;
  const struct elf *e = (const void *)g->image;
  struct process *p = make(name);
  if (!p) return 0;
  p->program = g, p->level = g->level;
  p->dir = space_new();
  if (!p->dir) goto fail;
  p->pages = 3;
  for (int i = 0; i < e->phnum; i++) {
    const struct elf_part *s = (const void *)(g->image + e->phoff + i * e->phsize);
    if (s->type != 1) continue;
    for (u32 v = s->virt & ~4095u; v < s->virt + s->memsize; v += PAGE) {
      u32 *old = space_entry(p->dir, v, 1), page = old && (*old & PRESENT) ? *old & ~4095u : 0;
      if (!page) {
        page = pages_get(1);
        if (!page || !space_map(p->dir, v, page, USER | (s->flags & 2 ? WRITE : 0))) goto fail;
        p->pages++;
      }
      u32 from = max(v, s->virt), to = min(v + PAGE, s->virt + s->filesize);
      if (to > from && to <= v + PAGE && from < s->virt + s->filesize)
        memcpy((u8 *)VIRT(page) + (from - v), g->image + s->offset + (from - s->virt), to - from);
    }
  }
  u32 stack = pages_get(1);
  if (!stack || !space_map(p->dir, STACK_TOP - PAGE, stack, USER | WRITE)) goto fail;
  p->pages++;
  p->heap = HEAP_START;
  struct frame *f = (struct frame *)VIRT(p->kstack + 2 * PAGE) - 1;
  f->cs = UCODE, f->ds = f->es = f->fs = f->gs = f->ss = UDATA;
  f->eip = e->entry, f->esp = STACK_TOP - 16, f->flags = 0x202;
  p->frame = f;
  p->context = enter(p, (u32 *)f, trap_return);
  p->ready_at = ticks, p->state = READY;
  return p->pid;
fail:
  note("no memory to start %s", name);
  p->state = GONE;
  if (!p->dir) p->dir = PHYS(kernel_dir);
  return 0;
}

// A program has ended or has to go. The canvas is told if it was a helper; if it
// was the canvas itself it is started again, and finds everything on the disk.
static int canvas_wanted;
void process_end(struct process *p, u32 why) {
  p->state = GONE;
  if (p->program && p->program->may_draw) {
    tone(0);
    canvas_wanted = 1;
  } else {
    struct died d = { p->pid, why, "" };
    memcpy(d.name, p->name, 12);
    struct process *canvas = process_named("canvas");
    if (canvas) process_send(canvas, 0, MSG_DIED, &d, sizeof d);
  }
  if (p == me) schedule();
}

// ---- messages

int process_send(struct process *to, u32 from, u32 type, const void *data, u32 size) {
  if (size > MESSAGE_MAX || to->letter_bytes + size > 16 * MESSAGE_MAX || to->letters > 2000) return -1;
  struct letter *l = get(sizeof *l + size);
  if (!l) return -1;
  l->next = NULL, l->size = size, l->type = type, l->from = from;
  memcpy(l->data, data, size);
  if (to->last) to->last->next = l;
  else to->first = l;
  to->last = l;
  to->letters++, to->letters_total++, to->letter_bytes += size;
  wake(&to->first);
  return 0;
}

static int receive(struct message *m, u32 room, u32 ms) {
  if (!me->first && ms) sleep_on(&me->first, ms == ~0u ? 0 : ms);
  struct letter *l = me->first;
  if (!l) return -1;
  if (!(me->first = l->next)) me->last = NULL;
  me->letters--, me->letter_bytes -= l->size;
  m->type = l->type, m->from = l->from, m->size = min(l->size, room - sizeof *m);
  memcpy(m->data, l->data, m->size);
  put(l);
  return m->size;
}

// ---- taking turns

static int level_now(struct process *p) { return p != me && p != nobody && ticks - p->ready_at > TICKS / 20 ? -1 : (int)p->level; }

static struct process *pick(void) {
  struct process *best = nobody;
  int at = me - processes;
  for (int i = 1; i <= PROGRAMS; i++) {                 // starting after me, so that others come first
    struct process *p = &processes[(at + i) % PROGRAMS];
    if (p->state == READY && level_now(p) < level_now(best)) best = p;
  }
  return best;
}

static void ready(struct process *p) { p->state = READY, p->ready_at = ticks; }

void schedule(void) {
  struct process *old = me, *p;
  if (old->state == READY && old != nobody && (i32)(ticks - turn_ends) < 0) {
    int better = 0;                                     // my turn isn't over; only the more important may cut in
    for (int i = 1; i < PROGRAMS; i++) better |= processes[i].state == READY && level_now(&processes[i]) < (int)old->level;
    if (!better) return;
  }
  p = pick();
  turn_ends = ticks + (level_now(p) < 0 ? 1 : 5);
  if (p == old) return;
  old->ready_at = ticks;
  u64 now = cycles();
  old->cycles += now - since;
  since = now;
  switches++;
  __asm__ volatile("fxsave %0" : "=m"(old->fpu));
  me = p;
  cpu_kernel_stack((u32)VIRT(p->kstack + 2 * PAGE));
  __asm__ volatile("mov %0, %%cr3" :: "r"(p->dir) : "memory");
  __asm__ volatile("fxrstor %0" :: "m"(p->fpu));
  switch_to(&old->context, p->context);
}

void sleep_on(void *what, u32 ms) {
  me->waiting_for = what;
  me->wake_at = ms ? ticks + 1 + (ms * TICKS + 999) / 1000 : 0;
  me->state = ASLEEP;
  schedule();
  me->waiting_for = NULL;
}

void wake(void *what) {
  for (int i = 1; i < PROGRAMS; i++)
    if (processes[i].state == ASLEEP && processes[i].waiting_for == what) ready(&processes[i]);
}

void process_tick(void) {
  for (int i = 1; i < PROGRAMS; i++) {
    struct process *p = &processes[i];
    if (p->state == ASLEEP && p->wake_at && (i32)(ticks - p->wake_at) >= 0) ready(p);
  }
}

void idle(void) {
  running = 1;
  for (;;) {
    for (int i = 1; i < PROGRAMS; i++)
      if (processes[i].state == GONE) clean_up(&processes[i]);
    if (canvas_wanted && process_start("canvas")) canvas_wanted = 0;
    schedule();
    __asm__ volatile("sti; hlt; cli");
  }
}

int process_grow_stack(u32 at) {
  if (me == nobody || at >= STACK_TOP || at < STACK_TOP - STACK_MOST) return 0;
  u32 *e = space_entry(me->dir, at, 0);
  if (e && (*e & PRESENT)) return 0;                    // there is memory, so that wasn't the problem
  u32 page = pages_get(1);
  if (!page || !space_map(me->dir, at & ~4095u, page, USER | WRITE)) return 0;
  me->pages++;
  return 1;
}

// ---- the calls programs can make

static void look(struct look *l) {
  memset(l, 0, sizeof *l);
  l->ms = time_ms(), l->memory_pages = memory_pages, l->free_pages = free_pages;
  l->calls = calls, l->switches = switches;
  extern u32 interrupts;
  l->interrupts = interrupts;
  l->disk_reads = disk_reads, l->disk_writes = disk_writes;
  l->log_used = log_tail, l->log_size = log_sectors, l->kept = log_kept, l->disk = disk_size > 0;
  for (int i = 0; i < PROGRAMS; i++) {
    struct process *p = &processes[i];
    if (p->state == NOBODY || p->state == GONE) continue;
    memcpy(l->program[i].name, p->name, 12);
    l->program[i].pid = p->pid, l->program[i].state = p == me ? 3 : p->state;
    l->program[i].micros = micros(p->cycles), l->program[i].pages = p->pages;
    l->program[i].messages = p->letters_total, l->program[i].restarts = p->restarts;
  }
}

static u32 call(u32 number, u32 a, u32 b, u32 c, u32 d) {
#define YOURS(at, size) if (!user_ok(me->dir, at, size, 1)) return -1
#define READABLE(at, size) if (!user_ok(me->dir, at, size, 0)) return -1
  int trusted = me->program && me->program->may_draw;
  switch (number) {
    case CALL_EXIT:
      process_end(me, 0);
      return 0;
    case CALL_WAIT:
      if (b < sizeof(struct message)) return -1;
      YOURS(a, b);
      return receive((struct message *)a, b, c);
    case CALL_SEND:
      if (d > MESSAGE_MAX) return -1;
      READABLE(c, d);
      if (b < MSG_FIRST) return -1;                     // only the kernel sends kernel messages
      for (int i = 1; i < PROGRAMS; i++)
        if (processes[i].pid == a && processes[i].state != NOBODY && processes[i].state != GONE) {
          if (!trusted && !(processes[i].program && processes[i].program->may_draw)) return -1;
          return process_send(&processes[i], me->pid, b, (void *)c, d);
        }
      return -1;
    case CALL_MEMORY: {
      u32 at = me->heap;
      if (a > 32768 || a + 256 > free_pages || at + a * PAGE > SCREEN_AT) return 0;
      for (u32 i = 0; i < a; i++) {
        u32 page = pages_get(1);
        if (!page || !space_map(me->dir, at + i * PAGE, page, USER | WRITE)) return 0;
        me->pages++, me->heap += PAGE;
      }
      return at;
    }
    case CALL_NOW:
      YOURS(a, sizeof(struct now));
      *(struct now *)a = (struct now){ time_ms(), time_wall() };
      return 0;
    case CALL_SAY: {
      char line[200];
      if (b >= sizeof line) b = sizeof line - 1;
      READABLE(a, b);
      memcpy(line, (void *)a, b);
      line[b] = 0;
      note("%s: %s", me->name, line);
      return 0;
    }
    case CALL_LOOK:
      YOURS(a, sizeof(struct look));
      look((struct look *)a);
      return 0;
  }
  if (!trusted) return -1;                              // the rest is for the canvas alone
  switch (number) {
    case CALL_START: {
      char name[12];
      READABLE(a, 12);
      memcpy(name, (void *)a, 12);
      name[11] = 0;
      return process_named(name) ? process_named(name)->pid : process_start(name);
    }
    case CALL_STOP:
      for (int i = 1; i < PROGRAMS; i++)
        if (processes[i].pid == a && processes[i].program && !processes[i].program->may_draw && processes[i].state != GONE
            && processes[i].state != NOBODY) return process_end(&processes[i], 0), 0;
      return -1;
    case CALL_SCREEN: {
      YOURS(a, sizeof(struct screen));
      u32 bytes = boot.pitch * boot.height;
      for (u32 o = 0; o < bytes; o += PAGE)
        if (!space_map(me->dir, SCREEN_AT + o, (boot.fb & ~4095u) + o, USER | WRITE | BORROWED)) return -1;
      struct screen s = { (u32 *)(SCREEN_AT + (boot.fb & 4095)), boot.width, boot.height, boot.pitch / 4, boot.swap, "" };
      memcpy(s.words, boot.words, sizeof s.words);
      *(struct screen *)a = s;
      return 0;
    }
    case CALL_KEEP: {
      YOURS(a, sizeof(struct keep));
      struct keep k = *(struct keep *)a;
      READABLE((u32)k.data, k.size);
      int ok = log_add(&k);
      ((struct keep *)a)->at = k.at;
      return ok;
    }
    case CALL_READ: {
      YOURS(a, sizeof(struct reading));
      struct reading r = *(struct reading *)a;
      YOURS((u32)r.data, r.size);
      int got = log_read(&r);
      *(struct reading *)a = r;
      return got;
    }
    case CALL_KEY: return log_key(a, b);
    case CALL_TONE: return tone(a), 0;
    case CALL_CLOCK: return time_set(a), 0;
  }
  return -1;
}

void call_handle(struct frame *f) {
  calls++;
  f->eax = call(f->eax, f->ebx, f->ecx, f->edx, f->esi);
}
