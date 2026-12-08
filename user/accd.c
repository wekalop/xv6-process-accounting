// accd: background collector (playbook Phase 6). Owner: member 6.
//
//   $ accd [-i TICKS] &
//   ... run workloads ...
//   $ kill PID
//   $ acct report
//
// Samples at a fixed interval and appends fixed-size binary records to
// /acct.log, starting with a header (magic, record size, write position)
// and wrapping before the Xv6 maximum file size (~268 KB).
//
// IMPORTANT: the collector must print nothing, or it garbles the shell.

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "user/acctlib.h"

#define ACCTLOG_PATH  "/acct.log"
#define ACCTLOG_MAGIC 0x41434354   // "ACCT"

int
main(int argc, char **argv)
{
  // TODO(member 6): open/create the log, write the header, then
  //   for(;;){ acct_sample(); append records; pause(interval); }
  exit(0);
}
