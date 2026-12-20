// acctlib: sampler, history and report helpers.
// Scaffold: function bodies are stubs. See docs/ and the playbook
// (Phase 4) for the algorithm each function must implement.

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "user/user.h"
#include "user/acctlib.h"

// Data source: the real system calls, or the scripted mock
// (build with `make clean; make ACCT_MOCK=1 qemu`).
#ifdef ACCT_MOCK
int mock_getprocs(struct pstat *, int);
int mock_sysstat(struct sysstat *);
int mock_getacct(struct acctrec *, int, uint);
#define SRC_getprocs mock_getprocs
#define SRC_sysstat  mock_sysstat
#define SRC_getacct  mock_getacct
#else
#define SRC_getprocs getprocs
#define SRC_sysstat  sysstat
#define SRC_getacct  getacct
#endif

// Global, never on the stack.
static struct hslot slots[MAXTRACK];
static struct acctsys sys;
static struct pstat snap[64];         // NPROC entries
static struct acctrec recs[32];
static char seen[MAXTRACK];           // slot was in the current getprocs() snapshot

// ======================= sampler (member 4) =======================

// Forgets every tracked process and the machine totals.
// Call once before the first acct_sample().
void
acct_init(void)
{
  memset(slots, 0, sizeof(slots));
  memset(&sys, 0, sizeof(sys));
  memset(seen, 0, sizeof(seen));
}

// Find a tracked process. The key is (pid, starttick): Xv6 reuses PIDs, and
// starttick tells a recycled PID apart from its predecessor.
static struct hslot *
find_slot(int pid, uint starttick)
{
  for(int i = 0; i < MAXTRACK; i++)
    if(slots[i].used && slots[i].pid == pid && slots[i].starttick == starttick)
      return &slots[i];
  return 0;
}

// Return a zeroed, used slot: a free one if any, otherwise evict the exited
// slot that exited longest ago. A live slot is never evicted; if the table
// is full of live processes this returns 0 and the caller skips the process.
static struct hslot *
alloc_slot(void)
{
  struct hslot *victim = 0;

  for(int i = 0; i < MAXTRACK; i++){
    if(!slots[i].used){
      victim = &slots[i];
      break;
    }
  }
  if(victim == 0){
    for(int i = 0; i < MAXTRACK; i++){
      struct hslot *s = &slots[i];
      if(!s->alive && (victim == 0 || s->last_tick < victim->last_tick))
        victim = s;
    }
  }
  if(victim == 0)
    return 0;
  memset(victim, 0, sizeof(*victim));
  victim->used = 1;
  return victim;
}

// CPU% in tenths of a percent. Guards dt == 0; clamps to 100.0% because a
// single-threaded Xv6 process cannot use more than one core (tick jitter can
// make dcpu slightly larger than dt).
static uint
pct10_of(uint dcpu, uint dt)
{
  uint64 v;

  if(dt == 0)
    return 0;
  v = (uint64)1000 * dcpu / dt;
  return v > 1000 ? 1000 : (uint)v;
}

// Converts bytes to KB, capped at 65535 so it fits in the history ring.
static uint
kb_of(uint64 bytes)
{
  uint64 kb = bytes / 1024;
  return kb > 65535 ? 65535 : (uint)kb;     // mem_kb[] is a ushort ring
}

// Copy the latest cumulative values of a live process into its slot.
static void
slot_from_pstat(struct hslot *s, struct pstat *p, uint now)
{
  s->ppid = p->ppid;
  memmove(s->name, p->name, sizeof(s->name));
  s->state = p->state;
  s->alive = 1;
  s->last_tick = now;
  s->utime = p->utime;
  s->stime = p->stime;
  s->cpu_total = p->utime + p->stime;
  s->mem_now = p->sz;
  s->mem_peak = p->maxsz;
  s->nsched_total = p->nsched;
  s->nvcsw = p->nvcsw;
  s->nivcsw = p->nivcsw;
  s->nsyscall = p->nsyscall;
}

// Merge one exit record: it carries the exact final totals. Updates an
// existing slot in place (never counts an exit twice); a process that was
// born and died between two samples has no slot yet, so create one and mark
// it short-lived (seen only through the exit log).
static void
merge_rec(struct acctrec *r)
{
  struct hslot *s = find_slot(r->pid, r->starttick);

  if(s == 0){
    s = alloc_slot();
    if(s == 0)
      return;
    s->pid = r->pid;
    s->starttick = r->starttick;
    s->first_tick = r->starttick;
    s->shortlived = 1;
  }
  s->ppid = r->ppid;
  memmove(s->name, r->name, sizeof(s->name));
  s->alive = 0;
  s->last_tick = r->endtick;
  s->utime = r->utime;
  s->stime = r->stime;
  s->cpu_total = r->utime + r->stime;
  s->prev_cpu = s->cpu_total;
  s->mem_peak = r->maxsz;
  s->nvcsw = r->nvcsw;
  s->nivcsw = r->nivcsw;
  s->xstate = r->xstate;
}

