// uifeed: stream accounting data to the dashboard (ui/server.py).
//
//   $ uifeed [INTERVAL_TICKS] &
//
// Takes one acct_sample() per interval and prints it in a form a program can
// read. The numbers come from the real system calls and from acctlib, so the
// dashboard shows what our kernel and sampler produce; it computes nothing.
//
// One frame:
//   ~S,ticks,ncpu,nproc,freemem,idleticks,busy10,dropped*CK
//   ~P,pid,ppid,state,pct10,utime,stime,mem,peak,nsched,nvcsw,nivcsw,nsyscall,start,name*CK
//   ~X,seq,pid,ppid,start,end,utime,stime,peak,nvcsw,nivcsw,xstate,name*CK
//   ~E,ticks,number_of_P_lines*CK
// CK is the sum of the bytes between ~ and *, modulo 256, in hex. The console
// is shared with the shell, so lines can get mixed; the reader drops any line
// whose checksum is wrong.

#include "kernel/types.h"
#include "kernel/pstat.h"
#include "user/user.h"
#include "user/acctlib.h"

static char line[256];
static int len;
static struct acctrec recs[32];

// Adds one character to the line being built.
static void
put_char(char c)
{
  if(len < (int)sizeof(line) - 5)
    line[len++] = c;
}

// Adds a comma and a number to the line.
static void
put_num(uint64 v)
{
  char d[20];
  int n = 0;

  do {
    d[n++] = '0' + v % 10;
    v /= 10;
  } while(v);
  put_char(',');
  while(n > 0)
    put_char(d[--n]);
}

// Like put_num(), but allows negative numbers.
static void
put_int(int v)
{
  if(v >= 0){
    put_num(v);
    return;
  }
  // Exit status can be negative: write the sign after the comma.
  put_num((uint64)(-(long)v));
  int i = len;
  while(line[i - 1] != ',')
    i--;
  for(int j = len; j > i; j--)
    line[j] = line[j - 1];
  line[i] = '-';
  len++;
}

// Adds a comma and a process name. Characters the dashboard uses as
// markers are replaced with '?'.
static void
put_name(const char *s)
{
  put_char(',');
  for(int i = 0; i < 16 && s[i]; i++){
    char c = s[i];
    put_char(c == ',' || c == '*' || c == '~' || c < ' ' ? '?' : c);
  }
}

// Starts a new line of the given type: S (machine), P (process),
// X (exit record) or E (end of sample).
static void
begin(char type)
{
  len = 0;
  line[len++] = '~';
  line[len++] = type;
}

// Ends the line with a checksum, so the dashboard can spot damaged
// lines, and prints it.
static void
finish(void)
{
  static const char hex[] = "0123456789ABCDEF";
  uint sum = 0;

  for(int i = 1; i < len; i++)
    sum += (uchar)line[i];
  line[len++] = '*';
  line[len++] = hex[(sum >> 4) & 15];
  line[len++] = hex[sum & 15];
  line[len++] = '\n';
  write(1, line, len);
}

// Print exit records with seq > since. Returns the last seq seen.
static uint
send_exits(uint since)
{
  int n;

  while((n = getacct(recs, 32, since)) > 0){
    for(int i = 0; i < n; i++){
      struct acctrec *r = &recs[i];
      begin('X');
      put_num(r->seq);
      put_num(r->pid);
      put_num(r->ppid);
      put_num(r->starttick);
      put_num(r->endtick);
      put_num(r->utime);
      put_num(r->stime);
      put_num(r->maxsz);
      put_num(r->nvcsw);
      put_num(r->nivcsw);
      put_int(r->xstate);
      put_name(r->name);
      finish();
      since = r->seq;
    }
  }
  return since;
}

// Sends one P line per live process. Returns how many were sent.
static int
send_procs(void)
{
  struct hslot *s = acct_slots();
  int n = 0;

  for(int i = 0; i < MAXTRACK; i++, s++){
    if(!s->used || !s->alive)
      continue;
    begin('P');
    put_num(s->pid);
    put_num(s->ppid);
    put_num(s->state);
    put_num(s->count ? s->pct10[(s->head + HIST - 1) % HIST] : 0);
    put_num(s->utime);
    put_num(s->stime);
    put_num(s->mem_now);
    put_num(s->mem_peak);
    put_num(s->nsched_total);
    put_num(s->nvcsw);
    put_num(s->nivcsw);
    put_num(s->nsyscall);
    put_num(s->starttick);
    put_name(s->name);
    finish();
    n++;
  }
  return n;
}

// uifeed [INTERVAL]: samples forever and prints each sample for the
// dashboard.
int
main(int argc, char **argv)
{
  // Exec names a process after its file, so each workload gets a file name.
  static char *names[] = { "hog", "sleepy", "grower", "spawner", "pingpong", "caller" };
  int interval = argc > 1 ? atoi(argv[1]) : 5;
  uint sent = 0, sent_before = 0;

  if(interval < 1 || interval > 100){
    fprintf(2, "usage: uifeed [interval in ticks, 1-100]\n");
    exit(1);
  }
  for(int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
    link("uiload", names[i]);       // fails harmlessly if it exists

  acct_init();
  for(;;){
    if(acct_sample() < 0)
      exit(1);
    struct acctsys *sys = acct_sys();
    begin('S');
    put_num(sys->now.ticks);
    put_num(sys->now.ncpu);
    put_num(sys->now.nproc);
    put_num(sys->now.freemem);
    put_num(sys->now.idleticks);
    put_num(sys->busy10);
    put_num(sys->dropped);
    finish();

    int n = send_procs();

    // Send every exit record in two frames, in case one copy is garbled.
    uint last = send_exits(sent_before);
    sent_before = sent;
    sent = last;

    begin('E');
    put_num(sys->now.ticks);
    put_num(n);
    finish();
    pause(interval);
  }
}
