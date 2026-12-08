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

TODO(member 2): fields, return values, error cases, example.

## `int getacct(struct acctrec *buf, int max, uint since)` (SYS 25)

TODO(member 3): returns records with `seq > since`, oldest first. Describe how
a caller detects dropped records from the sequence gap.
