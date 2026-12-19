# Lock order

Owner: member 3.

```
wait_lock  ->  p->lock  ->  acctlog.lock

tickslock     (independent, never held with the above)
kmem.lock     (independent, never held with the above)
```

| Lock | Protects | Taken by (new code) |
|---|---|---|
| `wait_lock` | `p->parent` | `getprocs` (to read `ppid`) |
| `p->lock` | state and accounting counters of `p` | `acct_tick`, `scheduler`, `yield`, `sleep`, `getprocs`, `acct_exit` |
| `acctlog.lock` | exit-log ring buffer | `acct_exit`, `getacct` |
| `tickslock` | `ticks` | `sysstat`, `kexit` |
| `kmem.lock` | free page list | `kfreemem` |

The lock order is deadlock-free for the following reasons:

- `wait_lock` is acquired before `p->lock` in `kexit` and `kwait`, so
  these paths follow the same order when accessing parent/child state.
- `p->lock` is acquired before `acctlog.lock` when `kexit` calls
  `acct_exit`, so the exit path never reverses the lock order.
- `getacct` acquires only `acctlog.lock` and releases it before calling
  `copyout`, so it does not create a reverse lock dependency.

`tickslock` is independent: `kexit` reads `ticks` and releases
`tickslock` before acquiring `wait_lock`. `acct_reset` reads `ticks` without
the lock, because `clockintr` holds `tickslock` while `wakeup` takes `p->lock`.

`kmem.lock` is independent of the accounting lock order.

Pitfalls:
- Do not call `acct_tick` when `p->lock` is already held if
  `acct_tick` acquires that lock internally.
- Do not call `copyout` while holding any spinlock.
- Never acquire `wait_lock` while already holding `p->lock`.
- Never acquire `p->lock` while already holding `acctlog.lock`.
