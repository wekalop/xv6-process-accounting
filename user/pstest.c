// pstest: smoke test for getprocs() and sysstat() (playbook Phase 2.4).
// Owner: member 2.
//
// Done when: the table matches Ctrl-P, and bad arguments
// (null pointer, max of 0) return -1 without a kernel panic.


#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/pstat.h"
#include "user/user.h"

// Global: 64 entries do not fit on the one-page user stack.
static struct pstat tab[64];

int
main(int argc, char **argv)
{
  int n = getprocs(tab, 64);
  printf("getprocs returned %d\n", n);
  for(int i = 0; i < n; i++)
    printf("%d %d %d %s sz=%d utime=%d stime=%d\n",
           tab[i].pid, tab[i].ppid, tab[i].state, tab[i].name,
           (int)tab[i].sz, tab[i].utime, tab[i].stime);

  // TODO(member 2): sysstat() output and the error-path checks:
  //   getprocs(0, 64), getprocs(tab, 0), getprocs((void*)0xffffffffff, 64)
  exit(0);
}
