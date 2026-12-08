// syscaller: test workload (playbook Phase 7). Owner: member 7.
//
// Loops on getpid(). Expect nsyscall to grow fast, mostly kernel (stime) ticks.

#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  // TODO(member 7): implement the workload.
  exit(0);
}
