// acctdump: print every exit record from getacct() (playbook Phase 3.4).
// Owner: member 3.
//
// Done when: `forker` followed by `acctdump` shows all children exactly
// once, and flooding the log shows the sequence gap as dropped records.

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "user/user.h"

static struct acctrec recs[32];

int
main(int argc, char **argv)
{
  uint since = 0;
  int n;

  while((n = getacct(recs, 32, since)) > 0){
    for(int i = 0; i < n; i++){
      printf("seq=%d pid=%d ppid=%d %s start=%d end=%d utime=%d stime=%d xstate=%d\n",
             recs[i].seq, recs[i].pid, recs[i].ppid, recs[i].name,
             recs[i].starttick, recs[i].endtick,
             recs[i].utime, recs[i].stime, recs[i].xstate);
      since = recs[i].seq;
    }
  }
  // TODO(member 3): report dropped records from the sequence gap.
  exit(0);
}
