// acct: process accounting front-end (Layer 3). Owner: member 6.
//
//   acct top    [-s cpu|mem|pid|name|ctx|time] [-n N] [-i TICKS] [-c COUNT] [-f NAME_OR_PID]
//   acct report [-n N] [-i TICKS] [-c COUNT]
//   acct hist   PID [-c COUNT] [-i TICKS]
//   acct log    [-n N]
//   acct sys
//
// All numbers come from acctlib (the sampler and history layer).  This file
// only parses arguments, formats tables and decides between live sampling
// and replaying the files written by accd.

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "user/acctlib.h"
#include "user/acctlog.h"

#define DEF_TOP_N    10
#define DEF_TOP_I    10
#define DEF_TOP_C    5
#define DEF_REP_N    5
#define DEF_REP_I    10
#define DEF_REP_C    5
#define DEF_HIST_C   10
#define DEF_HIST_I   5
#define MAX_RECS     128
#define NO_TICK      ((uint)-1)

// One row of a report.  Live sampling fills it from acctlib slots; log
// replay fills it from the frames written by accd.
struct reprow {
  int  pid, ppid;
  char name[16];
  int  state;
  int  alive;
  int  shortlived;
  uint starttick;
  uint last_tick;
  uint cpu_total, utime, stime;
  uint pct10_last, pct10_max, pct10_sum, samples;
  uint64 mem_now, mem_peak;
  uint nvcsw, nivcsw, nsyscall;
  int  xstate;
};

static struct acctrec recbuf[32];
static struct acctrec allrecs[MAX_RECS];
static struct reprow rows[MAXTRACK];
static int nrows;
static int order[MAXTRACK];

static struct acctloghdr loghdr;
static struct acctlogframe logframe;

// Machine-wide values for the report currently being printed.
static uint rep_ticks, rep_ncpu, rep_nproc, rep_busy10, rep_dropped;
static uint rep_last_tick, rep_session_start;
static uint64 rep_freemem;
static uint machine_busy_sum, machine_busy_n;

// When >= 0, load_log() also collects the history of this PID.
static int hist_target = -1;
static uint hist_ticks[ACCTLOG_FILES * ACCTLOG_FRAMES];
static ushort hist_vals[ACCTLOG_FILES * ACCTLOG_FRAMES];
static int hist_n;

// Prints how to use acct, then exits with an error.
static void
usage(void)
{
  fprintf(2,
    "usage: acct top    [-s cpu|mem|pid|name|ctx|time] [-n N] [-i TICKS] [-c COUNT] [-f NAME_OR_PID]\n"
    "       acct report [-n N] [-i TICKS] [-c COUNT]\n"
    "       acct hist   PID [-c COUNT] [-i TICKS]\n"
    "       acct log    [-n N]\n"
    "       acct sys\n");
  exit(1);
}

// Strict unsigned parser: no atoi(), so "12x" is rejected instead of 12.
static int
parse_uint(const char *s, uint *out)
{
  uint v = 0;

  if(*s == '\0')
    return -1;
  for(; *s; s++){
    if(*s < '0' || *s > '9' || v > 1000000)
      return -1;
    v = v * 10 + (uint)(*s - '0');
  }
  *out = v;
  return 0;
}

// Turns a process state number into a short word, such as RUN or SLEEP.
static char *
state_name(int state)
{
  switch(state){
  case PS_SLEEPING: return "SLEEP";
  case PS_RUNNABLE: return "RUNBL";
  case PS_RUNNING:  return "RUN";
  case PS_ZOMBIE:   return "ZOMB";
  case PS_USED:     return "USED";
  default:          return "UNUSED";
  }
}

// State word for a report row: EXIT if the process has ended.
static char *
row_state(struct reprow *r)
{
  if(!r->alive || r->shortlived)
    return "EXIT";
  return state_name(r->state);
}

// Like print_uint_padded(), but also handles negative numbers.
static void
print_int_padded(int v, int width)
{
  if(v < 0){
    printf("-");
    print_uint_padded((uint)(-v), width - 1);
  } else {
    print_uint_padded((uint)v, width);
  }
}

// CPU% in tenths, right aligned as "12.3".
static void
print_pct(uint v)
{
  print_uint_padded(v / 10, 3);
  printf(".%d", (int)(v % 10));
}

