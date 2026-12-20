// cpuhog: uses as much CPU as it can. Owner: member 7.
//
//   cpuhog      run until killed. Expect ~100% of one CPU; with more hogs
//               than CPUs they share, e.g. 2 hogs on 1 CPU get ~50% each.
//   cpuhog N    do N million loops, print how many ticks they took, exit.
//               The work is fixed, so a longer time means something else
//               (such as the sampler) used the CPU.

#include "kernel/types.h"
#include "user/user.h"

// Counts to n. Does nothing useful: it only uses CPU time.
static void
spin(int n)
{
  // volatile: without it the compiler would delete this useless loop.
  for(volatile int i = 0; i < n; i++)
    ;
}

// No argument: uses CPU forever. With N: does N million loops, prints
// how many ticks they took, and exits.
int
main(int argc, char **argv)
{
  if(argc < 2)
    for(;;)
      spin(1000000);

  int millions = atoi(argv[1]);
  if(millions < 1){
    fprintf(2, "usage: cpuhog [millions of loops]\n");
    exit(1);
  }

  int start = uptime();
  for(int i = 0; i < millions; i++)
    spin(1000000);
  printf("cpuhog: %d million loops took %d ticks\n", millions, uptime() - start);
  exit(0);
}
