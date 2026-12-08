// acct_mock: fake getprocs / sysstat / getacct that replay scripted
// scenarios, so the user-space team never waits for the kernel.
// Owner: member 4.
//
// Compiled only with `make clean; make ACCT_MOCK=1 qemu`.
//
// Scenarios to script (playbook Phase 4.1 / member 4 task 1):
//   - steady CPU hog
//   - spike then idle
//   - a process that exits
//   - a late arrival
//   - a process born and dead between two samples (exit log only)
// Write the expected values for each scenario in docs/test-plan.md.

#ifdef ACCT_MOCK

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "user/user.h"

static uint mock_tick;   // advances by one interval per sysstat() call

int
mock_sysstat(struct sysstat *st)
{
  // TODO(member 4): scripted machine stats
  mock_tick += 10;
  memset(st, 0, sizeof(*st));
  st->ticks = mock_tick;
  st->ncpu = 1;
  return 0;
}

int
mock_getprocs(struct pstat *dst, int max)
{
  // TODO(member 4): scripted processes for the current mock_tick
  return 0;
}

int
mock_getacct(struct acctrec *dst, int max, uint since)
{
  // TODO(member 4): scripted exit records with seq > since
  return 0;
}

#endif // ACCT_MOCK
