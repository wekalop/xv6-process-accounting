#include "kernel/types.h"
#include "kernel/pstat.h"
#include "user/user.h"

static struct acctrec recs[32];

// Prints every exit record still in the kernel's log, and warns about
// records that were overwritten.
int
main(int argc, char **argv)
{
  uint since = 0;
  int n;

  while((n = getacct(recs, 32, since)) > 0){
    for(int i = 0; i < n; i++){

      // Detect missing records.
      if(recs[i].seq > since + 1){
        printf("WARNING: dropped %d records\n",
               recs[i].seq - since - 1);
      }

      printf("seq=%d pid=%d ppid=%d %s start=%d end=%d utime=%d stime=%d xstate=%d\n",
             recs[i].seq, recs[i].pid, recs[i].ppid, recs[i].name,
             recs[i].starttick, recs[i].endtick,
             recs[i].utime, recs[i].stime, recs[i].xstate);

      since = recs[i].seq;
    }
  }

  exit(0);
}