// How busy the whole machine is, in tenths of a percent. Uses the
// sampler's value, or the time since boot when there is only one sample.
static uint
machine_busy10(struct acctsys *s)
{
  uint64 cap, idle;

  if(s->nsamples > 1)
    return s->busy10;
  if(s->now.ticks == 0 || s->now.ncpu == 0)
    return 0;
  cap = (uint64)s->now.ticks * s->now.ncpu;
  idle = s->now.idleticks;
  if(idle > cap)
    idle = cap;
  return (uint)(1000 - 1000 * idle / cap);
}

// ======================= acct sys =======================

// acct sys: prints machine-wide numbers (ticks, CPUs, processes,
// CPU busy and free memory).
static int
cmd_sys(int argc, char **argv)
{
  struct sysstat st;
  uint busy10 = 0;

  (void)argv;
  if(argc != 0)
    usage();
  if(sysstat(&st) < 0){
    fprintf(2, "acct sys: sysstat failed\n");
    return 1;
  }
  if(st.ticks > 0 && st.ncpu > 0){
    uint64 cap = (uint64)st.ticks * st.ncpu;
    uint64 idle = st.idleticks;
    if(idle > cap)
      idle = cap;
    busy10 = (uint)(1000 - 1000 * idle / cap);
  }

  printf("ticks       : %u\n", st.ticks);
  printf("cpus        : %u\n", st.ncpu);
  printf("processes   : %u\n", st.nproc);
  printf("idle ticks  : %u\n", st.idleticks);
  printf("CPU busy    : ");
  fmt_pct10(busy10);
  printf("%%\n");
  printf("free memory : %u KB (%u MB)\n",
         (uint)(st.freemem / 1024), (uint)(st.freemem / (1024 * 1024)));
  return 0;
}

// ======================= acct log =======================

// Prints the column titles for acct log.
static void
print_log_header(void)
{
  print_padded("SEQ", 4, 1); printf(" ");
  print_padded("PID", 5, 1); printf(" ");
  print_padded("PPID", 5, 1); printf(" ");
  print_padded("NAME", 10, 0); printf(" ");
  print_padded("START", 7, 1); printf(" ");
  print_padded("END", 7, 1); printf(" ");
  print_padded("UTIME", 6, 1); printf(" ");
  print_padded("STIME", 6, 1); printf(" ");
  print_padded("PEAK", 7, 1); printf(" ");
  print_padded("NVCSW", 6, 1); printf(" ");
  print_padded("NIVCSW", 6, 1); printf(" ");
  print_padded("XSTATE", 7, 1); printf("\n");
}

// acct log [-n N]: prints the exit records of processes that ended, and
// warns when some were overwritten before they could be read.
static int
cmd_log(int argc, char **argv)
{
  uint want = MAX_RECS;
  uint since = 0;
  int total = 0;
  int n;

  for(int i = 0; i < argc; i++){
    if(strcmp(argv[i], "-n") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &want) < 0 || want == 0)
        usage();
      if(want > MAX_RECS)
        want = MAX_RECS;
    } else {
      usage();
    }
  }

  while(total < MAX_RECS){
    int room = MAX_RECS - total;

    n = getacct(allrecs + total, room, since);
    if(n < 0){
      fprintf(2, "acct log: getacct failed\n");
      return 1;
    }
    if(n == 0)
      break;
    for(int i = 0; i < n; i++){
      struct acctrec *r = &allrecs[total + i];
      if(r->seq > since + 1)
        printf("warning: %u exit record(s) were overwritten\n",
               r->seq - since - 1);
      since = r->seq;
    }
    total += n;
    if(n < room)
      break;
  }

  if(total == 0){
    printf("acct log: no exit records\n");
    return 0;
  }

  printf("acct log: %d record(s), showing last %u\n", total, want);
  print_log_header();
  int start = total > (int)want ? total - (int)want : 0;
  for(int i = start; i < total; i++){
    struct acctrec *r = &allrecs[i];
    print_uint_padded(r->seq, 4); printf(" ");
    print_uint_padded((uint)r->pid, 5); printf(" ");
    print_uint_padded((uint)r->ppid, 5); printf(" ");
    print_padded(r->name, 10, 0); printf(" ");
    print_uint_padded(r->starttick, 7); printf(" ");
    print_uint_padded(r->endtick, 7); printf(" ");
    print_uint_padded(r->utime, 6); printf(" ");
    print_uint_padded(r->stime, 6); printf(" ");
    print_uint_padded((uint)(r->maxsz / 1024), 7); printf(" ");
    print_uint_padded(r->nvcsw, 6); printf(" ");
    print_uint_padded(r->nivcsw, 6); printf(" ");
    print_int_padded(r->xstate, 7); printf("\n");
  }
  return 0;
}

