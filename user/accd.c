// accd: background collector (playbook Phase 6). Owner: member 6.
//
//   $ accd [-i TICKS] &
//   ... run workloads ...
//   $ kill PID
//   $ acct report
//
// Samples at a fixed interval and appends fixed-size binary frames to
// the rotating log described in user/acctlog.h.  It prints nothing:
// the console is shared with the shell, so any output would garble the
// prompt.

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "user/acctlib.h"
#include "user/acctlog.h"

// A frame is larger than the one-page user stack.
static struct acctlogframe frame;
static struct acctloghdr hdr;

// Open and truncate file i, then write its header.  Returns fd or -1.
static int
open_logfile(int i)
{
  char *path = ACCTLOG_PATH(i);
  int fd;

  unlink(path);
  fd = open(path, O_CREATE | O_RDWR | O_TRUNC);
  if(fd < 0)
    return -1;
  hdr.magic = ACCTLOG_MAGIC;
  hdr.version = ACCTLOG_VERSION;
  hdr.framesize = (uint)sizeof(struct acctlogframe);
  hdr.reserved = 0;
  if(write(fd, &hdr, (int)sizeof(hdr)) != (int)sizeof(hdr)){
    close(fd);
    return -1;
  }
  return fd;
}

// Copies the latest sample of every live process into `frame`, the
// record that is written to the log file.
static void
fill_frame(void)
{
  struct acctsys *sys = acct_sys();
  struct hslot *s = acct_slots();
  uint n = 0;

  memset(&frame, 0, sizeof(frame));
  frame.magic = ACCTLOG_FRAME_MAGIC;
  frame.ticks = sys->now.ticks;
  frame.ncpu = sys->now.ncpu;
  frame.nproc = sys->now.nproc;
  frame.idleticks = sys->now.idleticks;
  frame.busy10 = sys->busy10;
  frame.dropped = sys->dropped;
  frame.freemem = sys->now.freemem;

  for(int i = 0; i < MAXTRACK && n < NPROC; i++){
    struct acctlogent *e;
    if(!s[i].used || !s[i].alive)
      continue;
    e = &frame.ent[n++];
    e->pid = s[i].pid;
    e->ppid = s[i].ppid;
    e->starttick = s[i].starttick;
    e->utime = s[i].utime;
    e->stime = s[i].stime;
    e->pct10 = s[i].count ?
      s[i].pct10[(s[i].head + HIST - 1) % HIST] : 0;
    e->mem_kb = (uint)(s[i].mem_now / 1024);
    e->peak_kb = (uint)(s[i].mem_peak / 1024);
    e->nvcsw = s[i].nvcsw;
    e->nivcsw = s[i].nivcsw;
    e->nsyscall = s[i].nsyscall;
    strcpy(e->name, s[i].name);
    e->state = (uchar)s[i].state;
  }
  frame.nents = n;
}

// accd [-i TICKS]: samples every INTERVAL ticks, forever, and appends each
// sample to the rotating log files. Prints nothing.
int
main(int argc, char **argv)
{
  uint interval = 10;
  int fd = -1;
  int file = 0;
  uint frames = 0;

  for(int i = 1; i < argc; i++){
    if(strcmp(argv[i], "-i") == 0 && i + 1 < argc){
      uint v = 0;
      char *p = argv[++i];
      if(*p == '\0')
        exit(1);
      for(; *p; p++){
        if(*p < '0' || *p > '9' || v > 100000)
          exit(1);
        v = v * 10 + (uint)(*p - '0');
      }
      if(v < 1 || v > 1000)
        exit(1);
      interval = v;
    } else {
      exit(1);
    }
  }

  acct_init();

  // A fresh collector starts with fresh files.
  for(int i = 0; i < ACCTLOG_FILES; i++)
    unlink(ACCTLOG_PATH(i));
  fd = open_logfile(0);
  if(fd < 0)
    exit(1);

  // Baseline sample (not written): every stored frame then has a real delta.
  if(acct_sample() < 0)
    exit(1);

  for(;;){
    pause(interval);
    if(acct_sample() < 0)
      exit(1);

    // Rotate before appending to the next file.
    if(frames >= ACCTLOG_FRAMES){
      close(fd);
      file = (file + 1) % ACCTLOG_FILES;
      fd = open_logfile(file);
      if(fd < 0)
        exit(1);
      frames = 0;
    }

    fill_frame();
    if(write(fd, &frame, (int)sizeof(frame)) != (int)sizeof(frame))
      exit(1);
    frames++;
  }
}
