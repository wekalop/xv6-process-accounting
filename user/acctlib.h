// acctlib: user-space accounting library (Layer 2).
//
//   sampler (member 4): turns cumulative kernel counters into rates
//   history (member 5): ring buffers, running aggregates, sort, filter
//
// Include after "kernel/types.h" and "kernel/pstat.h".
// Everything is stored in global arrays: no malloc in the sampling loop,
// and nothing large on the one-page user stack.

#ifndef ACCTLIB_H
#define ACCTLIB_H

#define HIST     32     // samples kept per process
#define MAXTRACK 256    // processes tracked at once

// One tracked process (see playbook Phase 4.2).
struct hslot {
  int    used;                        // slot in use
  int    pid, ppid;
  char   name[16];
  int    state;                       // last seen PS_* state
  int    alive;                       // 0 = exited
  int    shortlived;                  // seen only through the exit log
  uint   starttick;                   // tells a reused PID from its predecessor
  uint   first_tick, last_tick;
  uint   prev_cpu, prev_tick;         // for delta computation
  uint   cpu_total;                   // utime + stime, latest
  uint   utime, stime;
  uint64 mem_now, mem_peak;
  uint   nsched_total, nvcsw, nivcsw, nsyscall;
  int    xstate;                      // exit status, if known
  ushort pct10[HIST];                 // CPU% in tenths, ring buffer
  ushort mem_kb[HIST];                // memory in KB, ring buffer
  int    head, count;                 // ring position and fill level
  uint   sum_pct10, samples, max_pct10;  // running aggregates
};

// Machine-wide view after the latest sample.
struct acctsys {
  struct sysstat now, prev;
  uint   busy10;                      // machine CPU busy%, tenths
  uint   nsamples;
  uint   last_seq;                    // highest exit-record seq consumed
  uint   dropped;                     // exit records lost to overwrite
};

// Sort keys for top_n().
enum acct_key {
  KEY_CPU,        // CPU% in the latest interval
  KEY_CPUTOTAL,   // cumulative CPU ticks
  KEY_MEM,        // memory now
  KEY_PEAK,       // peak memory
  KEY_PID,
  KEY_NAME,
  KEY_CTX,        // context switches
  KEY_TIME,       // lifetime
};

// ---- sampler (member 4) ----
void acct_init(void);
int  acct_sample(void);               // one sampling step; 0 ok, -1 error
struct hslot *acct_slots(void);       // array of MAXTRACK slots
struct acctsys *acct_sys(void);

// ---- history and reports (member 5) ----
void hist_push(struct hslot *s, uint pct10, uint mem_kb);
int  hist_get(struct hslot *s, ushort *out, int n);   // oldest to newest
int  top_n(enum acct_key key, int n, int *idx, const char *filter);
int  parse_key(const char *s, enum acct_key *key);

// ---- small utilities (member 5, with member 6) ----
int  contains(const char *hay, const char *needle);
void fmt_pct10(uint v);               // prints "12.3"
void print_padded(const char *s, int width, int right);
void print_uint_padded(uint v, int width);

#endif // ACCTLIB_H
