# The project, explained simply

Read this first. It assumes you know nothing about the project.
It takes about 15 minutes.

## 1. The idea in one minute

Open Task Manager on Windows. You see a list of running programs, and how much
CPU and memory each one uses.

**We are building a small Task Manager, inside a small operating system called Xv6.**

Xv6 is a tiny operating system made for teaching. It can run programs, but it
does not measure them. If you ask it "which program is using the CPU?", it
cannot answer. Our job is to make it able to answer.

That measuring is called **process accounting**: keeping an account of what each
process used, like a phone bill lists the minutes you used.

## 2. Words you need

| Word | Simple meaning |
|---|---|
| **Process** | A program that is running. Every process has a number, its **PID**. |
| **Kernel** | The core of the operating system. It controls everything and can see everything. |
| **User program** | A normal program, such as `ls` or our `acct`. It cannot look inside the kernel. |
| **System call** | The only way a user program can ask the kernel for something. Think of a service window at a bank. |
| **Tick** | One beat of the system's clock, about 0.1 second. We measure CPU time in ticks. |
| **Context switch** | The CPU stops running one process and starts running another. |
| **QEMU** | A program that pretends to be a computer, so we can run Xv6 in a window. |
| **Lock** | A "one at a time" rule, so two CPUs do not change the same data at the same moment. |
| **Stub** | An empty placeholder function that someone still has to write. |

## 3. How it works: the bank story

Imagine the kernel is a bank.

1. **Counting.** Ten times a second, a clock rings. Each time, the bank writes one
   mark next to the customer being served right now. After a while, the marks
   show who took the most time.
2. **Asking.** Customers cannot walk behind the counter and read the notebook.
   They go to a window and ask. The bank hands them a copy.
3. **Leaving.** When a customer leaves, their page in the notebook is wiped, so
   the bank first writes a final receipt and puts it in a box.
4. **Reporting.** Someone outside asks for a copy every second, compares it with
   the previous copy, and makes a nice report.

In our project:

| Story | Real thing | Where |
|---|---|---|
| Marks in the notebook | Counters for each process | `kernel/proc.h`, `kernel/proc.c`, `kernel/trap.c` |
| The window | Three system calls | `kernel/sysproc.c` |
| The box of receipts | The exit log | `kernel/proc.c` |
| The person comparing copies | The sampler | `user/acctlib.c` |
| The report | The `acct` command | `user/acct.c` |

## 4. The three layers

```
   YOU type:  acct top
        |
        v
+---------------------------+
| 3. The command            |   shows tables on the screen
|    user/acct.c            |
+---------------------------+
        |
        v
+---------------------------+
| 2. The library            |   calculates percentages, keeps history, sorts
|    user/acctlib.c         |
+---------------------------+
        |   system calls: getprocs, sysstat, getacct
========|=================== the wall between user and kernel ====
        v
+---------------------------+
| 1. The kernel             |   counts everything
|    kernel/proc.c, trap.c  |
+---------------------------+
```

Each layer talks only to the one below it. That is why seven people can work at
the same time.

## 5. Each part, step by step

### 5.1 The kernel counts

For every process, the kernel now keeps:

| Counter | Meaning |
|---|---|
| `utime` | Ticks spent running the program's own code |
| `stime` | Ticks spent in the kernel, working for the program |
| `nsched` | How many times it was given a CPU |
| `nvcsw` | Times it gave up the CPU by itself, because it was waiting |
| `nivcsw` | Times the CPU was taken away from it, because its turn ended |
| `nsyscall` | System calls it made |
| `sz`, `maxsz` | Memory now, and the most it ever had |
| `starttick` | When it was born |

On every tick, the function `acct_tick()` adds 1 to the process running on that
CPU. If no process is running, it adds 1 to the CPU's **idle** counter instead.

### 5.2 Three questions you can ask the kernel

| System call | The question | The answer |
|---|---|---|
| `getprocs` | Who is running now? | A list of all processes with their counters |
| `sysstat` | How is the whole machine? | Number of CPUs, free memory, idle time |
| `getacct` | Who has finished? | The receipts of processes that exited |

The answers use fixed shapes defined in `kernel/pstat.h`. Both halves of the team
depend on that file, so nobody changes it alone.

### 5.3 Receipts for finished processes

Some programs start and finish in a blink. If we only look once a second, we
never see them.

So when a process exits, the kernel writes a receipt. It keeps the **last 128**.
When the box is full, the newest receipt replaces the oldest one. Every receipt
has a number (1, 2, 3...), so if you read number 5 and then number 9, you know
that you missed three.

### 5.4 The sampler: why we must look twice

This is the most important idea in the project.

The kernel counters only go up, like the distance counter in a car. If it says
50,000 km, how fast is the car going now? You cannot know. But read it twice:

- 10:00 shows 50,000 km
- 11:00 shows 50,080 km
- so the speed was 80 km/h

CPU usage is the same:

```
CPU% = 100 x (ticks used between the two looks) / (ticks that passed)
```

Example: a process had 40 ticks. Ten ticks later it has 45. It used 5 of the 10,
so it is at **50%**.

Xv6 cannot print decimal numbers, so we store tenths: `123` means 12.3%.

### 5.5 History, sorting and filtering

For each process we keep only the last 32 measurements. When there is no more
room, the newest replaces the oldest. This is called a **ring buffer**, and it
stops us from running out of memory.

