// memhog: takes 4 MB in steps, gives it back, then stays alive. Owner: member 7.
//
// Expect mem and peak to rise together. After the memory is freed, mem drops
// and peak stays at its highest value. Runs until killed.

#include "kernel/types.h"
#include "user/user.h"

#define STEP   (256 * 1024)   // bytes added each time
#define NSTEPS 16             // 16 * 256 KB = 4 MB

// Grows to 4 MB, holds it, gives it back, then stays alive.
int
main(int argc, char **argv)
{
  // Grow slowly, so the increase is visible.
  for(int i = 0; i < NSTEPS; i++){
    if(sbrk(STEP) == SBRK_ERROR){
      fprintf(2, "memhog: out of memory\n");
      exit(1);
    }
    pause(2);
  }

  pause(30);               // hold all of it for about 3 seconds
  sbrk(-(STEP * NSTEPS));  // a negative size gives memory back

  // Stay alive, so the lower mem and the unchanged peak can be compared.
  for(;;)
    pause(10);
}
