/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File test_xh3kernel.c: The kernel on Xh3edf (EscapementHardXh3edf.c), on the model of
** the unit (xh3edf_model.c).
**
**   test_xh3kernel                 six periodic tasks over 30,000 ticks: each instance
**                                  released at its arrival, ended by its deadline, given
**                                  its argument; none overruns; tasks preempt
**   test_xh3kernel create          what OSCreateTask refuses before the start (after it:
**                                  start)
**   test_xh3kernel start           the start's order: f with the interrupts masked, the
**                                  time stopped at 0, no slot armed and no overrun left;
**                                  then every slot released at 0, the time running, ties
**                                  on
**   test_xh3kernel overrun         a task two and a half times as long as its period:
**                                  each release that finds it running counted, told to
**                                  the hook, and skipped; the counts of each task
**   test_xh3kernel overrunstop     the same without a hook, and with one that answers
**                                  OS_OVERRUN_STOP, and with one that unmasks and stops,
**                                  in a child process: the kernel stops, masked
**   test_xh3kernel slots           built with a unit of fewer slots or more than the
**                                  kernel's (test_xh3kernel_few, _more): the start refuses
**   test_xh3kernel trace <ticks>   the periodic tasks read on the standard input, in the
**                                  lines of test_xh3edf's mode trace less "E" and "S",
**                                  which come with the event-driven tasks; prints who ran
**                                  when for tools/differential.py
**
** The test stands for the port. Its handler of the unit's lines is External below, as
** sw/edf's of escapement-core is: claim while a slot preempts, call the task, and claim
** again once the task has ended; OSEndTask's _OSXh3edfEndTask writes EDFDONE and goes
** back to it by longjmp, as the target's handler takes the stack back. Interrupts are
** taken at each tick unless masked, then the timer's, the overruns, before the unit's
** lines, as the core's MTIP is above Xh3irq's levels. A task takes whole ticks; the tick
** in which it ends is the unit's last before the end, as in test_xh3edf's mode trace, so
** that both give one trace for one set.
*/

#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "Escapement.h"
#include "EscapementXh3edf.h"

#ifdef HOST_COVERAGE
   int __llvm_profile_write_file(void);
#endif
extern unsigned HostTimerInitialised;   /* host_port.c */

static unsigned Failures = 0;

static void Check(const char *what, int ok)
{
  printf("%-58s %s\n", what, ok ? "ok" : "FAILED");
  if (!ok) Failures += 1;
}

static void Fail(const char *what)
{
  printf("FAILED: %s\n", what);
  exit(1);
}

/* ChildExit: A child process ends with _exit, which skips the handler that writes its
** coverage: written first, as test_scheduler does. */
static void ChildExit(int status)
{
  #ifdef HOST_COVERAGE
     (void)__llvm_profile_write_file();
  #endif
  _exit(status);
}

/* The tasks of a run. */
#define MAX_EACH 1024
typedef struct {
  UINT32 Slot, Period, Deadline;
  INT32 Takes;                     /* ticks an instance takes */
  BOOL Each;                       /* or EachTakes, by the number of its release */
  UINT32 Runs, Late, WrongStart, OverrunsSeen;
} RunTask;
static RunTask Tasks[XH3EDF_SLOTS];
static UINT32 NbTasks = 0;
static INT32 EachTakes[XH3EDF_SLOTS][MAX_EACH];

/* The time as the test counts it, in ticks from the start, and the run's end. The unit's
** is Now, or Now - 1 while Due: a task that has spent the tick it ends in ends before
** the unit moves on (Spend, Catch). */
static INT32 Now = 0, Duration = 0;
static BOOL Due = FALSE;
static jmp_buf Stop;
static int Current = -1;           /* the task running, -1 for the idle loop */
static UINT32 Preemptions = 0, Initialized = 0, InitializedMasked = 0, EndsUnmasked = 0;

/* The trace (mode trace): each line "S start length task 0", "E end task", "O time task",
** then "T duration", as test_xh3edf's. */
static FILE *Out = NULL;
static int SegmentTask = -1;
static INT32 SegmentStart = 0;

static void Segment(INT32 end)
{
  if (Out != NULL && end > SegmentStart)
     fprintf(Out, "S %d %d %d 0\n", (int)SegmentStart, (int)(end - SegmentStart),
             SegmentTask);
  SegmentStart = end;
}

