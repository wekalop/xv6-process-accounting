// ctxping: two processes pass one byte back and forth. Owner: member 7.
//
// read() on an empty pipe sleeps until the other process writes, so each side
// gives up the CPU again and again. Expect a high nvcsw, an nivcsw near 0 and
// low CPU%. Runs until either process is killed.

#include "kernel/types.h"
#include "user/user.h"

// Makes two pipes and a child; then parent and child pass one byte back
// and forth forever.
int
main(int argc, char **argv)
{
  int ping[2], pong[2];   // [0] is the reading end, [1] the writing end
  char ball = 'x';

  if(pipe(ping) < 0 || pipe(pong) < 0){
    fprintf(2, "ctxping: pipe failed\n");
    exit(1);
  }
  int pid = fork();
  if(pid < 0){
    fprintf(2, "ctxping: fork failed\n");
    exit(1);
  }

  // Each process closes the ends it does not use. If one process is killed,
  // the other's read() then returns 0 instead of waiting forever.
  int in, out;
  if(pid == 0){           // child: reads ping, writes pong
    in = ping[0];
    out = pong[1];
    close(ping[1]);
    close(pong[0]);
  } else {                // parent: reads pong, writes ping
    in = pong[0];
    out = ping[1];
    close(pong[1]);
    close(ping[0]);
    write(out, &ball, 1); // the parent serves first
  }

  // Rest for one tick after every 100 passes. Without this the two would keep
  // a CPU busy and the low CPU% would be lost.
  for(int i = 1; read(in, &ball, 1) == 1; i++){
    if(i % 100 == 0)
      pause(1);
    if(write(out, &ball, 1) != 1)
      break;
  }
  exit(0);
}
