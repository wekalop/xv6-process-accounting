#!/bin/bash
# Build the kernel and fs.img on Windows with MSYS2, without WSL.
# On Linux, WSL and macOS you do not need this: use
#   make kernel/kernel fs.img
#
# Usage (from PowerShell, in the repository):
#   C:\msys64\usr\bin\bash.exe ui/build-windows.sh
#
# The RISC-V compiler is taken from RISCV_BIN. See ui/README.md.
set -e
cd "$(dirname "${BASH_SOURCE[0]}")/.."
RISCV_BIN=${RISCV_BIN:-/l/riscv-toolchain/ucrt64/bin}
# /ucrt64/bin also provides the DLLs the RISC-V compiler needs.
export PATH="$RISCV_BIN:/c/msys64/ucrt64/bin:/c/msys64/usr/bin:$PATH"
# The compiler is a Windows program and needs a temp folder it can write to.
export TMP="$(cygpath -m /tmp)"; export TEMP="$TMP"

if [ ! mkfs/mkfs.exe -nt mkfs/mkfs.c ]; then
  # mkfs expects Unix: binary files and the old BSD string functions.
  gcc -I. -Iui -include ui/mkfs-windows.h -o mkfs/mkfs.exe mkfs/mkfs.c
fi
make -j4 TOOLPREFIX=riscv64-unknown-elf- -o mkfs/mkfs kernel/kernel fs.img "$@"
