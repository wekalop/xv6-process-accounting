// acctlog.h: on-disk format shared by accd (writer) and acct (reader).
// Owner: member 6.
//
// The collector keeps a bounded, rotating log so `acct report` and
// `acct hist` can work after the workloads have finished.  Xv6 has no
// lseek(), so rotation is done with fixed-size files instead of moving
// a write pointer inside one file:
//
//   /acct.log     first file
//   /acct.log.1   second file
//   /acct.log.2   third file
//
// Each file starts with a header and then holds at most ACCTLOG_FRAMES
// frames.  accd writes file 0 until it is full, then rotates to file 1,
// then file 2, then starts again at file 0 (unlinking and recreating it).
// Readers scan all three files and order frames by their tick values.
//
// One frame is one sample: machine-wide stats plus the live process
// snapshots returned by getprocs() at that time.  Everything is fixed
// size so a reader can walk a file by reading sizeof(struct acctlogframe)
// at a time and ignore a partially written tail.

#ifndef ACCTLOG_H
#define ACCTLOG_H

#include "kernel/types.h"
#include "kernel/param.h"

#define ACCTLOG_MAGIC        0x41434354u   // "ACCT"
#define ACCTLOG_VERSION      1u
#define ACCTLOG_FRAME_MAGIC  0x46524d31u   // "FRM1"

#define ACCTLOG_FILES  3
#define ACCTLOG_FRAMES 20

// 16 bytes + 20 * 4136 bytes = 82736 bytes (81 blocks), below Xv6
// MAXFILE (12 + 256 blocks = 274432 bytes).  Three files use 243
// blocks; the stock fs.img has ~292 free blocks after all user programs,
// leaving enough room for the log files to be created and rotated.
#define ACCTLOG_PATH0 "/acct.log"
#define ACCTLOG_PATH1 "/acct.log.1"
#define ACCTLOG_PATH2 "/acct.log.2"
#define ACCTLOG_PATH(i) ((i) == 0 ? ACCTLOG_PATH0 : \
                         (i) == 1 ? ACCTLOG_PATH1 : ACCTLOG_PATH2)

struct acctloghdr {
  uint magic;
  uint version;
  uint framesize;
  uint reserved;
};

struct acctlogent {
  int  pid;
  int  ppid;
  uint starttick;
  uint utime;
  uint stime;
  uint pct10;       // CPU% in tenths from the latest sample
  uint mem_kb;      // current memory, KB
  uint peak_kb;     // peak memory, KB
  uint nvcsw;
  uint nivcsw;
  uint nsyscall;
  char name[16];
  uchar state;      // PS_*
  uchar pad[3];
};

struct acctlogframe {
  uint magic;
  uint ticks;
  uint ncpu;
  uint nproc;
  uint idleticks;
  uint busy10;
  uint dropped;
  uint nents;
  uint64 freemem;
  struct acctlogent ent[NPROC];
};

#endif // ACCTLOG_H
