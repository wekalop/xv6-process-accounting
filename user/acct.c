// acct: process accounting front-end (Layer 3). Owner: member 6.
//
//   acct top    [-s cpu|mem|pid|name|ctx|time] [-n N] [-i TICKS] [-c COUNT] [-f NAME_OR_PID]
//   acct report [-n N] [-i TICKS] [-c COUNT]
//   acct hist   PID
//   acct log    [-n N]
//   acct sys
//
// Scaffold: prints usage and dispatches to stub commands.

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "user/user.h"
#include "user/acctlib.h"

static void
usage(void)
{
  fprintf(2,
    "usage: acct top    [-s cpu|mem|pid|name|ctx|time] [-n N] [-i TICKS] [-c COUNT] [-f NAME_OR_PID]\n"
    "       acct report [-n N] [-i TICKS] [-c COUNT]\n"
    "       acct hist   PID\n"
    "       acct log    [-n N]\n"
    "       acct sys\n");
  exit(1);
}

static int
cmd_top(int argc, char **argv)
{
  // TODO(member 6): parse options, loop COUNT times:
  //   acct_sample(); top_n(); print table; pause(interval);
  printf("acct top: not implemented yet\n");
  return 0;
}

static int
cmd_report(int argc, char **argv)
{
  // TODO(member 6): live samples, or rebuild history from /acct.log
  printf("acct report: not implemented yet\n");
  return 0;
}

static int
cmd_hist(int argc, char **argv)
{
  // TODO(member 6): sparkline of hist_get() using " .:-=+*#"
  printf("acct hist: not implemented yet\n");
  return 0;
}

static int
cmd_log(int argc, char **argv)
{
  // TODO(member 6): print exit records from getacct()
  printf("acct log: not implemented yet\n");
  return 0;
}

static int
cmd_sys(int argc, char **argv)
{
  // TODO(member 6): print struct sysstat
  printf("acct sys: not implemented yet\n");
  return 0;
}

int
main(int argc, char **argv)
{
  if(argc < 2)
    usage();

  acct_init();

  if(strcmp(argv[1], "top") == 0)
    exit(cmd_top(argc - 2, argv + 2));
  if(strcmp(argv[1], "report") == 0)
    exit(cmd_report(argc - 2, argv + 2));
  if(strcmp(argv[1], "hist") == 0)
    exit(cmd_hist(argc - 2, argv + 2));
  if(strcmp(argv[1], "log") == 0)
    exit(cmd_log(argc - 2, argv + 2));
  if(strcmp(argv[1], "sys") == 0)
    exit(cmd_sys(argc - 2, argv + 2));

  usage();
  exit(1);
}