// ======================= acct top =======================

// Prints the column titles for acct top.
static void
print_top_header(void)
{
  print_padded("PID", 5, 1); printf(" ");
  print_padded("PPID", 5, 1); printf(" ");
  print_padded("NAME", 10, 0); printf(" ");
  print_padded("STATE", 7, 0); printf(" ");
  print_padded("CPU%", 5, 1); printf(" ");
  print_padded("CPUTIME", 8, 1); printf(" ");
  print_padded("MEM", 8, 1); printf(" ");
  print_padded("PEAK", 8, 1); printf(" ");
  print_padded("CTXSW", 7, 1); printf("\n");
}

// Prints one process as a row of acct top.
static void
print_top_row(struct hslot *s)
{
  uint pct = s->count ? s->pct10[(s->head + HIST - 1) % HIST] : 0;

  print_uint_padded((uint)s->pid, 5); printf(" ");
  print_uint_padded((uint)s->ppid, 5); printf(" ");
  print_padded(s->name, 10, 0); printf(" ");
  print_padded(state_name(s->state), 7, 0); printf(" ");
  print_pct(pct); printf(" ");
  print_uint_padded(s->cpu_total, 8); printf(" ");
  print_uint_padded((uint)(s->mem_now / 1024), 8); printf(" ");
  print_uint_padded((uint)(s->mem_peak / 1024), 8); printf(" ");
  print_uint_padded(s->nvcsw + s->nivcsw, 7); printf("\n");
}

// acct top: takes COUNT samples, INTERVAL ticks apart. After each one,
// prints the top N live processes sorted by the chosen key.
static int
cmd_top(int argc, char **argv)
{
  enum acct_key key = KEY_CPU;
  uint n = DEF_TOP_N;
  uint interval = DEF_TOP_I;
  uint count = DEF_TOP_C;
  char *filter = 0;

  for(int i = 0; i < argc; i++){
    if(strcmp(argv[i], "-s") == 0 && i + 1 < argc){
      if(parse_key(argv[++i], &key) < 0)
        usage();
    } else if(strcmp(argv[i], "-n") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &n) < 0 || n == 0)
        usage();
      if(n > MAXTRACK)
        n = MAXTRACK;
    } else if(strcmp(argv[i], "-i") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &interval) < 0 || interval == 0 ||
         interval > 1000)
        usage();
    } else if(strcmp(argv[i], "-c") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &count) < 0 || count == 0 ||
         count > 10000)
        usage();
    } else if(strcmp(argv[i], "-f") == 0 && i + 1 < argc){
      filter = argv[++i];
    } else {
      usage();
    }
  }

  for(uint sample = 1; sample <= count; sample++){
    struct acctsys *sys;
    int cnt, printed = 0;

    if(acct_sample() < 0){
      fprintf(2, "acct top: sample failed\n");
      return 1;
    }
    sys = acct_sys();
    printf("up %u ticks | cpus %u | procs %u | CPU busy ",
           sys->now.ticks, sys->now.ncpu, sys->now.nproc);
    fmt_pct10(machine_busy10(sys));
    printf("%% | free mem %u KB | sample %u/%u\n",
           (uint)(sys->now.freemem / 1024), sample, count);

    print_top_header();
    // Ask for all matches, then skip exited slots so the N rows we print
    // are all live processes.
    cnt = top_n(key, MAXTRACK, order, filter);
    for(int i = 0; i < cnt && printed < (int)n; i++){
      struct hslot *s = &acct_slots()[order[i]];
      if(!s->alive)
        continue;
      print_top_row(s);
      printed++;
    }
    if(printed == 0)
      printf("(no live processes)\n");
    if(sample < count)
      printf("\n");
    if(sample < count)
      pause(interval);
  }
  return 0;
}

// ======================= log replay =======================

