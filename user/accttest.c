// Temporary checks for the kernel accounting counters.
// Each child stays alive so Ctrl-P can show its numbers.
// Run:  accttest        then press Ctrl-P twice, a few seconds apart.
#include "kernel/types.h"
#include "user/user.h"

static void
rename_and_run(char *mode)
{
  char *argv[] = { mode, mode, 0 };

  if(fork() == 0){
    // exec with a different argv[1] so each child knows its job.
    exec("accttest", argv);
    exit(1);
  }
}

int
main(int argc, char *argv[])
{
  volatile int x = 0;
  (void)x;   // newer GCC: "set but not used"

  if(argc < 2){
    rename_and_run("hog");
    rename_and_run("sleep");
    rename_and_run("sys");
    rename_and_run("mem");
    rename_and_run("lazy");
    pause(300);      // about 30 seconds
    printf("accttest: done\n");
    exit(0);
  }

  if(strcmp(argv[1], "mem") == 0){
    sbrk(1024*1024);       // grow 1 MB, then free it:
    sbrk(-1024*1024);      // peak must stay, mem must drop
  }
  if(strcmp(argv[1], "lazy") == 0){
    sbrklazy(2*1024*1024); // lazy growth goes through sys_sbrk
    sbrk(-2*1024*1024);
  }

  int start = uptime();
  while(uptime() - start < 280){
    if(strcmp(argv[1], "hog") == 0){
      for(int i = 0; i < 10000000; i++)
        x++;
    } else if(strcmp(argv[1], "sys") == 0){
      for(int i = 0; i < 1000; i++)
        getpid();
    } else {
      pause(10);
    }
  }
  exit(0);
}
