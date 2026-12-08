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

// ======================= sampler (member 4) =======================

void
acct_init(void)
{
  memset(slots, 0, sizeof(slots));
  memset(&sys, 0, sizeof(sys));
}

// One sampling step (playbook Phase 4.3):
//  1. sysstat + getprocs once; now = ticks
//  2. find slot by PID (and starttick)
//  3. new PID: baseline from starttick
//  4. known PID: pct10 = 1000 * dcpu / dt (guard dt == 0), push to rings
//  5. alive slots missing from snapshot -> exited
//  6. merge exit log via getacct(since), detect dropped records
//  7. evict oldest exited slot when full, never a live one
int
acct_sample(void)
{
  // TODO(member 4)
  if(SRC_sysstat(&sys.now) < 0)
    return -1;
  if(SRC_getprocs(snap, 64) < 0)
    return -1;
  if(SRC_getacct(recs, 32, sys.last_seq) < 0)
    return -1;
  sys.nsamples++;
  return 0;
}

struct hslot *
acct_slots(void)
{
  return slots;
}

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
  // TODO(member 5)
}

// Copy up to n ring entries, oldest first. Returns the number copied.
int
hist_get(struct hslot *s, ushort *out, int n)
{
  // TODO(member 5)
  return 0;
}

// Fill idx[] with up to n slot indices sorted by key (ties by PID),
// keeping only slots matching filter (name substring or PID; 0 = all).
// Sort indices, never whole structs. Returns the count.
int
top_n(enum acct_key key, int n, int *idx, const char *filter)
{
  // TODO(member 5)
  return 0;
}

// "cpu" "mem" "pid" "name" "ctx" "time" -> key. 0 ok, -1 unknown.
int
parse_key(const char *s, enum acct_key *key)
{
  // TODO(member 5)
  return -1;
}

// ===================== utilities =====================

// 1 if needle occurs in hay (Xv6 has no strstr).
int
contains(const char *hay, const char *needle)
{
  // TODO(member 5)
  return 0;
}

// Print a fixed-point tenths value: 123 -> "12.3".
void
fmt_pct10(uint v)
{
  printf("%d.%d", v / 10, v % 10);
}

// printf has no width specifiers: pad by hand.
void
print_padded(const char *s, int width, int right)
{
  // TODO(member 6)
  printf("%s ", s);
}

void
print_uint_padded(uint v, int width)
{
  // TODO(member 6)
  printf("%d ", v);
}
