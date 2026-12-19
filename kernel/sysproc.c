#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"
#include "pstat.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  kexit(n);
  return 0; // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return kfork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return kwait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int t;
  int n;

  argint(0, &n);
  argint(1, &t);
  addr = myproc()->sz;

  if (t == SBRK_EAGER || n < 0) {
    if (growproc(n) < 0) {
      return -1;
    }
  } else {
    // Lazily allocate memory for this process: increase its memory
    // size but don't allocate memory. If the processes uses the
    // memory, vmfault() will allocate it.
    if (addr + n < addr)
      return -1;
    if (addr + n > TRAPFRAME)
      return -1;
    myproc()->sz += n;
    acct_peak(myproc());
  }
  return addr;
}

uint64
sys_pause(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if (n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (killed(myproc())) {
      release(&tickslock);
      return -1;
    }
    sleep_prepare(&ticks);
    release(&tickslock);
    sleep();
    acquire(&tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kkill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

// ---------------------------------------------------------------
// Process accounting system calls (see kernel/pstat.h, docs/api.md)
// Scaffold stubs: they return 0 until the owners implement them.
// ---------------------------------------------------------------

// int getprocs(struct pstat *dst, int max)
// Owner: member 2. Fill up to max entries, return the count or -1.
uint64
sys_getprocs(void)
{
  uint64 dst;
  int max;

  argaddr(0, &dst);
  argint(1, &max);
  if(dst == 0 || max <=0)
    return -1;
  return getprocs(dst, max);
}

// int sysstat(struct sysstat *dst)
// Owner: member 2. Fill machine-wide stats, return 0 or -1.
  uint64
  sys_sysstat(void)
  {
    uint64 dst;
    struct sysstat s;
   argaddr(0, &dst);
   if(dst == 0)
     return -1;
   fillsysstat(&s);
   if(copyout(myproc()->pagetable, myproc()->sz, dst, (char*)&s, sizeof(s)) < 0)
     return -1;
  return 0;
}

// int getacct(struct acctrec *dst, int max, uint since)
// Owner: member 3. Copy exit records with seq > since, oldest first.
uint64
sys_getacct(void)
{
  uint64 dst;
  int max;
  int since;

  // Get arguments from user space.
  argaddr(0, &dst);
  argint(1, &max);
  argint(2, &since);

  // Validate arguments.
  if (max <= 0 || since < 0)
    return -1;

  // Read exit records through the helper in proc.c.
  return getacct(dst, max, (uint)since);
}
