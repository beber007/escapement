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
**   test_xh3kernel budget          the overruns of a budget an image before left:
**                                  cleared by the handler, counted nowhere (#217)
**   test_xh3kernel budgets         built with ESCAPEMENT_BUDGET
**                                  (test_xh3kernel_budget): the budgets, their hook
**                                  and the cycles counted
**   test_xh3kernel budgetstop      the same build: without a hook the task goes on; one
**                                  that answers OS_OVERRUN_STOP stops the kernel
**   test_xh3kernel budgetcore      the same build: a budget given from core 1, where
**                                  DEBUG_MODE stops
**   test_xh3kernel budgetlive      the same build: a task of the pool past its budget
**                                  and its period, its slot given to another
**   test_xh3kernel budgetboth      the same build: two budgets run past at once, one of
**                                  a task of the pool deleted
**   test_xh3kernel budgetgone      the same build: a task of the pool past its budget
**                                  once deleted, which nothing counts; and, as
**                                  budgetgonelong, past its next arrival too
**   test_xh3kernel user            built with ESCAPEMENT_UMODE too
**                                  (test_xh3kernel_user): a user task ended by its
**                                  budget, there and as another task runs; a fault
**   test_xh3kernel userover        the same, the other task of user mode too
**   test_xh3kernel userquiet       the user task past its budget, without a hook
**   test_xh3kernel lead            built with ESCAPEMENT_LEAD (test_xh3kernel_lead):
**                                  periodic tasks released early, each started at its
**                                  arrival, never before
**   test_xh3kernel leadshort       the same build: the shortest period taken
**   test_xh3kernel leaddeleted     the same build: a task of the pool deleted once
**                                  released, before its claim
**   test_xh3kernel leadwait        the same, in the handler's wait for its arrival
**   test_xh3kernel dm              built with deadline-monotonic scheduling
**                                  (test_xh3kernel_dm): the shorter deadline first,
**                                  though the other's instance is due earlier
**   test_xh3kernel dmties          the same build: of equal deadlines, the task created
**                                  first, which preempts the others
**   test_xh3kernel dmevents        the same build: the deadline of an event-driven task
**                                  its release plus its workload, from a signal of f on
**   test_xh3kernel dmunit          the same build on a unit without these priorities:
**                                  the start refuses
**   test_xh3kernel firm            built with ESCAPEMENT_FIRM (test_xh3kernel_firm,
**                                  _firm_dm): what the creations refuse
**   test_xh3kernel firmstart       the same: first arrivals put off, and the number each
**                                  instance reads, tests dropping some between
**   test_xh3kernel firmevents <n>  the same: an optional instance that the event-driven
**                                  tasks leave just the time for, or a tick too little
**   test_xh3kernel firmduring <n>  the same: n ticks pass in each test; a mandatory task
**                                  that comes meanwhile runs at once, an instance
**                                  replaced is not admitted
**   test_xh3kernel firmtime        the same: the time of a test itself, and of a task that
**                                  preempts it, leave an instance too little
**   test_xh3kernel firmchoice <n>  the same: another instance waits, or the one chosen is
**                                  replaced, while a test chooses (0 to 2)
**   test_xh3kernel firmread        the same: an arrival between two reads of its slot
**   test_xh3kernel firmheavy <n>   the same: declared executions whose sum passes 2^30
**   test_xh3kernel firmlast        the same: one tick left, which the event-driven task's
**                                  share, or its instance, takes
**   test_xh3kernel firmsums <n>    the same: n sets drawn at random, the first test of each
**                                  against a sum of this file's own, at the longest
**                                  execution it admits and a tick past it
**   test_xh3kernel firmwrap        the same: instances dropped over more than 2^32 ticks
**   test_xh3kernel slots           built with a unit of fewer slots or more than the
**                                  kernel's (test_xh3kernel_few, _more): the start refuses
**   test_xh3kernel events          event-driven tasks beside periodic ones over 30,000
**                                  ticks: one woken by a periodic task, one by the start's
**                                  f then by itself, two that share an event, one by a
**                                  slot buffer filling up; each deadline the server's,
**                                  or, in test_xh3kernel_dm, the release's
**   test_xh3kernel signals         a few signals at chosen instants, from f, from a task
**                                  and from an interrupt: each release and its deadline
**                                  as the unit holds them; a signal no task waits for
**                                  kept once, the next lost; what f may create
**   test_xh3kernel turns           three tasks on one event take turns, memory filled
**                                  with counts
**   test_xh3kernel suspend         a suspension with a signal pending and one without,
**                                  beside a periodic task that overruns: no overrun
**                                  counted to the event-driven task
**   test_xh3kernel createevents    what OSCreateSynchronousTask refuses, a refused call
**                                  changing nothing, and the start when memory runs out
**   test_xh3kernel buffers         the 3- and 4-slot buffers: a writer task waking its
**                                  reader
**   test_xh3kernel fifo            the FIFO queue: a producer task and its consumer,
**                                  which preempts it between two nodes
**   test_xh3kernel core            a signal from core 1, in a child process: DEBUG_MODE
**                                  stops the kernel, the task left waiting
**   test_xh3kernel trace <ticks>   the tasks read on the standard input, in the lines of
**                                  test_xh3edf's mode trace, the signals ("S") sent by a
**                                  device's interrupt; prints who ran when for
**                                  tools/differential.py
**
** The test stands for the port. Its handler of the unit's lines is External below, as
** sw/edf's of escapement-core is: claim while a slot preempts, call the task, and claim
** again once the task has ended; the _OSXh3edfEndTask of OSEndTask and of
** OSSuspendSynchronousTask writes EDFDONE and goes back to it by longjmp, as the
** target's handler takes the stack back. Interrupts are taken at each tick unless
** masked, then the timer's, the overruns, before the unit's lines, as the core's MTIP
** is above Xh3irq's levels; a mode's Device, the handler of a device's interrupt,
** between the two. A task takes whole ticks; the tick in which it ends is the unit's
** last before the end, as in test_xh3edf's mode trace, so that both give one trace for
** one set.
*/

#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "Escapement.h"
#include "EscapementXh3edf.h"
#include "watchdog.h"

#ifdef HOST_COVERAGE
   int __llvm_profile_write_file(void);
#endif
extern unsigned HostTimerInitialised;   /* host_port.c */

/* Under ESCAPEMENT_FIRM (test_xh3kernel_firm and _firm_dm) the kernel takes the soft
** kernel's API: the tasks of the other modes are then mandatory ones of no declared
** execution. The modes firm* call the functions themselves, their names in brackets. */
#ifdef ESCAPEMENT_FIRM
   #define OSCreateTask(task,cycles,offset,deadline,argument) \
              OSCreateTask(task,0,cycles,offset,deadline,1,1,0,argument)
   #define OSCreateSynchronousTask(task,workLoad,event,argument) \
              OSCreateSynchronousTask(task,0,workLoad,0,event,argument)
#endif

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
  INT32 Wcet;                      /* an (m,k)-firm task's, with its M and K, else 0 */
  UINT8 M, K;
  void *Event;                     /* an event-driven task's, its workload in Deadline */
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

/* Spend: The task running takes the tick from Now, whose cycles the unit counts for it.
** BudgetsRaised: the ticks that left a budget's overrun set. */
static UINT32 BudgetsRaised = 0;
static void Spend(void)
{
  if (Current != SegmentTask) {
     Segment(Now);
     SegmentTask = Current;
  }
  if (Current >= 0) {
     HostXh3edfCharge(XH3EDF_TICK_CYCLES);
     BudgetsRaised += HostXh3edfRead(XH3EDF_EDFOVR) >> 16 != 0;
  }
  Now += 1;
  Due = TRUE;
}

static void Interrupts(void);

/* InUser: Whether the core is in user mode (ESCAPEMENT_UMODE), in a task of that mode
** and not in a device's handler over it, Handling. CutEnded: the instances the port's
** handler ends as it goes back to them (_OSXh3edfCut), which BackToUser does. */
#ifdef ESCAPEMENT_UMODE
void *_OSXh3edfUserTop = NULL;   /* the port's */
   static UINT32 CutEnded = 0;
   static BOOL Handling = FALSE;
   static BOOL InUser(void)
   {
     return !Handling && Current >= 0 &&
            ((UINTPTR)_OSXh3edfTasks[Current].Entry & 1) != 0;
   }
   static void BackToUser(void)
   {
     if (InUser() && (_OSXh3edfCut & 1u << Current) != 0) {
        _OSXh3edfCut &= ~(1u << Current);
        CutEnded += 1;
        HostMasked = 1;
        _OSXh3edfEndTask();
     }
   }
#endif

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
** Frame is where _OSXh3edfEndTask goes back to, the claim of the level under way.
** MretCycles: what the unit counts for the task interrupted, from the mret to the
** interrupt that waits for it, taken there at once; 0 but in the mode budgetboth. */
static jmp_buf *Frame = NULL;
#ifdef ESCAPEMENT_LEAD
   static UINT32 LeadWaited = 0;      /* the ticks spent in the handler's wait */
#endif
static UINT32 MretCycles = 0;

/* Admission: The handler of the unit's last line, below all others: what the kernel
** unmasks the interrupts for takes them above it, and not the line again. The unit is at
** the instant Now: an end still Due leaves it a tick behind, which the test would take
** for a tick more. TestTicks: the ticks each test takes, the idle loop's for the trace,
** when it unmasks for the TicksAt-th time: with one slot waiting, 1 is during the choice
** and 2 once the trial is open. TicksOnce: the first test alone takes them. */
#ifdef ESCAPEMENT_FIRM
   static BOOL Admitting = FALSE, Ticking = FALSE;
   static INT32 TestTicks = 0, TicksLeft = 0;
   static UINT32 TicksAt = 2, Unmasked = 0;
   static BOOL TicksOnce = FALSE;
   static UINT32 MaskedDeadlines = 0;     /* read since the last time the test unmasked */
   static UINT32 Tests = 0, Opened = 0;   /* and the times they unmask */
   static void Interrupts(void);
   /* The unit selects one slot for all: an interrupt that selects another, as a handler
   ** of the kernel's other options does, must not come before the slot is read. */
   static UINT32 ReadArrives = 0;    /* the register whose masked read a tick precedes */
   static void AdmissionRead(UINT32 csr)
   {
     if (!Admitting || Ticking)
        return;
     if ((csr == XH3EDF_EDFARR || csr == XH3EDF_EDFMK || csr == XH3EDF_EDFABS) &&
         !HostMasked)
        Fail("a slot read unmasked in a test");
     if (csr == XH3EDF_EDFABS && ++MaskedDeadlines > 1)
        Fail("a test that masks the interrupts for more than one slot");
     if (csr == ReadArrives && HostMasked) {
        ReadArrives = 0;
        Spend();
        Due = FALSE;
        HostXh3edfTick();
     }
   }
   static void (*TestHook)(BOOL before) = NULL;
   static void Admission(void)
   {
     HostXh3edfReadHook = AdmissionRead;
     while (!Admitting && !Due && HostXh3edfAdmission()) {
        Admitting = TRUE;
        Tests += 1;
        TicksLeft = TicksOnce && Tests > 1 ? 0 : TestTicks;
        Unmasked = MaskedDeadlines = 0;
        Segment(Now);              /* differential.py decides where a line starts */
        if (TestHook != NULL)
           TestHook(TRUE);
        _OSXh3edfAdmit();
        if (!HostMasked)
           Fail("a test of an optional instance ends unmasked");
        if (TestHook != NULL)
           TestHook(FALSE);
        Admitting = FALSE;
        HostMasked = 0;            /* mret: an instance admitted takes its trap */
        Interrupts();
     }
   }
#endif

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
        #ifdef ESCAPEMENT_LEAD
           UINT32 start = HostXh3edfRead(XH3EDF_EDFSTART);
        #endif
        Current = (int)slot;
        /* Unmasked, the core takes at once a line the claim left raised: a slot of the
        ** same deadline, ties on, preempts the task before its first instruction. */
        HostMasked = 0;
        Interrupts();
        #ifdef ESCAPEMENT_LEAD
           /* The wait of the port's handler for the arrival, at most the lead. */
           for (;;) {
              Catch();
              if (start - HostXh3edfRead(XH3EDF_EDFTIME) - 1 >= ESCAPEMENT_LEAD)
                 break;
              LeadWaited += 1;
              Spend();
           }
        #endif
        #ifdef ESCAPEMENT_UMODE
           if (InUser()) {
              ((void (*)(void *))((UINTPTR)_OSXh3edfTasks[slot].Entry & ~(UINTPTR)1))
                 (_OSXh3edfTasks[slot].Argument);
              HostMasked = 1;       /* its return is a trap, and its end */
              _OSXh3edfEndTask();
           }
        #endif
        _OSXh3edfTasks[slot].Entry(_OSXh3edfTasks[slot].Argument);
        Fail("a task returned from its call");
     }
     Current = interrupted;
  }
  Frame = outer;
  #ifdef ESCAPEMENT_UMODE
     BackToUser();
  #endif
  HostMasked = 0;                  /* mret, which takes back the interrupted state */
  HostXh3edfCharge(MretCycles);
}

/* Device: A mode's handler of a device's interrupt, which the port gives a priority
** above the unit's lines (EscapementXh3edf.h): called masked, wherever interrupts are
** taken, it says itself whether its time has come. */
static void (*Device)(void) = NULL;