/* Spend: The task running takes the tick from Now. */
static void Spend(void)
{
  if (Current != SegmentTask) {
     Segment(Now);
     SegmentTask = Current;
  }
  Now += 1;
  Due = TRUE;
}

static void Interrupts(void);

/* Catch: The unit moves on to Now, if it has not yet, and the interrupts it raises are
** taken; the run stops once its time is out. A task that preempts and ends leaves the
** unit behind again: the task it preempted, or the idle loop, catches up first. */
static void Catch(void)
{
  while (Due) {
     if (Now >= Duration)
        longjmp(Stop, 1);
     Due = FALSE;
     HostXh3edfTick();
     Interrupts();
  }
}

/* The handler of the unit's lines, entered interrupts masked as the core enters a trap.
** Frame is where _OSXh3edfEndTask goes back to, the claim of the level under way. */
static jmp_buf *Frame = NULL;

static void External(void)
{
  jmp_buf frame, *outer = Frame;
  int interrupted = Current;
  HostMasked = 1;
  for (;;) {
     UINT32 slot = HostXh3edfRead(XH3EDF_EDFNEXT);
     if (slot & XH3EDF_NEXT_NONE)
        break;
     if ((HostXh3edfRead(XH3EDF_EDFDONE) & 31) > 1)
        Preemptions += 1;
     Frame = &frame;
     if (setjmp(frame) == 0) {
        Current = (int)slot;
        /* Unmasked, the core takes at once a line the claim left raised: a slot of the
        ** same deadline, ties on, preempts the task before its first instruction. */
        HostMasked = 0;
        Interrupts();
        _OSXh3edfTasks[slot].Entry(_OSXh3edfTasks[slot].Argument);
        Fail("a task returned from its call");
     }
     Current = interrupted;
  }
  Frame = outer;
  HostMasked = 0;                  /* mret, which takes back the interrupted state */
}

/* Interrupts: Taken unless masked, at each tick and when the kernel unmasks them
** (HostUnmaskHook): the timer's first, for the overruns, then the unit's lines. */
static void Interrupts(void)
{
  if (HostMasked)
     return;
  if (HostXh3edfOverrun()) {
     /* The segment under way stops here, as test_xh3edf's does: differential.py takes
     ** a release for skipped where a line shows its task unfinished at that instant. */
     Segment(Now);
     HostMasked = 1;
     _OSXh3edfOverrun();
     HostMasked = 0;
  }
  if (HostXh3edfRequest() >= 0)
     External();
}

/* The port's three functions (EscapementXh3edf.h). */
void _OSXh3edfInitialize(void)
{
  Initialized += 1;
  InitializedMasked += HostMasked != 0;
}

void _OSXh3edfEndTask(void)
{
  if (!HostMasked)
     EndsUnmasked += 1;
  Segment(Now);
  if (Out != NULL)
     fprintf(Out, "E %d %d\n", (int)Now, Current);
  SegmentTask = -2;                /* the next segment is another instance's */
  HostXh3edfWrite(XH3EDF_EDFDONE, 0);
  longjmp(*Frame, 1);
}

void _OSXh3edfIdle(void)
{
  Current = -1;
  for (;;) {
     Catch();
     Spend();
  }
}

/* Work: A task's code: what its instance takes, in ticks, each tick the unit's to take
** interrupts at; then its end. */
static void Work(void *argument)
{
  RunTask *task = argument;
  UINT32 start = HostXh3edfRead(XH3EDF_EDFSTART);
  INT32 left = task->Takes;
  if (task != &Tasks[Current])
     Fail("a task called with another's argument");
  if (start != task->Runs * task->Period)
     task->WrongStart += 1;
  if (task->Each) {
     UINT32 n = start / task->Period;
     if (n < MAX_EACH && EachTakes[task->Slot][n] != 0)
        left = EachTakes[task->Slot][n];
  }
  task->Runs += 1;
  task->OverrunsSeen = OSGetTaskOverruns();
  while (left-- > 0) {
     Catch();
     Spend();
  }
  if ((INT32)(Now - (start + task->Deadline)) > 0)
     task->Late += 1;
  OSEndTask();
}

/* Create: The tasks of Tasks, each in the slot of its index. */
static BOOL Create(void)
{
  UINT32 i;
  for (i = 0; i < NbTasks; i++) {
     Tasks[i].Slot = i;
     if (!OSCreateTask(Work, (UINT16)(Tasks[i].Period >> 30),
                       (INT32)(Tasks[i].Period & 0x3FFFFFFF), (INT32)Tasks[i].Deadline,
                       &Tasks[i]))
        return FALSE;
  }
  return TRUE;
}

