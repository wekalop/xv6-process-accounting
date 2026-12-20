// Exit-log overflow test: 140 short-lived children (the log holds 128).
// Run:  exittest; acctdump
#include "kernel/types.h"
#include "user/user.h"

// Starts 140 short-lived children in batches of 20: more than the 128
// records the exit log holds, so some records get overwritten.
int
main(int argc, char **argv)
{
  int pid;

  // Create 140 children in batches of 20.
  for(int batch = 0; batch < 7; batch++){
    for(int i = 0; i < 20; i++){
      pid = fork();

      if(pid < 0){
        printf("fork failed\n");
        exit(1);
      }

      if(pid == 0){
        exit(batch * 20 + i);
      }
    }

    // Wait for this batch before creating the next one.
    for(int i = 0; i < 20; i++){
      wait(0);
    }
  }

  exit(0);
}
