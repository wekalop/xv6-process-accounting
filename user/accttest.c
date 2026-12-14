#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char **argv)
{
  int pid;

  // Create 10 children without waiting immediately.
  for(int i = 0; i < 10; i++){
    pid = fork();

    if(pid < 0){
      printf("fork failed\n");
      exit(1);
    }

    if(pid == 0){
      exit(i);
    }
  }

  // Wait for all children.
  for(int i = 0; i < 10; i++){
    wait(0);
  }

  exit(0);
}
