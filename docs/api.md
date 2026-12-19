# System-call API

Owner: member 2 (`getprocs`, `sysstat`), member 3 (`getacct`).
Structures are defined in [`kernel/pstat.h`](../kernel/pstat.h).

All three calls copy data to user memory with `copyout`; no spinlock is held
during the copy. They return `-1` on a bad pointer or invalid argument and must
never panic the kernel.

## `int getprocs(struct pstat *buf, int max)` (SYS 23)

Fills `buf` with up to `max` entries, one per process slot that is not `UNUSED`.

| Return | Meaning |
|---|---|
| `n >= 0` | Number of entries written |
| `-1` | `max <= 0`, or `buf` is not valid user memory |

Snapshot semantics: each entry is consistent (taken under `p->lock`), but the
table as a whole is not one atomic snapshot.

| Field | Meaning |
|---|---|
| `pid`, `ppid` | Process and parent ID (`ppid` read under `wait_lock`) |
| `state` | `PS_*`, same numbering as `enum procstate` |
| `name` | Command name |
| `sz`, `maxsz` | Current and peak user memory, bytes |
| `utime`, `stime` | Ticks charged in user / kernel mode |
| `nsched` | Times scheduled onto a CPU |
| `nvcsw`, `nivcsw` | Voluntary (sleep) / involuntary (preempted) switches |
| `nsyscall` | System calls made |
| `starttick` | `ticks` at creation |

Example:

```c
static struct pstat tab[64];   // global: too big for the stack
int n = getprocs(tab, 64);
```

## `int sysstat(struct sysstat *st)` (SYS 24)

Fills `*s` with machine-wide numbers.

**Returns:** 0 on success, -1 if `s` is NULL or not a valid writable user address.

| Field | Unit | Meaning |
|---|---|---|
| ticks | ticks | current value of `ticks` |
| ncpu | count | CPUs that have started (not the compile-time maximum NCPU) |
| nproc | count | used process slots (state not UNUSED) |
| freemem | bytes | free physical memory (free pages x 4096) |
| idleticks | ticks | idle ticks summed over all CPUs |

Example:

```c
struct sysstat s;
if(sysstat(&s) == 0)
  printf("free=%d bytes\n", (int)s.freemem);
```

## `int getacct(struct acctrec *buf, int max, uint since)` (SYS 25)

Returns up to `max` exit records whose sequence number is greater than
`since`, ordered from oldest to newest.

The ring buffer stores at most 128 records. If `max` is greater than
128, it is limited to 128.


| Return | Meaning |
|---|---|
| `n > 0` | Number of records copied to `buf` |
| `0` | No newer records are available |
| `-1` | `max <= 0`, `since < 0`, or `buf` is not valid user memory |


Dropped records can be detected using the sequence numbers. If the first
returned record has a sequence number greater than `since + 1`, some older
records have been overwritten because the ring buffer was full.

Example:

```c
static struct acctrec records[128];   // global: too big for the stack
int n = getacct(records, 128, 0);
```
