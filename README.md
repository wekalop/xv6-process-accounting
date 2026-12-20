# Process Accounting on Xv6

Operating Systems team project (7 members). We extend the
[xv6-riscv](https://github.com/mit-pdos/xv6-riscv) teaching kernel so that it
**measures per-process resource use** (CPU ticks, memory, context switches,
system calls, lifetime, exit status), and we build a tool that **samples
these counters over time, keeps a bounded history, and reports on it**: top
CPU, top memory, averages, and views you can sort and filter.

Two classic styles of accounting, combined:

- **Sampling (live monitoring)**, like `top`/`pidstat`: read cumulative
  counters periodically and turn differences into rates.
- **Exit records**, like BSD `acct(2)`/`lastcomm`: the kernel writes one record
  per process exit, so short-lived processes are never missed.

> Status: **scaffold**. The interface is in place and everything builds; the
> bodies are `TODO(member N)` stubs. See [Work packages](#work-packages).

## What it will look like

```
$ acct top -s cpu -n 5 -c 3
up 412 ticks | cpus 3 | procs 9 | CPU busy 68.3% | free mem 126 MB | sample 3/3
PID  PPID NAME     STATE  CPU%   CPUTIME  MEM(KB)  PEAK(KB)  CTXSW
 14     2 cpuhog   RUN    99.8      311       72        72       3
 16     2 memhog   SLEEP   0.4       12     4096      4096      40
  2     1 sh       SLEEP   0.0        1       12        16      18
```
*(illustrative mock-up, not real output)*

## Architecture

```
+--------------------------------------------------------------+
| Layer 3  Front-end        user/acct.c, user/accd.c           |
|          commands, tables, filters, live top, sparklines     |
+--------------------------------------------------------------+
| Layer 2  User library     user/acctlib.c (+ acctlib.h)       |
|          sampler, history, aggregates, sort, filter          |
+==== system-call boundary: getprocs / sysstat / getacct =======+
| Layer 1  Kernel           proc.c, trap.c, sysproc.c, ...     |
|          counters, snapshot syscall, exit log                |
+--------------------------------------------------------------+
```

The contract between the kernel half and the user half is
[`kernel/pstat.h`](kernel/pstat.h) plus three system calls, documented in
[docs/api.md](docs/api.md). **It is frozen**: changing it needs the whole team.

| Syscall | Number | Purpose |
|---|---|---|
| `int getprocs(struct pstat *buf, int max)` | 23 | Snapshot of every live process |
| `int sysstat(struct sysstat *st)` | 24 | Machine-wide ticks, CPUs, free memory, idle ticks |
| `int getacct(struct acctrec *buf, int max, uint since)` | 25 | Exit records with `seq > since` |

## Repository layout

| Path | What | Owner |
|---|---|---|
| `kernel/pstat.h` | Shared structs (the contract) | Member 2 |
| `kernel/proc.h`, `proc.c`, `trap.c`, `exec.c` | Accounting counters, timer charging | Member 1 |
| `kernel/sysproc.c`, `syscall.*`, `kalloc.c` | `getprocs`, `sysstat`, `kfreemem` | Member 2 |
| `kernel/proc.c` (exit path) | Exit-log ring buffer, `getacct` | Member 3 |
| `user/acctlib.c` (sampler), `user/acct_mock.c` | Sampler engine, mock provider | Member 4 |
| `user/acctlib.c` (history), `user/acctlib.h` | History, aggregates, sort, filter | Member 5 |
| `user/acct.c`, `user/accd.c`, `user/acctlog.h` | Commands, collector, log file | Member 6 |
| `user/cpuhog.c` ... `user/syscaller.c`, `docs/`, CI | Workloads, tests, docs | Member 7 |
| `user/pstest.c` | `getprocs` smoke test | Member 2 |
| `user/acctdump.c` | Exit-log dump test | Member 3 |

## Build and run

You need the RISC-V GCC toolchain and QEMU. See [docs/setup.md](docs/setup.md)
(Ubuntu, WSL on Windows, macOS).

```sh
make qemu              # boot Xv6 (3 CPUs); leave with Ctrl-A then X
make qemu CPUS=1       # deterministic single-CPU runs
make clean; make ACCT_MOCK=1 qemu   # user tools against the fake syscalls
./test-xv6.py -q usertests          # regression gate after every kernel change
```

Inside Xv6:

```
$ acct                    # prints usage
$ pstest                  # getprocs smoke test
$ cpuhog & ; acct top -s cpu
$ accd & ; forker ; kill <accd-pid> ; acct report
```

Press **Ctrl-P** at the console to run `procdump()` (it will show the new counters).

> **Note for this xv6 version:** the user-space sleep call is `pause(n)`, not
> `sleep(n)`; kernel `exit`/`fork`/`wait` are `kexit`/`kfork`/`kwait`. The
> syscall numbers 23-25 come right after the upstream `SYS_sync` (22).

## Commands

```
acct top    [-s cpu|mem|pid|name|ctx|time] [-n N] [-i TICKS] [-c COUNT] [-f NAME_OR_PID]
acct report [-n N] [-i TICKS] [-c COUNT]
acct hist   PID [-c COUNT] [-i TICKS]
acct log    [-n N]
acct sys
accd        [-i TICKS] &        # silent background collector: /acct.log* rotation
```

`accd` writes up to 20 fixed-size frames per file across three rotating files
(`/acct.log`, `/acct.log.1`, `/acct.log.2`), keeping at least 40 frames. When a
log is present, `acct report` and `acct hist` replay it (and `acct report` adds
the kernel exit records); with no usable log, `acct report` and `acct hist`
sample live. For live `acct top`/`acct report`, `-i` defaults to 10 ticks and
`-c` to 5; `acct hist` defaults to 10 samples 5 ticks apart.

## Work packages

| # | Package | Branch | Layer |
|---|---|---|---|
| 1 | Kernel counters | `kernel-counters` | Kernel |
| 2 | Syscall layer and interface | `syscalls` | Kernel |
| 3 | Exit log, concurrency, kernel review | `exit-log` | Kernel |
| 4 | Sampler engine | `sampler` | User library |
| 5 | History, aggregation, reports | `history` | User library |
| 6 | Front-end, collector, usability | `frontend` | User program |
| 7 | Integration, testing, Git, docs | `qa-docs` | Whole project |

Milestones: **M0** scaffold merged and interface frozen · **M1** `pstest`
prints a real table, Ctrl-P shows counters · **M2** `acct top` and `acct report`
run on the real kernel · **M3** feature freeze · **M4** final tag.

See [CONTRIBUTING.md](CONTRIBUTING.md) for the Git workflow.

## Documentation

- [docs/api.md](docs/api.md): syscall API (member 2)
- [docs/lock-order.md](docs/lock-order.md): locks and their order (member 3)
- [docs/test-plan.md](docs/test-plan.md): scenarios, tolerances, results (member 7)
- [docs/setup.md](docs/setup.md): toolchain installation

## Known limitations (by design)

- Tick-based CPU accounting is statistical: a process that runs and sleeps
  between two ticks is not charged.
- `getprocs` snapshots each process atomically, not the whole table at once.
- History is bounded (`HIST` samples × `MAXTRACK` processes).
- The rotating log files (`/acct.log*`) are wiped whenever `fs.img` is rebuilt.

## License

xv6 is MIT-licensed (see [LICENSE](LICENSE)); the original xv6 README is kept
as [`README`](README) because the build copies it into the file system image.