// Finds the report row of a process (PID plus start tick), or returns 0.
static struct reprow *
row_find(int pid, uint starttick)
{
  for(int i = 0; i < nrows; i++)
    if(rows[i].pid == pid && rows[i].starttick == starttick)
      return &rows[i];
  return 0;
}

// Adds an empty report row for a new process. Returns 0 if the table is full.
static struct reprow *
row_add(int pid, uint starttick, uint tick)
{
  struct reprow *r;

  if(nrows >= MAXTRACK)
    return 0;
  r = &rows[nrows++];
  memset(r, 0, sizeof(*r));
  r->pid = pid;
  r->starttick = starttick;
  r->last_tick = tick;
  r->alive = 1;
  return r;
}

// Adds one frame read from accd's log file to the report rows and the
// machine totals.
static void
process_frame(void)
{
  struct acctlogframe *f = &logframe;

  if(f->ticks >= rep_last_tick){
    rep_last_tick = f->ticks;
    rep_ticks = f->ticks;
    rep_ncpu = f->ncpu;
    rep_nproc = f->nproc;
    rep_busy10 = f->busy10;
    rep_dropped = f->dropped;
    rep_freemem = f->freemem;
  }
  if(rep_session_start == NO_TICK || f->ticks < rep_session_start)
    rep_session_start = f->ticks;
  machine_busy_sum += f->busy10;
  machine_busy_n++;

  for(uint i = 0; i < f->nents && i < NPROC; i++){
    struct acctlogent *e = &f->ent[i];
    struct reprow *r = row_find(e->pid, e->starttick);

    if(r == 0){
      r = row_add(e->pid, e->starttick, f->ticks);
      if(r == 0)
        continue;
    }
    r->pct10_sum += e->pct10;
    r->samples++;
    if(e->pct10 > r->pct10_max)
      r->pct10_max = e->pct10;
    if((uint64)e->peak_kb * 1024 > r->mem_peak)
      r->mem_peak = (uint64)e->peak_kb * 1024;

    if(f->ticks >= r->last_tick){
      r->last_tick = f->ticks;
      r->ppid = e->ppid;
      strcpy(r->name, e->name);
      r->state = e->state;
      r->utime = e->utime;
      r->stime = e->stime;
      r->cpu_total = e->utime + e->stime;
      r->pct10_last = e->pct10;
      r->mem_now = (uint64)e->mem_kb * 1024;
      r->nvcsw = e->nvcsw;
      r->nivcsw = e->nivcsw;
      r->nsyscall = e->nsyscall;
    }
    if(hist_target >= 0 && e->pid == hist_target &&
       hist_n < (int)(sizeof(hist_ticks) / sizeof(hist_ticks[0]))){
      hist_ticks[hist_n] = f->ticks;
      hist_vals[hist_n] = (ushort)e->pct10;
      hist_n++;
    }
  }
}

// Read every valid frame in the rotating log.  Returns the frame count.
static int
load_log(void)
{
  int frames = 0;

  nrows = 0;
  hist_n = 0;
  machine_busy_sum = 0;
  machine_busy_n = 0;
  rep_ticks = rep_ncpu = rep_nproc = rep_busy10 = rep_dropped = 0;
  rep_freemem = 0;
  rep_last_tick = 0;
  rep_session_start = NO_TICK;

  for(int file = 0; file < ACCTLOG_FILES; file++){
    int fd = open(ACCTLOG_PATH(file), O_RDONLY);

    if(fd < 0)
      continue;
    if(read(fd, &loghdr, (int)sizeof(loghdr)) != (int)sizeof(loghdr) ||
       loghdr.magic != ACCTLOG_MAGIC ||
       loghdr.version != ACCTLOG_VERSION ||
       loghdr.framesize != (uint)sizeof(struct acctlogframe)){
      close(fd);
      continue;
    }
    for(;;){
      int n = read(fd, &logframe, (int)sizeof(logframe));

      if(n != (int)sizeof(logframe) || logframe.magic != ACCTLOG_FRAME_MAGIC)
        break;
      frames++;
      process_frame();
    }
    close(fd);
  }

  if(rep_session_start == NO_TICK)
    rep_session_start = 0;
  // A process absent from the newest frame has exited.
  for(int i = 0; i < nrows; i++)
    rows[i].alive = (rows[i].last_tick == rep_last_tick);
  return frames;
}

