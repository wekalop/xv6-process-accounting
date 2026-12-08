# Toolchain setup

You need a RISC-V cross compiler and QEMU (`qemu-system-riscv64`).

## Ubuntu / Debian (and WSL on Windows)

```sh
sudo apt-get update
sudo apt-get install -y git build-essential gdb-multiarch \
    qemu-system-misc gcc-riscv64-linux-gnu binutils-riscv64-linux-gnu
```

On **Windows**, install WSL first (`wsl --install -d Ubuntu` in an admin
PowerShell), then run the commands above inside Ubuntu. Clone the repo inside
the Linux file system (`~/`), not under `/mnt/c`, for much faster builds.

## macOS

```sh
brew tap riscv/riscv
brew install riscv-tools qemu
```

## Check

```sh
make qemu
```

The `$` prompt should appear. Try `ls`, `echo hi`, `acct` (prints usage) and
Ctrl-P. Leave QEMU with **Ctrl-A then X**. Then run the baseline:

```sh
./test-xv6.py -q usertests
```