// One sampling step:
//  1. sysstat + getprocs once; now = ticks
//  2. find slot by (PID, starttick)
//  3. new PID: baseline from starttick
//  4. known PID: pct10 = 1000 * dcpu / dt (guard dt == 0), push to rings
//  5. alive slots missing from snapshot -> exited
//  6. merge exit log via getacct(since), detect dropped records
//  7. evict oldest exited slot when full, never a live one
int
acct_sample(void)
{
  struct sysstat cur;        // 40 bytes: fine on the stack
  uint now;
  int n, got;

  // Read everything before committing any state, so a failed syscall
  // leaves the previous sample intact.
  if(SRC_sysstat(&cur) < 0)
    return -1;
  n = SRC_getprocs(snap, 64);
  if(n < 0)
    return -1;
  now = cur.ticks;
  sys.prev = sys.now;
  sys.now = cur;

  // Machine-wide CPU busy% from the idle ticks of all CPUs.
  if(sys.nsamples > 0){
    uint dt = sys.now.ticks - sys.prev.ticks;
    uint cap = dt * sys.now.ncpu;          // CPU-ticks available in the window
    if(cap > 0){
      uint didle = sys.now.idleticks - sys.prev.idleticks;
      if(didle > cap)
        didle = cap;
      sys.busy10 = 1000 - (uint)((uint64)1000 * didle / cap);
    }
  }

  // Live processes.
  memset(seen, 0, sizeof(seen));
  for(int i = 0; i < n; i++){
    struct pstat *p = &snap[i];
    struct hslot *s = find_slot(p->pid, p->starttick);
    uint cpu = p->utime + p->stime;
    uint dcpu, dt;
    int fresh = (s == 0);

    if(fresh){
      s = alloc_slot();
      if(s == 0)
        continue;                          // table full of live processes
      s->pid = p->pid;
      s->starttick = p->starttick;
      s->first_tick = p->starttick;
      dcpu = cpu;                          // baseline = process start
      dt = now - p->starttick;
    } else if(!s->alive){
      // Already closed by its exit record but still a zombie in the table:
      // do not revive it.
      seen[s - slots] = 1;
      continue;
    } else {
      dcpu = cpu - s->prev_cpu;            // unsigned: wrap-around safe
      dt = now - s->prev_tick;             // real elapsed ticks, not nominal
    }

    seen[s - slots] = 1;
    slot_from_pstat(s, p, now);
    if(fresh || dt > 0){                   // dt == 0: no interval elapsed
      s->prev_cpu = cpu;
      s->prev_tick = now;
      hist_push(s, pct10_of(dcpu, dt), kb_of(p->sz));
    }
  }

  // Alive but absent from the snapshot -> it has exited.
  for(int i = 0; i < MAXTRACK; i++){
    if(slots[i].used && slots[i].alive && !seen[i]){
      slots[i].alive = 0;
      slots[i].last_tick = now;
    }
  }

  // Exit log: exact final values, and the only trace of processes that were
  // born and died between two samples. Records older than this session
  // (first sample) only advance last_seq. They are not merged or counted
  // as dropped.
  {
    int baseline = (sys.nsamples == 0);
    for(;;){
      uint before = sys.last_seq;
      got = SRC_getacct(recs, 32, sys.last_seq);
      if(got < 0)
        return -1;
      for(int i = 0; i < got; i++){
        struct acctrec *r = &recs[i];
        if(r->seq <= sys.last_seq)
          continue;                        // defensive: never merge twice
        if(!baseline){
          if(r->seq > sys.last_seq + 1)    // sequence gap = overwritten records
            sys.dropped += r->seq - sys.last_seq - 1;
          merge_rec(r);
        }
        sys.last_seq = r->seq;
      }
      if(got < 32 || sys.last_seq == before)
        break;
    }
  }

  sys.nsamples++;
  return 0;
}

// Returns the array of tracked processes (MAXTRACK slots).
struct hslot *
acct_slots(void)
{
  return slots;
}

// Returns the machine-wide totals from the latest sample.
struct acctsys *
acct_sys(void)
{
  return &sys;
}


// ===================== history (member 5) =====================

// Push one sample into the rings and update sum, max, count in O(1).
void
hist_push(struct hslot *s, uint pct10, uint mem_kb)
{
  s->pct10[s->head] = pct10;
    s->mem_kb[s->head] = mem_kb;

    s->head = (s->head + 1) % HIST;

    if (s->count < HIST)
        s->count++;

    s->sum_pct10 += pct10;
    s->samples++;

    if (pct10 > s->max_pct10)
        s->max_pct10 = pct10;
}

// Copy up to n ring entries, oldest first. Returns the number copied.
int
hist_get(struct hslot *s, ushort *out, int n)
{
    if (n <= 0)
        return 0;

    if (n > s->count)
        n = s->count;

    int start = (s->head - s->count + HIST) % HIST;

    for (int i = 0; i < n; i++) {
        out[i] = s->pct10[(start + i) % HIST];
    }

    return n;
}

// Sort helper for top_n(): returns 1 if process a should be listed
// before b for this key (biggest first; ties go to the lower PID).
static int
comes_before(struct hslot *a, struct hslot *b,
             enum acct_key key)
{
    uint64 va = 0;
    uint64 vb = 0;

