# Process Accounting System Call API

Header shared by kernel and user code: `kernel/pstat.h` (frozen).
In user code include `kernel/types.h` first.

## getprocs

    int getprocs(struct pstat *buf, int max);

Fills `buf` with up to `max` entries, one per live process (slots in state UNUSED are skipped).

**Returns:** the number of entries written (0 to max), or -1 on error.

**Errors (-1):** `buf` is NULL, `max <= 0`, or `buf` is not a valid writable user address.

**Notes:**
- The snapshot is per process, not atomic for the whole machine.
- `buf` is too large for the 4 KB user stack at 64 entries; declare it `static` or global.
- The kernel takes `wait_lock` then `p->lock` while reading one process, and releases both before copying out.

### struct pstat

| Field | Unit | Meaning |
|---|---|---|
| pid | | process id |
| ppid | | parent pid, 0 if none |
| state | | 0 UNUSED, 1 USED, 2 SLEEPING, 3 RUNNABLE, 4 RUNNING, 5 ZOMBIE (`PS_*` in pstat.h) |
| name[16] | | process name |
| sz | bytes | current user memory |
| maxsz | bytes | peak user memory |
| utime | ticks | timer ticks in user mode |
| stime | ticks | timer ticks in kernel mode |
| nsched | count | times scheduled onto a CPU |
| nvcsw | count | voluntary switches (went to sleep) |
| nivcsw | count | involuntary switches (preempted) |
| nsyscall | count | system calls made |
| starttick | ticks | value of `ticks` at creation |

## sysstat

    int sysstat(struct sysstat *s);

Fills `*s` with machine-wide numbers.

**Returns:** 0 on success, -1 if `s` is NULL or not a valid writable user address.

### struct sysstat

| Field | Unit | Meaning |
|---|---|---|
| ticks | ticks | current value of `ticks` |
| ncpu | count | CPUs that have started (not the compile-time maximum NCPU) |
| nproc | count | used process slots (state not UNUSED) |
| freemem | bytes | free physical memory (free pages x 4096) |
| idleticks | ticks | idle ticks summed over all CPUs |

## getacct

    int getacct(struct acctrec *buf, int max, uint since);

Owned by Member 3. Returns exit records with `seq > since`, oldest first. See their documentation.

## Example

    static struct pstat tab[64];
    int n = getprocs(tab, 64);
    for(int i = 0; i < n; i++)
      printf("%d %s utime=%d\n", tab[i].pid, tab[i].name, tab[i].utime);

    struct sysstat s;
    if(sysstat(&s) == 0)
      printf("free=%d bytes\n", (int)s.freemem);

## Known limitations

- Tick accounting is statistical.
- `idleticks` and `stime` stay 0 until `kerneltrap()` calls `acct_tick(0)` (pending in Member 1's work).
