// cpuhog: test workload (playbook Phase 7). Owner: member 7.
//
// Tight CPU loop. Expect ~100% CPU on one core; with N hogs on 1 CPU, ~100/N% each.

#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  // TODO(member 7): implement the workload.
  exit(0);
}
