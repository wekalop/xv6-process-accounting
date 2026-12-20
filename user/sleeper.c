// sleeper: sleeps almost all the time. Owner: member 7.
//
// Expect ~0% CPU and a growing nvcsw: every pause() gives up the CPU
// voluntarily. Runs until killed.

#include "kernel/types.h"
#include "user/user.h"

// Sleeps one tick at a time, forever.
int
main(int argc, char **argv)
{
  for(;;)
    pause(1);   // sleep for one clock tick (about 0.1 s)
}