/* Run: The kernel started, for duration ticks; FALSE if the start refused. */
static BOOL Run(INT32 duration, void (*f)(void *))
{
  BOOL refused = FALSE;
  Duration = duration;
  HostUnmaskHook = Interrupts;
  if (setjmp(Stop) == 0)
     refused = !OSStartMultitasking(f, NULL);
  HostUnmaskHook = NULL;
  Segment(Now);
  if (Out != NULL && !refused)
     fprintf(Out, "T %d\n", (int)Duration);
  return !refused;
}

static UINT32 Ends(void)
{
  UINT32 i, n = 0;
  for (i = 0; i < NbTasks; i++)
     n += Tasks[i].Late + Tasks[i].WrongStart;
  return n;
}


/* TestSchedule: Six periodic tasks, a utilisation of 0.735 and a density of 0.89, the
** deadlines of three shorter than their periods. */
static void TestSchedule(void)
{
  static const struct { UINT32 Period, Deadline; INT32 Takes; } set[] = {
     {20, 20, 4}, {50, 30, 8}, {100, 100, 15}, {250, 200, 25}, {400, 300, 30}, {1000, 1000, 50},
  };
  UINT32 i, runs = 0, want = 0, overruns = 0;
  printf("six periodic tasks over 30,000 ticks\n\n");
  NbTasks = sizeof set / sizeof set[0];
  for (i = 0; i < NbTasks; i++) {
     Tasks[i].Period = set[i].Period;
     Tasks[i].Deadline = set[i].Deadline;
     Tasks[i].Takes = set[i].Takes;
  }
  Check("  each task created", Create());
  Check("  the kernel started", Run(30000, NULL));
  for (i = 0; i < NbTasks; i++) {
     runs += Tasks[i].Runs;
     /* The instances released before the end, the last of which may not have started. */
     want += (30000 + Tasks[i].Period - 1) / Tasks[i].Period;
     overruns += Tasks[i].OverrunsSeen;
  }
  Check("  each instance started at its release, ended by its deadline", Ends() == 0);
  Check("  each task released as often as its period calls for",
        runs <= want && runs + NbTasks >= want);
  Check("  no overrun, none counted", OSGetOverruns() == 0 && overruns == 0);
  Check("  tasks preempted others", Preemptions > 0);
  Check("  each instance ended with the interrupts masked", EndsUnmasked == 0);
  Check("  the idle loop asks for no task's overruns", OSGetTaskOverruns() == 0);
}

/* TestCreate: The bounds of OSCreateTask, and the slots. */
static void Nothing(void *argument)
{
  (void)argument;
  OSEndTask();
}

static BOOL CreatedAfterStart = TRUE;
static void CreateInside(void *argument)
{
  (void)argument;
  CreatedAfterStart = OSCreateTask(Nothing, 0, 10, 10, NULL);
  OSEndTask();
}

static void TestCreate(void)
{
  UINT32 i;
  BOOL all = TRUE;
  printf("what OSCreateTask refuses\n\n");
  Check("  a period of 2^31 ticks or more", !OSCreateTask(Nothing, 2, 0, 10, NULL) &&
                                            !OSCreateTask(Nothing, 0xFFFF, 0, 10, NULL));
  Check("  a remainder below 0 or of 2^30", !OSCreateTask(Nothing, 0, -1, 10, NULL) &&
                                            !OSCreateTask(Nothing, 1, 0x40000000, 10, NULL));
  Check("  a deadline of 0, below 0, or of 2^30",
        !OSCreateTask(Nothing, 0, 10, 0, NULL) && !OSCreateTask(Nothing, 0, 10, -1, NULL) &&
        !OSCreateTask(Nothing, 1, 0, 0x40000000, NULL));
  Check("  a deadline beyond the period", !OSCreateTask(Nothing, 0, 10, 11, NULL) &&
                                          !OSCreateTask(Nothing, 0, 0, 1, NULL));
  Check("  a period of 2^31 - 1, a deadline of 2^30 - 1 taken",
        OSCreateTask(Nothing, 1, 0x3FFFFFFF, 0x3FFFFFFF, NULL));
  Check("  a period of 2^30, a deadline of 1 taken", OSCreateTask(Nothing, 1, 0, 1, NULL));
  Check("  a deadline equal to the period taken", OSCreateTask(Nothing, 0, 10, 10, NULL));
  for (i = 3; i < XH3EDF_SLOTS; i++)
     all = all && OSCreateTask(Nothing, 0, 1000, 1000, NULL);
  Check("  every slot taken", all);
  Check("  one more than the slots", !OSCreateTask(Nothing, 0, 1000, 1000, NULL));
}