// Lifetime average CPU% (tenths) for a process never caught by a sample.
static uint
lifetime_pct10(uint cpu, uint start, uint end)
{
  uint64 v;

  if(end <= start)
    return 0;
  v = (uint64)1000 * cpu / (end - start);
  return v > 1000 ? 1000 : (uint)v;
}

// Copies every process the sampler tracked into the report rows.
// Used by a live report, when there is no log file.
static void
fill_rows_from_slots(void)
{
  struct hslot *s = acct_slots();

  nrows = 0;
  for(int i = 0; i < MAXTRACK; i++){
    struct reprow *r;

    if(!s[i].used)
      continue;
    r = row_add(s[i].pid, s[i].starttick, s[i].last_tick);
    if(r == 0)
      continue;
    r->ppid = s[i].ppid;
    strcpy(r->name, s[i].name);
    r->state = s[i].state;
    r->alive = s[i].alive;
    r->shortlived = s[i].shortlived;
    r->last_tick = s[i].last_tick;
    r->utime = s[i].utime;
    r->stime = s[i].stime;
    r->cpu_total = s[i].cpu_total;
    r->pct10_last = s[i].count ?
      s[i].pct10[(s[i].head + HIST - 1) % HIST] : 0;
    r->pct10_max = s[i].max_pct10;
    r->pct10_sum = s[i].sum_pct10;
    r->samples = s[i].samples;
    r->mem_now = s[i].mem_now;
    r->mem_peak = s[i].mem_peak;
    r->nvcsw = s[i].nvcsw;
    r->nivcsw = s[i].nivcsw;
    r->nsyscall = s[i].nsyscall;
    r->xstate = s[i].xstate;
    if(r->samples == 0){
      r->pct10_last = lifetime_pct10(r->cpu_total, r->starttick, r->last_tick);
      if(r->pct10_max < r->pct10_last)
        r->pct10_max = r->pct10_last;
    }
  }
}

// Adds one exit record to the report rows and marks the process as ended.
static void
merge_exit(struct acctrec *rec)
{
  struct reprow *r = row_find(rec->pid, rec->starttick);

  if(r == 0){
    r = row_add(rec->pid, rec->starttick, rec->endtick);
    if(r == 0)
      return;
    r->shortlived = 1;
  }
  r->ppid = rec->ppid;
  strcpy(r->name, rec->name);
  r->alive = 0;
  r->shortlived = 1;
  r->last_tick = rec->endtick;
  r->utime = rec->utime;
  r->stime = rec->stime;
  r->cpu_total = rec->utime + rec->stime;
  if(rec->maxsz > r->mem_peak)
    r->mem_peak = rec->maxsz;
  r->nvcsw = rec->nvcsw;
  r->nivcsw = rec->nivcsw;
  r->xstate = rec->xstate;
  if(r->samples == 0){
    r->pct10_last = lifetime_pct10(r->cpu_total, r->starttick, r->last_tick);
    if(r->pct10_max < r->pct10_last)
      r->pct10_max = r->pct10_last;
  }
}

// Merge exit records that belong to the session into the report rows.
static void
load_exits(void)
{
  uint since = 0;
  int n;

  while((n = getacct(recbuf, 32, since)) > 0){
    for(int i = 0; i < n; i++){
      if(recbuf[i].endtick >= rep_session_start)
        merge_exit(&recbuf[i]);
      since = recbuf[i].seq;
    }
  }
}

// ======================= report =======================

// Average CPU% (in tenths) of a report row over its samples.
static uint
row_avg(struct reprow *r)
{
  return r->samples ? r->pct10_sum / r->samples : r->pct10_last;
}

// Sort helper: returns 1 if row a goes before row b. Keys: 0 = CPU time,
// 1 = highest CPU%, 2 = peak memory, 3 = average CPU%, 5 = last seen.
// Ties go to the lower PID.
static int
row_before(int a, int b, int key)
{
  uint64 va = 0, vb = 0;

  switch(key){
  case 0: va = rows[a].cpu_total; break;
  case 1: va = rows[a].pct10_max; break;
  case 2: va = rows[a].mem_peak; break;
  case 3: va = row_avg(&rows[a]); break;
  case 5: va = rows[a].last_tick; break;
  }
  switch(key){
  case 0: vb = rows[b].cpu_total; break;
  case 1: vb = rows[b].pct10_max; break;
  case 2: vb = rows[b].mem_peak; break;
  case 3: vb = row_avg(&rows[b]); break;
  case 5: vb = rows[b].last_tick; break;
  }
  if(va != vb)
    return va > vb;
  return rows[a].pid < rows[b].pid;
}

