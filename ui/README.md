# Dashboard

A web page that runs Xv6 on your computer and shows, live, what our kernel
measures. Use it to test the project and to demo it.

## 1. Build Xv6

**Linux, WSL or macOS**, after [docs/setup.md](../docs/setup.md):

```sh
make kernel/kernel fs.img
```

**Windows without WSL:** install [MSYS2](https://www.msys2.org), then in its UCRT64 window:

```sh
pacman -S make gcc perl mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-riscv64-unknown-elf-gcc
RISCV_BIN=/ucrt64/bin bash ui/build-windows.sh
```

Also install [QEMU](https://www.qemu.org/download/). If it is not found, set the
`QEMU` environment variable to the full path of `qemu-system-riscv64`.

## 2. Start the dashboard

Python 3.10 or newer. Nothing else to install.

```sh
python ui/server.py
```

Open <http://127.0.0.1:8765> and press **Start Xv6**.

Rebuild (step 1) after changing kernel or user code, then stop and start Xv6 on
the page.

## How it works

```
Xv6 in QEMU                        your computer            browser
uifeed -> acct_sample()  --text--> ui/server.py  --JSON-->  ui/index.html
          getprocs, sysstat, getacct
```

- `user/uifeed.c` takes a sample with our own library (`acctlib`) twice a second
  and prints it. The CPU percentages on the page are the sampler's, not
  recalculated by the page.
- `user/uiload.c` contains the workloads: hog, sleepy, grower, spawner, pingpong
  and caller.
- `ui/server.py` runs Xv6 on a temporary copy of `fs.img` and only accepts
  connections from your own computer.

## Good to know

- **The monitor is visible in its own results.** `uifeed` appears in the process
  list. It sleeps while each character is printed, so its "Gave up CPU" count is high.
- **Peak memory of a small program can be larger than expected.** The shell forks
  before it runs a program, and the peak is kept across `exec`, so part of it
  comes from the shell.
- **Lost exit records are normal in the 140-process test.** The kernel keeps the
  last 128, so some may be overwritten before they are read. The test checks that
  every lost record is noticed.
- **These tests do not cover** the `acct` command or `accd`, which are not written yet.
