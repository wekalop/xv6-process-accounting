// Shared accounting structures (the kernel <-> user-space contract).
//
// Included by both the kernel and user programs, like kernel/stat.h.
// In user code, include "kernel/types.h" first.
//
// FROZEN after the interface review (Phase 0). Any change needs the
// agreement of the whole team, because members 1-6 all depend on it.

#ifndef PSTAT_H
#define PSTAT_H

// One live process, returned by getprocs().
struct pstat {
  int    pid;
  int    ppid;
  int    state;           // same numbering as enum procstate in proc.h
  char   name[16];
  uint64 sz;              // current user memory, bytes
  uint64 maxsz;           // peak user memory, bytes
  uint   utime;           // ticks spent in user mode
  uint   stime;           // ticks spent in kernel mode
  uint   nsched;          // times scheduled onto a CPU
  uint   nvcsw;           // voluntary switches (went to sleep)
  uint   nivcsw;          // involuntary switches (preempted)
  uint   nsyscall;        // system calls made
  uint   starttick;       // value of ticks at creation
};

// Machine-wide numbers, returned by sysstat().
struct sysstat {
  uint   ticks;
  uint   ncpu;
  uint   nproc;           // used process slots
  uint64 freemem;         // bytes
  uint   idleticks;       // idle ticks summed over all CPUs
};

// Written by the kernel when a process exits, returned by getacct().
struct acctrec {
  uint   seq;             // 1, 2, 3, ... never reused
  int    pid, ppid;
  char   name[16];
  uint   starttick, endtick;
  uint   utime, stime;
  uint64 maxsz;
  uint   nvcsw, nivcsw;
  int    xstate;          // exit status
};

// Process states as reported in pstat.state (mirror of enum procstate).
#define PS_UNUSED   0
#define PS_USED     1
#define PS_SLEEPING 2
#define PS_RUNNABLE 3
#define PS_RUNNING  4
#define PS_ZOMBIE   5

#endif // PSTAT_H