// Sorts the report rows into order[] by the given key, biggest first.
static void
sort_rows(int key)
{
  for(int i = 0; i < nrows; i++)
    order[i] = i;
  for(int i = 1; i < nrows; i++){
    int v = order[i];
    int j = i - 1;

    while(j >= 0 && row_before(v, order[j], key)){
      order[j + 1] = order[j];
      j--;
    }
    order[j + 1] = v;
  }
}

// Prints the column titles of the report's CPU table.
static void
print_report_cpu_header(void)
{
  print_padded("PID", 5, 1); printf(" ");
  print_padded("PPID", 5, 1); printf(" ");
  print_padded("NAME", 10, 0); printf(" ");
  print_padded("STATE", 7, 0); printf(" ");
  print_padded("AVG%", 5, 1); printf(" ");
  print_padded("MAX%", 5, 1); printf(" ");
  print_padded("CPUTIME", 8, 1); printf(" ");
  print_padded("MEM", 8, 1); printf(" ");
  print_padded("PEAK", 8, 1); printf(" ");
  print_padded("CTXSW", 7, 1); printf("\n");
}

// Prints one process as a row of the report's CPU table.
static void
print_report_row(struct reprow *r)
{
  print_uint_padded((uint)r->pid, 5); printf(" ");
  print_uint_padded((uint)r->ppid, 5); printf(" ");
  print_padded(r->name, 10, 0); printf(" ");
  print_padded(row_state(r), 7, 0); printf(" ");
  print_pct(row_avg(r)); printf(" ");
  print_pct(r->pct10_max); printf(" ");
  print_uint_padded(r->cpu_total, 8); printf(" ");
  print_uint_padded((uint)(r->mem_now / 1024), 8); printf(" ");
  print_uint_padded((uint)(r->mem_peak / 1024), 8); printf(" ");
  print_uint_padded(r->nvcsw + r->nivcsw, 7); printf("\n");
}

// Prints the column titles of the report's memory table.
static void
print_report_mem_header(void)
{
  print_padded("PID", 5, 1); printf(" ");
  print_padded("NAME", 10, 0); printf(" ");
  print_padded("MEM", 9, 1); printf(" ");
  print_padded("PEAK", 9, 1); printf("\n");
}

// Prints one process as a row of the report's memory table.
static void
print_report_mem_row(struct reprow *r)
{
  print_uint_padded((uint)r->pid, 5); printf(" ");
  print_padded(r->name, 10, 0); printf(" ");
  print_uint_padded((uint)(r->mem_now / 1024), 9); printf(" ");
  print_uint_padded((uint)(r->mem_peak / 1024), 9); printf("\n");
}

