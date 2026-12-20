// acct_mock: fake getprocs / sysstat / getacct that replay scripted
// scenarios, so the user-space team never waits for the kernel.
// Owner: member 4.
//
// Compiled only with `make clean; make ACCT_MOCK=1 qemu`.
//
// Time model: 3 CPUs; every sysstat() call advances the clock by 10 ticks,
// so sample k happens at tick 10*k. The other two mock calls report the world
// as it is at the current tick. acct_sample() calls sysstat() first, so the
// three calls of one sample always agree on the time.
//
//   pid 10 "hog"     start  0  100% CPU for the whole run
//   pid 11 "spiker"  start 10  100% CPU during ticks 10-40, then idle
//   pid 12 "exiter"  start  0  50% CPU, visible until tick 45, then exits
//                              (exit record seq 1: final cpu 22 = 16 + 6)
//   pid 13 "late"    start 55  appears at the tick-60 sample; 100% for its
//                              first 5 ticks, then 50%
//   pid 14 "blip"    start 62  born and dead between samples 60 and 70:
//                              never in getprocs(), exit record seq 2 only
//   pid 15 "lost"    start 72  same, but record seq 3 is missing from the
//                              log (overwritten): seq 4 arrives, so the
//                              sampler must report 1 dropped record
//
// The hand-computed expected values are in docs/test-plan.md.

#ifdef ACCT_MOCK

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "user/user.h"

#define MOCK_NCPU 3

static uint mock_tick;   // advances by one interval per sysstat() call

// ---- scripted cumulative CPU ticks of each process at time t ----

static uint hog_cpu(uint t)    { return t; }
static uint spiker_cpu(uint t) { return t < 10 ? 0 : (t <= 40 ? t - 10 : 30); }
static uint exiter_cpu(uint t) { return t < 45 ? t / 2 : 22; }   // 22 = final
static uint late_cpu(uint t)   { return t < 55 ? 0 : (t <= 60 ? t - 55 : 5 + (t - 60) / 2); }
static uint blip_cpu(uint t)   { return t >= 67 ? 5 : 0; }
static uint lost_cpu(uint t)   { return t >= 75 ? 2 : 0; }

// Total CPU ticks all the fake processes have used by tick t.
static uint
total_cpu(uint t)
{
  return hog_cpu(t) + spiker_cpu(t) + exiter_cpu(t) + late_cpu(t) +
         blip_cpu(t) + lost_cpu(t);
}

// Returns 1 if fake process number idx is alive at tick t.
static int
visible(int idx, uint t)      // is process idx present in getprocs() at t?
{
  switch(idx){
  case 0: return 1;                 // hog
  case 1: return t >= 10;           // spiker
  case 2: return t < 45;            // exiter
  case 3: return t >= 55;           // late
  }
  return 0;                         // blip and lost never appear
}

// Fills one fake process entry with made-up but consistent counters.
static void
put(struct pstat *p, int pid, int state, char *name, uint64 sz,
    uint cpu, uint start)
{
  memset(p, 0, sizeof(*p));
  p->pid = pid;
  p->ppid = 2;
  p->state = state;
  strcpy(p->name, name);
  p->sz = sz;
  p->maxsz = sz;
  p->utime = cpu * 8 / 10;
  p->stime = cpu - p->utime;
  p->nsched = cpu + 1;
  p->nvcsw = mock_tick / 10;
  p->nivcsw = cpu / 10;
  p->nsyscall = cpu * 20;
  p->starttick = start;
}

// Fake sysstat(): moves the clock 10 ticks forward, then returns the
// machine totals for that moment.
int
mock_sysstat(struct sysstat *st)
{
  uint t, total;

  if(st == 0)
    return -1;
  mock_tick += 10;
  t = mock_tick;
  total = total_cpu(t);
  memset(st, 0, sizeof(*st));
  st->ticks = t;
  st->ncpu = MOCK_NCPU;
  for(int i = 0; i < 4; i++)
    st->nproc += visible(i, t);
  st->freemem = 128UL * 1024 * 1024;
  st->idleticks = MOCK_NCPU * t - total;     // idle = capacity - busy
  return 0;
}

// Fake getprocs(): lists the fake processes alive at the current tick.
int
mock_getprocs(struct pstat *dst, int max)
{
  uint t = mock_tick;
  int n = 0;

  if(dst == 0 || max <= 0)
    return -1;
  if(n < max && visible(0, t))
    put(&dst[n++], 10, PS_RUNNING, "hog", 12288, hog_cpu(t), 0);
  if(n < max && visible(1, t))
    put(&dst[n++], 11, t <= 40 ? PS_RUNNING : PS_SLEEPING, "spiker", 16384,
        spiker_cpu(t), 10);
  if(n < max && visible(2, t))
    put(&dst[n++], 12, PS_SLEEPING, "exiter", 8192, exiter_cpu(t), 0);
  if(n < max && visible(3, t))
    put(&dst[n++], 13, PS_SLEEPING, "late", 4096, late_cpu(t), 55);
  return n;
}

// Exit log. Sequence number 3 is deliberately missing: it models a record
// that was overwritten before the sampler read it.
static const struct acctrec script[] = {
  { .seq = 1, .pid = 12, .ppid = 2, .name = "exiter", .starttick = 0,
    .endtick = 45, .utime = 16, .stime = 6, .maxsz = 8192,
    .nvcsw = 20, .nivcsw = 3, .xstate = 0 },
  { .seq = 2, .pid = 14, .ppid = 2, .name = "blip", .starttick = 62,
    .endtick = 67, .utime = 3, .stime = 2, .maxsz = 4096,
    .nvcsw = 1, .nivcsw = 0, .xstate = 0 },
  { .seq = 4, .pid = 15, .ppid = 2, .name = "lost", .starttick = 72,
    .endtick = 75, .utime = 1, .stime = 1, .maxsz = 4096,
    .nvcsw = 1, .nivcsw = 0, .xstate = 0 },
};
#define NSCRIPT (sizeof(script) / sizeof(script[0]))

// Fake getacct(): returns the scripted exit records that have happened
// by now and are newer than `since`.
int
mock_getacct(struct acctrec *dst, int max, uint since)
{
  int n = 0;

  if(dst == 0 || max <= 0)
    return -1;
  for(int i = 0; i < (int)NSCRIPT && n < max; i++){
    if(script[i].seq > since && script[i].endtick <= mock_tick)
      memmove(&dst[n++], &script[i], sizeof(struct acctrec));
  }
  return n;
}

#endif // ACCT_MOCK
