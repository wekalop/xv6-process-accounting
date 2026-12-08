// memhog: test workload (playbook Phase 7). Owner: member 7.
//
// Grows memory with sbrk(), holds it, then frees. Expect mem and peak to rise; peak stays after free.

#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  // TODO(member 7): implement the workload.
  exit(0);
}
