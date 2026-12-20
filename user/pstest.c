#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/pstat.h"
#include "user/user.h"

static struct pstat tab[64];   // global: too big for the 4 KB stack

// Prints the getprocs() table and the sysstat() totals, then checks that
// bad arguments return -1.
int
main(void)
{
  struct sysstat s;
  int n;

  n = getprocs(tab, 64);
  printf("getprocs returned %d\n", n);
  for(int i = 0; i < n; i++)
    printf("%d %d %d %s sz=%d utime=%d stime=%d\n",
           tab[i].pid, tab[i].ppid, tab[i].state, tab[i].name,
           (int)tab[i].sz, tab[i].utime, tab[i].stime);

  if(sysstat(&s) == 0)
    printf("sysstat: ticks=%d ncpu=%d nproc=%d freemem=%d idleticks=%d\n",
           s.ticks, s.ncpu, s.nproc, (int)s.freemem, s.idleticks);
  else
    printf("sysstat failed\n");

  printf("error checks (each should print -1):\n");
  printf("  getprocs(0, 64)        = %d\n", getprocs(0, 64));
  printf("  getprocs(tab, 0)       = %d\n", getprocs(tab, 0));
  printf("  getprocs(tab, -1)      = %d\n", getprocs(tab, -1));
  printf("  getprocs(badptr, 64)   = %d\n", getprocs((struct pstat*)0xffffffffffUL, 64));
  printf("  sysstat(0)             = %d\n", sysstat(0));
  exit(0);
}
