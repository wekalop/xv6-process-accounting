// syscaller: makes system calls nonstop. Owner: member 7.
//
// getpid() does almost nothing, so most of the time goes into entering and
// leaving the kernel. Expect nsyscall to grow fast, ~100% CPU, and more
// kernel ticks (stime) than user ticks (utime). Runs until killed.

#include "kernel/types.h"
#include "user/user.h"

// Calls getpid() forever.
int
main(int argc, char **argv)
{
  for(;;)
    getpid();
}