// Prints the whole report: machine summary, top CPU users, top memory
// users, how many processes are in each state, and the ones that ended.
static void
print_report(int fromlog, int samples, uint topn)
{
  uint run = 0, sleep = 0, runbl = 0, zomb = 0, exited = 0;
  uint avg_busy = machine_busy_n ? machine_busy_sum / machine_busy_n :
    rep_busy10;

  printf("acct report (%s): %d sample(s) | up %u ticks | cpus %u | procs %u\n",
         fromlog ? "from /acct.log" : "live", samples, rep_ticks,
         rep_ncpu, rep_nproc);
  printf("CPU busy avg: ");
  fmt_pct10(avg_busy);
  printf("%% | free mem %u KB", (uint)(rep_freemem / 1024));
  if(rep_dropped)
    printf(" | dropped exit records: %u", rep_dropped);
  printf("\n");

  for(int i = 0; i < nrows; i++){
    if(!rows[i].alive || rows[i].shortlived){
      exited++;
      continue;
    }
    switch(rows[i].state){
    case PS_RUNNING:  run++; break;
    case PS_SLEEPING: sleep++; break;
    case PS_RUNNABLE: runbl++; break;
    case PS_ZOMBIE:   zomb++; break;
    }
  }

  printf("\nTop CPU (session):\n");
  print_report_cpu_header();
  sort_rows(0);
  for(int i = 0; i < nrows && i < (int)topn; i++)
    print_report_row(&rows[order[i]]);
  if(nrows == 0)
    printf("(no processes seen)\n");

  printf("\nTop memory (peak):\n");
  print_report_mem_header();
  sort_rows(2);
  for(int i = 0; i < nrows && i < (int)topn; i++)
    print_report_mem_row(&rows[order[i]]);

  printf("\nStates: RUN %u | SLEEP %u | RUNBL %u | ZOMB %u | EXIT %u\n",
         run, sleep, runbl, zomb, exited);

  printf("Exited during session: %u\n", exited);
  if(exited > 0){
    int shown = 0;
    sort_rows(5);
    for(int i = 0; i < nrows && shown < (int)topn; i++){
      struct reprow *r = &rows[order[i]];
      if(r->alive && !r->shortlived)
        continue;
      printf("  pid %d %s cpu %u ticks xstate %d\n",
             r->pid, r->name, r->cpu_total, r->xstate);
      shown++;
    }
  }
}

// acct report: summarizes a whole session. Uses accd's log file if there
// is one; otherwise takes COUNT live samples first.
static int
cmd_report(int argc, char **argv)
{
  uint n = DEF_REP_N;
  uint interval = DEF_REP_I;
  uint count = DEF_REP_C;
  int frames;

  for(int i = 0; i < argc; i++){
    if(strcmp(argv[i], "-n") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &n) < 0 || n == 0)
        usage();
      if(n > MAXTRACK)
        n = MAXTRACK;
    } else if(strcmp(argv[i], "-i") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &interval) < 0 || interval == 0 ||
         interval > 1000)
        usage();
    } else if(strcmp(argv[i], "-c") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &count) < 0 || count == 0 ||
         count > 10000)
        usage();
    } else {
      usage();
    }
  }
  hist_target = -1;
  frames = load_log();
  if(frames > 0 && nrows > 0){
    load_exits();
    print_report(1, frames, n);
    return 0;
  }

  // No usable log: take one baseline sample, then report over `count`
  // measured intervals so every sample (including the first) has a delta.
  if(acct_sample() < 0){
    fprintf(2, "acct report: sample failed\n");
    return 1;
  }
  rep_session_start = acct_sys()->now.ticks;
  machine_busy_sum = 0;
  machine_busy_n = 0;
  for(uint i = 0; i < count; i++){
    pause(interval);
    if(acct_sample() < 0){
      fprintf(2, "acct report: sample failed\n");
      return 1;
    }
    machine_busy_sum += acct_sys()->busy10;
    machine_busy_n++;
  }
  fill_rows_from_slots();
  rep_ticks = acct_sys()->now.ticks;
  rep_ncpu = acct_sys()->now.ncpu;
  rep_nproc = acct_sys()->now.nproc;
  rep_busy10 = acct_sys()->busy10;
  rep_dropped = acct_sys()->dropped;
  rep_freemem = acct_sys()->now.freemem;
  rep_last_tick = rep_ticks;
  load_exits();
  print_report(0, (int)count, n);
  return 0;
}

// ======================= acct hist =======================

// Sorts the collected history points by tick, oldest first.
static void
sort_hist(void)
{
  for(int i = 1; i < hist_n; i++){
    uint t = hist_ticks[i];
    ushort v = hist_vals[i];
    int j = i - 1;

    while(j >= 0 && hist_ticks[j] > t){
      hist_ticks[j + 1] = hist_ticks[j];
      hist_vals[j + 1] = hist_vals[j];
      j--;
    }
    hist_ticks[j + 1] = t;
    hist_vals[j + 1] = v;
  }
}