    switch (key) {
    case KEY_CPU:
        if (a->count > 0)
            va = a->pct10[(a->head + HIST - 1) % HIST];

        if (b->count > 0)
            vb = b->pct10[(b->head + HIST - 1) % HIST];
        break;

    case KEY_CPUTOTAL:
        va = a->cpu_total;
        vb = b->cpu_total;
        break;

    case KEY_MEM:
        va = a->mem_now;
        vb = b->mem_now;
        break;

    case KEY_PEAK:
        va = a->mem_peak;
        vb = b->mem_peak;
        break;

    case KEY_PID:
        return a->pid < b->pid;

    case KEY_NAME:
        if (strcmp(a->name, b->name) != 0)
            return strcmp(a->name, b->name) < 0;
        break;

    case KEY_CTX:
        va = (uint64)a->nvcsw + a->nivcsw;
        vb = (uint64)b->nvcsw + b->nivcsw;
        break;

    case KEY_TIME:
        va = a->last_tick - a->starttick;
        vb = b->last_tick - b->starttick;
        break;
    }

    if (va != vb)
        return va > vb;

    return a->pid < b->pid;
}
// Fill idx[] with up to n slot indices sorted by key (ties by PID),
// keeping only slots matching filter (name substring or PID; 0 = all).
// Sort indices, never whole structs. Returns the count.
  int
top_n(enum acct_key key, int n, int *idx, const char *filter)
{
    int count = 0;

    if (n <= 0)
        return 0;

    if (n > MAXTRACK)
        n = MAXTRACK;

    for (int i = 0; i < MAXTRACK; i++) {
        if (!slots[i].used)
            continue;

        if (filter && filter[0] != '\0') {
            int numeric = 1;

            for (int j = 0; filter[j] != '\0'; j++) {
                if (filter[j] < '0' || filter[j] > '9') {
                    numeric = 0;
                    break;
                }
            }

            if (numeric) {
                if (slots[i].pid != atoi(filter))
                    continue;
            } else {
                if (!contains(slots[i].name, filter))
                    continue;
            }
        }

        int pos = count;

        while (pos > 0 &&
               comes_before(&slots[i],
                            &slots[idx[pos - 1]], key)) {
            pos--;
        }

        if (pos >= n)
            continue;

        if (count < n)
            count++;

        for (int j = count - 1; j > pos; j--)
            idx[j] = idx[j - 1];

        idx[pos] = i;
    }

    return count;
}


// "cpu" "mem" "pid" "name" "ctx" "time" -> key. 0 ok, -1 unknown.
// "cpu" "cputotal" "mem" "peak" "pid" "name" "ctx" "time"
// Returns 0 on success, -1 for an unknown key.

int
parse_key(const char *s, enum acct_key *key)
{
    if (strcmp(s, "cpu") == 0)
        *key = KEY_CPU;
    else if (strcmp(s, "cputotal") == 0)
        *key = KEY_CPUTOTAL;
    else if (strcmp(s, "mem") == 0)
        *key = KEY_MEM;
    else if (strcmp(s, "peak") == 0)
        *key = KEY_PEAK;
    else if (strcmp(s, "pid") == 0)
        *key = KEY_PID;
    else if (strcmp(s, "name") == 0)
        *key = KEY_NAME;
    else if (strcmp(s, "ctx") == 0)
        *key = KEY_CTX;
    else if (strcmp(s, "time") == 0)
        *key = KEY_TIME;
    else
        return -1;

    return 0;
}

// ===================== utilities ====================
// 1 if needle occurs in hay (Xv6 has no strstr).
int
contains(const char *hay, const char *needle)
{
    if (*needle == '\0')
        return 1;

    for (int i = 0; hay[i] != '\0'; i++) {
        int j = 0;

        while (needle[j] != '\0' &&
               hay[i + j] == needle[j]) {
            j++;
        }

        if (needle[j] == '\0')
            return 1;
    }

    return 0;
}

// Print a fixed-point tenths value: 123 -> "12.3".
void
fmt_pct10(uint v)
{
  printf("%d.%d", v / 10, v % 10);
}

// printf has no width specifiers: pad by hand.
// Prints exactly max(width, strlen(s)) characters: right=1 pads on the
// left (numbers), right=0 pads on the right (names).
void
print_padded(const char *s, int width, int right)
{
  int len = (int)strlen(s);
  int pad = width - len;

  if(pad < 0)
    pad = 0;
  if(right)
    while(pad-- > 0)
      printf(" ");
  printf("%s", s);
  if(!right)
    while(pad-- > 0)
      printf(" ");
}

// Prints a number right-aligned in a column `width` characters wide.
void
print_uint_padded(uint v, int width)
{
  char digits[12];
  int n = 0;
  int pad;

  do {
    digits[n++] = '0' + (char)(v % 10);
    v /= 10;
  } while(v > 0);
  pad = width - n;
  while(pad-- > 0)
    printf(" ");
  while(n > 0)
    printf("%c", digits[--n]);
}
