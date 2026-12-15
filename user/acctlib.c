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