// Prints a process's CPU% history as a one-line bar chart, followed by
// the lowest, highest and average values.
static void
print_hist(int pid, const char *name, ushort *vals, int n)
{
  static const char bars[] = " .:-=+*#";
  uint min = 1000, max = 0, sum = 0;
  int start = n > HIST ? n - HIST : 0;

  if(n <= 0){
    printf("acct hist: no samples for pid %d\n", pid);
    return;
  }
  for(int i = start; i < n; i++){
    if(vals[i] < min)
      min = vals[i];
    if(vals[i] > max)
      max = vals[i];
    sum += vals[i];
  }
  n -= start;
  printf("pid %d %s: ", pid, name);
  for(int i = 0; i < n; i++){
    uint level = ((uint)vals[start + i] * 7 + 500) / 1000;

    if(level > 7)
      level = 7;
    printf("%c", bars[level]);
  }
  printf("\n");
  printf("  samples %d | min ", n);
  fmt_pct10(min);
  printf("%% | max ");
  fmt_pct10(max);
  printf("%% | avg ");
  fmt_pct10(sum / (uint)n);
  printf("%%\n");
}

// Returns the name of a PID from its newest report row, or "?".
static char *
hist_name(int pid)
{
  struct reprow *best = 0;

  for(int i = 0; i < nrows; i++)
    if(rows[i].pid == pid && (best == 0 || rows[i].last_tick > best->last_tick))
      best = &rows[i];
  return best ? best->name : "?";
}

// acct hist PID: shows that process's CPU% over time. Uses accd's log
// file if there is one; otherwise takes COUNT live samples first.
static int
cmd_hist(int argc, char **argv)
{
  uint pid = 0;
  uint count = DEF_HIST_C;
  uint interval = DEF_HIST_I;
  int have_pid = 0;
  int count_set = 0;
  int frames;

  for(int i = 0; i < argc; i++){
    if(strcmp(argv[i], "-c") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &count) < 0 || count == 0 || count > 1000)
        usage();
      count_set = 1;
    } else if(strcmp(argv[i], "-i") == 0 && i + 1 < argc){
      if(parse_uint(argv[++i], &interval) < 0 || interval == 0 ||
         interval > 1000)
        usage();
    } else if(!have_pid){
      if(parse_uint(argv[i], &pid) < 0 || pid == 0)
        usage();
      have_pid = 1;
    } else {
      usage();
    }
  }
  if(!have_pid)
    usage();

  // Prefer the collector's history when a log exists.
  hist_target = (int)pid;
  frames = load_log();
  if(frames > 0){
    if(hist_n > 0){
      int n = hist_n;

      sort_hist();
      // Replay keeps up to HIST points: honour an explicit -c, otherwise
      // show the whole retained history.  -i only applies to live sampling.
      if(count_set && n > (int)count)
        n = (int)count;
      if(n > HIST)
        n = HIST;
      print_hist((int)pid, hist_name((int)pid), hist_vals + (hist_n - n), n);
      return 0;
    }
    fprintf(2, "acct hist: no samples for pid %d\n", (int)pid);
    return 1;
  }
  hist_target = -1;

  // Otherwise build a short live history.
  for(uint i = 0; i < count; i++){
    if(acct_sample() < 0){
      fprintf(2, "acct hist: sample failed\n");
      return 1;
    }
    if(i + 1 < count)
      pause(interval);
  }
  {
    struct hslot *s = acct_slots();
    struct hslot *best = 0;
    ushort vals[HIST];
    int n;

    for(int i = 0; i < MAXTRACK; i++)
      if(s[i].used && s[i].pid == (int)pid &&
         (best == 0 || s[i].starttick > best->starttick))
        best = &s[i];
    if(best == 0){
      fprintf(2, "acct hist: pid %d not found\n", (int)pid);
      return 1;
    }
    n = hist_get(best, vals, HIST);
    print_hist((int)pid, best->name, vals, n);
  }
  return 0;
}

// ======================= main =======================

// Runs the subcommand named in argv[1]: top, report, hist, log or sys.
int
main(int argc, char **argv)
{
  if(argc < 2)
    usage();

  acct_init();

  if(strcmp(argv[1], "top") == 0)
    exit(cmd_top(argc - 2, argv + 2));
  if(strcmp(argv[1], "report") == 0)
    exit(cmd_report(argc - 2, argv + 2));
  if(strcmp(argv[1], "hist") == 0)
    exit(cmd_hist(argc - 2, argv + 2));
  if(strcmp(argv[1], "log") == 0)
    exit(cmd_log(argc - 2, argv + 2));
  if(strcmp(argv[1], "sys") == 0)
    exit(cmd_sys(argc - 2, argv + 2));

  usage();
  exit(1);
}