/* TestStart: What f finds, then what the unit holds once started, on a unit that an image
** before this one left running at 779, slots 0, 1 and 3 armed, their arrivals not come,
** and slot 4 armed, its overrun set, its instance ended: the time, the arrivals and the
** overruns are the start's. f creates the task of slot 3, which must find it disarmed
** too. A task of the set tries to create another, a slot being free: refused once the
** kernel runs. */
static UINT32 Seen[10];
static void BeforeStart(void *argument)
{
  UINT32 slot;
  (void)argument;
  Seen[0] = HostMasked;
  Seen[1] = Initialized == 1 && InitializedMasked == 1;
  Seen[2] = HostTimerInitialised;
  Seen[3] = HostXh3edfRead(XH3EDF_EDFTIME);
  Seen[4] = HostXh3edfRead(XH3EDF_EDFCTRL);
  Seen[5] = 0;                     /* the slots left armed, every one of the unit */
  for (slot = 0; slot < HOST_XH3EDF_SLOTS; slot++) {
     HostXh3edfWrite(XH3EDF_EDFSEL, slot);
     Seen[5] += (HostXh3edfRead(XH3EDF_EDFCFG) & XH3EDF_CFG_PERIODIC) != 0;
  }
  if (OSCreateTask(Nothing, 0, 1000, 1000, NULL)) {
     HostXh3edfWrite(XH3EDF_EDFSEL, 3);
     Seen[9] = HostXh3edfRead(XH3EDF_EDFCFG) == 0;
  }
  Seen[6] = Tasks[0].Runs + Tasks[1].Runs;
  HostXh3edfTick();                /* the time stopped: it moves not */
  Seen[7] = HostXh3edfRead(XH3EDF_EDFTIME);
}

/* GoOn: The overrun hook that goes on, counting its calls. */
static UINT32 HookCalls = 0, HookWrong = 0, HookMasked = 0;
static UINT8 GoOn(void *argument)
{
  HookCalls += 1;
  HookWrong += argument != &Tasks[1];
  HookMasked += HostMasked != 0;
  if (Out != NULL)
     fprintf(Out, "O %d %u\n", (int)Now, (unsigned)((RunTask *)argument)->Slot);
  return OS_OVERRUN_CONTINUE;
}

static void TestStart(void)
{
  printf("the start\n\n");
  NbTasks = 2;
  Tasks[0].Period = 10; Tasks[0].Deadline = 10; Tasks[0].Takes = 2;
  Tasks[1].Period = 30; Tasks[1].Deadline = 5; Tasks[1].Takes = 1;
  Check("  two tasks created", Create() && OSCreateTask(CreateInside, 0, 1000, 1000, NULL));
  HostXh3edfWrite(XH3EDF_EDFCTRL, XH3EDF_CTRL_ENABLE);
  HostXh3edfWrite(XH3EDF_EDFTIME, 777);
  HostXh3edfWrite(XH3EDF_EDFSEL, 0);
  HostXh3edfWrite(XH3EDF_EDFARR, 4000);   /* armed, its arrival not come */
  HostXh3edfWrite(XH3EDF_EDFCFG, XH3EDF_CFG_PERIODIC);
  HostXh3edfWrite(XH3EDF_EDFSEL, 1);
  HostXh3edfWrite(XH3EDF_EDFARR, 5000);   /* armed, its arrival not come */
  HostXh3edfWrite(XH3EDF_EDFCFG, XH3EDF_CFG_PERIODIC);
  HostXh3edfWrite(XH3EDF_EDFSEL, 3);      /* the slot f's task will take */
  HostXh3edfWrite(XH3EDF_EDFARR, 6000);
  HostXh3edfWrite(XH3EDF_EDFCFG, XH3EDF_CFG_PERIODIC);
  HostXh3edfWrite(XH3EDF_EDFSEL, 4);      /* an overrun left: released, then again */
  HostXh3edfWrite(XH3EDF_EDFPER, 1);
  HostXh3edfWrite(XH3EDF_EDFDL, 1);
  HostXh3edfWrite(XH3EDF_EDFARR, 778);
  HostXh3edfWrite(XH3EDF_EDFCFG, XH3EDF_CFG_PERIODIC);
  HostXh3edfTick();
  HostXh3edfTick();
  Check("  an overrun left in a slot no task has",
        HostXh3edfRead(XH3EDF_EDFNEXT) == 4 && HostXh3edfOverrun());
  HostXh3edfWrite(XH3EDF_EDFDONE, 0);     /* ended: only the bit stays */
  OSSetOverrunHook(GoOn);
  Check("  the kernel started", Run(100, BeforeStart));
  Check("  f runs with the interrupts masked", Seen[0] == 1);
  Check("  after the unit's lines are set, masked, once", Seen[1]);
  Check("  after the timer of the timer events", Seen[2] == 1);
  Check("  the time at 0 and stopped", Seen[3] == 0 && Seen[4] == 0 && Seen[7] == 0);
  Check("  no slot armed yet", Seen[5] == 0);
  Check("  a task created by f, its slot disarmed", Seen[9] == 1);
  Check("  no task run before f returns", Seen[6] == 0);
  Check("  then the time runs, ties preempting",
        HostXh3edfRead(XH3EDF_EDFCTRL) == (XH3EDF_CTRL_ENABLE | XH3EDF_CTRL_TIES));
  Check("  each task released at 0 and at each period after",
        Ends() == 0 && Tasks[0].Runs == 10 && Tasks[1].Runs == 4);
  Check("  a creation once the kernel runs", !CreatedAfterStart);
  Check("  the overrun left cleared, not counted",
        OSGetOverruns() == 0 && HookCalls == 0);
}

