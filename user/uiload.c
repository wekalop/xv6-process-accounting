// uiload: demo workloads for the dashboard. The mode is the program's own
// name; uifeed creates the links:
//
//   hog       uses as much CPU as it can
//   sleepy    sleeps almost all the time
//   grower    grows to 4 MB, gives it back, repeats
//   spawner   starts a short-lived child over and over
//   pingpong  two processes pass one byte back and forth
//   caller    makes system calls nonstop
//
// Each runs until killed.

#include "kernel/types.h"
#include "user/user.h"

#define STEP   (256 * 1024)
#define NSTEPS 16

// Counts forever: uses all the CPU it is given.
static void
hog(void)
{
  volatile uint x = 0;
  for(;;)
    x = x + 1;
}

// Grows to 4 MB in steps, holds it, gives it back, and repeats.
static void
grower(void)
{
  for(;;){
    for(int i = 0; i < NSTEPS; i++){
      if(sbrk(STEP) == SBRK_ERROR)
        exit(1);
      pause(2);
    }
    pause(20);
    sbrk(-(STEP * NSTEPS));
    pause(30);
  }
}

// Starts a child that ends at once, then waits 5 ticks, forever.
static void
spawner(void)
{
  for(int i = 0;; i++){
    int pid = fork();
    if(pid == 0)
      exit(i % 100);
    if(pid > 0)
      wait(0);
    pause(5);
  }
}

// Two processes pass one byte back and forth through two pipes.
static void
pingpong(void)
{
  int a[2], b[2];
  char c = 'x';

  if(pipe(a) < 0 || pipe(b) < 0)
    exit(1);
  int pid = fork();
  if(pid < 0)
    exit(1);
  int rd = pid ? b[0] : a[0];
  int wr = pid ? a[1] : b[1];
  // Close the other ends, so when one side is killed the other sees EOF.
  close(pid ? a[0] : b[0]);
  close(pid ? b[1] : a[1]);
  if(pid)
    write(wr, &c, 1);
  while(read(rd, &c, 1) == 1 && write(wr, &c, 1) == 1)
    pause(1);
  exit(0);
}

// Runs the workload named by argv[0], the name it was started as.
int
main(int argc, char **argv)
{
  char *m = argv[0];

  if(strcmp(m, "hog") == 0)
    hog();
  else if(strcmp(m, "sleepy") == 0)
    for(;;)
      pause(3);
  else if(strcmp(m, "grower") == 0)
    grower();
  else if(strcmp(m, "spawner") == 0)
    spawner();
  else if(strcmp(m, "pingpong") == 0)
    pingpong();
  else if(strcmp(m, "caller") == 0)
    for(;;)
      getpid();
  fprintf(2, "run as: hog sleepy grower spawner pingpong caller\n");
  exit(1);
}
