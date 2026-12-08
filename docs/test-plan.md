# Test plan

Owner: member 7. Tick accounting is statistical, so expected values use
tolerance bands (±10 percentage points unless noted). Fill in results for both
`make qemu CPUS=1` and the default 3 CPUs.

## Workload scenarios

| # | Scenario | Command | CPUs | Expected | Tolerance | Result (1 CPU) | Result (3 CPUs) |
|---|---|---|---|---|---|---|---|
| 1 | One hog | `cpuhog &; acct top` | 1 | ~100% CPU | ±10 | | |
| 2 | Two hogs | `cpuhog &; cpuhog &; acct top` | 1 | ~50% each | ±10 | | |
| 3 | Three hogs | 3 × `cpuhog &` | 3 | ~100% each | ±10 | | |
| 4 | Four hogs | 4 × `cpuhog &` | 3 | ~75% each | ±10 | | |
| 5 | Sleeper | `sleeper &` | 1, 3 | ~0% CPU, many `nvcsw` | ±2 | | |
| 6 | Memory | `memhog &` | 1, 3 | mem and peak rise; peak stays after free | exact | | |
| 7 | Forker | `forker; acctdump` | 1, 3 | every child appears once in the exit log | exact | | |
| 8 | Ping-pong | `ctxping &` | 1, 3 | high `nvcsw`, low CPU% | — | | |
| 9 | Syscalls | `syscaller &` | 1, 3 | `nsyscall` grows fast, mostly `stime` | — | | |

## Error paths

| Call | Expected | Result |
|---|---|---|
| `getprocs(0, 64)` | -1, no panic | |
| `getprocs(buf, 0)` | -1 | |
| `getprocs(kernel address, 64)` | -1 | |
| `sysstat(0)` | -1 | |
| `getacct(0, 32, 0)` | -1 | |
| `acct hist 9999` (unknown PID) | error message | |
| `acct top -s bogus` | usage message | |

## Stress (member 3)

| Test | Expected | Result |
|---|---|---|
| Fork 100 short-lived children | 100 records, no duplicates | |
| Flood the exit log past 128 records | sequence gap reported as dropped | |
| `usertests -q` with `accd` running | passes, no deadlock | |

## Mock scenarios (member 4)

| Scenario | Hand-computed expected | Result |
|---|---|---|
| Steady hog | | |
| Spike then idle | | |
| Process exits | | |
| Late arrival | | |
| Born and dead between samples | appears via exit log only | |

## Sampling overhead

| Sampler interval (ticks) | `cpuhog` fixed-work time | Slowdown |
|---|---|---|
| none | | — |
| 100 | | |
| 10 | | |
| 1 | | |
