## What this PR does

<!-- One or two sentences. Link the work package / issue. -->

## Checklist

- [ ] Builds with `make` (and `make ACCT_MOCK=1` for user-space changes)
- [ ] Kernel change: boots, and `./test-xv6.py -q usertests` passes
- [ ] Tested with `make qemu CPUS=1` and default 3 CPUs (if behaviour depends on it)
- [ ] `kernel/pstat.h` unchanged (or the whole team agreed)
- [ ] No build output committed
- [ ] Reviewer from the review ring requested
