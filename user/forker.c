// forker: starts many children that end at once. Owner: member 7.
//
//   forker      10 children
//   forker N    N children
//
// They end too fast to be seen in getprocs(). Expect each one exactly once in
// the exit log (run acctdump), with exit status 0, 1, 2, ...

#include "kernel/types.h"
#include "user/user.h"

// Starts N children (default 10), one at a time. Each child ends at once.
int
main(int argc, char **argv)
{
  int n = argc > 1 ? atoi(argv[1]) : 10;
  if(n < 1){
    fprintf(2, "usage: forker [number of children]\n");
    exit(1);
  }

  for(int i = 0; i < n; i++){
    int pid = fork();
    if(pid < 0){
      fprintf(2, "forker: fork failed after %d children\n", i);
      exit(1);
    }
    if(pid == 0)
      exit(i);     // child: end now, using its number as the exit status
    wait(0);       // parent: clean up this child before starting the next,
                   // so the 64-process table never fills up
  }
  printf("forker: started %d children\n", n);
  exit(0);
}
