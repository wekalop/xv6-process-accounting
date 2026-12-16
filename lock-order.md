# Kernel Lock Ordering – Process Accounting

## Lock Acquisition Order

The accounting implementation follows this lock order:

wait_lock -> process lock (p->lock) -> acctlog.lock

### wait_lock
Protects process parent relationships.
It is acquired before p->lock in process exit and wait operations.

### Process lock (p->lock)
Protects process state and accounting fields.
acct_exit() is called while the exiting process lock is held.

### acctlog.lock
Protects the accounting ring buffer, sequence number, and record count.
It is acquired inside acct_exit() after the process lock.

## Tick Lock

tickslock is acquired separately to read the current tick count.
It is released before acquiring wait_lock in kexit().
Therefore, it is not held as part of the accounting lock chain.

## getacct() and copyout()

getacct() releases acctlog.lock before calling copyout().
This avoids holding a spinlock while copying data to user space.

## Overwritten Records

The ring buffer stores the latest 128 records.
Sequence numbers allow user programs to detect missing records when older records have been overwritten.

## Concurrency Considerations

Readers copy each record while holding acctlog.lock, then release it.
They verify the sequence number before returning the record.
This prevents returning an overwritten slot as if it were the requested record.