The same file also sorts ("top 5 by CPU") and filters ("only names containing
`hog`").

### 5.6 The commands you will type

```
acct top       live table, like Task Manager
acct report    summary of everything seen
acct hist 14   small graph for process 14
acct log       finished processes
acct sys       numbers for the whole machine
accd &         records in the background
```

These are planned. Today they only print "not implemented yet", and `accd` does
nothing.

## 6. One complete example

You run a program that loops forever, then type `acct top` (once it is written):

1. The clock ticks. The kernel sees the loop running and adds 1 to its `utime`.
2. `acct` asks the library for a sample.
3. The library calls `getprocs`. The loop has 40 ticks.
4. `acct` waits 10 ticks, about one second.
5. The library calls `getprocs` again. Now it has 50 ticks.
6. It calculates 100 x (50 - 40) / 10 = **100%**.
7. It sorts the list. The loop is at the top.
8. `acct` prints the table.

If you can explain these eight steps in your own words, you understand the project.

## 7. Who does what, and what is finished

| # | Part | Simple meaning | Status |
|---|---|---|---|
| 1 | Kernel counters | Write the marks in the notebook | Done |
| 2 | System calls | Build the window | Done |
| 3 | Exit log | Write receipts | Done |
| 4 | Sampler | Look twice and calculate | Done |
| 5 | History | Remember, sort, filter | Done |
| 6 | Front-end | The `acct` and `accd` commands | **Not started** |
| 7 | Testing and docs | Test programs, results, demo | **Test programs and results still empty** |

*Status on 20 December 2026. Update it when it changes.*

The test programs of part 7 each create one known situation, so we can check
that our numbers are right:

| Program | What it will do | What we should see |
|---|---|---|
| `cpuhog` | Loops forever | Near 100% CPU |
| `sleeper` | Mostly sleeps | Near 0% CPU |
| `memhog` | Takes memory, then gives it back | Peak memory stays high |
| `forker` | Starts many tiny processes | All of them have receipts |
| `ctxping` | Two processes pass a message back and forth | Many context switches |
| `syscaller` | Makes system calls nonstop | `nsyscall` grows fast |

## 8. Try it yourself

Install the tools first: see [setup.md](setup.md). Then, in the project folder:

```sh
make qemu
```

Wait for the `$` sign. You are now inside Xv6. Type:

| Type | What you see |
|---|---|
| `pstest` | The list of processes, then five error checks that should all say `-1` |
| `exittest` | Nothing. It quietly starts and ends 140 tiny processes |
| `acctdump` | The last 128 receipts, and a warning that older ones were dropped |
| Ctrl-P | The counters of every process |

To leave: press **Ctrl-A**, let go, then press **X**.

Prefer buttons and charts? The dashboard shows the same numbers live in your
browser: see [ui/README.md](../ui/README.md).

## 9. How we work together on GitHub

`main` is the official copy. Nobody edits it directly. You work on your own copy,
called a **branch**, then ask for it to be added.

```
update  ->  edit  ->  commit  ->  push  ->  pull request  ->  review  ->  merged
```

**1. Go to your branch and update it.**

```sh
git switch your-branch
git pull origin main
```

**2. Edit the code, and test it with `make qemu`.**

**3. Save your work (commit) and upload it (push).** Use the names of the files
you changed.

```sh
git add user/acct.c
git commit -m "Add acct top table"
git push
```

**4. Open a pull request** on the GitHub website. It means "please add my work to
`main`".

**5. Wait for two things:** the automatic checks turn green, and a teammate
approves.

**6. Press Merge.** Choose a merge commit.

Branch names and the detailed rules are in [CONTRIBUTING.md](../CONTRIBUTING.md).

## 10. Questions the TA may ask

**What is process accounting?**
Measuring and recording what each process uses: CPU, memory, switches, lifetime.

**Why do you need two readings for CPU%?**
The counters only go up. One reading gives a total. Two readings give a speed.

**Why did you add system calls?**
User programs cannot read kernel memory. A system call is the only safe way to ask.

**How do you catch very short processes?**
The kernel writes a receipt when each process exits.

**What if too many processes exit?**
We keep the last 128. The numbers on the receipts show how many were lost.

**Is the CPU measurement exact?**
No. We only look at each tick. A process that runs and stops between two ticks is
not counted. Over a longer time the errors mostly even out.

**How do you know a CPU is idle?**
The clock ticked while no process was running on that CPU.

**What is the difference between a voluntary and an involuntary switch?**
Voluntary: the process was waiting and gave up the CPU. Involuntary: its turn
ended and the CPU was taken away.

**Why use locks?**
Xv6 runs on several CPUs. Without locks, one could read data while another is
halfway through changing it.

**Why always take locks in the same order?**
If two CPUs each hold one lock and wait for the other's, both wait forever. That
is a **deadlock**. A fixed order prevents it.

## 11. What to read next

1. Your own part in the playbook PDF (section 8).
2. `kernel/pstat.h`: short, and it shows exactly what we measure.
3. [api.md](api.md): the three system calls in detail.
4. `acct_tick()` in `kernel/proc.c`: about 20 lines, the heart of the kernel side.
5. `acct_sample()` in `user/acctlib.c`: the heart of the user side.
6. [lock-order.md](lock-order.md) and [test-plan.md](test-plan.md), when you need them.