/* Interrupts: Taken unless masked, at each tick and when the kernel unmasks them
** (HostUnmaskHook): the timer's first, for the overruns, then a device's, then the
** unit's lines. */
static void Interrupts(void)
{
  if (HostMasked)
     return;
  #ifdef ESCAPEMENT_FIRM
     if (Admitting && !Ticking) {
        Ticking = TRUE;
        Opened += 1;
        Unmasked += 1;
        MaskedDeadlines = 0;
        for (; Unmasked >= TicksAt && TicksLeft > 0; TicksLeft -= 1) {
           Spend();
           Catch();
        }
        Ticking = FALSE;
     }
  #endif
  if (HostXh3edfOverrun()) {
     /* The segment under way stops here, as test_xh3edf's does: differential.py takes
     ** a release for skipped where a line shows its task unfinished at that instant. */
     Segment(Now);
     HostMasked = 1;
     #ifdef ESCAPEMENT_UMODE
        if (_OSXh3edfOverrun(InUser()))
           _OSXh3edfEndTask();
     #else
        _OSXh3edfOverrun();
     #endif
     HostMasked = 0;
  }
  if (Device != NULL) {
     HostMasked = 1;
     Device();
     HostMasked = 0;
  }
  if (HostXh3edfRequest() >= 0)
     External();
  #ifdef ESCAPEMENT_FIRM
     Admission();
  #endif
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
  if (task->K == 0 ? start != task->Runs * task->Period : start % task->Period != 0)
     task->WrongStart += 1;
  #ifdef ESCAPEMENT_FIRM
     if (task->K != 0 && OSGetTaskInstance() != start / task->Period % task->K)
        Fail("an instance told another's number");
  #endif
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

/* EventWork: The code of an event-driven task of the mode trace: what it takes, then
** its suspension. */
static void EventWork(void *argument)
{
  RunTask *task = argument;
  INT32 left = task->Takes;
  if (task != &Tasks[Current])
     Fail("a task called with another's argument");
  task->Runs += 1;
  while (left-- > 0) {
     Catch();
     Spend();
  }
  OSSuspendSynchronousTask();
}

/* Create: The tasks of Tasks, each in the slot of its index. */
static BOOL Create(void)
{
  UINT32 i;
  for (i = 0; i < NbTasks; i++) {
     Tasks[i].Slot = i;
     #ifdef ESCAPEMENT_FIRM
        if (Tasks[i].K != 0) {
           if (!(OSCreateTask)(Work, Tasks[i].Wcet, 0, (INT32)Tasks[i].Period,
                               (INT32)Tasks[i].Deadline, Tasks[i].M, Tasks[i].K, 0,
                               &Tasks[i]))
              return FALSE;
           continue;
        }
     #endif
     if (Tasks[i].Event != NULL ?
         !OSCreateSynchronousTask(EventWork, (INT32)Tasks[i].Deadline, Tasks[i].Event,
                                  &Tasks[i]) :
         !OSCreateTask(Work, (UINT16)(Tasks[i].Period >> 30),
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
#if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
   #define CTRL_STOPPED XH3EDF_CTRL_DM
   #define CTRL_ORDER XH3EDF_CTRL_DM
#else
   #define CTRL_STOPPED 0
   #define CTRL_ORDER XH3EDF_CTRL_TIES
#endif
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
  Check("  the time at 0 and stopped", Seen[3] == 0 && Seen[4] == CTRL_STOPPED &&
                                         Seen[7] == 0);
  Check("  no slot armed yet", Seen[5] == 0);
  Check("  a task created by f, its slot disarmed", Seen[9] == 1);
  Check("  no task run before f returns", Seen[6] == 0);
  Check("  then the time runs, ties preempting or by deadline-monotonic priorities",
        HostXh3edfRead(XH3EDF_EDFCTRL) == (XH3EDF_CTRL_ENABLE | CTRL_ORDER));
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
** loops, interrupts masked, until the child's watchdog ends it with its own code. */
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
     Watchdog(StoppedAtOverrun, 2);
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

#ifndef ESCAPEMENT_BUDGET
/* TestBudget: A budget an image before this one left in a slot's EDFBUD, which the
** kernel does not use: the unit sets the slot's bit in EDFOVR[31:16] once an instance
** of its task counts a cycle past it, and that bit raises the timer's interrupt as an
** overrun does (#217). The handler must clear it, or the interrupt is taken again at
** every unmasking, for ever; it is no overrun of the kernel's, counted nowhere. Here a
** budget of one tick, under instances of three. */
static UINT32 BudgetStillRaised = 0;
static void WatchBudget(void)
{
  BudgetStillRaised += HostXh3edfOverrun();
}

static void TestBudget(void)
{
  printf("the overruns of a budget an image before left\n\n");
  NbTasks = 1;
  Tasks[0].Period = 10; Tasks[0].Deadline = 10; Tasks[0].Takes = 3;
  HostXh3edfWrite(XH3EDF_EDFSEL, 0);
  HostXh3edfWrite(XH3EDF_EDFBUD, XH3EDF_TICK_CYCLES);
  Check("  a task created", Create());
  OSSetOverrunHook(GoOn);
  Device = WatchBudget;
  Check("  the kernel started", Run(100, NULL));
  Check("  the budget run past in each instance", BudgetsRaised == 10);
  Check("  cleared by the first pass of the handler", BudgetStillRaised == 0 &&
        (HostXh3edfRead(XH3EDF_EDFOVR) >> 16) == 0);
  Check("  counted nowhere, the hook not called", OSGetOverruns() == 0 && HookCalls == 0);
  Check("  the task run at each period", Ends() == 0 && Tasks[0].Runs == 10);
}
#else
/* TestBudgets: The budgets of the kernel (EscapementHard.h, "BUDGETS"). Slot 0, of
** period 10, takes 2 and has no budget. Slot 1, of period 50 and budget 10, is
** preempted by it: it takes 8, then 10, its budget to the cycle, then 15. Its fourth
** instance, of 8, sets the budget to 4, which only the fifth, of 8 too, runs past, and
** sets it back.
** An image before left a budget and a longest instance in both slots, and in slot 2,
** that of an event-driven task never signaled. */
#define CYCLES(ticks) ((UINT32)(ticks) * XH3EDF_TICK_CYCLES)
static UINT32 BudgetCalls = 0, BudgetRun[4], BudgetWrongArg = 0, BudgetUnmasked = 0;
static UINT32 BudgetedRuns = 0, BudgetedCycles = 0, BudgetedMost = 0;
static BOOL BudgetedSet = TRUE;
static int BudgetedArg;

static UINT8 BudgetGoOn(void *argument)
{
  if (BudgetCalls < 4)
     BudgetRun[BudgetCalls] = OSGetTaskCycles(1);
  BudgetCalls += 1;
  BudgetWrongArg += argument != &BudgetedArg;
  BudgetUnmasked += HostMasked == 0;
  return OS_OVERRUN_CONTINUE;
}

static void TakeTicks(INT32 left)
{
  while (left-- > 0) {
     Catch();
     Spend();
  }
}

static void PlainTask(void *argument)
{
  (void)argument;
  TakeTicks(2);
  OSEndTask();
}

static void BudgetedTask(void *argument)
{
  static const INT32 takes[5] = {8, 10, 15, 8, 8};
  UINT32 n = BudgetedRuns++;
  (void)argument;
  if (n == 3)
     BudgetedSet = BudgetedSet && OSSetBudget(OS_THIS_TASK, 4);
  if (n == 4)
     BudgetedSet = BudgetedSet && OSSetBudget(1, 10);
  TakeTicks(n < 5 ? takes[n] : 8);
  if (n == 0)
     BudgetedCycles = OSGetTaskCycles(OS_THIS_TASK);
  if (n == 1)
     BudgetedMost = OSGetMaxCycles(OS_THIS_TASK);
  BudgetedSet = BudgetedSet && HostMasked == 0;
  OSEndTask();
}

static void LeaveBudgets(void)
{
  UINT32 slot;
  for (slot = 0; slot < XH3EDF_SLOTS; slot++) {
     HostXh3edfWrite(XH3EDF_EDFSEL, slot);
     HostXh3edfWrite(XH3EDF_EDFBUD, 1);
     HostXh3edfWrite(XH3EDF_EDFMAX, 99999);
  }
}

static void TestBudgets(void)
{
  UINT32 most = ((1u << HOST_XH3EDF_BUDGET_BITS) - 1) / XH3EDF_TICK_CYCLES;
  printf("the budgets of two tasks, one preempting the other\n\n");
  LeaveBudgets();
  Check("  two tasks created", OSCreateTask(PlainTask, 0, 10, 10, NULL) &&
        OSCreateTask(BudgetedTask, 0, 50, 50, &BudgetedArg));
  Check("  and an event-driven one", OSCreateSynchronousTask(PlainTask, 10,
        OSCreateEventDescriptor(), NULL));
  Check("  the interrupts left unmasked", HostMasked == 0);
  HostXh3edfWrite(XH3EDF_EDFSEL, 2);
  Check("  its slot with no budget nor longest instance",
        HostXh3edfRead(XH3EDF_EDFBUD) == 0 && HostXh3edfRead(XH3EDF_EDFMAX) == 0);
  Check("  a budget refused to a slot not created, or to no task",
        !OSSetBudget(3, 10) && !OSSetBudget(-2, 10) && !OSSetBudget(OS_THIS_TASK, 10));
  Check("  whose cycles read 0", OSGetMaxCycles(3) == 0 && OSGetTaskCycles(3) == 0 &&
        OSGetMaxCycles(OS_THIS_TASK) == 0);
  Check("  the longest budget the unit counts taken", OSSetBudget(0, most));
  Check("  one tick more refused, the task left without", !OSSetBudget(0, most + 1) &&
        HostXh3edfRead(XH3EDF_EDFBUD) == 0);
  Check("  a budget of 10 ticks set", OSSetBudget(1, 10) &&
        HostXh3edfRead(XH3EDF_EDFBUD) == CYCLES(10));
  HostMasked = 1;
  Check("  called masked, each call leaves the interrupts masked",
        OSSetBudget(1, 10) && HostMasked != 0 &&
        OSGetMaxCycles(1) == 0 && HostMasked != 0 &&
        OSGetTaskCycles(1) == 0 && HostMasked != 0);
  HostMasked = 0;
  OSSetBudgetHook(BudgetGoOn);
  Check("  the kernel started", Run(300, NULL));
  Check("  the instances past the budget counted, those within it not",
        BudgetedRuns == 6 && OSGetBudgetOverruns() == 2 && BudgetCalls == 2);
  Check("  the hook told at the first tick past it", BudgetRun[0] == CYCLES(11) &&
        BudgetRun[1] == CYCLES(5));
  Check("  with the task's argument, masked", BudgetWrongArg == 0 &&
        BudgetUnmasked == 0);
  Check("  a budget changed from the task's next instance on", BudgetedSet);
  Check("  the cycles of the tasks preempting it left out",
        BudgetedCycles == CYCLES(8));
  Check("  the longest instance so far, read by the task", BudgetedMost == CYCLES(8));
  Check("  the longest instance of each", OSGetMaxCycles(0) == CYCLES(2) &&
        OSGetMaxCycles(1) == CYCLES(15));
  Check("  no overrun of a period", OSGetOverruns() == 0);
}

/* TestBudgetStop: Without a hook, an instance past its budget is counted and goes on;
** a hook that answers OS_OVERRUN_STOP, unmasked or not, stops the kernel, masked. */
static UINT8 BudgetStop(void *argument)
{
  (void)argument;
  HostMasked = 0;
  return OS_OVERRUN_STOP;
}

static void TestBudgetStop(void)
{
  int status = 0;
  pid_t child;
  printf("a budget run past without a hook, then with one that stops\n\n");
  fflush(stdout);
  child = fork();
  if (child < 0)
     Fail("fork");
  if (child > 0)
     waitpid(child, &status, 0);
  else {
     Watchdog(StoppedAtOverrun, 2);
     OSSetBudgetHook(BudgetStop);
  }
  if (!OSCreateTask(PlainTask, 0, 10, 10, NULL) || !OSSetBudget(0, 1))
     Fail("a task and its budget");
  Run(100, NULL);
  if (child == 0)
     ChildExit(0);                       /* ran to the end: the kernel did not stop */
  Check("  without a hook, each counted, the task going on",
        OSGetBudgetOverruns() == 10);
  Check("  the hook answering OS_OVERRUN_STOP: it stops, masked",
        WIFEXITED(status) && WEXITSTATUS(status) == STOPPED_AT_OVERRUN + 2);
}

/* TestBudgetCore: The unit's registers are each core's: a budget given from core 1
** would go to its own unit. DEBUG_MODE stops there, before a register is written. In a
** child process, as TestCore's. */
#define STOPPED_AT_BUDGET 62
static void StoppedAtBudget(int signal)
{
  (void)signal;
  HostXh3edfWrite(XH3EDF_EDFSEL, 0);
  _exit(STOPPED_AT_BUDGET + (HostXh3edfRead(XH3EDF_EDFBUD) == CYCLES(3) ? 1 : 0));
}

static void TestBudgetCore(void)
{
  int status = 0;
  pid_t child;
  printf("a budget given from the other core, under DEBUG_MODE\n\n");
  Check("  a task and its budget, from core 0",
        OSCreateTask(PlainTask, 0, 10, 10, NULL) && OSSetBudget(0, 3));
  fflush(stdout);
  child = fork();
  if (child < 0)
     Fail("fork");
  if (child == 0) {
     Watchdog(StoppedAtBudget, 1);
     HostXh3edfCore = 1;
     (void)OSSetBudget(0, 5);
     ChildExit(0);                       /* it returned: the kernel did not stop */
  }
  waitpid(child, &status, 0);
  Check("  from core 1: the kernel stops, the budget left as it was",
        WIFEXITED(status) && WEXITSTATUS(status) == STOPPED_AT_BUDGET + 1);
}

#ifdef ESCAPEMENT_LIVE_TASKS
/* TestBudgetLive: A task of the pool gives itself a budget in its first instance, runs
** past it and past its period in the second, masked, deletes itself and ends. The
** timer's handler finds both: the budget's hook, called first, creates a task, which
** must not take the slot whose overrun is still to count. The slot is then given to a
** task that has no budget and no longest instance of its own. */
static void *PoolHandle[3];
static UINT32 PoolRuns[3], PoolOverrunsSeen = 0, PoolMostSeen = 1, HookOrder = 0;
static BOOL PoolSet = FALSE, PoolDeleted = FALSE;

static void PoolLater(void *argument)
{
  UINT32 *runs = argument;
  if ((*runs)++ == 0 && runs == &PoolRuns[2])
     PoolMostSeen = OSGetMaxCycles(OS_THIS_TASK);
  PoolOverrunsSeen += OSGetTaskOverruns();
  TakeTicks(9);
  OSEndTask();
}

static void PoolFirst(void *argument)
{
  (void)argument;
  if (PoolRuns[0]++ == 0) {
     PoolSet = OSSetBudget(OS_THIS_TASK, 5);
     TakeTicks(7);                       /* no budget yet: loaded at the next claim */
  }
  else {
     _OSDisableInterrupts();
     TakeTicks(35);
     PoolDeleted = OSDeleteTaskLive(PoolHandle[0]);
  }
  OSEndTask();
}

static UINT8 PoolBudgetHook(void *argument)
{
  HookOrder = HookOrder * 10 + (argument == &PoolRuns[0] ? 1 : 9);
  PoolHandle[1] = OSCreateTaskLive(PoolLater, 0, 50, 50, &PoolRuns[1]);
  return OS_OVERRUN_CONTINUE;
}

static UINT8 PoolOverrunHook(void *argument)
{
  HookOrder = HookOrder * 10 + (argument == &PoolRuns[0] ? 2 : 9);
  PoolHandle[2] = OSCreateTaskLive(PoolLater, 0, 50, 50, &PoolRuns[2]);
  return OS_OVERRUN_CONTINUE;
}

static void TestBudgetLive(void)
{
  printf("a task of the pool past its budget and its period, its slot given again\n\n");
  LeaveBudgets();
  PoolHandle[0] = OSCreateTaskLive(PoolFirst, 0, 30, 30, &PoolRuns[0]);
  Check("  a task of the pool created", PoolHandle[0] != NULL);
  Check("  its slot refused by its number", !OSSetBudget(4, 5));
  OSSetBudgetHook(PoolBudgetHook);
  OSSetOverrunHook(PoolOverrunHook);
  Check("  the kernel started", Run(200, NULL));
  Check("  it set its own budget, then deleted itself", PoolSet && PoolDeleted &&
        PoolRuns[0] == 2);
  Check("  past its budget once and its period once, the budget told first",
        OSGetBudgetOverruns() == 1 && OSGetOverruns() == 1 && HookOrder == 12);
  Check("  the task the budget's hook created kept off the slot left to count",
        PoolHandle[1] != NULL && PoolHandle[1] != PoolHandle[0] && PoolRuns[1] > 0);
  Check("  the slot then taken again", PoolHandle[2] == PoolHandle[0] &&
        PoolRuns[2] > 1);
  Check("  with no budget nor longest instance of the task before", PoolMostSeen == 0);
  Check("  and no overrun", PoolOverrunsSeen == 0);
}

/* TestBudgetBoth: Two budgets run past before the handler reads either. The task of
** slot 0 has spent its budget to the cycle when a task of the pool preempts it, which
** runs past its own, masked, deletes itself and ends: the first cycle back in slot 0,
** counted before the interrupt is taken, sets the second bit. The hook, called for slot
** 0 first, creates a task, which must not take the slot left to tell: the hook would
** then be given its argument for the other's. */
static UINT32 BothRuns = 0, BothCalls = 0;
static void *BothArguments[3], *BothHandle[2];
static int BothLow, BothPool, BothLater;

static void BothLowTask(void *argument)
{
  (void)argument;
  TakeTicks(20);
  OSEndTask();
}

static void BothPoolTask(void *argument)
{
  (void)argument;
  if (BothRuns++ == 0) {
     PoolSet = OSSetBudget(OS_THIS_TASK, 2);
     TakeTicks(1);
  }
  else {
     _OSDisableInterrupts();
     TakeTicks(3);
     PoolDeleted = OSDeleteTaskLive(BothHandle[0]);
  }
  OSEndTask();
}

static UINT8 BothHook(void *argument)
{
  if (BothCalls < 3)
     BothArguments[BothCalls] = argument;
  if (BothCalls++ == 0)
     BothHandle[1] = OSCreateTaskLive(PoolLater, 0, 50, 50, &BothLater);
  return OS_OVERRUN_CONTINUE;
}

static void TestBudgetBoth(void)
{
  printf("two budgets run past before the handler reads either\n\n");
  Check("  a task and its budget of 3",
        OSCreateTask(BothLowTask, 0, 100, 100, &BothLow) && OSSetBudget(0, 3));
  BothHandle[0] = OSCreateTaskLive(BothPoolTask, 0, 4, 4, &BothPool);
  Check("  a task of the pool, of a shorter deadline", BothHandle[0] != NULL);
  OSSetBudgetHook(BothHook);
  MretCycles = 1;
  Check("  the kernel started", Run(60, NULL));
  Check("  it set its budget of 2, then deleted itself", PoolSet && PoolDeleted &&
        BothRuns == 2);
  Check("  each told once", BothCalls == 2 && OSGetBudgetOverruns() == 2);
  Check("  with its own argument", BothArguments[0] == &BothLow &&
        BothArguments[1] == &BothPool);
  Check("  the task the hook created kept off the slot left to tell",
        BothHandle[1] != NULL && BothHandle[1] != BothHandle[0]);
}

/* TestBudgetGone: A task of the pool that deletes itself, then runs past its budget:
** the unit takes the slot's next arrival for its start, and counts nothing until then
** (#292). In the mode budgetgonelong, the instance goes past that arrival. */
static UINT32 BudgetGoneRuns = 0, BudgetGoneCycles = 1;
static INT32 BudgetGoneTicks;
static void *BudgetGoneHandle;

static void BudgetGoneTask(void *argument)
{
  (void)argument;
  if (BudgetGoneRuns++ == 0)
     PoolSet = OSSetBudget(OS_THIS_TASK, 5);
  else {
     PoolDeleted = OSDeleteTaskLive(BudgetGoneHandle);
     TakeTicks(BudgetGoneTicks);
     BudgetGoneCycles = OSGetTaskCycles(OS_THIS_TASK);
  }
  OSEndTask();
}

static UINT32 BudgetGoneCalls = 0;
static UINT8 BudgetGoneHook(void *argument)
{
  BudgetGoneCalls += argument == &BudgetGoneCalls;
  return OS_OVERRUN_CONTINUE;
}

static void TestBudgetGone(INT32 ticks)
{
  printf("a task of the pool past its budget once deleted, %d ticks\n\n", (int)ticks);
  BudgetGoneTicks = ticks;
  OSSetBudgetHook(BudgetGoneHook);
  BudgetGoneHandle = OSCreateTaskLive(BudgetGoneTask, 0, 30, 30, &BudgetGoneCalls);
  Check("  a task of the pool created", BudgetGoneHandle != NULL);
  Check("  the kernel started", Run(200, NULL));
  Check("  it set its budget of 5, then deleted itself", PoolSet && PoolDeleted &&
        BudgetGoneRuns == 2);
  Check("  its cycles counted from its next arrival on",
        BudgetGoneCycles == (ticks > 30 ? CYCLES(ticks - 30) : 0));
  Check("  its budget run past only then, and told", BudgetGoneCalls == (ticks > 35) &&
        OSGetBudgetOverruns() == BudgetGoneCalls);
}
#endif

#ifdef ESCAPEMENT_UMODE
/* TestUser: The kernel's part of user mode (EscapementHard.h, "USER MODE"); the port's,
** the traps and the PMP, is UserPico2's to check. Slot 0, of period 10, in machine
** mode, takes 2. Slot 1, a user task of period 50 and budget 10 ticks, takes 8, then
** loops: its budget ends it at its 11th tick. Its third instance does so masked, as a
** trap taken at that very tick leaves it: slot 0 is claimed first, and the budget told
** in it. In the fifth, a device's handler comes first, and must go on. The hook answers
** OS_OVERRUN_STOP, which a user task's budget does not heed. In the mode userover, slot
** 0 is a user task too, which that budget must not end. */
static UINT32 OverRuns = 0, OverEnds = 0;
static void UserOver(void *argument)
{
  (void)argument;
  OverRuns += 1;
  TakeTicks(2);
  OverEnds += 1;
}

static UINT32 UserRuns = 0, UserEnds = 0, UserCalls = 0, UserFaults = 0;
static UINT32 UserEndedAt[3], UserPast = 0, Handled = 0;
static INT32 UserFaultSlot = 9;

static UINT8 UserStop(void *argument)
{
  if (UserCalls < 3)
     UserEndedAt[UserCalls] = OSGetTaskCycles(1);
  UserCalls += argument == &UserRuns;
  return OS_OVERRUN_STOP;
}

static void UserFaultHook(INT32 slot)
{
  UserFaults += OSUserFault.Count == UserFaults + 1;
  UserFaultSlot = slot;
}

static void UserWork(void *argument)
{
  UINT32 n = UserRuns++;
  (void)argument;
  if (n == 2) {
     TakeTicks(7);
     HostMasked = 1;
     TakeTicks(9);                       /* past its budget, slot 0 arrived */
     External();
     UserPast += 1;
  }
  if (n == 4) {
     TakeTicks(10);
     HostMasked = 1;
     TakeTicks(1);
     Handling = TRUE;
     HostMasked = 0;                     /* as the port calls a handler */
     Interrupts();
     Handled += 1;
     Handling = FALSE;
     BackToUser();
     UserPast += 1;
  }
  TakeTicks(n == 1 ? 100 : 8);
  if (n == 1)
     UserPast += 1;
  if (n == 3)
     _OSXh3edfUserFault(7, 0x1234);
  UserEnds += 1;
}

static void TestUser(BOOL over)
{
  void *event = OSCreateEventDescriptor();
  printf("a task in user mode past its budget, and a fault\n\n");
  Check("  a user task refused before its memory is given",
        !OSCreateTask(OS_USER_TASK(UserWork), 0, 50, 50, NULL));
  _OSXh3edfUserTop = &UserRuns;
  Check(over ? "  two tasks created, of user mode" :
               "  two tasks created, one of user mode",
        OSCreateTask(over ? OS_USER_TASK(UserOver) : PlainTask, 0, 10, 10, NULL) &&
        OSCreateTask(OS_USER_TASK(UserWork), 0, 50, 50, &UserRuns) &&
        OSSetBudget(1, 10));
  Check("  an event-driven one refused, its slot left free",
        !OSCreateSynchronousTask(OS_USER_TASK(UserWork), 10, event, NULL) &&
        _OSXh3edfTasks[2].Entry == NULL);
  #ifdef ESCAPEMENT_LIVE_TASKS
     Check("  one of the pool refused",
           OSCreateTaskLive(OS_USER_TASK(UserWork), 0, 50, 50, NULL) == NULL &&
           _OSXh3edfTasks[XH3EDF_SLOTS - ESCAPEMENT_LIVE_TASKS].Entry == NULL);
  #endif
  _OSXh3edfUserFault(2, 0x5678);
  Check("  a fault without a hook counted, of no task's slot", OSUserFault.Count == 1 &&
        OSUserFault.Cause == 2 && OSUserFault.Address == 0x5678 &&
        OSUserFault.Slot == -1);
  OSUserFault.Count = 0;
  OSSetUserFaultHook(UserFaultHook);
  OSSetBudgetHook(UserStop);
  Check("  the kernel started", Run(250, NULL));
  Check("  the unit's time open to user mode, its tick kept",
        HostXh3edfRead(XH3EDF_EDFCTRL) == ((UINT32)(XH3EDF_TICK_CYCLES - 1) << 16 |
        XH3EDF_CTRL_USER | XH3EDF_CTRL_TIES | XH3EDF_CTRL_ENABLE));
  Check("  released at each period", UserRuns == 5);
  Check("  ended past its budget, the others going on to their end", UserPast == 0 &&
        UserEnds == 2);
  Check("  its hook told, whose answer does not stop the kernel", UserCalls == 3 &&
        OSGetBudgetOverruns() == 3 && UserEndedAt[0] == CYCLES(11));
  Check("  told in another task or a device's handler, ended once back to it",
        CutEnded == 2 && Handled == 1 && _OSXh3edfCut == 0);
  Check("  the task above it not ended", OverEnds == OverRuns &&
        OverRuns == (over ? 25 : 0));
  Check("  a fault recorded and told, with its slot", UserFaults == 1 &&
        UserFaultSlot == 1 && OSUserFault.Cause == 7 && OSUserFault.Address == 0x1234 &&
        OSUserFault.Slot == 1);
}

/* TestUserQuiet: The same task without a hook: its budget ends it all the same. */
static void TestUserQuiet(void)
{
  printf("a task in user mode past its budget, no hook set\n\n");
  _OSXh3edfUserTop = &UserRuns;
  Check("  two tasks created, one of user mode",
        OSCreateTask(PlainTask, 0, 10, 10, NULL) &&
        OSCreateTask(OS_USER_TASK(UserWork), 0, 50, 50, NULL) && OSSetBudget(1, 10));
  Check("  the kernel started", Run(250, NULL));
  Check("  each budget spent counted", OSGetBudgetOverruns() == 3);
  Check("  and its instance ended, the others going on to their end", UserRuns == 5 &&
        UserPast == 0 && UserEnds == 2 && CutEnded == 2);
}
#endif
#endif /* ESCAPEMENT_BUDGET */

#ifdef ESCAPEMENT_LEAD
/* TestLead: Three periodic tasks and an event-driven one that the first signals, each
** periodic one released ESCAPEMENT_LEAD ticks early. An instance starts at its arrival,
** never before, a task of an earlier deadline preempts the wait, and the event-driven
** task waits for nothing. */
static UINT32 LeadRuns[4], LeadEarly = 0, LeadLate = 0, LeadSignalled = 0;
static UINT32 LeadEventLate = 0;
static void *LeadEvent;

static void LeadTask(void *argument)
{
  UINT32 i = (UINT32)((UINT32 *)argument - LeadRuns);
  UINT32 start = HostXh3edfRead(XH3EDF_EDFSTART);
  if (start != LeadRuns[i] * Tasks[i].Period || (INT32)(Now - start) < 0)
     LeadEarly += 1;
  if (i == 0 && Now != (INT32)start)      /* the earliest deadline: at its arrival */
     LeadLate += 1;
  LeadRuns[i] += 1;
  TakeTicks(Tasks[i].Takes);
  if (i == 0) {
     LeadSignalled = Now;
     OSScheduleSuspendedTask(LeadEvent);
  }
  OSEndTask();
}

static void LeadEventTask(void *argument)
{
  (void)argument;
  LeadRuns[3] += 1;
  if (Now != (INT32)LeadSignalled)
     LeadEventLate += 1;
  TakeTicks(1);
  OSSuspendSynchronousTask();
}

static void TestLead(void)
{
  static const UINT32 period[3] = {40, 70, 201}, deadline[3] = {10, 60, 200};
  static const INT32 takes[3] = {4, 9, 30};
  UINT32 i;
  BOOL created = TRUE;
  printf("periodic tasks released %d ticks early\n\n", ESCAPEMENT_LEAD);
  LeaveBudgets();
  Check("  a period of the lead refused",
        !OSCreateTask(LeadTask, 0, ESCAPEMENT_LEAD, ESCAPEMENT_LEAD, &LeadRuns[0]) &&
        OSCreateTaskLive(LeadTask, 0, ESCAPEMENT_LEAD, 1, &LeadRuns[0]) == NULL);
  for (i = 0; i < 3; i++) {
     Tasks[i].Period = period[i];
     Tasks[i].Takes = takes[i];
     created = created && OSCreateTask(LeadTask, 0, (INT32)period[i],
                                       (INT32)deadline[i], &LeadRuns[i]);
  }
  LeadEvent = OSCreateEventDescriptor();
  Check("  the tasks created", created && LeadEvent != NULL &&
        OSCreateSynchronousTask(LeadEventTask, 2, LeadEvent, NULL));
  Check("  a budget of its own ticks", OSSetBudget(0, takes[0]));
  Check("  the kernel started", Run(20000, NULL));
  Check("  the unit given the lead", HostXh3edfRead(XH3EDF_EDFLEAD) == ESCAPEMENT_LEAD);
  Check("  each released as often as its period calls for", LeadRuns[0] == 500 &&
        LeadRuns[1] >= 285 && LeadRuns[2] >= 99);
  Check("  none started before its arrival", LeadEarly == 0);
  Check("  the earliest deadline started at its arrival", LeadLate == 0);
  Check("  the handler waited", LeadWaited > 0);
  Check("  the event-driven task at its signal", LeadRuns[3] == 500 &&
        LeadEventLate == 0);
  Check("  the wait in no task's budget", OSGetBudgetOverruns() == 0 &&
        OSGetMaxCycles(0) == 4 * XH3EDF_TICK_CYCLES);
  Check("  no overrun", OSGetOverruns() == 0);
} /* end of TestLead */


/* TestLeadShort: The least period taken, one tick more than the lead. */
static void TestLeadShort(void)
{
  Check("  a period a tick longer than the lead taken",
        OSCreateTask(LeadTask, 0, ESCAPEMENT_LEAD + 1, ESCAPEMENT_LEAD + 1,
                     &LeadRuns[0]));
  Check("  and one of 2^30 ticks and more", OSCreateTask(LeadTask, 1, 0, 100, NULL));
}


/* TestLeadLive: A task of the pool deleted by another of an earlier deadline, once
** ready and not yet claimed, then in its wait. The unit gives as its start, from then
** on, its next arrival: the handler must not wait for it. */
static UINT32 GoneRuns = 0, KillerRuns = 0, DeleteAt = 0;
static INT32 GoneAt[4];
static void *GoneHandle;

static void Gone(void *argument)
{
  (void)argument;
  if (GoneRuns < 4)
     GoneAt[GoneRuns] = Now;
  GoneRuns += 1;
  TakeTicks(1);
  OSEndTask();
}

static void Killer(void *argument)
{
  (void)argument;
  TakeTicks(3);
  if (KillerRuns++ == DeleteAt)
     Check("  the task deleted", OSDeleteTaskLive(GoneHandle));
  OSEndTask();
}

static void TestLeadLive(UINT32 at)
{
  printf("a task deleted %s\n\n", at == 0 ? "once released, before its claim" :
         "while the handler waits for its arrival");
  LeaveBudgets();
  DeleteAt = at;
  GoneHandle = OSCreateTaskLive(Gone, 0, 60, 60, NULL);
  Check("  the tasks created", GoneHandle != NULL &&
        OSCreateTask(Killer, 0, 60 + ESCAPEMENT_LEAD - 1, 10, NULL));
  Check("  the kernel started", Run(200, NULL));
  Check("  its last instance ran", GoneRuns == at + 1);
  Check("  as soon as the task that deleted it ended",
        GoneAt[at] == (at == 0 ? 3 : 60 + ESCAPEMENT_LEAD - 1 + 3));
} /* end of TestLeadLive */
#endif /* ESCAPEMENT_LEAD */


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
** overrun fails the run. "E": an event-driven task, alone on an event of its own, and
** "S", a signal of it, as in test_xh3edf's mode trace: the signals of a tick are sent
** by a device's interrupt once the unit has made its own releases, in the order of
** their lines, and before the unit's lines are served. */
#define MAX_SIGNALS 1024
static INT32 SignalAt[MAX_SIGNALS];
static UINT32 SignalTo[MAX_SIGNALS];
static UINT32 NbSignals = 0, NextSignal = 0;

static void TraceDevice(void)
{
  INT32 time = (INT32)HostXh3edfRead(XH3EDF_EDFTIME);
  for (; NextSignal < NbSignals && SignalAt[NextSignal] <= time; NextSignal++)
     OSScheduleSuspendedTask(Tasks[SignalTo[NextSignal]].Event);
}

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
  #ifdef ESCAPEMENT_FIRM
     long m, k;
  #endif
  OSSetOverrunHook(Unexpected);
  while (fscanf(in, "%1s", kind) == 1) {
     if ((kind[0] == 'P' || kind[0] == 'E' || kind[0] == 'F') && NbTasks == XH3EDF_SLOTS)
        Fail("more tasks than slots");
     if (kind[0] == 'P' && fscanf(in, "%ld %ld %ld %ld", &a, &b, &c, &d) == 4 && b > 0) {
        RunTask *task = &Tasks[NbTasks++];
        task->Period = (UINT32)b;
        task->Deadline = (UINT32)c;
        task->Takes = (INT32)d;
     }
     #ifdef ESCAPEMENT_FIRM
     else if (kind[0] == 'F' && fscanf(in, "%ld %ld %ld %ld %ld %ld", &a, &b, &c, &d, &m,
                                       &k) == 6 && b > 0 && k > 0) {
        RunTask *task = &Tasks[NbTasks++];
        task->Wcet = (INT32)a;
        task->Period = (UINT32)b;
        task->Deadline = (UINT32)c;
        task->Takes = (INT32)d;
        task->M = (UINT8)m;
        task->K = (UINT8)k;
     }
     #endif
     else if (kind[0] == 'E' && fscanf(in, "%ld %ld", &a, &b) == 2 &&
              (Tasks[NbTasks].Event = OSCreateEventDescriptor()) != NULL) {
        RunTask *task = &Tasks[NbTasks++];
        task->Deadline = (UINT32)b;
        task->Takes = (INT32)a;
     }
     else if (kind[0] == 'S' && fscanf(in, "%ld %ld", &a, &b) == 2 &&
              NbSignals < MAX_SIGNALS && b >= 0 && b < (long)NbTasks &&
              Tasks[b].Event != NULL && (NbSignals == 0 || a >= SignalAt[NbSignals - 1])) {
        SignalAt[NbSignals] = (INT32)a;
        SignalTo[NbSignals++] = (UINT32)b;
     }
     else if (kind[0] == 'D' && fscanf(in, "%ld %ld %ld", &a, &b, &c) == 3 && a >= 0 &&
              a < (long)NbTasks && Tasks[a].Event == NULL && b >= 0 && b < MAX_EACH &&
              c > 0) {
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
  Device = TraceDevice;
  if (!Run(duration, NULL))
     Fail("the start refused");
}

#ifdef ESCAPEMENT_FIRM
/* THE (m,k)-FIRM TASKS. differential.py runs them at random, periodic and tested in no
** time; the modes below hold the rest. */
#define DM (SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING)

static RunTask *FirmTask(INT32 wcet, INT32 period, INT32 deadline, INT32 takes, UINT8 m,
                         UINT8 k)
{
  RunTask *task = &Tasks[NbTasks++];
  task->Wcet = wcet;
  task->Period = (UINT32)period;
  task->Deadline = (UINT32)deadline;
  task->Takes = takes;
  task->M = m;
  task->K = k;
  return task;
}

/* FirmEvent: An event-driven task, the slot after the tasks of FirmTask once created. */
static void *FirmEvent(INT32 wcet, INT32 workLoad, INT32 takes)
{
  RunTask *task = &Tasks[NbTasks++];
  task->Takes = takes;
  task->Event = OSCreateEventDescriptor();
  if (!(OSCreateSynchronousTask)(EventWork, wcet, workLoad, 0, task->Event, task))
     Fail("an event-driven task refused");
  return task->Event;
}

static void TestFirmCreate(void)
{
  void *event = OSCreateEventDescriptor();
  #define FIRM(wcet,cycles,offset,deadline,m,k,first) \
             (OSCreateTask)(Nothing, wcet, cycles, offset, deadline, m, k, first, NULL)
  #define SYNC(wcet,load,share) \
             (OSCreateSynchronousTask)(Nothing, wcet, load, share, event, NULL)
  printf("The creations of (m,k)-firm tasks:\n");
  Check("  m of 0, and m past k: refused", !FIRM(1,0,10,10,0,1,0) && !FIRM(1,0,10,10,3,2,0));
  Check("  a wcet below 0, and past the deadline: refused",
        !FIRM(-1,0,10,10,1,1,0) && !FIRM(9,0,10,8,1,1,0));
  Check("  a first arrival at 2^31: refused",
        !FIRM(1,1,0,10,1,3,2) && !FIRM(1,0,0x10000000,10,1,9,8));
  Check("  an event-driven wcet below 0, or past its workload: refused",
        !SYNC(-1,10,0) && !SYNC(11,10,0));
  #if DM
     Check("  an event-driven task without a workload: refused", !SYNC(5,0,128));
  #else
     Check("  no workload and no share, or no wcet: refused", !SYNC(5,0,0) && !SYNC(0,0,128));
     Check("  a share above 255 / 256: refused", !SYNC(1000,1001,0));
     Check("  a workload from the wcet past 2^30: refused", !SYNC(0x3FFFFFFF,0,1));
     Check("  a workload from the wcet and the share", SYNC(50,0,128) && SYNC(1,0,128));
  #endif
  Check("  at the bounds: taken", FIRM(8,0,10,8,255,255,0) && FIRM(0,1,0,10,1,2,1) &&
        FIRM(1,0,0x0FFFFFFF,10,1,9,8) && SYNC(10,11,0));
  #if !DM
     if (setjmp(Stop) == 0) {
        Duration = 1;
        HostUnmaskHook = Interrupts;
        OSStartMultitasking(NULL, NULL);
     }
     HostXh3edfWrite(XH3EDF_EDFSEL, 0);
     Check("  that workload in the unit, wcet * 256 / share",
           HostXh3edfRead(XH3EDF_EDFDL) == 100);
  #endif
  /* The line seen before an arrival replaced the instance: none waits any more. */
  HostMasked = 0;
  _OSXh3edfAdmit();
  Check("  a test with no instance waiting ends masked, nothing written",
        HostMasked && HostXh3edfRead(XH3EDF_EDFOPT) == 0);
}

/* TestFirmStart: FirmAt reads the number of its instance, twice, and its arrival. */
static UINT32 FirmAtRuns[3], FirmAtFirst[3], FirmAtWrong = 0, FirmAtEvent = 0;
static const struct { INT32 Wcet, Period; UINT8 M, K, First; } FirmAtSet[3] = {
  {5, 50, 1, 4, 0}, {55, 90, 2, 5, 3}, {10, 70, 3, 3, 2}
};
static void *FirmAtQueue;
static void FirmAt(void *argument)
{
  UINT32 i = (UINT32)(UINTPTR)argument, start = HostXh3edfRead(XH3EDF_EDFSTART);
  UINT32 period = (UINT32)FirmAtSet[i].Period, n = start / period - FirmAtSet[i].First;
  INT32 left = FirmAtSet[i].Wcet;
  if (FirmAtRuns[i]++ == 0)
     FirmAtFirst[i] = start;
  /* One in three does not ask: its end counts it. */
  if (n % 3 != 0 && (OSGetTaskInstance() != n % FirmAtSet[i].K ||
                     OSGetTaskInstance() != n % FirmAtSet[i].K))
     FirmAtWrong += 1;
  if (i == 2)
     OSScheduleSuspendedTask(FirmAtQueue);
  while (left-- > 0) {
     Catch();
     Spend();
  }
  OSEndTask();
}
static void FirmAtEventTask(void *argument)
{
  (void)argument;
  FirmAtEvent += 1;
  FirmAtWrong += OSGetTaskInstance() != 0;
  OSSuspendSynchronousTask();
}
/* Idle: The call is a task's; from elsewhere, it must leave the numbers as they are. */
static void FirmAtIdle(void)
{
  if ((HostXh3edfRead(XH3EDF_EDFDONE) & 31) == 0 && OSGetTaskInstance() != 0)
     FirmAtWrong += 1;
}
static void TestFirmStart(void)
{
  UINT32 i;
  printf("(m,k)-firm tasks, two put off by startInstance:\n");
  for (i = 0; i < 3; i++)
     if (!(OSCreateTask)(FirmAt, FirmAtSet[i].Wcet, 0, FirmAtSet[i].Period,
                         FirmAtSet[i].Period, FirmAtSet[i].M, FirmAtSet[i].K,
                         FirmAtSet[i].First, (void *)(UINTPTR)i))
        Fail("a task refused");
  FirmAtQueue = OSCreateEventDescriptor();
  if (!(OSCreateSynchronousTask)(FirmAtEventTask, 1, 60, 0, FirmAtQueue, NULL))
     Fail("an event-driven task refused");
  Device = FirmAtIdle;
  if (!Run(9000, NULL))
     Fail("the start refused");
  Check("  each first arrival", FirmAtFirst[0] == 0 && FirmAtFirst[1] == 270 &&
                                FirmAtFirst[2] == 140);
  Check("  some instances run and others dropped, the mandatory all run",
        FirmAtRuns[0] > 45 && FirmAtRuns[0] < 180 &&
        FirmAtRuns[1] >= 39 &&
        FirmAtRuns[2] == 127);
  Check("  each told its number, the event-driven task 0", FirmAtWrong == 0 &&
                                                           FirmAtEvent > 100);
  Check("  no overrun", OSGetOverruns() == 0);
}

/* TestFirmEvents: A (1,2)-firm task of period 100, its instance at 100 optional, beside an
** event-driven task. */
static void *FirmSignal;
static INT32 FirmSignalAt;
static void FirmDevice(void)
{
  if (FirmSignalAt != 0 && (INT32)HostXh3edfRead(XH3EDF_EDFTIME) >= FirmSignalAt) {
     FirmSignalAt = 0;
     OSScheduleSuspendedTask(FirmSignal);
  }
}
static void TestFirmEvents(int n)
{
  /* The signal at 100: the event runs first, 30 ticks, to the time 130. Under EDF a share
  ** of half doubles what the server has not served ahead: 49 + 49 < 100 alone, and
  ** 130 + 49 + (49 - (160 - 130)) < 200 after the event. Under deadline-monotonic
  ** priorities, the event may come at once, then each 60: 2 * 30 from 100, and from
  ** 130. One of a longer deadline comes after the instance, and does not count. */
  static const struct { INT32 Wcet, Load, At; } cases[] = {
     #if DM
        {39, 60, 0}, {40, 60, 0}, {9, 60, 100}, {10, 60, 100}, {99, 150, 0}, {100, 150, 0},
        {69, 100, 0}, {99, 101, 0}
     #else
        {49, 60, 0}, {50, 60, 0}, {49, 60, 100}, {50, 60, 100}
     #endif
  };
  RunTask *task;
  if (n < 0 || n >= (int)(sizeof cases / sizeof cases[0]))
     Fail("no such case");
  printf("An optional instance of %d beside an event-driven task of 30 in %d, %s:\n",
         (int)cases[n].Wcet, (int)cases[n].Load, cases[n].At ? "signalled" : "not signalled");
  if (cases[n].Load == 100)         /* equal deadlines: the lower slot comes first */
     FirmSignal = FirmEvent(30, cases[n].Load, 30);
  task = FirmTask(cases[n].Wcet, 100, 100, cases[n].Wcet, 1, 2);
  if (!(OSCreateTask)(Work, task->Wcet, 0, 100, 100, 1, 2, 0, task))
     Fail("a task refused");
  if (cases[n].Load != 100)
     FirmSignal = FirmEvent(30, cases[n].Load, 30);
  FirmSignalAt = cases[n].At;
  Device = FirmDevice;
  if (!Run(199, NULL))
     Fail("the start refused");
  Check(n & 1 && n != 7 ? "  dropped" : "  admitted",
        Tests == 1 && HostXh3edfRead(XH3EDF_EDFOPT) == 0 &&
        task->Runs == (n & 1 && n != 7 ? 1u : 2u));
}

/* TestFirmLast: One tick left without the event-driven task, which takes it. Under EDF, the
** event of workload 98 runs from 100 to 130, its server's deadline 198: of the 69 ticks
** of the instance due at 200, one comes after it, and a share of half asks one more.
** Under deadline-monotonic priorities, a task holds the processor until 19, and the
** instance due at 20, of no declared execution, would leave none to an event's. */
static void TestFirmLast(void)
{
  RunTask *task;
  printf("An optional instance that the event-driven task leaves no tick:\n");
  #if DM
     FirmTask(1, 10, 9, 9, 1, 1);
     task = FirmTask(0, 10, 10, 1, 1, 2);
     if (!Create())
        Fail("a task refused");
     (void)FirmEvent(1, 5, 1);
     if (!Run(20, NULL))
        Fail("the start refused");
  #else
     task = FirmTask(69, 100, 100, 69, 1, 2);
     if (!Create())
        Fail("a task refused");
     Tasks[NbTasks].Takes = 30;
     FirmSignal = OSCreateEventDescriptor();
     if (!(OSCreateSynchronousTask)(EventWork, 30, 98, 128, FirmSignal, &Tasks[NbTasks++]))
        Fail("an event-driven task refused");
     FirmSignalAt = 100;
     Device = FirmDevice;
     if (!Run(199, NULL))
        Fail("the start refused");
  #endif
  Check("  dropped", Tests == 1 && HostXh3edfRead(XH3EDF_EDFOPT) == 0 && task->Runs == 1);
}

/* TestFirmDuring: The tests take time. The (1,2)-firm task's optional instances, at 100,
** 300 and on, are tested as a mandatory task's come 2, 6, 10 ticks after. */
static void TestFirmDuring(INT32 ticks)
{
  RunTask *firm, *other;
  printf("%d ticks in each test:\n", (int)ticks);
  TestTicks = ticks;
  firm = FirmTask(20, 100, 100, 20, 1, 2);
  other = FirmTask(10, 102, 102, 10, 1, 1);
  if (!Create() || !Run(1000, NULL))
     Fail("the start refused");
  Check("  each mandatory instance run, its deadline kept",
        other->Runs == 10 && Ends() == 0);
  Check("  no overrun", OSGetOverruns() == 0);
  if (ticks < 100) {
     Check("  each optional instance admitted", firm->Runs == 10 && Tests >= 5);
     /* Once the slot that waits is read, the trial open, then the other slot read. */
     Check("  each test unmasked between two slots", Opened == 3 * Tests);
  }
  else
     Check("  no instance admitted once replaced", firm->Runs == 5 && Tests >= 5);
}

/* TestFirmTime: 80 ticks fit in the 100 of the optional instances, but not after the 15 of
** the test and the 10 of the task that comes meanwhile: the time is read last. */
static void TestFirmTime(void)
{
  RunTask *firm, *other;
  printf("A test that takes the time it grants:\n");
  TestTicks = 15;
  firm = FirmTask(80, 100, 100, 80, 1, 2);
  other = FirmTask(10, 102, 102, 10, 1, 1);
  if (!Create() || !Run(1000, NULL))
     Fail("the start refused");
  Check("  each optional instance dropped", firm->Runs == 5 && Tests >= 5);
  Check("  no overrun, each deadline kept", other->Runs == 10 && Ends() == 0 &&
                                            OSGetOverruns() == 0);
}

/* TestFirmChoice: What changes while a test chooses its instance. 0: at 102, an instance
** due at 192 comes to wait, before the one chosen at 100, due at 200: it must run first,
** or only one of them can. 1: the instance chosen at 100 is replaced at 200 by another
** optional one: the test is made on that one, whose number Work checks. 2: the same, just
** after its deadline is read again: the trial, opened before, ends with that instance. */
static void TestFirmChoice(int n)
{
  RunTask *firm, *other;
  printf("A change while the instance is chosen (%d):\n", n);
  TicksAt = 1;
  TicksOnce = TRUE;
  if (n == 0) {
     TestTicks = 5;
     firm = FirmTask(47, 100, 100, 47, 1, 2);
     other = FirmTask(40, 102, 90, 40, 1, 2);
     if (!Create() || !Run(199, NULL))
        Fail("the start refused");
     Check("  both admitted", firm->Runs == 2 && other->Runs == 2 && Ends() == 0);
  }
  else {
     TestTicks = n == 1 ? 100 : 99;
     ReadArrives = n == 1 ? 0 : XH3EDF_EDFOPT;
     firm = FirmTask(40, 100, 100, 40, 1, 3);
     if (!Create() || !Run(299, NULL))
        Fail("the start refused");
     Check("  the second admitted", firm->Runs == 2 && Ends() == 0 && ReadArrives == 0);
  }
}

/* TestFirmRead: At 100, the test of the first task's optional instance, due at 200, reads
** the other's next arrival, 101, which comes before its accumulator is read: an optional
** instance, the one after at 202. Read again, nothing of that task counts; the arrival of
** before with the accumulator of after would count 30 ticks at 101, too much. */
static void TestFirmRead(void)
{
  RunTask *firm;
  printf("An arrival between two reads of its slot:\n");
  ReadArrives = XH3EDF_EDFMK;
  firm = FirmTask(90, 100, 100, 10, 1, 2);
  FirmTask(30, 101, 101, 10, 1, 2);
  if (!Create() || !Run(199, NULL))
     Fail("the start refused");
  Check("  admitted", firm->Runs == 2 && ReadArrives == 0);
}

/* TestFirmHeavy: An optional instance of deadline near 2^30, whose sums pass 2^30: the
** time is moved on, the processor idle, to just before each arrival. */
#define HEAVY 0x10000000
static UINT32 HeavyNext = 0, HeavyJumps = 4;
static void HeavyDevice(void)
{
  if (Current < 0 && !Admitting && HeavyJumps > 0 &&
      HostXh3edfRead(XH3EDF_EDFTIME) % HEAVY == 20) {
     HeavyJumps -= 1;
     HeavyNext += HEAVY;
     HostXh3edfWrite(XH3EDF_EDFTIME, HeavyNext - 2);
  }
}
static void TestFirmHeavy(int n)
{
  /* Under EDF an event-driven task counts by its share of the rest, little here. */
  BOOL admitted = n >= 3 || (n == 2 && !DM);
  RunTask *firm;
  printf("Declared executions whose sum passes 2^30, or comes near (%d):\n", n);
  if (n == 4)                       /* a lower slot, which comes first if event-driven */
     (void)FirmEvent(0x20000001, 0x3FFFFFFF, 1);
  firm = FirmTask(1, 0x3FFFFFFF, 0x3FFFFFFF, 1, 1, 2);
  if (n == 0)                       /* the sum of several */
     FirmTask(HEAVY, HEAVY, HEAVY, 1, 1, 1), FirmTask(HEAVY, HEAVY, HEAVY, 1, 1, 1);
  else if (n == 1)                  /* one alone: 2 * 2^29 */
     FirmTask(2 * HEAVY, 2 * HEAVY, 2 * HEAVY, 1, 1, 1);
  else if (n == 5)                  /* more than 2^29, cut by the deadline */
     FirmTask(0x20000001, 3 * HEAVY, 3 * HEAVY, 1, 1, 1);
  else if (n == 6) {                /* the same, its second arrival at the deadline */
     firm->Period = 0x5FFFFFFF;
     firm->Deadline = 0x30000001;
     FirmTask(2 * HEAVY, 3 * HEAVY, 3 * HEAVY, 1, 1, 1);
     HeavyJumps = 6;
  }
  else if (n != 4)                  /* an event-driven one, or none */
     FirmTask(1, HEAVY, HEAVY, 1, 1, 1);
  if (n == 4 || n == 6) {
     if (!(OSCreateTask)(Work, 1, (UINT16)(firm->Period >> 30),
                         (INT32)(firm->Period & 0x3FFFFFFF), (INT32)firm->Deadline, 1, 2, 0,
                         firm))
        Fail("a task refused");
     if (n == 6 && !(OSCreateTask)(Work, 2 * HEAVY, 0, 3 * HEAVY, 3 * HEAVY, 1, 1, 0,
                                   &Tasks[1]))
        Fail("a task refused");
  }
  else if (!Create())
     Fail("a task refused");
  if (n == 2)
     (void)FirmEvent(2 * HEAVY - 1, DM ? 2 * HEAVY - 1 : 2 * HEAVY + 0x400000, 1);
  Device = HeavyDevice;
  if (!Run(200, NULL))
     Fail("the start refused");
  Check(admitted ? "  admitted" : "  dropped",
        Tests >= 1 && HostXh3edfRead(XH3EDF_EDFOPT) == 0 &&
        firm->Runs == (admitted ? 2u : 1u));
}

/* TestFirmWrap: Of each five instances, 2^30 ticks apart, one alone runs: the others'
** execution leaves no tick. Each that is dropped is counted, or the next to run would
** read its number modulo 2^32. */
static UINT32 WrapRuns = 0, WrapWrong = 0;
static void WrapTask(void *argument)
{
  (void)argument;
  WrapRuns += 1;
  WrapWrong += OSGetTaskInstance() != 0;
  Catch();
  Spend();
  OSEndTask();
}
/* WrapLate: Each instance runs, and the eighth is the first to read its number: the ends
** have counted those before. */
static UINT32 LateRuns = 0, LateNumber = 0xFF;
static void WrapLate(void *argument)
{
  (void)argument;
  if (++LateRuns == 8)
     LateNumber = OSGetTaskInstance();
  Catch();
  Spend();
  OSEndTask();
}
static void TestFirmWrap(void)
{
  printf("Instances dropped, or that do not ask, over more than 2^32 ticks:\n");
  if (!(OSCreateTask)(WrapLate, 0, 1, 0, 50, 5, 5, 0, NULL))
     Fail("a task refused");
  if (!(OSCreateTask)(WrapTask, 100, 1, 0, 100, 1, 5, 0, NULL))
     Fail("a task refused");
  Device = HeavyDevice;
  HeavyJumps = 44;
  if (!Run(1200, NULL))
     Fail("the start refused");
  Check("  three run, each the first of five", WrapRuns == 3 && WrapWrong == 0);
  Check("  the eighth of five and five is the third", LateNumber == 2);
}

/* TestFirmSums: The first test of a set, each task's execution in the test's time a tick
** whatever it declares, which so changes nothing before. The first run of a set finds the
** slot to test and the longest execution to admit; the next two declare it, then a tick
** more. Each run is a process of its own, the kernel starting once. */
typedef struct {
  INT32 Wcet, Period, Deadline, First, Share;
  UINT8 M, K;
  BOOL Event;
} SumTask;
static SumTask SumSet[XH3EDF_SLOTS];
static UINT32 SumTasks;
static void *SumEvents[XH3EDF_SLOTS];
static UINT32 SumSeed, SumMask;      /* the events signalled by the start's f */
typedef struct { INT32 Slot, Longest; BOOL Tested, Admitted, Wrong; } SumResult;
static SumResult *Sums;
static UINT32 Draw(UINT32 n)
{
  SumSeed = SumSeed * 1664525u + 1013904223u;
  return (SumSeed >> 8) % n;
}
static void SumSlot(void *argument)
{
  (void)argument;
  Catch();
  Spend();
  OSEndTask();
}
static void SumEvent(void *argument)
{
  (void)argument;
  Catch();
  Spend();
  OSSuspendSynchronousTask();
}
static void SumSignals(void *argument)
{
  UINT32 i;
  (void)argument;
  for (i = 0; i < SumTasks; i++)
     if (SumSet[i].Event && (SumMask >> i & 1))
        OSScheduleSuspendedTask(SumEvents[i]);
}
/* SumAdmits: Arrival by arrival, where the kernel divides. */
static BOOL SumAdmits(INT32 slot, INT32 wcet, INT32 now, INT32 deadline)
{
  long long work = wcet, left, rest, share = 0;
  UINT32 i;
  INT32 at, j;
  for (i = 0; i < SumTasks; i++) {
     const SumTask *t = &SumSet[i];
     if (!t->Event && (INT32)i != slot) {
        for (j = 0; (at = (j + t->First) * t->Period) < deadline; j++) {
           INT32 in = j % t->K;
           if (at > now && in == (in * t->M + t->K - 1) / t->K * t->K / t->M)
              work += t->Wcet < deadline - at ? t->Wcet : deadline - at;
        }
     }
     else if (t->Event && DM) {
        if (t->Deadline < SumSet[slot].Deadline ||
            (t->Deadline == SumSet[slot].Deadline && (INT32)i < slot))
           for (at = now; at < deadline; at += t->Deadline)
              work += t->Wcet;
     }
     else if (t->Event) {
        long long needed = 0;
        while ((needed * t->Deadline) / 256 < t->Wcet)
           needed += 1;
        share = needed > share ? needed : share;
        share = t->Share > share ? t->Share : share;
     }
  }
  left = deadline - now - FIRM_MARGIN - work;
  rest = work - ((INT32)HostXh3edfRead(XH3EDF_EDFSRV) - now);
  return left > 0 && (share == 0 || rest <= 0 || rest * share < left * (256 - share));
}
static void SumHook(BOOL before)
{
  static UINT32 waiting;
  static INT32 deadline, now;
  UINT32 i;
  if (before) {
     waiting = HostXh3edfRead(XH3EDF_EDFOPT) & 0xFFFF;
     now = (INT32)HostXh3edfRead(XH3EDF_EDFTIME);
     Sums->Slot = -1;
     for (i = 0; i < SumTasks; i++)
        if (waiting >> i & 1) {
           const SumTask *t = &SumSet[i];
           INT32 due = now / t->Period * t->Period + t->Deadline;
           if (Sums->Slot < 0 || (DM ? t->Deadline < SumSet[Sums->Slot].Deadline :
                                       due < deadline)) {
              Sums->Slot = (INT32)i;
              deadline = due;
           }
        }
     Sums->Longest = -1;
     while (Sums->Longest < SumSet[Sums->Slot].Deadline &&
            SumAdmits(Sums->Slot, Sums->Longest + 1, now, deadline))
        Sums->Longest += 1;
     return;
  }
  HostXh3edfWrite(XH3EDF_EDFSEL, (UINT32)Sums->Slot);
  Sums->Admitted = (HostXh3edfRead(XH3EDF_EDFCFG) & XH3EDF_CFG_READY) != 0;
  Sums->Wrong = (HostXh3edfRead(XH3EDF_EDFOPT) & 0xFFFF) !=
                (waiting & ~(1u << (UINT32)Sums->Slot));
  Sums->Tested = TRUE;
  longjmp(Stop, 1);
}
/* SumRun: One test of the set; FALSE if it has none, or the kernel refuses a task. */
static BOOL SumRun(void)
{
  int status;
  pid_t child;
  Sums->Tested = FALSE;
  fflush(stdout);
  child = fork();
  if (child < 0)
     Fail("fork");
  if (child == 0) {
     UINT32 i;
     for (i = 0; i < SumTasks; i++) {
        const SumTask *t = &SumSet[i];
        if (t->Event) {
           SumEvents[i] = OSCreateEventDescriptor();
           if (!(OSCreateSynchronousTask)(SumEvent, t->Wcet, t->Deadline, (UINT8)t->Share,
                                          SumEvents[i], NULL))
              _exit(0);
        }
        else if (!(OSCreateTask)(SumSlot, t->Wcet, 0, t->Period, t->Deadline, t->M, t->K,
                                 (UINT8)t->First, NULL))
           _exit(0);
     }
     TestHook = SumHook;
     _exit(Run(20000, SumSignals) ? 0 : 1);
  }
  waitpid(child, &status, 0);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
     Fail("a set stopped its run");
  return Sums->Tested;
}
static void TestFirmSums(int sets)
{
  UINT32 tested = 0, bounds = 0, past = 0, wrong = 0;
  int n;
  printf("The first test of %d sets against a sum of its own:\n", sets);
  Sums = mmap(NULL, sizeof *Sums, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (Sums == MAP_FAILED)
     Fail("mmap");
  for (n = 0; n < sets; n++) {
     UINT32 i, longest;
     INT32 slot, scale;
     SumSeed = (UINT32)n * 7919u + 1;
     SumTasks = 2 + Draw(n % 8 == 0 ? XH3EDF_SLOTS - 1 : 3);
     scale = n % 3 == 0 ? 600 : n % 3 == 1 ? 60 : 12;
     SumMask = Draw(256);
     for (i = 0; i < SumTasks; i++) {
        SumTask *t = &SumSet[i];
        t->Event = Draw(4) == 0;
        t->Period = (INT32)(SumTasks + 2 + Draw((UINT32)scale));
        /* Periods and deadlines alike, often: arrivals at a deadline, and ties. */
        if (i > 0 && Draw(3) == 0)
           t->Period = SumSet[0].Period;
        t->Deadline = Draw(2) ? t->Period : t->Period - (INT32)Draw((UINT32)t->Period / 2);
        t->Wcet = Draw(3) == 0 ? (INT32)Draw(3) : (INT32)Draw((UINT32)t->Deadline / 3 + 1);
        t->Wcet = t->Wcet > t->Deadline ? t->Deadline : t->Wcet;
        t->K = (UINT8)(1 + Draw(6));
        t->M = (UINT8)(1 + Draw(t->K));
        t->First = Draw(4) == 0 ? (INT32)Draw(t->K) : 0;
        t->Share = Draw(3) == 0 ? (INT32)Draw(200) : 0;
     }
     if (!SumRun())
        continue;
     tested += 1;
     slot = Sums->Slot;
     wrong += Sums->Wrong || Sums->Admitted != (SumSet[slot].Wcet <= Sums->Longest);
     longest = (UINT32)Sums->Longest;
     if (Sums->Longest >= 0) {
        SumSet[slot].Wcet = (INT32)longest;
        bounds += 1;
        wrong += !SumRun() || Sums->Wrong || !Sums->Admitted;
     }
     if ((INT32)longest < SumSet[slot].Deadline) {
        SumSet[slot].Wcet = (INT32)longest + 1;
        past += 1;
        wrong += !SumRun() || Sums->Wrong || Sums->Admitted;
     }
     if (wrong != 0) {
        printf("  set %d, slot %d, longest %d\n", n, (int)slot, (int)longest);
        break;
     }
  }
  printf("  %u tested, %u at the longest execution, %u past it\n", (unsigned)tested,
         (unsigned)bounds, (unsigned)past);
  Check("  each tested in its turn, admitted to the tick", wrong == 0);
  Check("  sets enough", tested > (UINT32)sets / 3 && bounds > (UINT32)sets / 4 &&
                         past > (UINT32)sets / 4);
}
#undef DM
#endif /* ESCAPEMENT_FIRM */

/* THE EVENT-DRIVEN TASKS. Each takes a slot the kernel does not arm: a signal releases
** it by EDFREL, and the unit's server gives its deadline, the later of the time and the
** last deadline it gave, plus the task's workload; under deadline-monotonic scheduling,
** without a server, the time plus the workload. */

/* The first fields of an event's descriptor, as the kernel lays them out (FIFOQUEUE):
** the tests read the length of its queue, which counts its tasks, and what it holds. */
typedef struct {
  UINTPTR *Q;
  void *PendingOp;
  UINT32 Head, Tail, MaxIndex;
  UINT8 QueueLength;
} HostEvent;
#define EVENT_SIGNAL 0xFFFFu       /* the kernel's SIGNAL: a signal no task waited for */

/* Queued: The tasks that wait in an event's queue, or the markers it holds. */
static UINT32 Queued(void *event, BOOL markers)
{
  HostEvent *queue = event;
  UINT32 i, n = 0;
  for (i = 0; i < queue->QueueLength; i++)
     if (markers)
        n += queue->Q[i] == EVENT_SIGNAL;
     else
        n += queue->Q[i] != 0 && queue->Q[i] != EVENT_SIGNAL;
  return n;
}

/* What the unit holds of a slot. The kernel selects a slot in its start only. */
static UINT32 SlotCfg(UINT32 slot)
{
  HostXh3edfWrite(XH3EDF_EDFSEL, slot);
  return HostXh3edfRead(XH3EDF_EDFCFG);
}

static UINT32 SlotAbs(UINT32 slot)
{
  HostXh3edfWrite(XH3EDF_EDFSEL, slot);
  return HostXh3edfRead(XH3EDF_EDFABS);
}

/* The tasks of these modes, created through these two: Tasks keeps the workload of an
** event-driven task as its deadline, its period 0. */
static UINT32 Made = 0;

static BOOL Periodic(void task(void *), UINT32 period, UINT32 deadline, void *argument)
{
  if (!OSCreateTask(task, 0, (INT32)period, (INT32)deadline, argument))
     return FALSE;
  Tasks[Made].Period = period;
  Tasks[Made++].Deadline = deadline;
  return TRUE;
}

static BOOL Synchronous(void task(void *), INT32 workLoad, INT32 takes, void *event,
                        void *argument)
{
  if (!OSCreateSynchronousTask(task, workLoad, event, argument))
     return FALSE;
  Tasks[Made].Deadline = (UINT32)workLoad;
  Tasks[Made++].Takes = takes;
  return TRUE;
}

static void Take(INT32 ticks)
{
  while (ticks-- > 0) {
     Catch();
     Spend();
  }
}

/* Signal: A signal from a task, the interrupts unmasked: the core takes at once the line
** the release raises, where the test takes its interrupts at the ticks only. */
static void Signal(void *event)
{
  OSScheduleSuspendedTask(event);
  Interrupts();
}

/* Released: Called by each instance of an event-driven task as it starts. The server's
** deadlines grow, so the unit starts these instances in the order it released them:
** the deadline of each must be the later of its release and the deadline of the one
** started before it, plus its workload. Under deadline-monotonic scheduling there is no
** server, and the deadline is the release plus the workload. */
static UINT32 ServerLast = 0, ServerBreaks = 0, EventRuns = 0, Late = 0;
static void Released(void)
{
  UINT32 release = HostXh3edfRead(XH3EDF_EDFSTART), deadline = SlotAbs((UINT32)Current);
  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     UINT32 from = release;
  #else
     UINT32 from = (INT32)(ServerLast - release) > 0 ? ServerLast : release;
  #endif
  if (deadline != from + Tasks[Current].Deadline)
     ServerBreaks += 1;
  ServerLast = deadline;
  EventRuns += 1;
}

/* The end of an instance, which must come by the deadline the unit holds for it. */
static void InTime(void)
{
  if ((INT32)((UINT32)Now - SlotAbs((UINT32)Current)) > 0)
     Late += 1;
}

static void Suspend(void)
{
  InTime();
  OSSuspendSynchronousTask();
  Fail("a task returned from its suspension");
}

static void End(void)
{
  InTime();
  OSEndTask();
}

/* SignalerTask: A periodic task that signals an event at every instance. */
typedef struct {
  void *Event;
  UINT32 Runs;
} Signaler;

static void SignalerTask(void *argument)
{
  Signaler *signaler = argument;
  signaler->Runs += 1;
  Signal(signaler->Event);
  Take(1);
  End();
}

/* WriterTask: Writes one byte per instance; every SLOT_SIZE bytes a slot fills up, and
** OSWriteBuffer signals the buffer's event. */
#define SLOT_SIZE 4
typedef struct {
  void *Port;
  UINT32 Written, Reads, Wrong;
} Pipe;

static void WriterTask(void *argument)
{
  Pipe *pipe = argument;
  UINT8 byte = (UINT8)pipe->Written;
  pipe->Written += 1;
  if (OSWriteBuffer(pipe->Port, &byte, 1) != 1)
     pipe->Wrong += 1;
  Interrupts();                    /* the reader's line, as in Signal */
  Take(1);
  End();
}

/* ReaderTask: Woken by the buffer each time a slot fills up. It must find SLOT_SIZE
** consecutive bytes starting on a slot boundary, the last of them the last written,
** and nothing more to read once it has taken them with OS_READ_ONLY_ONCE. */
static void ReaderTask(void *argument)
{
  Pipe *pipe = argument;
  UINT8 data[SLOT_SIZE] = {0}, i;
  Released();
  pipe->Reads += 1;
  if (OSGetCopyBuffer(pipe->Port, OS_READ_ONLY_ONCE, data) != SLOT_SIZE ||
      data[0] % SLOT_SIZE || data[SLOT_SIZE - 1] != (UINT8)(pipe->Written - 1))
     pipe->Wrong += 1;
  for (i = 1; i < SLOT_SIZE; i++)
     if (data[i] != (UINT8)(data[0] + i))
        pipe->Wrong += 1;
  if (OSGetCopyBuffer(pipe->Port, OS_READ_ONLY_ONCE, data) != 0)
     pipe->Wrong += 1;
  Take(2);
  Suspend();
}

static BOOL WithinOne(UINT32 a, UINT32 b)
{
  return a <= b + 1 && b <= a + 1;
}

/* TestEvents: Five event-driven tasks, woken four different ways, two of them on one
** event, beside three periodic tasks, as test_scheduler's mode events.
** The unit keeps one signal that comes while a task runs or waits for its deadline: so
** does the task that signals itself. */
#define SELF_SIGNALS 5
static Signaler ToSignaled, ToShared;
static Pipe ToReader;
static void *SelfEvent;
static UINT32 SignaledRuns, SelfRuns, SharedRuns[2], SharedBreaks;
static int LastShared = -1;

static void SignaledTask(void *argument)
{
  (void)argument;
  Released();
  SignaledRuns += 1;
  Take(2);
  Suspend();
}

/* SelfTask: Woken first by a signal of the start's f, then signals itself while it runs,
** which the event's queue keeps until it suspends. */
static void SelfTask(void *event)
{
  Released();
  SelfRuns += 1;
  Take(1);
  if (SelfRuns <= SELF_SIGNALS)
     Signal(event);
  Take(1);
  Suspend();
}

/* SharedTask: Two tasks wait for one event; each signal wakes the one that has waited
** longest, so they take turns. */
static void SharedTask(void *argument)
{
  int who = (int)((UINT32 *)argument - SharedRuns);
  Released();
  SharedRuns[who] += 1;
  if (who == LastShared)
     SharedBreaks += 1;
  LastShared = who;
  Take(3);
  Suspend();
}

static void StartEvents(void *argument)
{
  (void)argument;
  Seen[0] = HostMasked;
  OSScheduleSuspendedTask(SelfEvent);
}

static void TestEvents(void)
{
  void *sharedEvent = OSCreateEventDescriptor(), *bufferEvent = OSCreateEventDescriptor();
  char label[80];
  printf("event-driven tasks beside periodic ones over 30,000 ticks\n\n");
  ToSignaled.Event = OSCreateEventDescriptor();
  SelfEvent = OSCreateEventDescriptor();
  ToShared.Event = sharedEvent;
  ToReader.Port = OSInitBuffer(SLOT_SIZE, OS_BUFFER_TYPE_3_SLOT, bufferEvent);
  Check("  eight tasks created, five of them event-driven",
        Periodic(SignalerTask, 100, 100, &ToSignaled) &&
        Synchronous(SignaledTask, 20, 2, ToSignaled.Event, NULL) &&
        Synchronous(SelfTask, 20, 2, SelfEvent, SelfEvent) &&
        Periodic(SignalerTask, 300, 300, &ToShared) &&
        Synchronous(SharedTask, 60, 3, sharedEvent, &SharedRuns[0]) &&
        Synchronous(SharedTask, 60, 3, sharedEvent, &SharedRuns[1]) &&
        Periodic(WriterTask, 50, 50, &ToReader) &&
        Synchronous(ReaderTask, 40, 2, bufferEvent, &ToReader));
  Check("  the kernel started", Run(30000, StartEvents));
  Check("  f ran with the interrupts masked", Seen[0] == 1);
  snprintf(label, sizeof label, "  one wake-up per signal: %u for %u", (unsigned)SignaledRuns,
           (unsigned)ToSignaled.Runs);
  Check(label, SignaledRuns <= ToSignaled.Runs && SignaledRuns + 1 >= ToSignaled.Runs &&
               ToSignaled.Runs == 300);
  snprintf(label, sizeof label, "  a signal from f, then to itself: %u runs",
           (unsigned)SelfRuns);
  Check(label, SelfRuns == SELF_SIGNALS + 1);
  snprintf(label, sizeof label, "  two waiters take turns: %u + %u for %u",
           (unsigned)SharedRuns[0], (unsigned)SharedRuns[1], (unsigned)ToShared.Runs);
  Check(label, SharedBreaks == 0 && WithinOne(SharedRuns[0], SharedRuns[1]) &&
               SharedRuns[0] + SharedRuns[1] <= ToShared.Runs &&
               SharedRuns[0] + SharedRuns[1] + 1 >= ToShared.Runs && ToShared.Runs == 100);
  snprintf(label, sizeof label, "  a full slot wakes its reader: %u for %u bytes",
           (unsigned)ToReader.Reads, (unsigned)ToReader.Written);
  Check(label, ToReader.Wrong == 0 && ToReader.Written == 600 &&
               WithinOne(ToReader.Reads, ToReader.Written / SLOT_SIZE));
  Check("  each deadline the server's, from its last or the time",
        ServerBreaks == 0 && EventRuns > 500);
  Check("  no deadline missed, no overrun", Late == 0 && OSGetOverruns() == 0);
  Check("  each instance ended with the interrupts masked", EndsUnmasked == 0);
}

/* TestSignals: Three event-driven tasks and a few signals, each at a chosen instant.
** Slots 0 and 1, of workloads 50 and 30, wait for the event E; slot 2, of workload 40,
** for F; f creates the periodic task of slot 3, which signals F at 0 and at 1000. The
** start queues the tasks of an event from the last created, as EscapementHard.c does:
** slot 1 is the first that E wakes.
**     0  f signals E: slot 1, deadline 30. The periodic task signals F: slot 2, behind
**        the server's 30, deadline 70. They run to 16.
**    20  an interrupt signals E twice: slot 0, deadline 70 + 50 = 120; slot 1, which
**        waits for its last deadline, 30. Slot 0 runs to 25.
**    22  an interrupt signals E twice more. No task waits: the first leaves the marker
**        in E's queue, and the unit is not told; the second finds the marker.
**    25  slot 0 suspends on the marker and releases itself: the unit keeps it until its
**        deadline, 120, and then gives 150 + 50 = 200.
**    30  slot 1 released, behind the server's 120: 150.
**   300, 310, 400, 410  an interrupt signals E: slots 1, 0, 1, 0, the order in which
**        they suspended.
*/
#define LOG 16
static struct { UINT32 Slot, Release, Deadline; } Log[LOG];
static UINT32 NbLog = 0;
static void *EventE, *EventF, *Alone;   /* Alone: an event no task was created for */
static Signaler ToF;

static void LoggedTask(void *argument)
{
  UINT32 slot = (UINT32)Current;
  if (argument != &Tasks[slot])
     Fail("an event-driven task called with another's argument");
  if (NbLog < LOG) {
     Log[NbLog].Slot = slot;
     Log[NbLog].Release = HostXh3edfRead(XH3EDF_EDFSTART);
     Log[NbLog].Deadline = SlotAbs(slot);
  }
  NbLog += 1;
  Released();
  Take(Tasks[slot].Takes);
  Suspend();
}

static void Waiter(void *argument)
{
  (void)argument;
  OSSuspendSynchronousTask();
}

static void BeforeSignals(void *argument)
{
  HostEvent *e = EventE;
  (void)argument;
  ToF.Event = EventF;
  Seen[0] = !OSCreateSynchronousTask(Waiter, 20, EventE, NULL) && e->QueueLength == 2 &&
            _OSXh3edfTasks[3].Entry == NULL;
  Seen[1] = Periodic(SignalerTask, 1000, 10, &ToF);
  Seen[2] = Queued(EventE, FALSE) == 2 && HostXh3edfRequest() < 0;
  OSScheduleSuspendedTask(Alone);
  Seen[5] = ((HostEvent *)Alone)->Q == NULL && HostXh3edfRequest() < 0;
  OSScheduleSuspendedTask(EventE);
  Seen[3] = SlotCfg(1) == (XH3EDF_CFG_READY | XH3EDF_CFG_ACTIVE) && SlotAbs(1) == 30 &&
            SlotCfg(0) == 0 && Queued(EventE, FALSE) == 1;
  Seen[4] = HostXh3edfRequest() == 0 && HostXh3edfRead(XH3EDF_EDFCTRL) == 0 &&
            HostXh3edfRead(XH3EDF_EDFTIME) == 0 && NbLog == 0;
}

/* NewTick: Whether the unit's time has moved since the device's handler last asked. */
static BOOL NewTick(UINT32 *time)
{
  static UINT32 last = 0xFFFFFFFFu;
  *time = HostXh3edfRead(XH3EDF_EDFTIME);
  if (*time == last)
     return FALSE;
  last = *time;
  return TRUE;
}

static UINT32 At[8];
static void SignalsDevice(void)
{
  UINT32 time;
  if (!NewTick(&time))
     return;
  switch (time) {
     case 20:
        OSScheduleSuspendedTask(EventE);
        OSScheduleSuspendedTask(EventE);
        At[0] = SlotCfg(0) == (XH3EDF_CFG_READY | XH3EDF_CFG_ACTIVE) && SlotAbs(0) == 120;
        At[1] = SlotCfg(1) == XH3EDF_CFG_PENDING && SlotAbs(1) == 30 &&
                Queued(EventE, FALSE) == 0 && Queued(EventE, TRUE) == 0;
        break;
     case 22:
        At[2] = Current == 0 && SlotCfg(0) == XH3EDF_CFG_ACTIVE;
        OSScheduleSuspendedTask(EventE);
        At[3] = Queued(EventE, TRUE) == 1 && SlotCfg(0) == XH3EDF_CFG_ACTIVE &&
                SlotCfg(1) == XH3EDF_CFG_PENDING;
        OSScheduleSuspendedTask(EventE);
        At[4] = Queued(EventE, TRUE) == 1 && Queued(EventE, FALSE) == 0 &&
                SlotCfg(0) == XH3EDF_CFG_ACTIVE && SlotCfg(1) == XH3EDF_CFG_PENDING;
        break;
     case 26:
        At[5] = SlotCfg(0) == XH3EDF_CFG_PENDING && SlotAbs(0) == 120 &&
                Queued(EventE, TRUE) == 0 && Queued(EventE, FALSE) == 0;
        break;
     case 36:
        At[6] = SlotCfg(1) == 0 && Queued(EventE, FALSE) == 1;
        break;
     case 126:
        At[7] = SlotCfg(0) == 0 && Queued(EventE, FALSE) == 2;
        break;
     case 300: case 310: case 400: case 410:
        OSScheduleSuspendedTask(EventE);
        break;
     default:
        break;
  }
}

static BOOL Logged(UINT32 from, UINT32 to)
{
  static const UINT32 want[10][3] = {
     {1, 0, 30}, {2, 0, 70}, {0, 20, 120}, {1, 30, 150}, {0, 120, 200},
     {1, 300, 330}, {0, 310, 380}, {1, 400, 430}, {0, 410, 480}, {2, 1000, 1040},
  };
  UINT32 i;
  for (i = from; i <= to; i++)
     if (Log[i].Slot != want[i][0] || Log[i].Release != want[i][1] ||
         Log[i].Deadline != want[i][2])
        return FALSE;
  return TRUE;
}

static void TestSignals(void)
{
  printf("signals from f, from a task and from an interrupt\n\n");
  EventE = OSCreateEventDescriptor();
  EventF = OSCreateEventDescriptor();
  Alone = OSCreateEventDescriptor();
  Check("  three event-driven tasks created, two for one event",
        Synchronous(LoggedTask, 50, 5, EventE, &Tasks[0]) &&
        Synchronous(LoggedTask, 30, 5, EventE, &Tasks[1]) &&
        Synchronous(LoggedTask, 40, 10, EventF, &Tasks[2]));
  Device = SignalsDevice;
  Check("  the kernel started", Run(1100, BeforeSignals));
  Check("  f creates no event-driven task: the queues are built", Seen[0]);
  Check("  f still creates a periodic task", Seen[1] && ToF.Runs == 2);
  Check("  f finds each task queued on its event, no slot released", Seen[2]);
  Check("  an event without a task has no queue: its signal does nothing", Seen[5]);
  Check("  a signal from f releases a slot, the time stopped at 0", Seen[3] && Seen[4]);
  Check("  its task runs at the start, its deadline its workload",
        Logged(0, 0));
  Check("  a signal from a task: behind the server's last deadline", Logged(1, 1));
  Check("  two signals from an interrupt: a slot released", At[0] && Logged(2, 2));
  Check("  and the other, which waits for its last deadline", At[1] && Logged(3, 3));
  Check("  a signal no task waits for: the marker, the unit not told",
        At[2] && At[3]);
  Check("  a second one finds the marker and adds nothing", At[4]);
  Check("  the task suspends on the marker: its release kept",
        At[5]);
  Check("  and released at its deadline, once", Logged(4, 4) && At[7]);
  Check("  a task that suspends with no signal waits on its event", At[6]);
  Check("  the tasks of one event woken in the order they suspended", Logged(5, 8));
  Check("  ten instances in all, each deadline the server's",
        NbLog == 10 && Logged(9, 9) && ServerBreaks == 0);
  Check("  no deadline missed, no overrun", Late == 0 && OSGetOverruns() == 0);
  Check("  each instance ended with the interrupts masked", EndsUnmasked == 0);
}

/* DEADLINE-MONOTONIC SCHEDULING. Each instance logs its slot, its start, its end and
** the deadline the unit holds for it. A device's interrupt sends the signals of
** DmSignals. */
#if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
#define DM_LOG 16
typedef struct {
  UINT32 Slot;
  INT32 Start, End;
  UINT32 Deadline;
} DmRun;
static DmRun DmRuns[DM_LOG];
static UINT32 NbDmRuns = 0;
static void *DmEvent[2];
static struct { INT32 At; void *Event; } DmSignals[4];
static UINT32 NbDmSignals = 0, NextDmSignal = 0;

static void DmTask(void *argument)
{
  UINT32 slot = (UINT32)Current, n = NbDmRuns++;
  (void)argument;
  if (n >= DM_LOG)
     Fail("more instances than the log holds");
  DmRuns[n].Slot = slot;
  DmRuns[n].Start = Now;
  DmRuns[n].Deadline = SlotAbs(slot);
  Take(Tasks[slot].Takes);
  DmRuns[n].End = Now;
  if (Tasks[slot].Period == 0)
     Suspend();
  End();
}

static BOOL DmPeriodic(UINT32 period, UINT32 deadline, INT32 takes)
{
  Tasks[Made].Takes = takes;
  return Periodic(DmTask, period, deadline, NULL);
}

static void DmDevice(void)
{
  for (; NextDmSignal < NbDmSignals && DmSignals[NextDmSignal].At <= Now;
       NextDmSignal++)
     OSScheduleSuspendedTask(DmSignals[NextDmSignal].Event);
}

static void DmSignal(INT32 at, void *event)
{
  DmSignals[NbDmSignals].At = at;
  DmSignals[NbDmSignals++].Event = event;
}

/* DmRan: Whether the instances are those of want, in the order of their starts. */
static BOOL DmRan(const DmRun *want, UINT32 n)
{
  UINT32 i;
  BOOL same = NbDmRuns == n;
  for (i = 0; i < NbDmRuns; i++) {
     same = same && DmRuns[i].Slot == want[i].Slot &&
            DmRuns[i].Start == want[i].Start &&
            DmRuns[i].End == want[i].End && DmRuns[i].Deadline == want[i].Deadline;
     printf("  slot %u from %d to %d, due at %u\n", (unsigned)DmRuns[i].Slot,
            (int)DmRuns[i].Start, (int)DmRuns[i].End, (unsigned)DmRuns[i].Deadline);
  }
  return same;
}

/* TestDm: At 15, slot 1 arrives due at 29, while slot 0 runs, due at 20. */
static void TestDm(void)
{
  static const DmRun want[] = {{1, 0, 2, 14}, {0, 2, 18, 20}, {1, 15, 17, 29}};
  printf("the shorter relative deadline first\n\n");
  Check("  two tasks created", DmPeriodic(100, 20, 14) && DmPeriodic(15, 14, 2));
  Check("  the kernel started", Run(29, NULL));
  Check("  the shorter preempts, though due later", DmRan(want, 3));
}

/* TestDmTies: Four tasks of one deadline. The signals of 4 wake slot 2, then slot 0,
** while slot 1 runs. */
static void TestDmTies(void)
{
  static const DmRun want[] = {{1, 0, 13, 40}, {0, 4, 7, 44}, {2, 13, 16, 44},
                               {3, 16, 18, 40}};
  printf("equal relative deadlines\n\n");
  DmEvent[0] = OSCreateEventDescriptor();
  DmEvent[1] = OSCreateEventDescriptor();
  Check("  four tasks created", Synchronous(DmTask, 40, 3, DmEvent[0], NULL) &&
        DmPeriodic(100, 40, 10) && Synchronous(DmTask, 40, 3, DmEvent[1], NULL) &&
        DmPeriodic(100, 40, 2));
  DmSignal(4, DmEvent[1]);
  DmSignal(4, DmEvent[0]);
  Device = DmDevice;
  Check("  the kernel started", Run(90, NULL));
  Check("  the task created first preempts, the others in their order", DmRan(want, 4));
}

/* TestDmEvents: f signals the events of slots 0 and 1: with a server, slot 1 would be
** due at 70, behind slot 2. The signal of 20 waits for slot 1's deadline, 40, and that
** of 41 gives slot 0 the deadline 41 + 30, which the signal of 50 waits for. */
static void DmStart(void *argument)
{
  (void)argument;
  OSScheduleSuspendedTask(DmEvent[0]);
  OSScheduleSuspendedTask(DmEvent[1]);
}

static void TestDmEvents(void)
{
  static const DmRun want[] = {{0, 0, 5, 30}, {1, 5, 10, 40}, {2, 10, 15, 50},
                               {1, 40, 50, 80}, {0, 41, 46, 71}, {0, 71, 76, 101}};
  printf("event-driven tasks, without a server\n\n");
  DmEvent[0] = OSCreateEventDescriptor();
  DmEvent[1] = OSCreateEventDescriptor();
  Check("  three tasks created", Synchronous(DmTask, 30, 5, DmEvent[0], NULL) &&
        Synchronous(DmTask, 40, 5, DmEvent[1], NULL) && DmPeriodic(100, 50, 5));
  DmSignal(20, DmEvent[1]);
  DmSignal(41, DmEvent[0]);
  DmSignal(50, DmEvent[0]);
  Device = DmDevice;
  Check("  the kernel started", Run(95, DmStart));
  Check("  each due a workload after its release, which waits for the last deadline",
        DmRan(want, 6));
}

/* TestDmUnit: A unit without the mode would schedule by EDF. */
static void TestDmUnit(void)
{
  printf("a unit without deadline-monotonic priorities\n\n");
  HostXh3edfHasDM = FALSE;
  Check("  the task created", DmPeriodic(10, 10, 1));
  Check("  the start refuses", !Run(100, NULL));
  Check("  before f and the port's initialisation, and runs no task",
        Initialized == 0 && NbDmRuns == 0);
}
#endif

/* TestTurns: Three event-driven tasks wait for one event, which a periodic task signals
** 60 times: they take turns, as in test_scheduler's mode eventturns. OSMalloc gives each
** word a small count: the bound at which the indices of the event's queue wrap, were it
** left as allocated, would be one that 3 does not divide. */
#define MAX_TURNS 100
static Signaler ToTurns;
static int TurnOrder[MAX_TURNS];
static UINT32 NbTurns = 0;

static void TurnTask(void *argument)
{
  Released();
  if (NbTurns < MAX_TURNS)
     TurnOrder[NbTurns] = (int)(UINTPTR)argument;
  NbTurns += 1;
  Take(2);
  Suspend();
}

static void TestTurns(void)
{
  UINT32 i, breaks = 0;
  BOOL made;
  char label[80];
  printf("three event-driven tasks on one event\n\n");
  HostMallocFill = HOST_FILL_COUNT;
  ToTurns.Event = OSCreateEventDescriptor();
  made = Periodic(SignalerTask, 100, 100, &ToTurns);
  for (i = 0; i < 3; i++)
     made = made && Synchronous(TurnTask, 30, 2, ToTurns.Event, (void *)(UINTPTR)i);
  Check("  the tasks created", made);
  Check("  the kernel started", Run(6000, NULL));
  snprintf(label, sizeof label, "  one wake-up per signal: %u for %u", (unsigned)NbTurns,
           (unsigned)ToTurns.Runs);
  Check(label, NbTurns == ToTurns.Runs && NbTurns == 60);
  for (i = 3; i < NbTurns && i < MAX_TURNS; i++)
     if (TurnOrder[i] != TurnOrder[i - 3])
        breaks += 1;
  snprintf(label, sizeof label, "  they take turns: %u out of order", (unsigned)breaks);
  Check(label, breaks == 0 && TurnOrder[0] != TurnOrder[1] && TurnOrder[1] != TurnOrder[2] &&
               TurnOrder[0] != TurnOrder[2]);
  Check("  each deadline the server's, none missed", ServerBreaks == 0 && Late == 0);
}

/* TestSuspend: An event-driven task of workload 20 in slot 1, beside the periodic task
** of slot 0, of period 50, which takes 120 ticks: released every 150 ticks, two of its
** arrivals skipped and counted each time. Each of its instances signals the event-driven
** task, whose first instance then signals itself before it suspends: the unit keeps
** that release until the deadline of the instance, 20 ticks after its release. The
** second instance suspends with no signal, and waits on its event. A device's interrupt
** looks at the slot and at the event's queue after each suspension. */
static void *SuspendEvent;
static UINT32 LongRuns, LongOverruns, SuspendRuns, SuspendOverruns, SuspendLate;
static UINT32 FoundPending, FoundWaiting, LastDeadline;

static void LongTask(void *argument)
{
  (void)argument;
  LongRuns += 1;
  LongOverruns = OSGetTaskOverruns();
  Signal(SuspendEvent);
  Take(120);
  OSEndTask();
}

static void SuspendingTask(void *argument)
{
  (void)argument;
  Released();
  SuspendRuns += 1;
  SuspendOverruns += OSGetTaskOverruns();
  /* The instance a pending signal released starts at the deadline of the one before. */
  if (SuspendRuns % 2 == 0 && HostXh3edfRead(XH3EDF_EDFSTART) != LastDeadline)
     SuspendLate += 1;
  LastDeadline = SlotAbs(1);
  Take(2);
  if (SuspendRuns % 2 == 1)
     Signal(SuspendEvent);
  Suspend();
}

static UINT8 Continue(void *argument)
{
  (void)argument;
  HookCalls += 1;
  return OS_OVERRUN_CONTINUE;
}

static void SuspendDevice(void)
{
  UINT32 time;
  if (!NewTick(&time))
     return;
  if (time % 150 == 3)
     FoundPending += SlotCfg(1) == XH3EDF_CFG_PENDING && Queued(SuspendEvent, FALSE) == 0 &&
                     Queued(SuspendEvent, TRUE) == 0;
  else if (time % 150 == 23)
     FoundWaiting += SlotCfg(1) == 0 && Queued(SuspendEvent, FALSE) == 1;
}

static void TestSuspend(void)
{
  printf("a suspension with a signal pending, and one without\n\n");
  SuspendEvent = OSCreateEventDescriptor();
  Check("  two tasks created", Periodic(LongTask, 50, 50, NULL) &&
                               Synchronous(SuspendingTask, 20, 2, SuspendEvent, NULL));
  OSSetOverrunHook(Continue);
  Device = SuspendDevice;
  Check("  the kernel started", Run(1500, NULL));
  Check("  two instances for each signal of the periodic task",
        LongRuns == 10 && SuspendRuns == 20);
  Check("  a signal pending at the suspension: the release kept",
        FoundPending == 10);
  Check("  and made at the deadline of the instance that suspended",
        SuspendLate == 0);
  Check("  no signal pending: the task waits, its slot at rest",
        FoundWaiting == 10);
  Check("  each deadline the server's, none missed", ServerBreaks == 0 && Late == 0);
  Check("  the periodic task's overruns counted, and to it",
        OSGetOverruns() == 20 && HookCalls == 20 && LongOverruns == 18);
  Check("  the event-driven task reads none of its own", SuspendOverruns == 0);
  Check("  each instance ended with the interrupts masked", EndsUnmasked == 0);
}

/* TestCreateEvents: The bounds of OSCreateSynchronousTask. A call refused must leave the
** event's queue as long as it was and the next slot free: the count of tasks on an event
** is the length of the queue the start allocates. An event counts its tasks in a byte,
** more than the unit has slots: the count is written here, to meet its bound. */
static void TestCreateEvents(void)
{
  HostEvent *event = OSCreateEventDescriptor(), *other = OSCreateEventDescriptor();
  UINT32 i;
  BOOL all = TRUE;
  printf("what OSCreateSynchronousTask refuses\n\n");
  HostMallocBudget = 0;
  Check("  an event descriptor when memory runs out", OSCreateEventDescriptor() == NULL);
  HostMallocBudget = -1;
  #define UNCHANGED(n, slot) (event->QueueLength == (n) && _OSXh3edfTasks[slot].Entry == NULL)
  Check("  a task without its event", !OSCreateSynchronousTask(Waiter, 20, NULL, NULL) &&
                                      UNCHANGED(0, 0));
  Check("  a workload of 0 or below", !OSCreateSynchronousTask(Waiter, 0, event, NULL) &&
                                      !OSCreateSynchronousTask(Waiter, -1, event, NULL) &&
                                      UNCHANGED(0, 0));
  Check("  a workload of 2^30", !OSCreateSynchronousTask(Waiter, 0x40000000, event, NULL) &&
                               UNCHANGED(0, 0));
  Check("  a workload of 1 taken, with its argument",
        OSCreateSynchronousTask(Waiter, 1, event, &all) && event->QueueLength == 1 &&
        _OSXh3edfTasks[0].Entry == Waiter && _OSXh3edfTasks[0].Argument == &all);
  Check("  a workload of 2^30 - 1 taken",
        OSCreateSynchronousTask(Waiter, 0x3FFFFFFF, event, NULL) && UNCHANGED(2, 2));
  event->QueueLength = 0xFF;
  Check("  a task on an event that has 255",
        !OSCreateSynchronousTask(Waiter, 20, event, NULL) && UNCHANGED(0xFF, 2));
  event->QueueLength = 0xFE;
  Check("  the 255th task of an event taken",
        OSCreateSynchronousTask(Waiter, 20, event, NULL) && UNCHANGED(0xFF, 3));
  event->QueueLength = 3;
  Check("  a periodic task between them", OSCreateTask(Nothing, 0, 100, 100, NULL));
  for (i = 4; i < XH3EDF_SLOTS; i++)
     all = all && OSCreateSynchronousTask(Waiter, 20, other, NULL);
  Check("  every slot taken", all && other->QueueLength == XH3EDF_SLOTS - 4);
  Check("  one more than the slots",
        !OSCreateSynchronousTask(Waiter, 20, other, NULL) &&
        !OSCreateSynchronousTask(Waiter, 20, event, NULL) && event->QueueLength == 3 &&
        other->QueueLength == XH3EDF_SLOTS - 4 && !OSCreateTask(Nothing, 0, 100, 100, NULL));
  #undef UNCHANGED
  /* The queue of the event of the last task created allocated, the other's not: the
  ** start goes from the last created to the first. */
  HostMallocBudget = 1;
  Check("  the start when memory runs out for an event's queue", !Run(100, NULL));
  HostMallocBudget = -1;
  Check("  before anything else: the port not asked, the time stopped",
        Initialized == 0 && HostTimerInitialised == 0 &&
        HostXh3edfRead(XH3EDF_EDFCTRL) == CTRL_STOPPED);
}

/* THE SLOT BUFFERS AND THE FIFO QUEUE, which this kernel has from EscapementHard.c, byte
** for byte (tools/check_shared.py), between tasks of this kernel. Alone, test_ipc drives
** them on this kernel as on the three others (test_ipc_xh3). */

/* TestBuffers: A writer task and its reader for each kind of buffer, the slot of the
** 3-slot one filled every 200 ticks and that of the 4-slot one every 280. */
static void TestBuffers(void)
{
  static Pipe three, four;
  void *event3 = OSCreateEventDescriptor(), *event4 = OSCreateEventDescriptor();
  printf("a writer task and its reader, through each kind of slot buffer\n\n");
  three.Port = OSInitBuffer(SLOT_SIZE, OS_BUFFER_TYPE_3_SLOT, event3);
  four.Port = OSInitBuffer(SLOT_SIZE, OS_BUFFER_TYPE_4_SLOT, event4);
  Check("  a slot type that does not exist is refused", OSInitBuffer(SLOT_SIZE, 2, NULL) == NULL);
  Check("  four tasks created", Periodic(WriterTask, 50, 50, &three) &&
                                Synchronous(ReaderTask, 40, 2, event3, &three) &&
                                Periodic(WriterTask, 70, 70, &four) &&
                                Synchronous(ReaderTask, 40, 2, event4, &four));
  Check("  the kernel started", Run(14000, NULL));
  Check("  3-slot: each full slot wakes the reader, which finds it, once",
        three.Written == 280 && three.Reads == 70 && three.Wrong == 0);
  Check("  4-slot: the same", four.Written == 200 && four.Reads == 50 && four.Wrong == 0);
  Check("  each deadline the server's, none missed", ServerBreaks == 0 && Late == 0);
}

/* The producer of the mode fifo: a node or two at each instance, a signal after each,
** so that the consumer preempts it between two nodes; at every fifth instance five
** nodes asked of a pool of four, and one signal after them. */
#define NODES     4
#define NODE_SIZE 8
static void *Fifo, *FifoEvent;
static UINT32 ProducerRuns, ConsumerRuns, Produced, Consumed, FifoWrong, FifoFull;

static void ProducerTask(void *argument)
{
  BOOL burst = ProducerRuns % 5 == 4;
  UINT32 i, n = burst ? NODES + 1 : 1 + ProducerRuns % 2;
  (void)argument;
  ProducerRuns += 1;
  for (i = 0; i < n; i++) {
     UINT32 *node = OSGetFreeNodeFIFO(Fifo);
     if (node == NULL) {
        FifoFull += 1;
        break;
     }
     *node = Produced;
     if (!OSEnqueueFIFO(Fifo, node, (UINT16)Produced))
        FifoWrong += 1;
     Produced += 1;
     if (!burst)
        Signal(FifoEvent);
  }
  if (burst)
     Signal(FifoEvent);
  Take(1);
  End();
}

static void ConsumerTask(void *argument)
{
  UINT32 *node;
  UINT16 size;
  (void)argument;
  Released();
  ConsumerRuns += 1;
  while ((node = OSDequeueFIFO(Fifo, &size)) != NULL) {
     if (*node != Consumed || size != (UINT16)Consumed)
        FifoWrong += 1;
     Consumed += 1;
     OSReleaseNodeFIFO(Fifo, node);
  }
  Take(1);
  Suspend();
}

static void TestFIFO(void)
{
  printf("a producer task and its consumer, through a FIFO queue\n\n");
  Fifo = OSInitFIFOQueue(NODES, NODE_SIZE);
  FifoEvent = OSCreateEventDescriptor();
  Check("  two tasks created", Periodic(ProducerTask, 40, 40, NULL) &&
                               Synchronous(ConsumerTask, 8, 1, FifoEvent, NULL));
  Check("  the kernel started", Run(4000, NULL));
  Check("  every node produced is consumed, in order, with its size",
        ProducerRuns == 100 && Produced == 200 && Consumed == Produced && FifoWrong == 0);
  Check("  the consumer preempts the producer between two nodes", ConsumerRuns == 140);
  Check("  the pool empty at the fifth node of each burst", FifoFull == 20);
  Check("  each deadline the server's, none missed", ServerBreaks == 0 && Late == 0);
}

/* TestCore: The unit's registers are each core's: a signal from core 1 would release
** the slot of its own unit. DEBUG_MODE stops there, before the task leaves its event's
** queue. In a child process, as the overruns that stop; on core 0 the same run ends.
** The child that stops leaves no profile: the kernel's line is one that
** tools/coverage.py is told the tests do not reach, and fails on if they do. */
#define STOPPED_AT_CORE 52
static void StoppedAtCore(int signal)
{
  (void)signal;
  _exit(STOPPED_AT_CORE + (SignaledRuns == 0 ? 1 : 0) +
        (Queued(ToSignaled.Event, FALSE) == 1 && SlotCfg(1) == 0 ? 2 : 0));
}

static void CoreStopsIn(unsigned core, const char *label)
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
     Watchdog(StoppedAtCore, 1);
     ToSignaled.Event = OSCreateEventDescriptor();
     (void)Periodic(SignalerTask, 100, 100, &ToSignaled);
     (void)Synchronous(SignaledTask, 20, 2, ToSignaled.Event, NULL);
     HostXh3edfCore = core;
     Run(300, NULL);
     ChildExit(SignaledRuns == 3 ? 0 : 1);   /* ran to the end: the kernel did not stop */
  }
  waitpid(child, &status, 0);
  Check(label, WIFEXITED(status) && WEXITSTATUS(status) == (core ? STOPPED_AT_CORE + 3 : 0));
}

static void TestCore(void)
{
  printf("a signal from the other core, under DEBUG_MODE\n\n");
  CoreStopsIn(0, "  from core 0: the task released, the run ends");
  CoreStopsIn(1, "  from core 1: the kernel stops, the task left on its event");
}

#ifdef ESCAPEMENT_LIVE_TASKS
/* TASKS CREATED AND DELETED WHILE THE KERNEL RUNS (ESCAPEMENT_LIVE_TASKS=4, the build
** test_xh3kernel_live, whose pool takes the slots 4 to 7). A task of the pool records its
** instances: each must start at its creation plus a whole number of periods, end by its
** deadline, and come before its deletion. */
typedef struct {
  UINT32 Period, Deadline;
  INT32 Takes, Created, DeletedAt;   /* DeletedAt: -1 until deleted */
  UINT32 Runs, Wrong, Ghosts, Late, OverrunsSeen, DeleteSelfAt;
  BOOL SelfDeleted, Masks;           /* Masks: its instances run masked throughout */
  void *Handle;
} LiveRec;
static LiveRec LiveA, LiveB, LiveC, LiveD, LiveF, LiveG, LiveI, LiveW, LiveX, LiveY;
static BOOL LiveWDeleted = FALSE;
/* Calls from a task that left the interrupts masked, and from a masked handler that
** unmasked them. */
static UINT32 LiveLeftMasked = 0, LiveLeftUnmasked = 0;

/* LiveWork: Its release read as its absolute deadline less its deadline: EDFSTART gives
** a slot no longer periodic its next arrival instead (hazard3_edf.v, start_top). */
static void LiveWork(void *argument)
{
  LiveRec *rec = argument;
  INT32 start, left = rec->Takes;
  if (Current < 4)
     Fail("a task of the pool run in a slot outside it");
  HostXh3edfWrite(XH3EDF_EDFSEL, (UINT32)Current);
  start = (INT32)HostXh3edfRead(XH3EDF_EDFABS) - (INT32)rec->Deadline;
  if (start != rec->Created + (INT32)(rec->Runs * rec->Period))
     rec->Wrong += 1;
  if (rec->DeletedAt >= 0 && start > rec->DeletedAt)
     rec->Ghosts += 1;
  rec->Runs += 1;
  rec->OverrunsSeen = OSGetTaskOverruns();
  if (rec->Masks)
     _OSDisableInterrupts();
  while (left-- > 0) {
     Catch();
     Spend();
  }
  if (rec->DeleteSelfAt == rec->Runs) {
     rec->SelfDeleted = OSDeleteTaskLive(rec->Handle);
     rec->DeletedAt = start + 1;
     LiveLeftMasked += (HostMasked != 0) != rec->Masks;
  }
  if (Now - (start + (INT32)rec->Deadline) > 0)
     rec->Late += 1;
  OSEndTask();
}

/* LiveCreate: A task of the pool created now, at the unit's time. */
static void *LiveCreate(LiveRec *rec, UINT32 period, UINT32 deadline, INT32 takes)
{
  memset(rec, 0, sizeof *rec);
  rec->Period = period;
  rec->Deadline = deadline;
  rec->Takes = takes;
  rec->DeletedAt = -1;
  rec->Created = (INT32)HostXh3edfRead(XH3EDF_EDFTIME);
  rec->Handle = OSCreateTaskLive(LiveWork, 0, (INT32)period, (INT32)deadline, rec);
  return rec->Handle;
}

static BOOL LiveDelete(LiveRec *rec)
{
  rec->DeletedAt = (INT32)HostXh3edfRead(XH3EDF_EDFTIME);
  return OSDeleteTaskLive(rec->Handle);
}

static BOOL LiveOk(const LiveRec *rec, UINT32 runs)
{
  return rec->Runs == runs && rec->Wrong == 0 && rec->Ghosts == 0 && rec->Late == 0;
}

/* The controller, slot 0, period 10: its instance n acts at 10n. */
static UINT32 LiveStep = 0;
static int LiveUnset;   /* what LiveE and LiveH hold until the controller sets them */
static void *LiveE = &LiveUnset, *LiveH = &LiveUnset;
static BOOL LiveTwice = TRUE, LiveForeign = TRUE, LiveNull = TRUE, LiveDeletedC = FALSE,
            LiveDeletedD = FALSE;

static void LiveController(void *argument)
{
  static int foreign;
  (void)argument;
  switch (LiveStep++) {
  case 1:   /* t = 10: the pool filled, a fifth refused */
     (void)LiveCreate(&LiveC, 7, 7, 1);
     (void)LiveCreate(&LiveD, 30, 30, 12);
     LiveE = OSCreateTaskLive(LiveWork, 0, 10, 10, NULL);
     break;
  case 2:   /* t = 20: C deleted between two instances, once only */
     LiveDeletedC = LiveDelete(&LiveC);
     LiveTwice = OSDeleteTaskLive(LiveC.Handle);
     LiveForeign = OSDeleteTaskLive(&foreign);
     LiveNull = OSDeleteTaskLive(NULL);
     break;
  case 3:   /* t = 30: C's slot taken again */
     (void)LiveCreate(&LiveF, 5, 5, 1);
     break;
  case 5:   /* t = 50: D deleted in its instance of 40, which goes on; B's slot free */
     LiveDeletedD = LiveDelete(&LiveD);
     (void)LiveCreate(&LiveG, 10, 10, 1);
     LiveH = OSCreateTaskLive(LiveWork, 0, 10, 10, NULL);
     break;
  case 7:   /* t = 70: D's instance has ended, its slot free */
     (void)LiveCreate(&LiveI, 10, 10, 1);
     break;
  default:
     break;
  }
  LiveLeftMasked += HostMasked != 0;
  Catch();
  Spend();
  OSEndTask();
}

static void LiveStart(void *argument)
{
  (void)argument;
  (void)LiveCreate(&LiveB, 20, 20, 2);   /* in f: armed with the others, once */
  LiveB.DeleteSelfAt = 3;
}

static void TestLive(void)
{
  BOOL early;
  printf("tasks of the pool created and deleted before the start, in f and as it runs\n\n");
  Check("  the controller created", OSCreateTask(LiveController, 0, 10, 10, NULL));
  /* A period of 2^31 ticks, a deadline of 0, one past the period. */
  Check("  the timings OSCreateTask refuses refused", OSCreateTaskLive(LiveWork, 2, 0, 10, &LiveA) == NULL &&
        OSCreateTaskLive(LiveWork, 0, 10, 0, &LiveA) == NULL &&
        OSCreateTaskLive(LiveWork, 0, 10, 11, &LiveA) == NULL);
  Check("  a task of the pool created before the start", LiveCreate(&LiveA, 10, 10, 1) != NULL);
  early = OSDeleteTaskLive(LiveA.Handle);
  Check("  and not deleted before it is released", !early);
  Check("  the kernel started", Run(100, LiveStart));
  Check("  released at the start, every period", LiveOk(&LiveA, 10));
  Check("  created in f: released at the start too, once", LiveOk(&LiveB, 3));
  Check("  a task deletes itself in an instance, which ends; none after",
        LiveB.SelfDeleted);
  Check("  created as it runs: released at once, every period", LiveOk(&LiveC, 2) &&
        LiveOk(&LiveF, 14) && LiveOk(&LiveG, 5) && LiveOk(&LiveI, 3));
  Check("  four handles, a fifth refused", LiveA.Handle != NULL && LiveB.Handle != NULL &&
        LiveC.Handle != NULL && LiveD.Handle != NULL && LiveA.Handle != LiveB.Handle &&
        LiveA.Handle != LiveC.Handle && LiveA.Handle != LiveD.Handle &&
        LiveB.Handle != LiveC.Handle && LiveB.Handle != LiveD.Handle &&
        LiveC.Handle != LiveD.Handle && LiveE == NULL);
  Check("  deleted between instances: no release after", LiveDeletedC);
  Check("  deleted once; a handle not of the pool, or NULL, refused",
        !LiveTwice && !LiveForeign && !LiveNull);
  Check("  the slot of a task ended taken again, its handle", LiveF.Handle == LiveC.Handle);
  Check("  deleted in an instance: it ends, none after", LiveDeletedD && LiveOk(&LiveD, 2));
  Check("  its slot kept until then", LiveG.Handle == LiveB.Handle && LiveH == NULL);
  Check("  then taken again", LiveI.Handle == LiveD.Handle);
  Check("  no overrun", OSGetOverruns() == 0);
  Check("  each call left the interrupts unmasked, as the task had them",
        LiveLeftMasked == 0);
}

/* TestLiveHook: A task of the pool that overruns, deleted by the overrun hook; its slot
** given by a device's interrupt to a task that does not see its overrun. */
static BOOL LiveHookDeleted = FALSE;
static UINT32 LiveHookCalls = 0;
static UINT8 LiveHook(void *argument)
{
  LiveHookCalls += 1;
  if (argument == &LiveX) {
     LiveX.DeletedAt = (INT32)HostXh3edfRead(XH3EDF_EDFTIME);
     LiveHookDeleted = OSDeleteTaskLive(LiveX.Handle);
     LiveLeftUnmasked += HostMasked == 0;
  }
  return OS_OVERRUN_CONTINUE;
}

static void LiveDevice(void)
{
  if (Now == 40 && LiveY.Handle == NULL) {
     (void)LiveCreate(&LiveY, 10, 10, 1);
     LiveLeftUnmasked += HostMasked == 0;
     /* Released by its creation, a task deleted at once: that instance only. */
     (void)LiveCreate(&LiveW, 10, 10, 1);
     LiveWDeleted = LiveDelete(&LiveW);
  }
}

static void LiveIdle(void *argument)
{
  (void)argument;
  Catch();
  Spend();
  OSEndTask();
}

static void TestLiveHook(void)
{
  printf("a task of the pool deleted by the overrun hook, its slot given again\n\n");
  Check("  a periodic task created", OSCreateTask(LiveIdle, 0, 50, 50, NULL));
  Check("  a task of the pool that takes 25 of its 10", LiveCreate(&LiveX, 10, 10, 25) != NULL);
  OSSetOverrunHook(LiveHook);
  Device = LiveDevice;
  Check("  the kernel started", Run(100, NULL));
  Device = NULL;
  Check("  its overrun at 10 counted, the hook deleting it",
        LiveHookDeleted && LiveHookCalls == 1 && OSGetOverruns() == 1);
  Check("  its instance ended, none after", LiveX.Runs == 1 && LiveX.Ghosts == 0);
  Check("  its slot given by an interrupt", LiveY.Handle == LiveX.Handle);
  Check("  to a task released at once, every period", LiveOk(&LiveY, 6));
  Check("  which sees no overrun of its own", LiveY.OverrunsSeen == 0);
  Check("  the hook and the handler left masked, as they were",
        LiveLeftUnmasked == 0);
  Check("  a task deleted as soon as created: released, its one instance run",
        LiveW.Handle != NULL && LiveWDeleted && LiveW.Runs == 1 && LiveW.Ghosts == 0);
}
/* TestLiveOverrun: A task of the pool that masks the interrupts through its instance,
** past its next arrival and that of a lower slot of the pool, then deletes itself and
** ends: the handler of the timer interrupt finds both overruns, the lower slot's first,
** and its hook creates a task, which must not take the slot whose overrun is still to
** count, nor be charged with it. */
static void *LiveHookArgs[8];
static UINT32 LiveHookArgCount = 0;
static LiveRec LiveZ;
static UINT8 LiveOverrunHook(void *argument)
{
  if (LiveHookArgCount < 8)
     LiveHookArgs[LiveHookArgCount] = argument;
  LiveHookArgCount += 1;
  if (argument == &LiveY && LiveZ.Handle == NULL)
     (void)LiveCreate(&LiveZ, 50, 50, 1);
  return OS_OVERRUN_CONTINUE;
}

static void TestLiveOverrun(void)
{
  printf("an overrun left to count when a hook creates a task of the pool\n\n");
  Check("  a periodic task created", OSCreateTask(LiveIdle, 0, 50, 50, NULL));
  Check("  a task of the pool of period 10, slot 4",
        LiveCreate(&LiveY, 10, 10, 1) != NULL);
  Check("  one that takes 22 of its 20 masked, slot 5",
        LiveCreate(&LiveX, 20, 5, 22) != NULL);
  LiveX.Masks = TRUE;
  LiveX.DeleteSelfAt = 1;
  OSSetOverrunHook(LiveOverrunHook);
  Check("  the kernel started", Run(60, NULL));
  Check("  it deleted itself, its overrun counted with the other's",
        LiveX.SelfDeleted && LiveX.Runs == 1 && OSGetOverruns() == 2);
  Check("  the hook told of each, with its own argument, in the order of the slots",
        LiveHookArgCount == 2 && LiveHookArgs[0] == &LiveY &&
        LiveHookArgs[1] == &LiveX);
  Check("  the task the hook created kept off the slot left to count",
        LiveZ.Handle != NULL && LiveZ.Handle != LiveX.Handle);
  Check("  and charged with no overrun", LiveZ.Runs > 0 && LiveZ.OverrunsSeen == 0);
}
/* TestLiveSlots: The pool takes the unit's last slots: OSCreateTask and
** OSCreateSynchronousTask stop before them. */
static void TestLiveSlots(void)
{
  UINT32 i;
  BOOL taken = TRUE;
  void *event = OSCreateEventDescriptor();
  printf("the slots the pool leaves to the other tasks\n\n");
  for (i = 0; i < XH3EDF_SLOTS - ESCAPEMENT_LIVE_TASKS; i++)
     taken = taken && OSCreateTask(LiveIdle, 0, 50, 50, NULL);
  Check("  as many periodic tasks as the slots outside the pool", taken);
  Check("  one more refused", !OSCreateTask(LiveIdle, 0, 50, 50, NULL));
  Check("  an event-driven one too", event != NULL &&
        !OSCreateSynchronousTask(LiveIdle, 10, event, NULL));
}
#endif /* ESCAPEMENT_LIVE_TASKS */

/* A kernel that loops would hold the run for ever. */
static void Timeout(int signal)
{
  static const char message[] = "\nFAILED: the kernel did not return in 20 s "
                                "of user time\n";
  (void)signal;
  (void)!write(STDOUT_FILENO, message, sizeof message - 1);
  _exit(1);
}

int main(int argc, char *argv[])
{
  setvbuf(stdout, NULL, _IOLBF, 0);
  Watchdog(Timeout, 20);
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
  #ifndef ESCAPEMENT_BUDGET
     else if (argc > 1 && strcmp(argv[1], "budget") == 0)
        TestBudget();
  #else
     else if (argc > 1 && strcmp(argv[1], "budgets") == 0)
        TestBudgets();
     else if (argc > 1 && strcmp(argv[1], "budgetstop") == 0)
        TestBudgetStop();
     else if (argc > 1 && strcmp(argv[1], "budgetcore") == 0)
        TestBudgetCore();
  #endif
  #ifdef ESCAPEMENT_UMODE
     else if (argc > 1 && strcmp(argv[1], "user") == 0)
        TestUser(FALSE);
     else if (argc > 1 && strcmp(argv[1], "userover") == 0)
        TestUser(TRUE);
     else if (argc > 1 && strcmp(argv[1], "userquiet") == 0)
        TestUserQuiet();
  #endif
  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     else if (argc > 1 && strcmp(argv[1], "dm") == 0)
        TestDm();
     else if (argc > 1 && strcmp(argv[1], "dmties") == 0)
        TestDmTies();
     else if (argc > 1 && strcmp(argv[1], "dmevents") == 0)
        TestDmEvents();
     else if (argc > 1 && strcmp(argv[1], "dmunit") == 0)
        TestDmUnit();
  #endif
  #ifdef ESCAPEMENT_FIRM
     else if (argc > 1 && strcmp(argv[1], "firm") == 0)
        TestFirmCreate();
     else if (argc > 1 && strcmp(argv[1], "firmstart") == 0)
        TestFirmStart();
     else if (argc > 2 && strcmp(argv[1], "firmevents") == 0)
        TestFirmEvents(atoi(argv[2]));
     else if (argc > 2 && strcmp(argv[1], "firmduring") == 0)
        TestFirmDuring(atoi(argv[2]));
     else if (argc > 1 && strcmp(argv[1], "firmtime") == 0)
        TestFirmTime();
     else if (argc > 2 && strcmp(argv[1], "firmchoice") == 0)
        TestFirmChoice(atoi(argv[2]));
     else if (argc > 1 && strcmp(argv[1], "firmread") == 0)
        TestFirmRead();
     else if (argc > 1 && strcmp(argv[1], "firmlast") == 0)
        TestFirmLast();
     else if (argc > 1 && strcmp(argv[1], "firmwrap") == 0)
        TestFirmWrap();
     else if (argc > 2 && strcmp(argv[1], "firmsums") == 0)
        TestFirmSums(atoi(argv[2]));
     else if (argc > 2 && strcmp(argv[1], "firmheavy") == 0)
        TestFirmHeavy(atoi(argv[2]));
  #endif
  #ifdef ESCAPEMENT_LEAD
     else if (argc > 1 && strcmp(argv[1], "lead") == 0)
        TestLead();
     else if (argc > 1 && strcmp(argv[1], "leadshort") == 0)
        TestLeadShort();
     else if (argc > 1 && strcmp(argv[1], "leaddeleted") == 0)
        TestLeadLive(0);
     else if (argc > 1 && strcmp(argv[1], "leadwait") == 0)
        TestLeadLive(1);
  #endif
  #if defined(ESCAPEMENT_BUDGET) && defined(ESCAPEMENT_LIVE_TASKS)
     else if (argc > 1 && strcmp(argv[1], "budgetlive") == 0)
        TestBudgetLive();
     else if (argc > 1 && strcmp(argv[1], "budgetboth") == 0)
        TestBudgetBoth();
     else if (argc > 1 && strcmp(argv[1], "budgetgone") == 0)
        TestBudgetGone(20);
     else if (argc > 1 && strcmp(argv[1], "budgetgonelong") == 0)
        TestBudgetGone(50);
  #endif
  else if (argc > 1 && strcmp(argv[1], "slots") == 0)
     TestSlots();
  else if (argc > 1 && strcmp(argv[1], "events") == 0)
     TestEvents();
  else if (argc > 1 && strcmp(argv[1], "signals") == 0)
     TestSignals();
  else if (argc > 1 && strcmp(argv[1], "turns") == 0)
     TestTurns();
  else if (argc > 1 && strcmp(argv[1], "suspend") == 0)
     TestSuspend();
  else if (argc > 1 && strcmp(argv[1], "createevents") == 0)
     TestCreateEvents();
  else if (argc > 1 && strcmp(argv[1], "buffers") == 0)
     TestBuffers();
  else if (argc > 1 && strcmp(argv[1], "fifo") == 0)
     TestFIFO();
  else if (argc > 1 && strcmp(argv[1], "core") == 0)
     TestCore();
  #ifdef ESCAPEMENT_LIVE_TASKS
     else if (argc > 1 && strcmp(argv[1], "live") == 0)
        TestLive();
     else if (argc > 1 && strcmp(argv[1], "livehook") == 0)
        TestLiveHook();
     else if (argc > 1 && strcmp(argv[1], "liveovr") == 0)
        TestLiveOverrun();
     else if (argc > 1 && strcmp(argv[1], "liveslots") == 0)
        TestLiveSlots();
  #endif
  else if (argc > 1) {
     printf("FAILED: \"%s\" is no mode of this test, or lacks its argument\n", argv[1]);
     return 1;
  }
  else
     TestSchedule();
  printf("\n%s\n", Failures ? "FAILURES" : "all checks passed");
  return Failures ? 1 : 0;
}