/* The task that overruns in slot 1, so that the kernel finds the bit of slot 0 clear. */
static void OverrunSet(void)
{
  NbTasks = 2;
  Tasks[0].Period = 100; Tasks[0].Deadline = 100; Tasks[0].Takes = 1;
  Tasks[1].Period = 10; Tasks[1].Deadline = 10; Tasks[1].Takes = 25;
}

/* TestOverrun: A task two and a half times as long as its period, the hook going on.
** The task of period 10 takes 25: each instance meets two releases, both counted and
** skipped, and starts at the third. */
static void TestOverrun(void)
{
  printf("a task two and a half times as long as its period\n\n");
  OverrunSet();
  Check("  two tasks created", Create());
  OSSetOverrunHook(GoOn);
  Check("  the kernel started", Run(300, NULL));
  /* Released at 0, 30, ..., 270: ten instances, each running 25 ticks, through the two
  ** releases that come 10 and 20 ticks after its own, both skipped. */
  Check("  the task released at every third period", Tasks[1].Runs == 10);
  Check("  each release that found it running counted", OSGetOverruns() == 20);
  Check("  and told to the hook, interrupts masked, with its argument",
        HookCalls == 20 && HookWrong == 0 && HookMasked == 20);
  Check("  the task's count, read as it starts", Tasks[1].OverrunsSeen == 18);
  Check("  none counted to the other", Tasks[0].Runs == 3 && Tasks[0].OverrunsSeen == 0);
}

/* TestOverrunStop: The same set without a hook, then with one that stops: the kernel
** loops, interrupts masked, until the child's alarm ends it with a code that tells. */
#define STOPPED_AT_OVERRUN 42
static volatile BOOL StopHookRan = FALSE;
static void StoppedAtOverrun(int signal)
{
  (void)signal;
  ChildExit(STOPPED_AT_OVERRUN + (StopHookRan ? 1 : 0) + (HostMasked ? 2 : 0));
}

static UINT8 StopOnOverrun(void *argument)
{
  StopHookRan = argument == &Tasks[1];
  return OS_OVERRUN_STOP;
}

/* A hook may unmask the interrupts: the stop masks them again. */
static UINT8 UnmaskAndStop(void *argument)
{
  HostMasked = 0;
  return StopOnOverrun(argument);
}

static void OverrunStopsIn(UINT8 (*hook)(void *), const char *label)
{
  int status;
  pid_t child = fork();
  if (child < 0) {
     Check("  fork", FALSE);
     return;
  }
  if (child == 0) {
     FILE *quiet = freopen("/dev/null", "w", stdout);
     (void)quiet;
     signal(SIGALRM, StoppedAtOverrun);
     alarm(2);
     OverrunSet();
     (void)Create();
     OSSetOverrunHook(hook);
     Run(300, NULL);
     ChildExit(0);                       /* ran to the end: the kernel did not stop */
  }
  waitpid(child, &status, 0);
  Check(label, WIFEXITED(status) &&
               WEXITSTATUS(status) == STOPPED_AT_OVERRUN + (hook != NULL ? 1 : 0) + 2);
}

