# Contributing

## Branches

One branch per work package, created from `main`:

| Branch | Member |
|---|---|
| `kernel-counters` | 1 |
| `syscalls` | 2 |
| `exit-log` | 3 |
| `sampler` | 4 |
| `history` | 5 |
| `frontend` | 6 |
| `qa-docs` | 7 |

```sh
git clone https://github.com/<owner>/xv6-process-accounting.git
cd xv6-process-accounting
git switch kernel-counters        # your branch
git pull --rebase origin main     # every day
```

## Rules

1. **Small, frequent commits** with meaningful messages.
2. **Merge into `main` only through a pull request** reviewed by one other member.
   - Kernel review ring: 1 → 2 → 3 → 1. User-space ring: 4 → 5 → 6 → 4.
   - Member 7 reviews anything touching the build, CI or tests.
3. **Kernel PRs:** the system must boot and `usertests -q` must pass
   (CI runs it; also try `make qemu CPUS=1`).
4. **Conflict hot spots** change only in tiny PRs by member 2 or 7:
   `kernel/syscall.h`, `kernel/syscall.c`, `user/usys.pl`, `user/user.h`, `Makefile`.
5. **`kernel/proc.c` regions:** member 1 edits existing functions
   (`allocproc`, `freeproc`, `kfork`, `scheduler`, `yield`, `sleep`, `growproc`);
   member 2 adds `getprocs` at the end of the file; member 3 adds `acct_exit`
   near `kexit`.
6. **`kernel/pstat.h` is frozen.** Changes need everyone's agreement.
7. **Never commit build output** (`*.o`, `*.d`, `*.asm`, `*.sym`, `fs.img`,
   `kernel/kernel`, `user/_*`, `mkfs/mkfs`). Run `git status` before committing.
8. Final submission is tagged: `git tag final`.

## Coding notes

- User stack and kernel stack are one page each: never put a 64-entry array of
  structs in a local variable. Use a global.
- No floating point: store percentages as tenths (`123` = 12.3%).
- No `qsort`, `strstr`, `snprintf` and no `printf` width specifiers: write helpers.
- Never hold a spinlock across `copyout`.
- Lock order: `wait_lock` → `p->lock` → `acctlog.lock`.
- Line endings are LF (enforced by `.gitattributes`). On Windows, set
  `git config core.autocrlf false` before cloning.
