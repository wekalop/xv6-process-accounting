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
| `tickslock` | `ticks` | `sysstat` |
| `kmem.lock` | free page list | `kfreemem` |

TODO(member 3): one sentence per order explaining why it is deadlock-free, and
the pitfalls (e.g. `acct_tick` must not be called where `p->lock` is already held).