static void TestOverrunStop(void)
{
  printf("the same, the hook stopping the system or no hook\n\n");
  OverrunStopsIn(NULL, "  without a hook, the kernel stops at the overrun, masked");
  OverrunStopsIn(StopOnOverrun, "  the hook told of it answers OS_OVERRUN_STOP: it stops");
  OverrunStopsIn(UnmaskAndStop, "  the same from a hook that unmasked: masked again");
}

/* TestSlots: Built with a unit whose slots are not the kernel's. */
static void TestSlots(void)
{
  printf("a unit of %d slots under a kernel of %d\n\n", HOST_XH3EDF_SLOTS, XH3EDF_SLOTS);
  NbTasks = 1;
  Tasks[0].Period = 10; Tasks[0].Deadline = 10; Tasks[0].Takes = 1;
  Check("  the task created", Create());
  Check("  the start refuses", !Run(100, NULL));
  Check("  and runs no task", Tasks[0].Runs == 0);
}

/* TestTrace: The mode trace. "H": overruns go on, the hook telling each; without it an
** overrun fails the run. */
static UINT8 Unexpected(void *argument)
{
  (void)argument;
  printf("FAILED: t=%d: an overrun\n", (int)Now);
  exit(1);
}

static void TestTrace(FILE *in, INT32 duration)
{
  char kind[2];
  long a, b, c, d;
  OSSetOverrunHook(Unexpected);
  while (fscanf(in, "%1s", kind) == 1) {
     if (kind[0] == 'P' && NbTasks == XH3EDF_SLOTS)
        Fail("more tasks than slots");
     if (kind[0] == 'P' && fscanf(in, "%ld %ld %ld %ld", &a, &b, &c, &d) == 4 && b > 0) {
        RunTask *task = &Tasks[NbTasks++];
        task->Period = (UINT32)b;
        task->Deadline = (UINT32)c;
        task->Takes = (INT32)d;
     }
     else if (kind[0] == 'D' && fscanf(in, "%ld %ld %ld", &a, &b, &c) == 3 && a >= 0 &&
              a < (long)NbTasks && b >= 0 && b < MAX_EACH && c > 0) {
        EachTakes[a][b] = (INT32)c;
        Tasks[a].Each = TRUE;
     }
     else if (kind[0] == 'H')
        OSSetOverrunHook(GoOn);
     else {
        printf("FAILED: a line not understood, at \"%s\"\n", kind);
        exit(1);
     }
  }
  if (!Create())
     Fail("a task refused");
  Out = stdout;
  if (!Run(duration, NULL))
     Fail("the start refused");
}

/* A kernel that loops would hold the run for ever. */
static void Timeout(int signal)
{
  static const char message[] = "\nFAILED: the kernel did not return within 10 s\n";
  (void)signal;
  (void)!write(STDOUT_FILENO, message, sizeof message - 1);
  _exit(1);
}

int main(int argc, char *argv[])
{
  setvbuf(stdout, NULL, _IOLBF, 0);
  signal(SIGALRM, Timeout);
  alarm(10);
  HostXh3edfReset();
  if (argc > 2 && strcmp(argv[1], "trace") == 0) {
     if (argc > 3 && strtol(argv[3], NULL, 10) != 0)
        Fail("a phase: the kernel starts its unit's time at 0");
     TestTrace(stdin, (INT32)strtol(argv[2], NULL, 10));
     return 0;
  }
  else if (argc > 1 && strcmp(argv[1], "create") == 0)
     TestCreate();
  else if (argc > 1 && strcmp(argv[1], "start") == 0)
     TestStart();
  else if (argc > 1 && strcmp(argv[1], "overrun") == 0)
     TestOverrun();
  else if (argc > 1 && strcmp(argv[1], "overrunstop") == 0)
     TestOverrunStop();
  else if (argc > 1 && strcmp(argv[1], "slots") == 0)
     TestSlots();
  else if (argc > 1) {
     printf("FAILED: \"%s\" is no mode of this test, or lacks its argument\n", argv[1]);
     return 1;
  }
  else
     TestSchedule();
  printf("\n%s\n", Failures ? "FAILURES" : "all checks passed");
  return Failures ? 1 : 0;
}
