/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File test_scheduler.c: Exercises the scheduler on the host.
**
** The kernel is compiled as it ships; only the target layer is simulated, so what runs
** here is the scheduling code itself. Time is a variable, which buys two things the
** board cannot give: task sets far larger than the three an example carries, and the
** 2^30 wraparound of the kernel clock, eighteen minutes away on hardware.
**
** Up to twenty-three runs, one per process since the kernel keeps its state in statics:
**   test_scheduler           ten tasks, the clock advanced one tick at a time
**   test_scheduler create    what the kernel refuses to create
**   test_scheduler priority  an event-driven task created before tasks of shorter deadline
**   test_scheduler wrap      long periods, the clock jumped from one event to the next
**                            across three wraparounds
**   test_scheduler wrapinside the same, the counter wrapping inside the timer handler
**   test_scheduler wrapsim   the same, an instance ending just before a wraparound
**   test_scheduler wrapevents the same, an event-driven task waiting across them
**   test_scheduler lull      one event-driven task woken every 400 s, nothing in between
**   test_scheduler events    event-driven tasks woken by periodic tasks, by themselves
**                            and by a buffer slot filling up
**   test_scheduler suspend   an event-driven task ending at its deadline, the soft timer
**                            interrupt taken inside it
**   test_scheduler signalinside an interrupt signaling an event-driven task as it suspends
**   test_scheduler busy      tasks that take time, each instance its WCET
**   test_scheduler early     the same, instances ending before their WCET
**   test_scheduler slack     the same, one instance leaving time to others
**   test_scheduler expiry    the same, the time left running out while the processor idles
**   test_scheduler reclaim   the same, the time left slowing down a task that is not the last
**   test_scheduler reuse     the same, that time wanted by two tasks in turn
**   test_scheduler overrun   the same, a task taking six times its WCET
**   test_scheduler overrunskip an instance unfinished at its next release, the hook going
**                            on: that release skipped, the overruns counted
**   test_scheduler overrunstop the same without a hook, in a child process: the kernel stops
**   test_scheduler overrunlate the timer's handler late by several periods: each release
**                            due skipped, the arrival queue whole
**   test_scheduler optionalbehind an optional instance dropped at its release behind another
**                            of an earlier deadline; soft kernel under EDF only
**   test_scheduler overrunadmitted an optional instance admitted and preempted before it
**                            starts, released again: dropped, the queue whole; soft kernel
**                            under EDF only
**   test_scheduler minspeed  the same, the power-aware kernel kept above its slowest speed
**   test_scheduler firm      (m,k)-firm tasks under overload, soft kernel only
**   test_scheduler firmwrap  optional instances across the wraparound, soft kernel only
**   test_scheduler firmwrapend an instance ending at the very tick of the wraparound,
**                            soft kernel under EDF only
**   test_scheduler firmlong  an optional instance of 2^23 ticks, soft kernel only
**   test_scheduler firmevents (m,k)-firm tasks beside an event-driven one, soft kernel only
**   test_scheduler live      tasks of the pool created and deleted as the kernel runs,
**                            the builds *_live* only (ESCAPEMENT_LIVE_TASKS)
**   test_scheduler livewrap  the same, one created just before the wraparound, one from
**                            inside the timer's handler
**   test_scheduler liveonly  the same, no other task
**   test_scheduler liveoverrun the same, one deleting itself in an instance that overruns
**   test_scheduler livehook  the same, one deleted by the overrun hook as it is due
**   test_scheduler livewraprace the same, one created as the counter wraps inside the
**                            handler; livewraplate, its overflow interrupt taken late
**   test_scheduler livewrapfirst the same at the first wraparound, no other task
**   test_scheduler fuzz      a task set made of the bytes on the standard input, for a
**                            fuzzer (tools/fuzz.sh); fuzz dump prints it instead
**
** Under the power-aware kernel every run also checks the speeds it asks for: always one
** of its operating points; below the fastest as well as at it where slowing down is
** possible; the fastest only with event-driven tasks in the set, or under DRA when tasks
** leave it nothing to reclaim. Only the runs of tasks that take time let the speed
** stretch the time a task takes.
**
** Tasks do not run on a stack of their own — there is no context switch here. The test
** calls the elected task itself, which is enough to observe what the scheduler decided.
** A soft timer interrupt requested by a task is served as soon as that task returns, or,
** where a run asks for it, at once inside the task, the tasks it elects running on top.
** The one OSSuspendSynchronousTask raises is always taken inside it, where the task waits
** (AwaitSoftTimer, #102).
*/

#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "Escapement.h"
#include "watchdog.h"

/* ChildExit: A child process ends with _exit, which skips the handler that writes its
** profile under tools/coverage.py: what only a child ran, the ends at the wrap of the
** counter among it, counted for nothing until 2026-10-06. The profile is written first. */
#ifdef HOST_COVERAGE
   int __llvm_profile_write_file(void);
#endif
static void ChildExit(int status)
{
  #ifdef HOST_COVERAGE
     (void)__llvm_profile_write_file();
  #endif
  _exit(status);
}

/* The tests of the power-aware kernel need a policy: their mirrors below assume one
** (#126). */
#if defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == NONE
   #error "NONE is not a policy of the host tests: the power-aware kernel needs one"
#endif

/* Mirror of the head of the task control block, as far as the test reads it. Declared
** here rather than shared because the kernels keep it private; the compiler lays it out
** the same way from the same declaration. The layout is not the same in every build:
** under deadline-monotonic scheduling EscapementHard.c inserts a priority byte after the
** state and drops the two deadline fields, which moves everything after them — reading a
** deadline through the wrong mirror returns a neighbouring pointer. The power-aware
** mirrors hold the work left of a periodic task under every policy, and of an
** event-driven task under DM_SLACK only, which keeps it before the period. */
#if defined(ESCAPEMENT_VERSION_HARD) && SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
   typedef struct HostTCB {
     struct HostTCB *Next[2];
     UINT8 TaskState;
     UINT8 Priority;
     INT32 NextArrivalTimeLow;
     void (*TaskCodePtr)(void *);
     void *Argument;
     INT32 PeriodLow;
     UINT16 PeriodHigh;
     UINT16 NextArrivalTimeHigh;
   } HostTCB;
#elif defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == DM_SLACK
   /* DM_SLACK keeps the execution time and the work left before the period. */
   typedef struct HostTCB {
     struct HostTCB *Next[2];
     UINT8 TaskState;
     UINT8 Priority;
     INT32 NextArrivalTimeLow;
     void (*TaskCodePtr)(void *);
     void *Argument;
     INT32 WCET;
     INT32 RemainingWork;
     INT32 PeriodLow;
     INT32 NextDeadline;
     INT32 Deadline;
     UINT16 PeriodHigh;
     UINT16 NextArrivalTimeHigh;
   } HostTCB;
#elif defined(ESCAPEMENT_VERSION_HARD_PA) && SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
   /* OTE under deadline-monotonic scheduling, the one policy that reaches this mirror:
   ** DM_SLACK has its own, and DRA and DR_OTE impose EDF*. The kernel keeps the deadline
   ** fields, the execution time before the cycle counts, the work left after. */
   typedef struct HostTCB {
     struct HostTCB *Next[2];
     UINT8 TaskState;
     UINT8 Priority;
     INT32 NextArrivalTimeLow;
     void (*TaskCodePtr)(void *);
     void *Argument;
     INT32 PeriodLow;
     INT32 NextDeadline;
     INT32 Deadline;
     INT32 WCET;
     UINT16 PeriodHigh;
     UINT16 NextArrivalTimeHigh;
     INT32 RemainingWork;
   } HostTCB;
#elif defined(ESCAPEMENT_VERSION_HARD_PA) && SCHEDULER_REAL_TIME_MODE == EARLIEST_DEADLINE_FIRST_STAR
   /* EDF*, which DRA and DR_OTE impose, keeps the arrival that breaks ties between equal
   ** deadlines, and those two the link and times of their simulation queue. OTE keeps
   ** the execution time after the deadlines; the work left is at the end. */
   typedef struct HostTCB {
     struct HostTCB *Next[2];
     UINT8 TaskState;
     INT32 NextArrivalTimeLow;
     void (*TaskCodePtr)(void *);
     void *Argument;
     INT32 CurrentArrivalTimeLow;
     #if POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE
        struct HostTCB *NextSim;
        INT32 WCET;
        INT32 CompletionTime;
     #endif
     INT32 PeriodLow;
     INT32 NextDeadline;
     INT32 Deadline;
     #if POWER_MANAGEMENT == OTE
        INT32 WCET;
     #endif
     UINT16 PeriodHigh;
     UINT16 NextArrivalTimeHigh;
     INT32 RemainingWork;
   } HostTCB;
#elif defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == OTE
   /* OTE under EDF: the execution time after the deadlines, the work left at the end. */
   typedef struct HostTCB {
     struct HostTCB *Next[2];
     UINT8 TaskState;
     INT32 NextArrivalTimeLow;
     void (*TaskCodePtr)(void *);
     void *Argument;
     INT32 PeriodLow;
     INT32 NextDeadline;
     INT32 Deadline;
     INT32 WCET;
     UINT16 PeriodHigh;
     UINT16 NextArrivalTimeHigh;
     INT32 RemainingWork;
   } HostTCB;
#elif defined(ESCAPEMENT_VERSION_SOFT) && SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
   typedef struct HostTCB {
     struct HostTCB *Next[2];
     UINT8 TaskState;
     INT32 NextArrivalTimeLow;
     UINT8 Priority, StaticPriority;
     void (*TaskCodePtr)(void *);
     void *Argument;
     INT32 PeriodLow;
     INT32 NextDeadline;    /* only set for optional instances */
     INT32 Deadline;
     UINT16 PeriodHigh;
     INT32 WCET;
     UINT8 M, K;
     UINT16 NextArrivalTimeHigh;
   } HostTCB;
#else
   typedef struct HostTCB {
     struct HostTCB *Next[2];
     UINT8 TaskState;
     INT32 NextArrivalTimeLow;
     void (*TaskCodePtr)(void *);
     void *Argument;
     INT32 PeriodLow;
     INT32 NextDeadline;
     INT32 Deadline;
   } HostTCB;
#endif

/* The two kernels take different parameters to create a task. Under the soft kernel every
** periodic task here is (1,1)-firm, i.e. hard, with no declared execution time. Its
** event-driven tasks take their workload directly under deadline-monotonic scheduling;
** under EDF they take it too when it is given, and otherwise compute it as
** (wcet << 8) / aperiodicUtilization: half the workload at an utilisation of 128 gives it
** back. TestEvents takes the other path once. */
#if defined(ESCAPEMENT_VERSION_SOFT)
   #define CREATE_TASK(code, period, arg) OSCreateTask(code, 0, 0, period, period, 1, 1, 0, arg)
   #define CREATE_SYNCHRONOUS_TASK(code, workload, event, arg) \
              OSCreateSynchronousTask(code, (workload) / 2, workload, 128, event, arg)
#elif defined(ESCAPEMENT_VERSION_HARD_PA)
   /* The power-aware kernel is given execution times, a twentieth of each period: the
   ** ten tasks of TestTaskSet then declare half the processor. */
   #define CREATE_TASK(code, period, arg) OSCreateTask(code, (period) / 20, 0, period, period, arg)
   #define CREATE_SYNCHRONOUS_TASK(code, workload, event, arg) \
              OSCreateSynchronousTask(code, (workload) / 20, workload, 13, event, arg)
#else
   #define CREATE_TASK(code, period, arg) OSCreateTask(code, 0, period, period, arg)
   #define CREATE_SYNCHRONOUS_TASK(code, workload, event, arg) \
              OSCreateSynchronousTask(code, workload, event, arg)
#endif

#define TASKTYPE_BLOCKING 0x08   /* set on event-driven tasks and on the idle sentinel */

/* Scheduling by deadline, EDF or the EDF* of the power-aware kernel, rather than by
** priority. */
#define BY_DEADLINE (SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING)

extern HostTCB *_OSActiveTask, *_OSQueueHead;
extern BOOL _OSNoSaveContext;
extern void _OSTimerInterruptHandler(void);

/* What the kernel must ask of the target each time, which the host's port only counts: a
** task that ends, by OSEndTask, or by OSSuspendSynchronousTask through the timer handler
** (#102), has its context left unsaved (_OSNoSaveContext) and asks for a context switch;
** the timer handler asks for one before it returns. Left out, each passed every run
** until 2026-10-04 (tools/mutants.py): on the target the next task would not be elected,
** or a context that ended would be restored. */
static unsigned EndBreaks = 0, HandlerBreaks = 0;
extern unsigned HostTimerStarted;
extern void (*HostTimeReadHook)(void);

/* The execution times (ESCAPEMENT_MEASURE_WCET, the builds *_wcet): the soft timer
** interrupt pauses the count on entry, and each context switch hands it on, as on the
** target, where the switch runs masked: the time it reads is no point for a test to
** take an interrupt at. */
#ifdef ESCAPEMENT_MEASURE_WCET
   static void MeasurePause(void)
   {
     void (*hook)(void) = HostTimeReadHook;
     HostTimeReadHook = NULL;
     _OSMeasurePause();
     HostTimeReadHook = hook;
   }

   static void MeasureSwitch(void *task)
   {
     void (*hook)(void) = HostTimeReadHook;
     HostTimeReadHook = NULL;
     _OSMeasureSwitch(task);
     HostTimeReadHook = hook;
   }
#else
   #define MeasurePause() ((void)0)
   #define MeasureSwitch(task) ((void)(task))
#endif

static void TimerHandler(void)
{
  unsigned asked = HostContextSwitchesRequested;
  if (!HostTimerStarted) {
     printf("FAILED: the timer's handler ran before the timer started\n");
     exit(1);
  }
  MeasurePause();
  _OSTimerInterruptHandler();
  if (HostContextSwitchesRequested == asked)
     HandlerBreaks += 1;
}
extern void HostAdvanceBy(INT32 delta);
extern void (*HostOverflowCheckHook)(void);
extern void HostSetClock(INT32 time);
extern void HostLoseReservation(void);
extern INT32 HostTicksToNextEvent(void);
extern unsigned HostClockWraps;
extern unsigned HostSoftTimerRequests, HostSoftTimerCleared;
extern void *_OSStackBasePointer;
extern void (*HostSoftTimerClearHook)(void);
extern BOOL HostOverflowHeld;
extern void HostRaiseOverflow(void);

#define MAX_TASKS 40
static unsigned Activations[MAX_TASKS];
static INT32    Periods[MAX_TASKS];
static unsigned NbTasks = 0;
static unsigned Failures = 0;
static unsigned LateArrivals = 0;
static unsigned DeadlinesOutOfReach = 0;
static unsigned SoftTimerServed = 0;
static unsigned OrderBreaks = 0;
static unsigned QueueBreaks = 0;
static HostTCB *IdleTCB = NULL;
static jmp_buf TaskFrame;

static void CountingTask(void *argument)
{
  Activations[(UINTPTR)argument] += 1;
  OSEndTask();
}

static void Check(const char *what, int ok)
{
  printf("%-58s %s\n", what, ok ? "ok" : "FAILED");
  if (!ok) Failures += 1;
}

/* CheckSpeeds: What the power-aware kernel asked of the processor during a run. When
** slowing down is expected, the speed must have changed and been both below the fastest
** and at it. The timer's handler runs at the fastest speed whatever the task it
** interrupted ran at, the idle task included, which keeps the speed of the task that
** ended before it. */
static void CheckSpeeds(BOOL slowsDown)
{
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     extern unsigned HostSpeedChanges, HostSpeedsUsed, HostInvalidSpeeds;
     extern unsigned HostSlowHandlerPasses;
     char label[80];
     Check("  every speed asked for is an operating point", HostInvalidSpeeds == 0);
     snprintf(label, sizeof label, "  the timer's handler at the fastest speed: %u passes not",
              HostSlowHandlerPasses);
     Check(label, HostSlowHandlerPasses == 0);
     if (!slowsDown) {
        snprintf(label, sizeof label, "  the speed stays at the fastest: %u changes", HostSpeedChanges);
        Check(label, HostSpeedChanges == 0 && HostSpeedsUsed == 1u << OS_MAX_SPEED);
        return;
     }
     snprintf(label, sizeof label, "  the speed changes: %u times", HostSpeedChanges);
     Check(label, HostSpeedChanges > 0);
     Check("  both below the fastest and at it",
           (HostSpeedsUsed & (1u << OS_MAX_SPEED)) && (HostSpeedsUsed & ((1u << OS_MAX_SPEED) - 1)));
  #else
     (void)slowsDown;
  #endif
}

/* StartKernel: Starts the kernel the way a target does. OSStartMultitasking() elects the
** idle task, whose first run starts the timer and lets later signals raise the soft timer
** interrupt instead of waiting for the next tick. */
static void StartKernel(void (*f)(void *), void *arg)
{
  unsigned asked = HostContextSwitchesRequested;
  OSStartMultitasking(f, arg);
  /* On the target the start returns into the idle task through a context switch, with
  ** interrupts unmasked; the idle task then sleeps (a reading of the surviving mutants,
  ** 2026-10-06). */
  if (HostContextSwitchesRequested == asked || HostMasked || _OSStackBasePointer == NULL) {
     printf("FAILED: the start asked no context switch, left interrupts masked, or left the"
            " stack's base unset\n");
     exit(1);
  }
  IdleTCB = _OSActiveTask;
  _OSNoSaveContext = FALSE;   /* cleared by the context switch to the idle task */
  IdleTCB->TaskCodePtr(NULL);
  if (HostMasked || HostSlept == 0) {
     printf("FAILED: the idle task left interrupts masked, or never slept\n");
     exit(1);
  }
}

/* IsLate: Whether an elected task starts past its deadline. Under deadline-monotonic
** scheduling the kernels keep no deadline for a hard instance, and the deadline is the next
** arrival, all tasks here having their deadline equal to their period; an event-driven
** task keeps there the end of its current period too. */
static BOOL IsLate(const HostTCB *task, INT32 now)
{
  #if BY_DEADLINE
     return task->NextDeadline < now;
  #else
     if (task->TaskState & TASKTYPE_BLOCKING)
        return task->NextArrivalTimeLow < now;
     return task->NextArrivalTimeHigh == 0 && task->NextArrivalTimeLow <= now;
  #endif
}

/* IsOutOfReach: Whether the absolute deadline, or under deadline-monotonic scheduling the
** next arrival, lies further than one relative deadline away, which a missing time shift
** at the 2^30 wrap would cause. Only periodic tasks carry the relative value to compare. */
static BOOL IsOutOfReach(const HostTCB *task, INT32 now)
{
  if (task->TaskState & TASKTYPE_BLOCKING)
     return FALSE;
  #if BY_DEADLINE
     return task->NextDeadline - now > task->Deadline;
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     /* With a policy, which the host tests require, the power-aware kernel keeps the
     ** absolute deadline under deadline-monotonic scheduling too, to bound how far it
     ** slows a task down. */
     return task->NextDeadline - now > task->Deadline ||
            (task->NextArrivalTimeHigh == 0 && task->NextArrivalTimeLow - now > task->PeriodLow);
  #else
     return task->NextArrivalTimeHigh == 0 && task->NextArrivalTimeLow - now > task->PeriodLow;
  #endif
}

/* ServeSoftTimer: Runs the timer handler once for every soft interrupt requested, but
** those its PENDSTCLR dropped. */
static void ServeSoftTimer(void)
{
  while (SoftTimerServed != HostSoftTimerRequests) {
     if ((int)(HostSoftTimerCleared - SoftTimerServed) > 0) {
        SoftTimerServed = HostSoftTimerCleared;
        continue;
     }
     SoftTimerServed += 1;
     TimerHandler();
  }
}

/* ReadyQueueHolds: Whether the ready queue leads from its head to the idle task, its
** tail, without a loop: a task inserted twice breaks it. */
static BOOL ReadyQueueHolds(void)
{
  HostTCB *task = _OSQueueHead;
  unsigned steps;
  for (steps = 0; steps <= MAX_TASKS + 1; steps += 1)
     if ((task = task->Next[0]) == IdleTCB)
        return TRUE;
  return FALSE;
}

/* PriorityKey: What orders periodic tasks in the ready queue, the smaller first: the
** absolute deadline under EDF, the priority under deadline-monotonic scheduling. */
#if BY_DEADLINE
   #define PriorityKey(task) ((task)->NextDeadline)
#else
   #define PriorityKey(task) ((INT32)(task)->Priority)
#endif

/* ElectedNoZombie: A task the kernel elects to run is never a zombie, one that has left
** the ready queue, but while it ends, its context not to be saved: an event-driven task
** put back in the ready queue still a zombie was run, and the next timer interrupt
** discarded a context (a reading of the surviving mutants, 2026-10-06). */
static void ElectedNoZombie(HostTCB *task, BOOL ending)
{
  if ((task->TaskState & 0x02) && !ending) {                /* STATE_ZOMBIE */
     printf("FAILED: a zombie elected\n");
     exit(1);
  }
}

/* RunElected: Calls each task the scheduler elects until only the idle task is left, which
** StartKernel() recognised when it ran it first. All of it happens at one instant, so the
** periodic tasks released by the last timer interrupt must come in priority order; the
** event-driven ones may come in between, woken by the tasks before them. */
/* Dispatch: What the context switch of the target does to the task it hands the processor
** to (Escapement_CortexMx_a.S): one not yet STATE_RUNNING starts a new instance and becomes
** so. Left out, a task that had started stayed STATE_INIT on the host, and the soft kernel's
** tests of STATE_RUNNING took other paths than on the target: an optional instance of an
** (m,k)-firm task that overran was dropped while it ran (2026-10-12). */
static void Dispatch(HostTCB *task)
{
  if (task != NULL && !(task->TaskState & 0x01))      /* STATE_RUNNING */
     task->TaskState |= 0x01;
  if (task != NULL)
     MeasureSwitch(task);
}

/* BeforeSwitchHook: Called where a task has ended or been suspended, its context not to
** be saved, before the context switch that follows (suspendagain, #107). */
static void (*BeforeSwitchHook)(void) = NULL;
#ifdef ESCAPEMENT_VERSION_HARD_PA
   static unsigned StartedCharged = 0;
#endif

static void RunElected(HostTCB *interrupted)
{
  BOOL started = FALSE;
  INT32 lastKey = 0;
  while (TRUE) {
     HostTCB *task;
     ServeSoftTimer();
     task = _OSActiveTask;
     if (task == NULL || task == IdleTCB || task == interrupted)
        break;
     ElectedNoZombie(task, FALSE);
     #ifdef ESCAPEMENT_VERSION_HARD_PA
        /* An instance that starts has its whole work left, nothing having run it (#107).
        ** A task that resumes is not checked here: endagain and suspendedagain check it in
        ** RunTimedUntil, where tasks preempt one another (#124). */
        if (BeforeSwitchHook != NULL && !(task->TaskState & 0x01) &&
            (POWER_MANAGEMENT == DM_SLACK || !(task->TaskState & TASKTYPE_BLOCKING)) &&
            task->RemainingWork != task->WCET)
           StartedCharged += 1;
     #endif
     Dispatch(task);
     if (IsLate(task, HostClockNow()))
        LateArrivals += 1;
     if (IsOutOfReach(task, HostClockNow()))
        DeadlinesOutOfReach += 1;
     if (!(task->TaskState & TASKTYPE_BLOCKING)) {
        if (started && PriorityKey(task) < lastKey)
           OrderBreaks += 1;
        lastKey = PriorityKey(task);
        started = TRUE;
     }
     if (setjmp(TaskFrame) != 0) {  /* the kernel ended the task in its place */
        HostLLHook = NULL;          /* hooks the task would have removed */
        HostSoftTimerHook = NULL;
        HostUnmaskHook = NULL;
        _OSNoSaveContext = FALSE;   /* cleared by the context switch that follows */
        continue;
     }
     {
        unsigned asked = HostContextSwitchesRequested;
        task->TaskCodePtr(task->Argument);
        if (_OSActiveTask != task &&
            (!_OSNoSaveContext || HostContextSwitchesRequested == asked))
           EndBreaks += 1;
     }
     if (BeforeSwitchHook != NULL)  /* an interrupt after OSEndTask, before the switch */
        BeforeSwitchHook();
     _OSNoSaveContext = FALSE;
     if (!ReadyQueueHolds()) {
        QueueBreaks += 1;
        break;
     }
     if (_OSActiveTask == task)     /* the task did not end: stop rather than spin */
        break;
  }
}

/* Finalize: What FinalizeContextSwitchPreparation (Escapement_CortexMx.c) does on entry
** of the soft timer interrupt: completes a task found removing itself from the ready
** queue, or, in the soft kernel under EDF, promoting itself, and discards its context. */
static void Finalize(void)
{
  _OSActiveTask = _OSQueueHead->Next[0];
  if (_OSActiveTask->TaskState & 0x02) {                  /* STATE_ZOMBIE */
     _OSActiveTask = _OSQueueHead->Next[0] = _OSActiveTask->Next[0];
     _OSNoSaveContext = TRUE;
  }
  #if defined(ESCAPEMENT_VERSION_SOFT) && BY_DEADLINE
     else if (_OSActiveTask->TaskState & 0x10) {          /* STATE_ACTIVATE */
        extern HostTCB *_OSQueueTail;
        if (_OSActiveTask->Next[0] != _OSQueueTail) {
           _OSQueueTail->Next[0] = _OSActiveTask->Next[0];
           _OSActiveTask->Next[0] = _OSQueueTail;
        }
        _OSActiveTask->TaskState = 0x00;                  /* STATE_INIT */
        _OSNoSaveContext = TRUE;
     }
  #endif
}

/* SoftTimerNow: Takes a soft timer interrupt at once, inside the task that raised it. A
** task that raised it while ending, its context no longer to be saved (_OSNoSaveContext),
** is gone: the context switch never returns to it, and the test does not either.
** Otherwise the tasks the handler elected run first, on top of the interrupted one as on
** the single stack of the target, until it is at the head of the ready queue again. */
static void SoftTimerNow(void)
{
  HostTCB *interrupted = _OSActiveTask;
  jmp_buf frame;
  HostSoftTimerHook = NULL;
  SoftTimerServed += 1;
  Finalize();
  TimerHandler();
  if (BeforeSwitchHook != NULL)
     BeforeSwitchHook();
  if (_OSNoSaveContext)
     longjmp(TaskFrame, 1);
  memcpy(frame, TaskFrame, sizeof frame);
  RunElected(interrupted);
  // cppcheck-suppress uninitvar ; set by the first memcpy, which cppcheck does not follow
  memcpy(TaskFrame, frame, sizeof frame);
}

/* AwaitSoftTimer: Where a task that asked to be suspended waits, the soft timer interrupt
** it raised taken there, as on the target: the handler suspends the task, and the test
** returns to it no more than the target does. */
static void AwaitSoftTimer(void)
{
  SoftTimerNow();
  printf("FAILED: a task asked to be suspended, and the handler left it running\n");
  exit(1);
}

/* RunFor: Advances the clock the way the hardware would and lets the kernel schedule,
** calling each elected task. Returns the number of scheduling rounds. */
static unsigned RunFor(INT32 duration)
{
  INT32 target = HostClockNow() + duration;
  unsigned rounds = 0;
  while (HostClockNow() < target) {
     HostAdvanceBy(1);
     TimerHandler();
     rounds += 1;
     RunElected(NULL);
  }
  return rounds;
}

/* RunAcross: Same, but the clock jumps straight to the next timer event, so the duration
** may span wraparounds. Time elapsed is counted apart, the kernel clock being modulo 2^30.
** Two things the hardware does are imitated around each wraparound, since the time shift
** has work to do only then: an arrival due in the last LATENCY ticks is served after the
** counter wrapped, as interrupt latency can have it, and tasks elected just before are
** called only after, as if still running, so their deadlines sit in the ready queue. */
#define LATENCY 100
static INT32 TicksToNextInterrupt(void)
{
  INT32 delta = HostTicksToNextEvent();
  if (HostClockNow() + delta > 0x40000000 - LATENCY)
     delta = 0x40000000 - HostClockNow();
  return delta;
}

/* SimOutOfReach: Under DRA and DR_OTE, the simulation queue keeps an instance that ended
** before its WCET until the simulation has used that WCET up, and its deadline must follow
** the clock at the wraparound as those of the ready queue do. */
static unsigned SimDeadlinesOutOfReach = 0;
static void CheckSimQueue(void)
{
  #if defined(ESCAPEMENT_VERSION_HARD_PA) && (POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE)
     HostTCB *task = _OSQueueHead;
     unsigned steps;
     for (steps = 0; steps <= MAX_TASKS + 1 && (task = task->NextSim) != IdleTCB; steps += 1)
        if ((task->TaskState & TASKTYPE_BLOCKING) == 0 &&
            task->NextDeadline - HostClockNow() > task->Deadline)
           SimDeadlinesOutOfReach += 1;
     if (steps > MAX_TASKS + 1)
        QueueBreaks += 1;
  #endif
}

/* DueAfter: Whether the elected task's deadline lies more than ticks ahead, as IsLate
** reads it; the idle task, never due, is not held. */
static BOOL DueAfter(const HostTCB *task, INT32 ticks)
{
  INT32 now = HostClockNow();
  if (task == NULL || task == IdleTCB)
     return FALSE;
  if (task->TaskState & TASKTYPE_BLOCKING)
     return task->NextArrivalTimeLow - now > ticks;
  #if BY_DEADLINE || defined(ESCAPEMENT_VERSION_SOFT) || defined(ESCAPEMENT_VERSION_HARD_PA)
     return task->NextDeadline - now > ticks;
  #else
     /* The hard kernel under DM keeps no deadline: the next arrival stands for it, the
     ** tasks here due at their period, and has none to shift in the ready queue. */
     return task->NextArrivalTimeHigh == 0 && task->NextArrivalTimeLow - now > ticks;
  #endif
}

static INT32 HookedTicks = 0;        /* moved by a hook inside the handler, see wrapinside */
static void RunAcross(long long duration)
{
  long long elapsed = 0;
  TimerHandler();        /* the arrivals at time zero */
  RunElected(NULL);
  while (TRUE) {
     INT32 delta = TicksToNextInterrupt();
     if (elapsed + delta > duration)
        break;
     HostAdvanceBy(delta);
     elapsed += delta;
     TimerHandler();
     elapsed += HookedTicks;
     HookedTicks = 0;
     CheckSimQueue();
     /* Held over the wrap only when its deadline lies beyond it: its deadline then sits in
     ** the ready queue while the kernel shifts the times, which only that reaches. Held
     ** whenever the wrap was the next interrupt, a task of a period past 2^30, released at
     ** 1000 and due at 2000, ran a whole turn late (longperiod, 2026-10-04); held only
     ** within LATENCY of the wrap, no task sat in the ready queue across it, and the shift
     ** of its deadlines ran in no test. */
     if (HostClockNow() + TicksToNextInterrupt() != 0x40000000 ||
         !DueAfter(_OSActiveTask, 0x40000000 - HostClockNow()))
        RunElected(NULL);
  }
}

static void CreateTask(INT32 period)
{
  Periods[NbTasks] = period;
  CREATE_TASK(CountingTask, period, (void *)(UINTPTR)NbTasks);
  NbTasks += 1;
}

/* Within one of the count expected: the run stops between a signal and its handling. */
static int WithinOne(unsigned count, unsigned expected)
{
  return count + 1 >= expected && count <= expected + 1;
}

/* CheckActivations: One activation either way is the boundary of the window, not a
** missed deadline. */
static void CheckActivations(long long duration)
{
  unsigned i;
  for (i = 0; i < NbTasks; i += 1) {
     unsigned expected = (unsigned)(duration / Periods[i]);
     char label[80];
     snprintf(label, sizeof label, "  period %9d: %u activations (expected %u)",
              Periods[i], Activations[i], expected);
     Check(label, Activations[i] + 1 >= expected && Activations[i] <= expected + 1);
  }
}

static void TestTaskSet(void)
{
  INT32 duration = 200000;

  /* A set of ten periodic tasks, co-prime enough that their arrivals interleave. */
  CreateTask(100);  CreateTask(150);  CreateTask(200);  CreateTask(250);
  CreateTask(300);  CreateTask(400);  CreateTask(600);  CreateTask(750);
  CreateTask(1000); CreateTask(1200);

  StartKernel(NULL, NULL);

  RunFor(duration);

  printf("\n%u tasks, %d ticks of simulated time\n\n", NbTasks, duration);
  CheckActivations(duration);
  Check("  tasks released together run in priority order", OrderBreaks == 0);
  Check("  no deadline missed", LateArrivals == 0);
  CheckSpeeds(TRUE);
}

/* TestWrap: The kernel shifts every temporal variable back by 2^30 when its counter wraps,
** and an arrival beyond the wraparound waits in the arrival queue with a cycle count
** instead of being armed. The periods are prime to one another, so arrivals fall on both
** sides of each boundary; 2^29 - 1 lands one arrival a few ticks short of every
** wraparound, which the latency above then serves after it. */
static void TestWrap(void)
{
  long long duration = 3LL * 0x40000000 + 1000000;

  CreateTask(1000003);   CreateTask(1999993);   CreateTask(4999999);
  CreateTask(99999989);  CreateTask(536870911); CreateTask(700000001);

  StartKernel(NULL, NULL);

  RunAcross(duration);

  printf("\n%u tasks, %lld ticks of simulated time\n\n", NbTasks, duration);
  CheckActivations(duration);
  Check("  the kernel clock wrapped three times", HostClockWraps == 3);
  Check("  no deadline missed", LateArrivals == 0);
  Check("  every deadline shifted with the clock", DeadlinesOutOfReach == 0);
  /* DRA gives a task only the time left unused by instances of earlier deadline that have
  ** ended, and here each instance is alone in the ready queue: it keeps the fastest speed.
  ** The others also stretch the last task up to the next arrival. */
  #if defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == DRA
     CheckSpeeds(FALSE);
  #else
     CheckSpeeds(TRUE);
  #endif
}

/* WrapInside: The counter wraps once the handler has found no overflow and before it
** reads the time, as it can on a target: the handler entered for an arrival due shortly
** before the wraparound reads a time from after it, while its arrivals are not shifted
** yet. The overflow interrupt, of higher priority, has raised its flag meanwhile, which
** the handler tests again before it returns. */
#define WRAP_WINDOW 1000
static unsigned WrapsInside = 0;
static void WrapInside(void)
{
  INT32 now = HostClockNow();
  if (now >= 0x40000000 - WRAP_WINDOW) {
     HookedTicks += 0x40000000 - now + 50;
     HostAdvanceBy(0x40000000 - now + 50);
     WrapsInside += 1;
  }
}

/* TestWrapInside: TestWrap's run, with a task of period 1000 whose last arrival before each
** wraparound, 824 ticks short of it (2^30 modulo 1000), finds the counter wrapping inside
** the handler. The arrival is then served late by that much, within its deadline. */
static void TestWrapInside(void)
{
  long long duration = 3LL * 0x40000000 + 1000000;

  CreateTask(1000);      CreateTask(1999993);   CreateTask(99999989);
  CreateTask(700000001);

  StartKernel(NULL, NULL);
  HostOverflowCheckHook = WrapInside;
  RunAcross(duration);
  HostOverflowCheckHook = NULL;

  printf("\n%u tasks, %lld ticks of simulated time, the counter wrapping inside the handler\n\n",
         NbTasks, duration);
  CheckActivations(duration);
  Check("  the counter wrapped inside the handler at each wraparound", WrapsInside == 3);
  Check("  the kernel clock wrapped three times", HostClockWraps == 3);
  Check("  no deadline missed", LateArrivals == 0);
  Check("  every deadline shifted with the clock", DeadlinesOutOfReach == 0);
}

/* TestWrapSim: A task of period 536870000 is released and ends 1824 ticks short of the
** first wraparound, between arrivals of a task of period 1000 that keep the test running
** it at once. Its WCET, a twentieth of its period, keeps it in the simulation queue of
** DRA and DR_OTE well past the wraparound. */
static void TestWrapSim(void)
{
  long long duration = 3LL * 0x40000000 + 1000000;

  CreateTask(1000);
  CreateTask(536870000);

  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%u tasks, %lld ticks of simulated time, an instance ending before the wraparound\n\n",
         NbTasks, duration);
  CheckActivations(duration);
  Check("  the kernel clock wrapped three times", HostClockWraps == 3);
  Check("  no deadline missed", LateArrivals == 0);
  Check("  every deadline shifted with the clock",
        DeadlinesOutOfReach == 0 && SimDeadlinesOutOfReach == 0);
  Check("  the simulation queue stays whole", QueueBreaks == 0);
}

/* TestWrapEvents: An event-driven task that signals itself waits in the arrival queue
** until the end of its period, or under EDF its deadline, and that time may lie beyond the
** next wraparound, where a periodic task counts wraparounds apart. The two must still
** come in the order of their times: a periodic task queued behind an event-driven one
** due later is released late, or released again while still ready. */
static unsigned LoopRuns;
static void StartEvents(void *event);
static void LoopingTask(void *event)
{
  LoopRuns += 1;
  OSScheduleSuspendedTask(event);
  OSSuspendSynchronousTask();
}

static void TestWrapEvents(void)
{
  long long duration = 3LL * 0x40000000 + 1000000;
  void *event = OSCreateEventDescriptor();

  CreateTask(10007);
  CREATE_SYNCHRONOUS_TASK(LoopingTask, 50000, event, event);

  StartKernel(StartEvents, event);
  RunAcross(duration);

  printf("\n%u tasks, %lld ticks of simulated time, one event-driven task signalling itself\n\n",
         NbTasks + 1, duration);
  CheckActivations(duration);
  Check("  the kernel clock wrapped three times", HostClockWraps == 3);
  Check("  the event-driven task keeps running", LoopRuns > duration / 50000 / 2);
  Check("  no deadline missed", LateArrivals == 0);
}

/* TestCreate: What the kernel cannot count with is refused when the task is created,
** rather than hanging or corrupting it later: a period of 0 releases a task again within
** the same handler, a remainder of 2^30 or more or 65535 turns of 2^30 overflow the
** arrival time, a deadline of 2^30 or more the absolute deadline under EDF. An event-
** driven task needs an event, and a workload from 1 tick to below 2^30. */
#if defined(ESCAPEMENT_VERSION_SOFT)
   #define TRY_TASK(cycles, offset, deadline) \
              OSCreateTask(CountingTask, 1, cycles, offset, deadline, 1, 1, 0, NULL)
#elif defined(ESCAPEMENT_VERSION_HARD_PA)
   #define TRY_TASK(cycles, offset, deadline) \
              OSCreateTask(CountingTask, 1, cycles, offset, deadline, NULL)
#else
   #define TRY_TASK(cycles, offset, deadline) \
              OSCreateTask(CountingTask, cycles, offset, deadline, NULL)
#endif

static void EventTask(void *argument)
{
  (void)argument;
  OSSuspendSynchronousTask();
}

static void TestCreate(void)
{
  void *event = OSCreateEventDescriptor();
  unsigned i, accepted;

  printf("\ntasks the kernel refuses to create\n\n");
  /* Before any other task: the kernel is set up, then the control block of the task cannot
  ** be allocated. Created later, the task meets a full queue or priorities first. */
  HostMallocBudget = 0;
  Check("  the first event-driven task when memory runs out",
        !CREATE_SYNCHRONOUS_TASK(EventTask, 20, event, NULL));
  HostMallocBudget = -1;
  #if defined(ESCAPEMENT_VERSION_SOFT)
     Check("  a negative WCET", !OSCreateTask(CountingTask, -1, 0, 100, 100, 1, 1, 0, NULL));
     Check("  a WCET past the deadline",
           !OSCreateTask(CountingTask, 101, 0, 200, 100, 1, 1, 0, NULL));
     Check("  an event-driven task with a negative WCET",
           !OSCreateSynchronousTask(EventTask, -1, 100, 0, event, NULL));
     Check("  an event-driven task with a WCET past its workload",
           !OSCreateSynchronousTask(EventTask, 101, 100, 0, event, NULL));
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     Check("  a negative WCET", !OSCreateTask(CountingTask, -1, 0, 100, 100, NULL));
     Check("  a WCET past the deadline", !OSCreateTask(CountingTask, 101, 0, 200, 100, NULL));
     Check("  an event-driven task with a negative WCET",
           !OSCreateSynchronousTask(EventTask, -1, 100, 13, event, NULL));
     Check("  an event-driven task with a WCET past its workload",
           !OSCreateSynchronousTask(EventTask, 101, 100, 13, event, NULL));
  #endif
  #if defined(ESCAPEMENT_VERSION_SOFT) && BY_DEADLINE
     /* Its share of the processor, the smallest n / 256 with n * workload >= WCET * 256,
     ** would be 256 / 256, which a byte does not hold. */
     Check("  an event-driven task whose WCET is its workload",
           !OSCreateSynchronousTask(EventTask, 100, 100, 0, event, NULL));
  #endif
  Check("  a period of 0", !TRY_TASK(0, 0, 1));
  Check("  a negative remainder", !TRY_TASK(1, -5, 100));
  Check("  a remainder of 2^30", !TRY_TASK(0, 0x40000000, 100));
  Check("  65535 turns of 2^30", !TRY_TASK(0xFFFF, 0, 100));
  Check("  a deadline of 0", !TRY_TASK(0, 100, 0));
  /* With a WCET of 1 the soft and power-aware kernels refuse it as a WCET past the
  ** deadline, which hid ValidTiming taking a deadline of 0 (mutant 30 of
  ** EscapementSoft.c); a WCET of 0 is no reason to refuse. */
  #if defined(ESCAPEMENT_VERSION_SOFT)
     Check("  nor with a WCET of 0", !OSCreateTask(CountingTask, 0, 0, 100, 0, 1, 1, 0, NULL));
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     Check("  nor with a WCET of 0", !OSCreateTask(CountingTask, 0, 0, 100, 0, NULL));
  #endif
  Check("  a deadline past the period", !TRY_TASK(0, 100, 101));
  Check("  a deadline of 2^30", !TRY_TASK(1, 0, 0x40000000));
  Check("  but a deadline equal to a period below 2^30", TRY_TASK(0, 100, 100));
  Check("  and a deadline below 2^30 in a longer period", TRY_TASK(0xFFFE, 5, 0x3FFFFFFF));
  #if defined(ESCAPEMENT_VERSION_SOFT)
     Check("  m of 0", !OSCreateTask(CountingTask, 1, 0, 100, 100, 0, 1, 0, NULL));
     Check("  k of 0", !OSCreateTask(CountingTask, 1, 0, 100, 100, 1, 0, 0, NULL));
     Check("  m above k", !OSCreateTask(CountingTask, 1, 0, 100, 100, 3, 2, 0, NULL));
     Check("  a first instance beyond what the arrival time counts",
           !OSCreateTask(CountingTask, 1, 0x8000, 0, 100, 1, 2, 2, NULL));
     Check("  but a (1,2)-firm task starting at instance 1",
           OSCreateTask(CountingTask, 1, 0, 100, 100, 1, 2, 1, NULL));
  #endif
  Check("  an event-driven task without its event",
        !CREATE_SYNCHRONOUS_TASK(EventTask, 20, NULL, NULL));
  Check("  a workload of 0", !CREATE_SYNCHRONOUS_TASK(EventTask, 0, event, NULL));
  Check("  a workload of 2^30", !CREATE_SYNCHRONOUS_TASK(EventTask, 0x40000000, event, NULL));
  Check("  but a workload of 20", CREATE_SYNCHRONOUS_TASK(EventTask, 20, event, NULL));
  /* The queue of an event counts its tasks in a byte, and so do the priorities under
  ** deadline-monotonic scheduling, the soft kernel adding the number of tasks to the
  ** priority of an optional instance. */
  for (i = 0, accepted = 1; i < 300; i += 1)
     accepted += CREATE_SYNCHRONOUS_TASK(EventTask, 20, event, NULL);
  /* Memory used up: each creation says so, and so does the start of the kernel when it
  ** cannot allocate the queue of an event. */
  HostMallocBudget = 0;
  Check("  a task when memory runs out", !TRY_TASK(0, 100, 100));
  Check("  an event descriptor when memory runs out", OSCreateEventDescriptor() == NULL);
  Check("  an event-driven task when memory runs out",
        !CREATE_SYNCHRONOUS_TASK(EventTask, 20, event, NULL));
  /* OSStartMultitasking returns on the host even when it starts: that it elected no task
  ** is what tells it gave up. */
  Check("  the start of the kernel when memory runs out",
        !OSStartMultitasking(NULL, NULL) && _OSActiveTask == NULL);
  HostMallocBudget = -1;
  #if BY_DEADLINE
     Check("  more than 255 tasks waiting on one event", accepted == 255);
  #elif defined(ESCAPEMENT_VERSION_SOFT)
     Check("  more than 127 tasks in all", accepted + 3 == 127);  /* three periodic */
  #else
     Check("  more than 255 tasks in all", accepted + 2 == 255);
  #endif
}

/* TestSignals: Signals of an event coalesce while its task has not run: the first wakes
** the task, the second is kept, and the third finds it kept and adds nothing, so the task
** runs twice. An event no task was created for has no queue: signalling it does nothing. */
static unsigned CoalescedRuns;
static void CoalescedTask(void *argument)
{
  (void)argument;
  CoalescedRuns += 1;
  OSSuspendSynchronousTask();
}

static void TestSignals(void)
{
  void *event = OSCreateEventDescriptor(), *alone = OSCreateEventDescriptor();
  char label[80];

  CREATE_SYNCHRONOUS_TASK(CoalescedTask, 100, event, NULL);
  StartKernel(NULL, NULL);
  OSScheduleSuspendedTask(alone);
  OSScheduleSuspendedTask(event);
  OSScheduleSuspendedTask(event);
  OSScheduleSuspendedTask(event);
  RunElected(NULL);
  RunFor(1000);

  printf("\nthree signals before the task runs, and an event without a task\n\n");
  snprintf(label, sizeof label, "  the task ran twice: %u", CoalescedRuns);
  Check(label, CoalescedRuns == 2);
  Check("  the ready queue stays whole", QueueBreaks == 0);
}

/* TestNoTask: The kernel started with no task created sets itself up there, and runs the
** idle task. */
static void TestNoTask(void)
{
  printf("\nthe kernel started without a task\n\n");
  /* It returns on the host, FALSE, as it does when it gives up: the task it elected
  ** tells the two apart. */
  OSStartMultitasking(NULL, NULL);
  Check("  it starts, the idle task elected",
        _OSActiveTask != NULL && (_OSActiveTask->TaskState & TASKTYPE_BLOCKING) != 0);
  /* Nothing allocated before: the start must set the base the first context switch
  ** starts the idle task's stack at (mutant 226 of EscapementHard.c). */
  Check("  the stack's base set for the first context switch", _OSStackBasePointer != NULL);
}

/* TestCreateBounds: Tasks the kernel must accept, at the edges of what it refuses: a
** period of one whole turn of 2^30 and no remainder, a deadline of one tick, a deadline
** past the remainder in a period of a turn or more, a workload of one tick. Each edge
** moved by one was accepted by no run before (tools/mutants.py, 2026-10-04). */
static void TestCreateBounds(void)
{
  void *event = OSCreateEventDescriptor();
  printf("\ntasks the kernel must accept, at the edges\n\n");
  Check("  a period of one turn of 2^30, no remainder", TRY_TASK(1, 0, 100));
  Check("  a period and a deadline of one tick", TRY_TASK(0, 1, 1));
  Check("  a turn and 5 ticks, a deadline of 100", TRY_TASK(1, 5, 100));
  Check("  an event-driven task of workload 1", CREATE_SYNCHRONOUS_TASK(EventTask, 1, event, NULL));
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     /* An event-driven task that always works, its WCET its workload: the power-aware
     ** kernel computes no share from them, and takes it (mutant 287 of
     ** EscapementHardPA.c refused it). */
     Check("  an event-driven task whose WCET is its workload",
           OSCreateSynchronousTask(EventTask, 100, 100, 255, OSCreateEventDescriptor(), NULL));
  #endif
}

#if defined(ESCAPEMENT_VERSION_SOFT)
/* TestCreateEventBounds: The soft kernel's tasks at the edges of what it accepts: under
** EDF the share of the processor it reserves for event-driven tasks, computed from the
** WCET, the workload and the utilization declared; a first arrival of 65,535 turns, as
** a period of as many is refused; under DM the 127 tasks a byte of priorities holds,
** an optional instance adding their number to its own (a reading of the surviving
** mutants, 2026-10-10: 49, 52, 378 to 381, 391 and 401 of EscapementSoft.c). Each
** event-driven task on an event of its own, a share accepted being kept for the rest of
** the run. */
static void TestCreateEventBounds(void)
{
  #if !BY_DEADLINE
     unsigned created = 0;
     char label[80];
  #endif

  printf("\nthe soft kernel's tasks at the edges of creation\n\n");
  Check("  a first arrival 255 periods of 257 turns away: refused",
        !OSCreateTask(CountingTask, 1, 257, 0, 100, 1, 1, 255, NULL));
  #if BY_DEADLINE
     /* No workload, so one computed from the utilization; none declared either: refused,
     ** whatever the WCET, rather than divided by 0. */
     Check("  no workload, no utilization, a WCET of 10: refused",
           !OSCreateSynchronousTask(EventTask, 10, 0, 0, OSCreateEventDescriptor(), NULL));
     /* A WCET whose workload, 256 times it at a utilization of 1/256, passes 2^30, and
     ** would not fit an INT32 computed. */
     Check("  a workload computed past 2^30: refused",
           !OSCreateSynchronousTask(EventTask, 0x40000000, 0, 1, OSCreateEventDescriptor(), NULL));
     /* The smallest share, 1/256, and the smallest WCET: a workload of 256. */
     Check("  a WCET of 1 at a utilization of 1/256: a workload of 256",
           OSCreateSynchronousTask(EventTask, 1, 0, 1, OSCreateEventDescriptor(), NULL));
     /* The largest share a byte holds: 255 of 256 ticks. */
     Check("  a share of 255/256: accepted",
           OSCreateSynchronousTask(EventTask, 255, 256, 0, OSCreateEventDescriptor(), NULL));
  #else
     /* Under DM no share is computed: a WCET equal to its workload is a task that always
     ** works, which the priorities allow. */
     Check("  a WCET equal to its workload: accepted",
           OSCreateSynchronousTask(EventTask, 100, 100, 0, OSCreateEventDescriptor(), NULL));
     /* One task is there already: tasks are created until one is refused. */
     while (created < 200 && OSCreateTask(CountingTask, 1, 0, 1000, 1000, 1, 1, 0, NULL))
        created += 1;
     snprintf(label, sizeof label, "  127 tasks at most: %u more accepted", created);
     Check(label, created == 126);
  #endif
}
#endif

/* TestLongPeriod: A task of period one turn of 2^30 and 1000 ticks, which counts its turns
** apart (PeriodHigh, NextArrivalTimeHigh), run across three wraps of the clock: released
** at 0, 2^30 + 1000, 2^31 + 2000 and 3 * 2^30 + 3000, four times, each on time. Until
** RunAcross was fixed the same day, each ran a whole turn after its release: the harness
** held a task elected whenever the wrap was its next interrupt. */
#if defined(ESCAPEMENT_VERSION_SOFT)
   #define CREATE_LONG_TASK(cycles, offset, deadline, arg) \
              OSCreateTask(CountingTask, 0, cycles, offset, deadline, 1, 1, 0, arg)
#elif defined(ESCAPEMENT_VERSION_HARD_PA)
   #define CREATE_LONG_TASK(cycles, offset, deadline, arg) \
              OSCreateTask(CountingTask, 0, cycles, offset, deadline, arg)
#else
   #define CREATE_LONG_TASK(cycles, offset, deadline, arg) \
              OSCreateTask(CountingTask, cycles, offset, deadline, arg)
#endif
static void TestLongPeriod(void)
{
  long long duration = 3LL * 0x40000000 + 100000;
  char label[80];

  CREATE_LONG_TASK(1, 1000, 1000, (void *)0);
  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, a period past 2^30\n\n", duration);
  Check("  the kernel clock wrapped three times", HostClockWraps == 3);
  snprintf(label, sizeof label, "  the task ran four times: %u", Activations[0]);
  Check(label, Activations[0] == 4);
  Check("  no deadline missed", LateArrivals == 0);
}

/* TestLongIdle: A task of period three turns of 2^30, the processor idle for the three
** wraps between its instances, run across seven: released at 0, 3 * 2^30 + 1000 and
** 6 * 2^30 + 2000, three times. Under the power-aware kernel LastRemainingWorkUpdate, and
** under DRA and DR_OTE the simulation's time and its zombies, were shifted at every wrap
** and brought forward only while a task ran: after two wraps idle they overflowed, which
** this build's sanitizer stops on (a review, 2026-10-11). */
static void TestLongIdle(void)
{
  long long duration = 7LL * 0x40000000 + 100000;
  char label[80];

  CREATE_LONG_TASK(3, 1000, 1000, (void *)0);
  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, three turns idle between instances\n\n", duration);
  Check("  the kernel clock wrapped seven times", HostClockWraps == 7);
  snprintf(label, sizeof label, "  the task ran three times: %u", Activations[0]);
  Check(label, Activations[0] == 3);
  Check("  no deadline missed", LateArrivals == 0);
}

/* TestTwoSignals: Two events signalled at the same instant, before the timer handler
** runs: both tasks wait in its list of tasks to release, and both must run. */
static unsigned FirstRuns, SecondRuns;
static void FirstTask(void *argument) { (void)argument; FirstRuns += 1; OSSuspendSynchronousTask(); }
static void SecondTask(void *argument) { (void)argument; SecondRuns += 1; OSSuspendSynchronousTask(); }

static void TestTwoSignals(void)
{
  void *first = OSCreateEventDescriptor(), *second = OSCreateEventDescriptor();

  CREATE_SYNCHRONOUS_TASK(FirstTask, 100, first, NULL);
  CREATE_SYNCHRONOUS_TASK(SecondTask, 100, second, NULL);
  StartKernel(NULL, NULL);
  OSScheduleSuspendedTask(first);
  OSScheduleSuspendedTask(second);
  RunElected(NULL);
  RunFor(1000);

  printf("\ntwo events signalled at once\n\n");
  Check("  both tasks ran, once each", FirstRuns == 1 && SecondRuns == 1);
  Check("  the ready queue stays whole", QueueBreaks == 0);
}

/* TestPriority: An event-driven task created first, with a workload longer than the
** deadlines of the periodic tasks created after it, is signalled before the timer starts
** and released with them at time 0: it must run after them. Its priority is its rank
** among the deadlines, which the tasks created after it change. */
static char RunOrder[8];
static unsigned NbRun;
static void OrderedTask(void *argument)
{
  if (NbRun < sizeof RunOrder)
     RunOrder[NbRun++] = (char)(UINTPTR)argument;
  OSEndTask();
}

static void OrderedEventTask(void *argument)
{
  if (NbRun < sizeof RunOrder)
     RunOrder[NbRun++] = (char)(UINTPTR)argument;
  OSSuspendSynchronousTask();
}

static void TestPriority(void)
{
  void *event = OSCreateEventDescriptor();
  CREATE_SYNCHRONOUS_TASK(OrderedEventTask, 1000, event, (void *)'E');
  CREATE_TASK(OrderedTask, 50, (void *)'A');
  CREATE_TASK(OrderedTask, 100, (void *)'T');

  StartKernel(StartEvents, event);
  RunFor(1);

  printf("\nan event-driven task created before tasks of shorter deadline\n\n");
  printf("  ran first: %.3s\n", RunOrder);
  Check("  it runs after them", NbRun >= 3 && memcmp(RunOrder, "ATE", 3) == 0);
}

/* TestTies: Under DM, of two tasks of one deadline, periodic or event-driven, the one
** created first has the higher priority (GetTaskPriority, a task created later ranked
** after those of its deadline): a periodic task, an event-driven task signalled before
** the timer starts and a second periodic task, all of one deadline and released at
** time 0, run in the order of their creation. tools/speed_reference.py orders such a
** tie the same way for the slack of DM_SLACK (#194). Under EDF, and the power-aware
** kernel's EDF*, the order of equal deadlines is another rule's, which this mode leaves
** out. */
static void TestTies(void)
{
  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     void *event = OSCreateEventDescriptor();
     CREATE_TASK(OrderedTask, 100, (void *)'A');
     CREATE_SYNCHRONOUS_TASK(OrderedEventTask, 100, event, (void *)'E');
     CREATE_TASK(OrderedTask, 100, (void *)'B');

     StartKernel(StartEvents, event);
     RunFor(1);

     printf("\ntasks of one deadline, under DM\n\n");
     printf("  ran first: %.3s\n", RunOrder);
     Check("  in the order of their creation",
           NbRun >= 3 && memcmp(RunOrder, "AEB", 3) == 0);
  #else
     printf("\ntasks of one deadline: a mode of DM\n");
  #endif
}

/* EVENT-DRIVEN TASKS ------------------------------------------------------------------ */
/* Four event-driven tasks, each woken a different way, share the processor with three
** periodic tasks. The workloads keep the event-driven load at about 60 %, since under EDF
** their deadlines follow one another (GetSuspendedSchedulingDeadline). */

typedef struct Signaler {
  void *Event;
  unsigned Runs;
} Signaler;

#define SELF_SIGNALS 5
#define SLOT_SIZE    4

static Signaler ToSignaled, ToShared, ToLull, ToTurns;
#define MAX_TURNS 100
static void *BufferPort;
static unsigned SignaledRuns, SelfRuns, SharedRuns[2], SharedOrderBreaks;
static unsigned WriterRuns, ReaderRuns, ReaderMismatches;
static int LastShared = -1;

/* SignalerTask: A periodic task that signals an event at every instance. */
static void SignalerTask(void *argument)
{
  Signaler *signaler = (Signaler *)argument;
  signaler->Runs += 1;
  OSScheduleSuspendedTask(signaler->Event);
  OSEndTask();
}

/* SignaledTask: Woken once per signal. */
static void SignaledTask(void *argument)
{
  (void)argument;
  SignaledRuns += 1;
  OSSuspendSynchronousTask();
}

/* SelfTask: Woken first by a signal given before the timer starts, then signals itself
** while it runs, which the kernel must remember until it suspends. */
static void SelfTask(void *event)
{
  SelfRuns += 1;
  if (SelfRuns <= SELF_SIGNALS)
     OSScheduleSuspendedTask(event);
  OSSuspendSynchronousTask();
}

/* SharedTask: Two instances wait on the same event; each signal wakes the one that has
** waited longest, so they must take turns. */
static void SharedTask(void *argument)
{
  int who = (int)(UINTPTR)argument;
  SharedRuns[who] += 1;
  if (who == LastShared)
     SharedOrderBreaks += 1;
  LastShared = who;
  OSSuspendSynchronousTask();
}

/* WriterTask: Writes one byte per instance; every SLOT_SIZE bytes a slot fills up. */
static void WriterTask(void *argument)
{
  UINT8 byte = (UINT8)WriterRuns;
  (void)argument;
  WriterRuns += 1;
  if (OSWriteBuffer(BufferPort, &byte, 1) != 1)
     ReaderMismatches += 1;
  OSEndTask();
}

/* ReaderTask: Woken by the buffer each time a slot fills up. It must find SLOT_SIZE
** consecutive bytes starting on a slot boundary, and nothing more to read once it has
** taken them with OS_READ_ONLY_ONCE. */
static void ReaderTask(void *argument)
{
  UINT8 data[SLOT_SIZE], i;
  (void)argument;
  ReaderRuns += 1;
  if (OSGetCopyBuffer(BufferPort, OS_READ_ONLY_ONCE, data) != SLOT_SIZE || data[0] % SLOT_SIZE)
     ReaderMismatches += 1;
  for (i = 1; i < SLOT_SIZE; i += 1)
     if (data[i] != (UINT8)(data[0] + i))
        ReaderMismatches += 1;
  if (OSGetCopyBuffer(BufferPort, OS_READ_ONLY_ONCE, data) != 0)
     ReaderMismatches += 1;
  OSSuspendSynchronousTask();
}

/* StartEvents: Called by OSStartMultitasking() before the timer starts. */
static void StartEvents(void *event)
{
  if (!HostMasked) {   /* the start runs its function before unmasking interrupts */
     printf("FAILED: the start's function ran with interrupts unmasked\n");
     exit(1);
  }
  OSScheduleSuspendedTask(event);
}

static void TestEvents(void)
{
  INT32 duration = 30000;
  void *selfEvent = OSCreateEventDescriptor(), *sharedEvent = OSCreateEventDescriptor();
  void *bufferEvent = OSCreateEventDescriptor();
  char label[80];
  #if defined(ESCAPEMENT_VERSION_SOFT) && SCHEDULER_REAL_TIME_MODE == EARLIEST_DEADLINE_FIRST
     BOOL noWorkLoadRefused;
  #endif

  ToSignaled.Event = OSCreateEventDescriptor();
  CREATE_TASK(SignalerTask, 100, &ToSignaled);
  #if defined(ESCAPEMENT_VERSION_SOFT) && SCHEDULER_REAL_TIME_MODE == EARLIEST_DEADLINE_FIRST
     /* Before any utilization is declared, a workload of 0 leaves nothing to compute it
     ** from; a given one is taken as is, as TestTimerEventF4 does. */
     noWorkLoadRefused = !OSCreateSynchronousTask(SignaledTask, 0, 0, 0, ToSignaled.Event, NULL);
     OSCreateSynchronousTask(SignaledTask, 0, 20, 0, ToSignaled.Event, NULL);
  #else
     CREATE_SYNCHRONOUS_TASK(SignaledTask, 20, ToSignaled.Event, NULL);
  #endif

  CREATE_SYNCHRONOUS_TASK(SelfTask, 20, selfEvent, selfEvent);

  ToShared.Event = sharedEvent;
  CREATE_TASK(SignalerTask, 300, &ToShared);
  CREATE_SYNCHRONOUS_TASK(SharedTask, 60, sharedEvent, (void *)0);
  // cppcheck-suppress intToPointerCast ; the argument is a number, the task casts it back
  CREATE_SYNCHRONOUS_TASK(SharedTask, 60, sharedEvent, (void *)1);

  BufferPort = OSInitBuffer(SLOT_SIZE, OS_BUFFER_TYPE_3_SLOT, bufferEvent);
  CREATE_TASK(WriterTask, 50, NULL);
  CREATE_SYNCHRONOUS_TASK(ReaderTask, 40, bufferEvent, NULL);

  StartKernel(StartEvents, selfEvent);
  RunFor(duration);

  printf("\n%d ticks of simulated time, event-driven tasks\n\n", duration);
  #if defined(ESCAPEMENT_VERSION_SOFT) && SCHEDULER_REAL_TIME_MODE == EARLIEST_DEADLINE_FIRST
     Check("  no workload and no utilization: refused", noWorkLoadRefused);
  #endif
  snprintf(label, sizeof label, "  one wake-up per signal: %u for %u", SignaledRuns, ToSignaled.Runs);
  Check(label, SignaledRuns <= ToSignaled.Runs && SignaledRuns + 1 >= ToSignaled.Runs);
  snprintf(label, sizeof label, "  signal before the timer, then to itself: %u runs", SelfRuns);
  Check(label, SelfRuns == SELF_SIGNALS + 1);
  snprintf(label, sizeof label, "  two waiters take turns: %u + %u for %u",
           SharedRuns[0], SharedRuns[1], ToShared.Runs);
  Check(label, SharedOrderBreaks == 0 && WithinOne(SharedRuns[0], SharedRuns[1]) &&
               SharedRuns[0] + SharedRuns[1] <= ToShared.Runs &&
               SharedRuns[0] + SharedRuns[1] + 1 >= ToShared.Runs);
  snprintf(label, sizeof label, "  a full slot wakes its reader: %u for %u bytes",
           ReaderRuns, WriterRuns);
  Check(label, ReaderMismatches == 0 && WithinOne(ReaderRuns, WriterRuns / SLOT_SIZE));
  Check("  no deadline missed", LateArrivals == 0);
  /* The power-aware kernel only slows a task down when nothing can arrive before it ends
  ** (one task extension), and a waiting event-driven task can be woken at any time: with
  ** event-driven tasks in the set it keeps the fastest speed. */
  CheckSpeeds(FALSE);
}


/* TestEventTurns: Three event-driven tasks wait for one event, which a periodic task
** signals 60 times: they take turns, in the order they queued, each time. The indices of
** the event's queue wrap at a multiple of its length (GetFIFOArrayMaxIndex), set when the
** kernel starts (mutant 236 of EscapementHard.c left it to what OSMalloc held). OSMalloc
** gives each word a small count here, and the event's descriptor is the first allocated:
** that bound would be 8, which 3 does not divide, the queue taking the wrong slot after 8
** operations. */
static int TurnOrder[MAX_TURNS];
static unsigned NbTurns;
static void TurnTask(void *argument)
{
  if (NbTurns < MAX_TURNS)
     TurnOrder[NbTurns] = (int)(UINTPTR)argument;
  NbTurns += 1;
  OSSuspendSynchronousTask();
}

static void TestEventTurns(void)
{
  void *event = OSCreateEventDescriptor();
  unsigned i, breaks = 0;
  char label[80];

  ToTurns.Event = event;
  CREATE_TASK(SignalerTask, 100, &ToTurns);
  for (i = 0; i < 3; i += 1)
     // cppcheck-suppress intToPointerCast ; the argument is a number, the task casts it back
     CREATE_SYNCHRONOUS_TASK(TurnTask, 60, event, (void *)(UINTPTR)i);
  StartKernel(NULL, NULL);
  RunFor(6000);

  printf("\n6000 ticks of simulated time, three event-driven tasks on one event\n\n");
  snprintf(label, sizeof label, "  one wake-up per signal: %u for %u", NbTurns, ToTurns.Runs);
  Check(label, NbTurns <= ToTurns.Runs && NbTurns + 1 >= ToTurns.Runs && NbTurns >= 50);
  for (i = 3; i < NbTurns && i < MAX_TURNS; i += 1)
     if (TurnOrder[i] != TurnOrder[i - 3])
        breaks += 1;
  snprintf(label, sizeof label, "  they take turns: %u out of order", breaks);
  Check(label, breaks == 0 && TurnOrder[0] != TurnOrder[1] && TurnOrder[1] != TurnOrder[2] &&
               TurnOrder[0] != TurnOrder[2]);
}

/* TestLull: A task of 400 s signals an event-driven task, and nothing else happens in
** between: the time jumps from one event to the next, and the power-aware kernel's
** reclaiming policies account for the aperiodic bandwidth over the whole interval at
** once — 4e8 ticks times the utilisation, which does not fit in 32 bits. */
static void TestLull(void)
{
  long long duration = 3LL * 400000000 + 1000;
  char label[80];

  ToLull.Event = OSCreateEventDescriptor();
  CREATE_TASK(SignalerTask, 400000000, &ToLull);
  CREATE_SYNCHRONOUS_TASK(SignaledTask, 20000, ToLull.Event, NULL);

  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, one signal every 400 s\n\n", duration);
  snprintf(label, sizeof label, "  one wake-up per signal: %u for %u", SignaledRuns, ToLull.Runs);
  Check(label, ToLull.Runs == 4 && SignaledRuns + 1 >= ToLull.Runs &&
               SignaledRuns <= ToLull.Runs);
  Check("  no deadline missed", LateArrivals == 0);
  CheckSpeeds(FALSE);
}


/* TestSuspend: An event-driven task ends exactly at its deadline, or under deadline-
** monotonic scheduling at the end of its period, as a task set that uses the whole
** processor lets it, and a signal is then pending: its next instance may start at once.
** The soft timer interrupt raised by OSSuspendSynchronousTask is taken at once, as on the
** target, while the task has not yet left the ready queue. A periodic task signals it
** every 100 ticks, and every other instance signals itself: two instances of 20 ticks
** back to back. */
#define SUSPEND_LOAD 20
static Signaler ToSuspending;
/* The modes suspendturn and suspendaloneturn: the handler's first read of the time finds
** 3 ticks gone and the comparator's flag raised, which takes its loop a second turn.
** Under DM_SLACK that turn charged its time to the instance it had just released (#102). */
extern volatile BOOL _OSComparatorInterruptFlag;
static BOOL SuspendSecondTurn = FALSE;
static void AdvanceOnce(void)
{
  HostTimeReadHook = NULL;
  HostAdvanceBy(3);
  _OSComparatorInterruptFlag = TRUE;
}
static void SoftTimerSecondTurn(void)
{
  HostTimeReadHook = AdvanceOnce;
  SoftTimerNow();
}
/* The modes suspendagain and suspendaloneagain: an interrupt raises the soft timer
** interrupt 3 ticks after a task ends (OSEndTask) or the handler suspends it, before the
** context switch that would start the next: the handler is entered with that task at
** the head of the ready queue, the context of the one ended not yet discarded
** (_OSNoSaveContext). Under DM_SLACK that entry took its 3 ticks from the work of the
** task, which had not run (#107). */
static unsigned EnteredAgain = 0;
static void SoftTimerAgain(void)
{
  if (!_OSNoSaveContext)
     return;
  EnteredAgain += 1;
  HostAdvanceBy(3);
  HostSoftTimerRequests += 1;
  SoftTimerServed += 1;
  Finalize();
  TimerHandler();
}
static unsigned SuspendRuns, SuspendBreaks, SuspendChain;
/* Under EDF, the deadline of an instance released by the task's own signal: the
** server's last deadline is the previous instance's, so the next counts from it, or
** from the end of that instance if it ended later, the time the handler first reads.
** In the modes that turn the handler's loop, a task released through the arrival queue
** at its very deadline took its deadline from the time read again in the second turn,
** 3 ticks later (a reading of the declarations that rest on a tie, 2026-12-06). */
#if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
   static unsigned SuspendLateDeadlines;
   static BOOL SuspendSignaledItself = FALSE;
   static INT32 SuspendLastDeadline, SuspendLastEnd;
#endif

/* CheckEnteredAgain: In the modes suspendagain and suspendaloneagain, that the handler
** was entered before the switch, and that each instance started with its whole work. */
static void CheckEnteredAgain(void)
{
  char label[80];
  if (BeforeSwitchHook == NULL)
     return;
  snprintf(label, sizeof label, "  the handler entered again before the switch: %u times",
           EnteredAgain);
  Check(label, EnteredAgain > 0);
  #ifdef ESCAPEMENT_VERSION_HARD_PA
     snprintf(label, sizeof label, "  each instance started with its whole work: %u not",
              StartedCharged);
     Check(label, StartedCharged == 0);
  #endif
}

static void SuspendingTask(void *event)
{
  SuspendRuns += 1;
  #if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
     if (SuspendSignaledItself &&
         _OSActiveTask->NextDeadline != (SuspendLastEnd > SuspendLastDeadline ?
                                         SuspendLastEnd : SuspendLastDeadline) + SUSPEND_LOAD)
        SuspendLateDeadlines += 1;
     SuspendLastDeadline = _OSActiveTask->NextDeadline;
     SuspendSignaledItself = FALSE;
  #endif
  /* Each instance closed apart (ESCAPEMENT_MEASURE_WCET): two charged as one, 40, when
  ** the handler made the task a zombie after the soft timer interrupt paused the count
  ** (#102). Each released again with its whole work in the simulation (DRA, DR_OTE),
  ** and the work done of the previous charged to that one, not to it. */
  #ifdef ESCAPEMENT_MEASURE_WCET
     if (SuspendRuns > 1 && OSGetTaskMaxTime() != SUSPEND_LOAD)
        SuspendBreaks += 1;
  #endif
  #if defined(ESCAPEMENT_VERSION_HARD_PA) && (POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE)
     /* The instance is in the simulation when it starts: the handler had removed it there
     ** before it charged the time of the one ended (#102). Started late, in the modes
     ** that turn the handler's loop, it is charged the ticks since its release, which
     ** the simulation, brought up to date at the end of the pass, gives its head, here
     ** this instance: its WCET of 1 runs out in those 3, and it leaves the simulation.
     ** The handler skipped that update once it had made one in the pass, and chose the
     ** speed on a simulation 3 ticks behind (#108). Those modes no longer see an instance
     ** never inserted: the modes without the turn do. */
     {
        HostTCB *t = _OSQueueHead;
        BOOL in = FALSE;
        int n = 0;
        INT32 since = HostClockNow() - _OSActiveTask->CurrentArrivalTimeLow;
        while ((t = t->NextSim) != IdleTCB && n++ <= MAX_TASKS + 1)
           if (t == _OSActiveTask)
              in = TRUE;
        if (since == 0 ? !in || _OSActiveTask->CompletionTime != _OSActiveTask->WCET
                       : in ? _OSActiveTask->CompletionTime != _OSActiveTask->WCET - since
                            : since < _OSActiveTask->WCET)
           SuspendBreaks += 1;
     }
  #elif defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == DM_SLACK
     if (_OSActiveTask->RemainingWork != _OSActiveTask->WCET)
        SuspendBreaks += 1;
  #endif
  if (SuspendChain ? SuspendRuns % SuspendChain != 0 : SuspendRuns % 2 == 1) {
     OSScheduleSuspendedTask(event);
     #if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
        SuspendSignaledItself = TRUE;
     #endif
  }
  HostAdvanceBy(SUSPEND_LOAD);
  #if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
     SuspendLastEnd = HostClockNow();
  #endif
  HostSoftTimerHook = SuspendSecondTurn ? SoftTimerSecondTurn : SoftTimerNow;
  OSSuspendSynchronousTask();
  HostSoftTimerHook = NULL;
}

static void TestSuspend(void)
{
  INT32 duration = 20000;
  char label[80];

  ToSuspending.Event = OSCreateEventDescriptor();
  CREATE_TASK(SignalerTask, 100, &ToSuspending);
  CreateTask(150);
  CREATE_SYNCHRONOUS_TASK(SuspendingTask, SUSPEND_LOAD, ToSuspending.Event, ToSuspending.Event);

  StartKernel(NULL, NULL);
  RunFor(duration);

  printf("\n%d ticks of simulated time, an event-driven task ending at its deadline\n\n",
         duration);
  CheckActivations(duration);
  snprintf(label, sizeof label, "  two instances back to back per signal: %u for %u",
           SuspendRuns, ToSuspending.Runs);
  Check(label, SuspendRuns + 2 >= 2 * ToSuspending.Runs && SuspendRuns <= 2 * ToSuspending.Runs);
  Check("  the ready queue stays whole", QueueBreaks == 0);
  Check("  no deadline missed", LateArrivals == 0);
  CheckEnteredAgain();
  snprintf(label, sizeof label, "  each instance measured and simulated apart: %u breaks",
           SuspendBreaks);
  Check(label, SuspendBreaks == 0);
  #if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
     snprintf(label, sizeof label,
              "  each instance it signals counts from the last deadline: %u not",
              SuspendLateDeadlines);
     Check(label, SuspendLateDeadlines == 0);
  #endif
}

/* TestSuspendAlone: The same task alone but for a signaler of period 1000, which starts
** chains of ten instances: each but the last signals itself, and the next is released
** at the head of the ready queue with no arrival in the handler's turn. Under DRA and
** DR_OTE the handler then found the head unchanged, and inserted the next instance in
** the simulation before charging it the time of the one ended (#102). */
static void TestSuspendAlone(void)
{
  INT32 duration = 20000;
  char label[80];

  SuspendChain = 10;
  ToSuspending.Event = OSCreateEventDescriptor();
  CREATE_TASK(SignalerTask, 1000, &ToSuspending);
  CREATE_SYNCHRONOUS_TASK(SuspendingTask, SUSPEND_LOAD, ToSuspending.Event, ToSuspending.Event);

  StartKernel(NULL, NULL);
  RunFor(duration);

  printf("\n%d ticks of simulated time, an event-driven task signaling itself alone\n\n",
         duration);
  snprintf(label, sizeof label, "  ten instances per signal: %u for %u",
           SuspendRuns, ToSuspending.Runs);
  Check(label, SuspendRuns + 10 >= 10 * ToSuspending.Runs && SuspendRuns <= 10 * ToSuspending.Runs);
  Check("  the ready queue stays whole", QueueBreaks == 0);
  CheckEnteredAgain();
  snprintf(label, sizeof label, "  each instance measured and simulated apart: %u breaks",
           SuspendBreaks);
  Check(label, SuspendBreaks == 0);
  #if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
     snprintf(label, sizeof label,
              "  each instance it signals counts from the last deadline: %u not",
              SuspendLateDeadlines);
     Check(label, SuspendLateDeadlines == 0);
  #endif
}


/* TestSignalInside: An interrupt signals an event-driven task while it suspends
** itself, at each of the LLs of its suspension in turn, one instance after another; the
** soft timer interrupt it raises is taken at once. Every other time the interrupt wakes
** instead an event-driven task of higher priority, which preempts the first and signals
** it itself. A task signaled before it had left the ready queue was inserted in it
** again, or had the context of another discarded in its place — that of the task
** preempting it: SoakPico hung under the soft kernel (2026-09-25). The timer's handler
** suspends the task since #102, and the LLs are its own: an interrupt in
** between must still wake the task once. The suspension done by the task, interrupts
** unmasked, fails here under every kernel. */
static Signaler ToInside;
static void *HelperEvent;
static unsigned InsideRuns, HelperRuns, InsideDirect, InsideViaHelper, InsideAt, InsideCount;

static void Interrupt(void)
{
  HostUnmaskHook = NULL;
  if (InsideRuns % 2) {
     InsideDirect += 1;
     OSScheduleSuspendedTask(ToInside.Event);
  }
  else {
     InsideViaHelper += 1;
     OSScheduleSuspendedTask(HelperEvent);
  }
}

static BOOL SignalInside(void)
{
  if (++InsideCount != InsideAt)
     return FALSE;
  HostLLHook = NULL;
  if (HostMasked) {       // taken when interrupts are unmasked
     HostUnmaskHook = Interrupt;
     return FALSE;
  }
  Interrupt();
  return TRUE;
}

static void InsideTask(void *argument)
{
  (void)argument;
  InsideRuns += 1;
  InsideCount = 0;
  InsideAt = 1 + InsideRuns / 2 % 8;
  HostLLHook = SignalInside;
  HostSoftTimerHook = SoftTimerNow;
  OSSuspendSynchronousTask();
  HostLLHook = NULL;
  HostSoftTimerHook = NULL;
}

/* HelperTask: Of higher priority, it signals the task it preempted. */
static void HelperTask(void *argument)
{
  (void)argument;
  HelperRuns += 1;
  OSScheduleSuspendedTask(ToInside.Event);
  OSSuspendSynchronousTask();
}

static void TestSignalInside(void)
{
  INT32 duration = 20000;
  unsigned total;
  char label[80];

  ToInside.Event = OSCreateEventDescriptor();
  HelperEvent = OSCreateEventDescriptor();
  CREATE_TASK(SignalerTask, 100, &ToInside);
  CreateTask(150);
  CREATE_SYNCHRONOUS_TASK(InsideTask, 20, ToInside.Event, NULL);
  CREATE_SYNCHRONOUS_TASK(HelperTask, 10, HelperEvent, NULL);

  StartKernel(NULL, NULL);
  RunFor(duration);
  HostLLHook = NULL;
  HostSoftTimerHook = NULL;
  HostUnmaskHook = NULL;

  printf("\n%d ticks of simulated time, an event-driven task signaled as it suspends\n\n",
         duration);
  CheckActivations(duration);
  /* A signal sent while one is already pending does not add up (docs/api.md): where
  ** the interrupt falls before the task asks to be suspended, as under DM_SLACK, whose
  ** slack takes LLs of its own first, two signals can make one run. */
  total = ToInside.Runs + InsideDirect + HelperRuns;
  snprintf(label, sizeof label, "  one run per signal: %u for %u + %u + %u", InsideRuns,
           ToInside.Runs, InsideDirect, HelperRuns);
  Check(label, InsideDirect > 0 && HelperRuns > 0 && InsideRuns <= total + 1 &&
               InsideRuns + total / 50 + 1 >= total);
  snprintf(label, sizeof label, "  the task of higher priority ran each time: %u for %u",
           HelperRuns, InsideViaHelper);
  Check(label, WithinOne(HelperRuns, InsideViaHelper));
  Check("  the ready queue stays whole", QueueBreaks == 0);
  Check("  no deadline missed", LateArrivals == 0);
}

/* TASKS THAT TAKE TIME ---------------------------------------------------------------- */
/* Everywhere else a task ends the moment it is called, which says what the scheduler
** elects but not whether the speed it picks leaves each task the time it needs. Here each
** instance has work to do, counted in 256ths of a tick at the fastest speed: the test
** hands the processor to the elected task until the next timer event, doing as much work
** as the speed allows — a ratio of _OSSlowdownRatios per tick below the fastest — and
** calls the task only when its work is done, so that it ends at that instant. A timer
** event in between is a preemption: the kernel elects another task, and the work left
** waits for its turn. The deadlines are checked against what the test itself knows of the
** arrivals, not against the kernel's fields. The kernel's own code takes no time, nor does
** a change of speed: what is checked is the policy, not its cost on a processor.
**   busy   every instance takes its WCET: the case each policy must survive
**   early  instances end between a quarter of their WCET and all of it, as real tasks do,
**          which leaves the reclaiming policies time to slow down
**   slack  a task of low priority ends early just before two of higher priority arrive:
**          the time it leaves may go to tasks of lower priority than it only, since they
**          alone counted its WCET in their response time
**   expiry a task ends early and the processor then idles: the time it leaves lasts
**          only as long as the WCET it stands for would have run, and is gone by the
**          next arrivals
**   reclaim the first of three tasks ends early each time: the time it leaves may slow
**          down the second, which the third still follows, and DM_SLACK must use it
**   reuse  a task slowed down on the time left is preempted by one that may use it too:
**          what the first has used of it is no longer there to give
**   overrun a task takes six times its WCET: once past it, the kernel knows no longer
**          what it has left to do, and must run it at the fastest speed
**   minspeed a light load, two tasks released together with equal deadlines, the power-
**          aware kernel kept above its slowest speed */

typedef enum { TIMED_BUSY, TIMED_EARLY, TIMED_SLACK, TIMED_EXPIRY, TIMED_RECLAIM,
               TIMED_REUSE, TIMED_OVERRUN, TIMED_MINSPEED, TIMED_IDLE, TIMED_FIRMWAIT } TimedMode;

typedef struct TimedTask {
  INT32 WCET, Period, Deadline;
  INT32 Takes;                /* what each instance takes, 0 when the mode decides */
  int Only;                   /* the one instance that takes it, -1 for all of them */
  unsigned Instance;          /* the one running or next to run, numbered from 0 */
  INT32 Work;                 /* left to do by that instance, in 256ths of a tick */
  unsigned Misses, EarlyStarts;
  UINT32 Overruns;            /* overrunskip: OSGetTaskOverruns() at its last end */
  unsigned Skipped;           /* overrunskip: releases skipped while its instance ran */
  unsigned LateEnds;          /* ends past the deadline of the instance the kernel ran,
                              ** told from the next arrival it had set when it first
                              ** elected it: right whatever was dropped, and across the
                              ** wrap of the counter */
  INT32 DueAt;                /* that deadline, on the counter */
  BOOL Started;               /* the instance has been elected */
  INT32 Slow;                 /* ticks run below the fastest speed */
  UINT8 Ran[32];              /* firmwait: the instances that ran, from the first */
  void *Event;                /* the event of an event-driven task, NULL if periodic */
  BOOL Each;                  /* trace: each instance takes what EachTakes says, its work
                              ** drawn when it is first elected (Work 0) */
  BOOL PeriodLowOnly;         /* a period below 2^30, whose LateEnds are counted */
  INT32 Got, GotBefore;       /* ticks given it in all, and up to its last end */
  INT32 MaxGot;               /* the most an instance ended was given */
  unsigned Ends;
} TimedTask;

#define TIMED_TASKS 8
static TimedTask Timed[TIMED_TASKS];
#define MAX_EACH 1024
static INT32 EachTakes[TIMED_TASKS][MAX_EACH];   /* by instance, from 0; 0 for its WCET */
/* trace: who runs, from when, for how long and at what speed, and when each instance
** ends, for tools/differential.py to check against the algorithms. */
static FILE *TraceOut = NULL;
static unsigned NbTimed;
static TimedMode TimedRun;
static UINT32 TimedSeed = 12345;
static long long BusyAt[8], IdleTime;

#if defined(ESCAPEMENT_VERSION_SOFT)
   #define CREATE_TIMED_TASK(code, wcet, period, deadline, arg) \
              OSCreateTask(code, wcet, 0, period, deadline, 1, 1, 0, arg)
#elif defined(ESCAPEMENT_VERSION_HARD_PA)
   #define CREATE_TIMED_TASK(code, wcet, period, deadline, arg) \
              OSCreateTask(code, wcet, 0, period, deadline, arg)
#else
   #define CREATE_TIMED_TASK(code, wcet, period, deadline, arg) \
              OSCreateTask(code, 0, period, deadline, arg)
#endif

/* Speed: The one the processor runs at, and the work it does per tick. */
static UINT8 Speed(void)
{
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     return OSGetProcessorSpeed();
  #else
     return 0;
  #endif
}

static INT32 WorkPerTick(UINT8 speed)
{
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     extern const UINT8 _OSSlowdownRatios[];
     if (speed != OS_MAX_SPEED)
        return _OSSlowdownRatios[speed];
  #endif
  (void)speed;
  return 256;
}

/* NextWork: What the next instance takes, in 256ths of a tick. */
static INT32 NextWork(const TimedTask *task)
{
  INT32 quarter = task->WCET / 4;
  if (task->Each) {
     INT32 takes = task->Instance < MAX_EACH ? EachTakes[task - Timed][task->Instance] : 0;
     return (takes != 0 ? takes : task->WCET) * 256;
  }
  if (task->Takes != 0 && (task->Only < 0 || task->Instance == (unsigned)task->Only))
     return task->Takes * 256;
  if (TimedRun != TIMED_EARLY)
     return task->WCET * 256;
  TimedSeed = TimedSeed * 1103515245u + 12345u;
  return (quarter + (INT32)((TimedSeed >> 16) % (UINT32)(task->WCET - quarter + 1))) * 256;
}

/* The timed runs start at TimedPhase of the counter, zero but for timewrap, and count
** time from there: TimedNow. */
static INT32 TimedPhase, TimedStart;
static unsigned TimedStartWraps;
static INT32 TimedNow(void)
{
  return (INT32)((long long)(HostClockWraps - TimedStartWraps) * 0x40000000 +
                 HostClockNow() - TimedStart);
}
#define MAX_ENDS 64
static INT32 Ends[MAX_ENDS];   /* when the first instances ended, for timewrap */
static unsigned NbEnds;
static INT32 EventEnds[MAX_ENDS];   /* the same for event-driven tasks */
static unsigned NbEventEnds;

/* TimedTaskCode: Called once the work of the instance is done. */
/* TimesBreaks: Ends where the kernel's largest time for the task was not the most an
** instance ended before was given (ESCAPEMENT_MEASURE_WCET), in every timed run. */
static unsigned TimesBreaks = 0;
static void TimedTaskCode(void *argument)
{
  TimedTask *task = (TimedTask *)argument;
  #ifdef ESCAPEMENT_MEASURE_WCET
     if (OSGetTaskMaxTime() != (UINT32)task->MaxGot)
        TimesBreaks += 1;
  #endif
  if (task->Got - task->GotBefore > task->MaxGot)
     task->MaxGot = task->Got - task->GotBefore;
  task->GotBefore = task->Got;
  task->Ends += 1;
  if (TraceOut != NULL)
     fprintf(TraceOut, "E %d %d\n", TimedNow(), (int)(task - Timed));
  if (task->Event != NULL) {
     if (NbEventEnds < MAX_ENDS)
        EventEnds[NbEventEnds++] = TimedNow();
     if (OSGetTaskOverruns() != 0)        /* an event-driven task never overruns */
        task->Overruns += 1;
     task->Instance += 1;
     task->Work = NextWork(task);
     OSSuspendSynchronousTask();
     return;
  }
  if (NbEnds < MAX_ENDS)
     Ends[NbEnds++] = TimedNow();
  task->Overruns = OSGetTaskOverruns();
  if (task->PeriodLowOnly) {
     /* The lateness modulo 2^30, from -2^29. */
     INT32 late = (HostClockNow() - task->DueAt) & 0x3FFFFFFF;
     if (late >= 0x20000000)
        late -= 0x40000000;
     if (late > 0)
        task->LateEnds += 1;
     task->Started = FALSE;
  }
  if (TimedRun == TIMED_FIRMWAIT) {
     /* Instances of an (m,k)-firm task may not run: the one ending is known from its
     ** next arrival, which the kernel has already set. */
     task->Instance = (unsigned)(_OSActiveTask->NextArrivalTimeLow / task->Period) - 1;
     if (task->Instance < sizeof task->Ran)
        task->Ran[task->Instance] += 1;
  }
  if (TimedNow() > (INT32)task->Instance * task->Period + task->Deadline)
     task->Misses += 1;
  task->Instance += 1 + task->Skipped;
  task->Skipped = 0;
  task->Work = task->Each ? 0 : NextWork(task);
  OSEndTask();
}

/* The timer interrupt taken inside the kernel: at its compiler barriers (endinside), where
** TimedTrace sums up who ran when and how fast, to compare with a run that takes none; or
** at the wrap of the counter (timewrap), at the WrapPoint-th time read or barrier of a task
** ending one tick before it. */
static BOOL AtBarriers, AtWrap;
static unsigned WrapPoint, WrapPoints, WrapsTaken;
static UINT32 BarrierSeed = 1, TimedTrace;
static unsigned BarrierInterrupts, BarrierPreemptions, BarrierZombies;
static jmp_buf TimedFrame;
static void RunTimedUntil(INT32 duration, HostTCB *interrupted);

static INT32 TimedDuration, TimedEnd;   /* the last RunTimed: asked, and where it stopped */

/* RunTimed: Gives the processor to the elected task from one timer event to the next. */
static void RunTimed(INT32 duration)
{
  TimedDuration = duration;
  if (TimedPhase != 0) {             /* the arrivals moved from time zero to the phase */
     HostTCB *task;
     for (task = _OSQueueHead->Next[1]; task != IdleTCB; task = task->Next[1])
        task->NextArrivalTimeLow = TimedPhase;
     HostSetClock(TimedPhase);
  }
  TimedStart = TimedPhase;
  TimedStartWraps = HostClockWraps;
  TimerHandler();        /* the first arrivals */
  RunTimedUntil(duration, NULL);
  TimedEnd = TimedNow();
}

static void SetKernelHooks(void);

/* Signals of an event, sent at those times as an interrupt handler would (firmeventwait). */
#define MAX_SIGNALS 256
static INT32 SignalAt[MAX_SIGNALS];
static void *SignalTo[MAX_SIGNALS];    /* the event of each signal, SignalEvent if NULL */
static unsigned NbSignals, NextSignal;
static void *SignalEvent;

#if defined(ESCAPEMENT_VERSION_SOFT)
/* CountStillReady: Instances found still in the ready queue, not yet started, when their
** task arrives again (firmwait), those of optional instances after the idle task under
** EDF included. */
static unsigned StillReady;
static void CountStillReady(void)
{
  HostTCB *task = _OSQueueHead;
  unsigned steps;
  for (steps = 0; steps <= MAX_TASKS + 1 && (task = task->Next[0]) != NULL; steps += 1)
     if (task != IdleTCB && (task->TaskState & 0x0B) == 0 &&   /* INIT, periodic */
         task->NextArrivalTimeLow <= HostClockNow())
        StillReady += 1;
}

/* WholeReadyQueue: The ready queue, and under EDF the optional instances after it, lead
** to their end with no task twice. */
static BOOL WholeReadyQueue(void)
{
  HostTCB *seen[MAX_TASKS + 2], *task = _OSQueueHead;
  unsigned n = 0, i;
  while ((task = task->Next[0]) != NULL) {
     if (n == MAX_TASKS + 2)
        return FALSE;
     for (i = 0; i < n; i += 1)
        if (seen[i] == task)
           return FALSE;
     seen[n++] = task;
  }
  return TRUE;
}
#endif

/* TakeInterrupt: Takes the soft timer interrupt inside the kernel's code. A task found
** ending is gone, its context discarded; a task elected over the interrupted one runs
** first, until the interrupted one is at the head of the ready queue again, as on the
** single stack. The reservation of an LL is lost, as on the target. */
static void TakeInterrupt(void)
{
  HostTCB *interrupted = _OSActiveTask;
  jmp_buf frame;
  HostCompilerBarrierHook = NULL;
  HostTimeReadHook = NULL;
  HostLoseReservation();
  BarrierInterrupts += 1;
  Finalize();
  TimerHandler();
  if (_OSNoSaveContext) {
     BarrierZombies += 1;
     longjmp(TimedFrame, 1);
  }
  if (_OSActiveTask != interrupted) {
     BarrierPreemptions += 1;
     memcpy(frame, TimedFrame, sizeof frame);
     RunTimedUntil(INT32_MAX, interrupted);
     // cppcheck-suppress uninitvar ; set by the memcpy above
     memcpy(TimedFrame, frame, sizeof frame);
  }
  SetKernelHooks();
}

/* AwaitTimed: As AwaitSoftTimer, for a task run by RunTimedUntil. */
static void AwaitTimed(void)
{
  HostCompilerBarrierHook = NULL;
  HostTimeReadHook = NULL;
  Finalize();
  TimerHandler();
  if (_OSNoSaveContext)
     longjmp(TimedFrame, 1);
  printf("FAILED: a task asked to be suspended, and the handler left it running\n");
  exit(1);
}

/* BarrierInterrupt: At no cost in time, one barrier in two picked at random. */
static void BarrierInterrupt(void)
{
  BarrierSeed = BarrierSeed * 1103515245u + 12345u;
  if (((BarrierSeed >> 16) & 1) == 0)
     TakeInterrupt();
}

/* WrapInterrupt: One tick before the wrap, the WrapPoint-th time read or barrier moves
** the clock past it and takes the interrupt. */
static void WrapInterrupt(void)
{
  if (HostClockNow() != 0x3FFFFFFF || WrapPoints++ != WrapPoint)
     return;
  WrapsTaken += 1;
  HostAdvanceBy(1);
  TakeInterrupt();
}

static void SetKernelHooks(void)
{
  HostCompilerBarrierHook = AtBarriers ? BarrierInterrupt : AtWrap ? WrapInterrupt : NULL;
  HostTimeReadHook = AtWrap ? WrapInterrupt : NULL;
}

/* CheckQueues: Between two slices, the ready queue leads to its end with no task twice,
** and holds every periodic task that has not ended, each found in the arrival queue for
** its next release. A task lost from the ready queue never runs again, and in a set that
** overruns looked like one overloaded, its releases skipped as told: a soft kernel that
** inserted an admitted optional instance again, still in the queue, passed differential.py
** so (2026-10-12). */
static void CheckQueues(void)
{
  HostTCB *ready[MAX_TASKS + 2], *task = _OSQueueHead;
  unsigned n = 0, i;
  while ((task = task->Next[0]) != NULL) {
     for (i = 0; i < n; i += 1)
        if (ready[i] == task) {
           printf("FAILED: a task twice in the ready queue at %d:", TimedNow());
           for (i = 0; i <= n; i += 1) {
              HostTCB *t = i < n ? ready[i] : task;
              printf(" %d/%#x", t == IdleTCB ? -1 : (t->TaskState & TASKTYPE_BLOCKING) ? -2 :
                     (int)((TimedTask *)t->Argument - Timed), t->TaskState);
           }
           printf("\n");
           exit(1);
        }
     if (n == MAX_TASKS + 2) {
        printf("FAILED: the ready queue does not end at %d\n", TimedNow());
        exit(1);
     }
     ready[n++] = task;
  }
  for (task = _OSQueueHead->Next[1]; task != IdleTCB && task != NULL; task = task->Next[1])
     /* Periodic, no zombie; nor an optional instance of the soft kernel being dropped
     ** (STATE_DROP), out of the queue before it is a zombie (ScheduleNextTask), which an
     ** interrupt at a barrier may find in between. */
     if (!(task->TaskState & (TASKTYPE_BLOCKING | 0x02 | 0x20))) {
        for (i = 0; i < n && ready[i] != task; i += 1)
           ;
        if (i == n) {
           printf("FAILED: a periodic task not ended is lost from the ready queue at %d: "
                  "task %d, state %#x\n", TimedNow(),
                  (int)((TimedTask *)task->Argument - Timed), task->TaskState);
           exit(1);
        }
     }
}

/* The mode busyagain: an interrupt raises the soft timer interrupt 3 ticks after a pass
** of the handler that elects an instance not yet started over the task it interrupted,
** before the context switch: the handler is entered with that instance at the head of
** the ready queue, the context of the interrupted task to be saved. The policies took
** those 3 ticks from the work of the instance, which had not run (#121). Not when a
** signal, a timer event or the end of the run falls within those ticks, which the loop
** would miss. */
static BOOL ElectedAgain = FALSE;
static unsigned ElectedEntries = 0, ElectedEventEntries = 0;
#ifdef ESCAPEMENT_VERSION_HARD_PA
   static unsigned ElectedCharged = 0;
#endif
static void EnterAgainIfElected(HostTCB *before, INT32 duration)
{
  if (!ElectedAgain || _OSNoSaveContext || _OSActiveTask == before ||
      _OSActiveTask == IdleTCB || (_OSActiveTask->TaskState & 0x01) ||   /* STATE_RUNNING */
      HostTicksToNextEvent() <= 3 ||
      (NextSignal < NbSignals && SignalAt[NextSignal] - TimedNow() <= 3) ||
      duration - TimedNow() <= 3)
     return;
  ElectedEntries += 1;
  if (_OSActiveTask->TaskState & TASKTYPE_BLOCKING)
     ElectedEventEntries += 1;
  HostAdvanceBy(3);
  HostSoftTimerRequests += 1;
  SoftTimerServed += 1;
  Finalize();
  TimerHandler();
}

/* The mode endagain: an interrupt raises the soft timer interrupt 3 ticks after a task
** ends, before the context switch, _OSNoSaveContext still set as on the target. The task
** at the head of the ready queue has not run since: an instance not yet started, or a
** task preempted before, which resumes. Each must keep the work it had, the one that
** resumes the work it had when it was preempted. The test of _OSNoSaveContext in the
** handler is all that keeps the second (#107, #124). Not when a signal, a timer event or
** the end of the run falls within those ticks. That last test never acted alone in
** endagain and suspendedagain, under any build: it keeps the rule of busyagain. */
static BOOL EndedAgain = FALSE;
static unsigned EndedEntries = 0, SuspendedEntries = 0;
#ifdef ESCAPEMENT_VERSION_HARD_PA
   static BOOL Preempted[TIMED_TASKS], EnteredOver[TIMED_TASKS];
   static INT32 PreemptedWork[TIMED_TASKS], PreemptedArrival[TIMED_TASKS];
   static unsigned ResumedChecked = 0, ResumedCharged = 0;
#endif
static void EnterAgainIfEnded(HostTCB *ended, INT32 duration)
{
  if (!EndedAgain || !_OSNoSaveContext || HostTicksToNextEvent() <= 3 ||
      (NextSignal < NbSignals && SignalAt[NextSignal] - TimedNow() <= 3) ||
      duration - TimedNow() <= 3)
     return;
  EndedEntries += 1;
  if (((TimedTask *)ended->Argument)->Event != NULL)
     SuspendedEntries += 1;
  HostAdvanceBy(3);
  HostSoftTimerRequests += 1;
  SoftTimerServed += 1;
  Finalize();
  #ifdef ESCAPEMENT_VERSION_HARD_PA
     /* The task at the head once the one ended is gone is the one the entry could charge:
     ** its resume is checked only then. */
     if (_OSActiveTask != IdleTCB) {
        int i = (int)((TimedTask *)_OSActiveTask->Argument - Timed);
        if (Preempted[i])
           EnteredOver[i] = TRUE;
     }
  #endif
  TimerHandler();
}

/* NotePreempted: After a pass, the work left of the task it preempted, still running. */
static void NotePreempted(HostTCB *before)
{
  #ifdef ESCAPEMENT_VERSION_HARD_PA
     if (EndedAgain && before != IdleTCB && _OSActiveTask != before &&
         (before->TaskState & 0x01) &&                               /* STATE_RUNNING */
         (POWER_MANAGEMENT == DM_SLACK || !(before->TaskState & TASKTYPE_BLOCKING))) {
        int i = (int)((TimedTask *)before->Argument - Timed);
        Preempted[i] = TRUE;
        EnteredOver[i] = FALSE;
        PreemptedWork[i] = before->RemainingWork;
        PreemptedArrival[i] = before->NextArrivalTimeLow;
     }
  #else
     (void)before;
  #endif
}

/* RunTimedUntil: The loop of RunTimed, which an interrupt inside the kernel enters again
** to run the tasks it elected, until the one it interrupted is elected again. */
static void RunTimedUntil(INT32 duration, HostTCB *interrupted)
{
  while (TimedNow() < duration) {
     INT32 now, toEvent, step;
     HostTCB *active;
     BOOL ended = FALSE;
     ServeSoftTimer();
     CheckQueues();
     if (interrupted != NULL && _OSActiveTask == interrupted)
        return;
     now = TimedNow();
     if (NextSignal < NbSignals && SignalAt[NextSignal] == now) {
        HostTCB *before = _OSActiveTask;
        NextSignal += 1;
        OSScheduleSuspendedTask(SignalTo[NextSignal - 1] != NULL ? SignalTo[NextSignal - 1]
                                                                 : SignalEvent);
        if (ElectedAgain || EndedAgain) {
           ServeSoftTimer();           /* the soft timer interrupt it raises */
           NotePreempted(before);
           EnterAgainIfElected(before, duration);
        }
        continue;                      /* else the soft timer interrupt it raises is served */
     }
     toEvent = HostTicksToNextEvent();
     step = toEvent < duration - now ? toEvent : duration - now;
     if (NextSignal < NbSignals && SignalAt[NextSignal] - now < step)
        step = SignalAt[NextSignal] - now;
     active = _OSActiveTask;
     if (active != IdleTCB) {
        TimedTask *task = (TimedTask *)active->Argument;
        ElectedNoZombie(active, _OSNoSaveContext);
        #ifdef ESCAPEMENT_VERSION_HARD_PA
           /* An instance that starts has its whole work left, nothing having run it. Only
           ** DM_SLACK keeps the work of an event-driven task where HostTCB mirrors it. */
           if ((ElectedAgain || EndedAgain) && !(active->TaskState & 0x01) &&
               (POWER_MANAGEMENT == DM_SLACK || !(active->TaskState & TASKTYPE_BLOCKING)) &&
               active->RemainingWork != active->WCET)
              ElectedCharged += 1;
        #endif
        #ifdef ESCAPEMENT_VERSION_HARD_PA
           {
              int i = (int)(task - Timed);
              if (Preempted[i] && EnteredOver[i] && (active->TaskState & 0x01) &&
                  active->NextArrivalTimeLow == PreemptedArrival[i]) {
                 ResumedChecked += 1;
                 if (active->RemainingWork != PreemptedWork[i])
                    ResumedCharged += 1;
              }
              Preempted[i] = EnteredOver[i] = FALSE;
           }
        #endif
        Dispatch(active);
        if (task->PeriodLowOnly && !task->Started) {
           /* First elected: its arrival is a period before the next the kernel set, the
           ** deadline after it. */
           task->Started = TRUE;
           task->DueAt = active->NextArrivalTimeLow - task->Period + task->Deadline;
        }
        if (task->Each && task->Work == 0) {
           /* An (m,k)-firm task's instances may be dropped: the one elected is known
           ** from the time, every instance running within its period. */
           task->Instance = (unsigned)(now / task->Period);
           task->Work = NextWork(task);
           if (task->Instance < sizeof task->Ran)
              task->Ran[task->Instance] += 1;
        }
        UINT8 speed = Speed();
        INT32 rate = WorkPerTick(speed), toEnd = (task->Work + rate - 1) / rate;
        if (now < (INT32)task->Instance * task->Period)
           task->EarlyStarts += 1;
        if (toEnd < step)
           step = toEnd;
        TimedTrace = TimedTrace * 31u + (UINT32)now * 7u + (UINT32)(task - Timed) * 3u + speed;
        if (TraceOut != NULL)
           fprintf(TraceOut, "S %d %d %d %u\n", now, step, (int)(task - Timed), speed);
        task->Work -= step * rate;
        task->Got += step;
        BusyAt[speed] += step;
        #if defined(ESCAPEMENT_VERSION_HARD_PA)
           if (speed != OS_MAX_SPEED)
              task->Slow += step;
        #endif
        HostAdvanceBy(step);
        if (task->Work <= 0) {
           void (*await)(void) = HostAwaitHook;
           ended = TRUE;
           HostAwaitHook = AwaitTimed;
           if (setjmp(TimedFrame) == 0) {
              unsigned asked = HostContextSwitchesRequested;
              WrapPoints = 0;
              SetKernelHooks();
              active->TaskCodePtr(active->Argument);
              if (!_OSNoSaveContext || HostContextSwitchesRequested == asked)
                 EndBreaks += 1;
           }
           HostAwaitHook = await;
           HostCompilerBarrierHook = NULL;
           HostTimeReadHook = NULL;
           EnterAgainIfEnded(active, duration);
           _OSNoSaveContext = FALSE;   /* the context switch that follows clears it */
           if (TimedNow() != now + step)
              continue;                /* the clock moved inside: its event is served */
        }
     }
     else {
        if (TraceOut != NULL)
           fprintf(TraceOut, "S %d %d -1 0\n", now, step);
        MeasureSwitch(active);
        IdleTime += step;
        HostAdvanceBy(step);
     }
     if (step == toEvent) {
        #if defined(ESCAPEMENT_VERSION_SOFT)
           if (TimedRun == TIMED_FIRMWAIT)
              CountStillReady();
        #endif
        if (TraceOut != NULL)
           fprintf(TraceOut, "I %d\n", TimedNow());
        TimerHandler();
        if (!ended)
           NotePreempted(active);
        /* Not after an end: the host clears _OSNoSaveContext before this pass, where the
        ** target enters with it set (#107) or with the next task switched to. */
        if (!ended)
           EnterAgainIfElected(active, duration);
        CheckSimQueue();
        #if defined(ESCAPEMENT_VERSION_SOFT)
           if (TimedRun == TIMED_FIRMWAIT && !WholeReadyQueue())
              QueueBreaks += 1;
        #endif
     }
  }
}

static void CreateTimedTask(INT32 wcet, INT32 period, INT32 deadline, INT32 takes, int only)
{
  TimedTask *task = &Timed[NbTimed++];
  task->WCET = wcet;
  task->Period = period;
  task->Deadline = deadline;
  task->Takes = takes;
  task->Only = only;
  task->Work = NextWork(task);
  CREATE_TIMED_TASK(TimedTaskCode, wcet, period, deadline, task);
}

/* The overruns (EscapementHard.h, "OVERRUNS"): a task of 200 every 1000 and one of 300
** every 2000 whose third instance, released at 4000, takes 2500. Under DM the first
** task preempts it and it ends near 7100, past its next release at 6000, which is
** skipped: one overrun. Under EDF it keeps its deadline of 6000, the earliest after it
** passes, and the instance of the first task released at 6000 cannot start: at 7000
** that one overruns too, EDF's domino, which the kernel does not prevent. */
static unsigned OverrunCalls;
static void *OverrunArgument;
static TimedTask *Reporter;           /* an event-driven task the hook signals */
static UINT8 ContinueOnOverrun(void *argument)
{
  OverrunCalls += 1;
  OverrunArgument = argument;
  OSScheduleSuspendedTask(Reporter->Event);
  /* The release skipped counts as an instance once the late one has ended, so that
  ** the next one is checked against its own deadline. */
  ((TimedTask *)argument)->Skipped += 1;
  return OS_OVERRUN_CONTINUE;
}

static void OverrunSet(void)
{
  TimedRun = TIMED_BUSY;
  CreateTimedTask(200, 1000, 1000, 0, -1);
  CreateTimedTask(300, 2000, 2000, 2500, 2);
}

static void TestOverrunSkip(void)
{
  const INT32 duration = 24000;
  unsigned i;
  char label[96];
  OverrunSet();
  Reporter = &Timed[NbTimed++];
  Reporter->WCET = 50;
  Reporter->Only = -1;
  Reporter->Work = Reporter->WCET * 256;
  Reporter->Event = OSCreateEventDescriptor();
  #if defined(ESCAPEMENT_VERSION_SOFT)
     OSCreateSynchronousTask(TimedTaskCode, 50, 1000, 0, Reporter->Event, Reporter);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateSynchronousTask(TimedTaskCode, 50, 1000, (UINT8)((50 * 256 + 999) / 1000),
                             Reporter->Event, Reporter);
  #else
     OSCreateSynchronousTask(TimedTaskCode, 1000, Reporter->Event, Reporter);
  #endif
  OSSetOverrunHook(ContinueOnOverrun);
  StartKernel(NULL, NULL);
  RunTimed(duration);
  printf("\n%d ticks, the third instance of the second task taking 2500 of its 2000\n\n",
         duration);
  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     const unsigned expected = 1;
     snprintf(label, sizeof label, "  the hook called once, for that task: %u", OverrunCalls);
     Check(label, OverrunCalls == 1 && OverrunArgument == &Timed[1]);
  #else
     const unsigned expected = 2;
     snprintf(label, sizeof label, "  the hook called twice, the first task last: %u",
              OverrunCalls);
     Check(label, OverrunCalls == 2 && OverrunArgument == &Timed[0]);
  #endif
  snprintf(label, sizeof label, "  overruns counted: %u in all", (unsigned)OSGetOverruns());
  Check(label, OSGetOverruns() == expected);
  snprintf(label, sizeof label, "  each task's own count: %u and %u",
           (unsigned)Timed[0].Overruns, (unsigned)Timed[1].Overruns);
  Check(label, Timed[0].Overruns == expected - 1 && Timed[1].Overruns == 1);
  snprintf(label, sizeof label, "  the hook's signal ran the reporting task each time: %u",
           Reporter->Instance);
  Check(label, Reporter->Instance == OverrunCalls);
  Check("  OSGetTaskOverruns is 0 for that event-driven task", Reporter->Overruns == 0);
  for (i = 0; i < 2; i += 1) {
     snprintf(label, sizeof label, "  period %5d: %u instances ended or skipped (expected %d)",
              Timed[i].Period, Timed[i].Instance, duration / Timed[i].Period);
     Check(label, WithinOne(Timed[i].Instance, (unsigned)(duration / Timed[i].Period)));
     Check("  no instance started before its arrival", Timed[i].EarlyStarts == 0);
  }
  snprintf(label, sizeof label, "  the late instance missed its deadline: %u", Timed[1].Misses);
  Check(label, Timed[1].Misses == 1);
  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     snprintf(label, sizeof label, "  the first task, of higher priority, missed none: %u",
              Timed[0].Misses);
     Check(label, Timed[0].Misses == 0);
  #else
     snprintf(label, sizeof label, "  the first task missed one deadline waiting for it: %u",
              Timed[0].Misses);
     Check(label, Timed[0].Misses == 1);
  #endif
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     {
        /* The late instance, its WCET used up, runs at the fastest speed; the policy's
        ** state, left as it was by the release skipped, must still ask for operating
        ** points only. */
        extern unsigned HostInvalidSpeeds;
        Check("  every speed asked for is an operating point", HostInvalidSpeeds == 0);
     }
  #endif
}

/* StartChild: Called first by a child process, whose output goes nowhere. fork gives it
** no watchdog, and the parent, waiting for it, uses no time of its own: a child whose
** kernel loops ends the parent as the parent's own watchdog would (Timeout). */
static pid_t TestProcess;
static void ChildTimeout(int signal)
{
  if (getppid() == TestProcess)
     kill(TestProcess, signal);
  _exit(1);
}

static void StartChild(void)
{
  FILE *quiet = freopen("/dev/null", "w", stdout);
  (void)quiet;
  Watchdog(ChildTimeout, 20);
}

/* TestOverrunStop: The same set, without a hook and with one that answers OS_OVERRUN_STOP:
** the kernel must stop at the overrun, which a child process meets and loops in, until its
** watchdog ends it, its coverage written, with a code that says if the hook ran. */
#define STOPPED_AT_OVERRUN 42
static volatile BOOL StopHookRan;
extern volatile unsigned HostMasked;
static void StoppedAtOverrun(int signal)
{
  (void)signal;
  /* The stop masks interrupts: left on, an interrupt could go on feeding a watchdog and
  ** keep alive a system that has stopped (tools/mutants.py, 2026-10-12). */
  ChildExit(STOPPED_AT_OVERRUN + (StopHookRan ? 1 : 0) + (HostMasked ? 2 : 0));
}

static UINT8 StopOnOverrun(void *argument)
{
  StopHookRan = argument == &Timed[1];
  return OS_OVERRUN_STOP;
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
     Watchdog(StoppedAtOverrun, 2);  /* not the test's watchdog, which fails */
     OverrunSet();
     OSSetOverrunHook(hook);
     StartKernel(NULL, NULL);
     RunTimed(24000);
     ChildExit(0);                       /* ran to the end: the kernel did not stop */
  }
  waitpid(child, &status, 0);
  Check(label, WIFEXITED(status) &&
               WEXITSTATUS(status) == STOPPED_AT_OVERRUN + (hook != NULL ? 1 : 0) + 2);
}

static void TestOverrunStop(void)
{
  printf("\nthe same set, the hook stopping the system or no hook\n\n");
  OverrunStopsIn(NULL, "  without a hook, the kernel stops at the overrun, masked");
  OverrunStopsIn(StopOnOverrun, "  the hook told of it answers OS_OVERRUN_STOP: it stops");
}

/* TestOverrunLate: The timer's handler late by several periods, as long masked sections
** or interrupts of a higher priority make it on the target: two tasks of periods 100 and
** 150, released at 0 and never run, and the handler run once more at 450. The first
** overruns at 100, 200, 300 and 400, the second at 150, 300 and 450, each release skipped
** finding its task due again; the next releases are at 500 and 600. A kernel that kept
** the task it had just put back for the next arrival unpicked it from the arrival queue
** where it no longer was (tools/mutants.py, 2026-10-12). */
static unsigned LateCalls[2];
static int LateTasks[2];
static UINT8 CountLate(void *argument)
{
  LateCalls[(int *)argument - LateTasks] += 1;
  return OS_OVERRUN_CONTINUE;
}

static void NeverRuns(void *argument)
{
  (void)argument;
  OSEndTask();
}

static void TestOverrunLate(void)
{
  HostTCB *task;
  INT32 next[3];
  unsigned n = 0;
  char label[96];
  CREATE_TIMED_TASK(NeverRuns, 10, 100, 100, &LateTasks[0]);
  CREATE_TIMED_TASK(NeverRuns, 10, 150, 150, &LateTasks[1]);
  OSSetOverrunHook(CountLate);
  StartKernel(NULL, NULL);
  TimerHandler();                     /* the releases at 0 */
  HostAdvanceBy(450);
  TimerHandler();                     /* late by four periods of the first task */
  printf("\nthe timer's handler late by several periods\n\n");
  snprintf(label, sizeof label, "  overruns: %u and %u, %u in all", LateCalls[0], LateCalls[1],
           (unsigned)OSGetOverruns());
  Check(label, LateCalls[0] == 4 && LateCalls[1] == 3 && OSGetOverruns() == 7);
  for (task = _OSQueueHead->Next[1]; task != IdleTCB && task != NULL && n < 3; task = task->Next[1])
     next[n++] = task->NextArrivalTimeLow;
  snprintf(label, sizeof label, "  the arrival queue whole, next at %d and %d",
           n > 0 ? next[0] : -1, n > 1 ? next[1] : -1);
  Check(label, n == 2 && task == IdleTCB && next[0] == 500 && next[1] == 600);
}

#if defined(ESCAPEMENT_VERSION_SOFT) && SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
/* TestOptionalBehind: An optional instance dropped at its task's next release while
** another, of an earlier deadline, waits ahead of it after the sentinel. Two (1,4)-firm
** tasks run their mandatory instances at 0: one of 10 every 200, deadline 30, one of 10
** every 150. Then one instance of 300 runs from 20 to 320, with no end in between where
** the kernel would test optional instances: at 150 the second task's optional instance
** waits, due at 300, at 200 the first one's, due at 230, ahead of it. At 300 the second
** task's is dropped from behind the first one's. A task of 100 every 100 does not do it:
** it ends at each release, where the optional instances are tested and dropped. A search that found
** the instance only first after the sentinel left it in the queue, inserted again
** (tools/mutants.py, 2026-10-12): with a deadline equal to the period, the instance
** dropped at its release is always the first, and no set had a shorter one. */
static TimedTask *NewFirm(INT32 wcet, INT32 period, INT32 deadline, UINT8 m, UINT8 k,
                          UINT8 start)
{
  TimedTask *task = &Timed[NbTimed++];
  task->WCET = task->Takes = wcet;
  task->Period = period;
  task->Deadline = deadline;
  task->Only = -1;
  task->Work = NextWork(task);
  OSCreateTask(TimedTaskCode, wcet, 0, period, deadline, m, k, start, task);
  return task;
}

static void TestOptionalBehind(void)
{
  TimedTask *busy;
  char label[96];
  TimedRun = TIMED_BUSY;
  NewFirm(10, 200, 30, 1, 4, 0);
  NewFirm(10, 150, 150, 1, 4, 0);
  busy = NewFirm(300, 400, 400, 1, 1, 0);
  StartKernel(NULL, NULL);
  RunTimed(600);
  printf("\nan optional instance dropped behind another of an earlier deadline\n\n");
  Check("  the ready queues stay whole (CheckQueues)", TRUE);
  snprintf(label, sizeof label, "  the long instance ended, once: %u", busy->Instance);
  Check(label, busy->Instance == 1);
  snprintf(label, sizeof label, "  no overrun: %u", (unsigned)OSGetOverruns());
  Check(label, OSGetOverruns() == 0);
}

/* TestOverrunAdmitted: An optional instance admitted, then preempted before its first
** instruction, still in state INIT when its task is released again. A (1,2)-firm task of
** 5 every 100, whose optional instance released at 100 is admitted at 150, when a task of
** 50 every 100 ends there and a task of 40 every 150, deadline 40, is released at that
** very instant: its earlier deadline preempts the optional one, and that instance takes
** 200, past the release at 200 of the first task. The kernel, which searched for the
** optional instance after the sentinel alone, took it for removed and inserted it again
** into the ready queue it was still in (2026-10-12); CheckQueues sees it twice. */
static void TestOverrunAdmitted(void)
{
  TimedTask *task = &Timed[NbTimed++];
  char label[96];
  TimedRun = TIMED_BUSY;
  task->WCET = 5;
  task->Period = task->Deadline = 100;
  task->Takes = 5;
  task->Only = -1;
  task->Work = NextWork(task);
  OSCreateTask(TimedTaskCode, 5, 0, 100, 100, 1, 2, 0, task);
  CreateTimedTask(50, 100, 100, 50, -1);
  CreateTimedTask(40, 150, 40, 200, 1);
  OSSetOverrunHook(ContinueOnOverrun);
  Reporter = &Timed[NbTimed++];        /* the hook signals it */
  Reporter->WCET = 1;
  Reporter->Only = -1;
  Reporter->Work = 256;
  Reporter->Event = OSCreateEventDescriptor();
  OSCreateSynchronousTask(TimedTaskCode, 1, 1000, 0, Reporter->Event, Reporter);
  StartKernel(NULL, NULL);
  RunTimed(1000);
  printf("\nan optional instance admitted, then preempted before it starts\n\n");
  Check("  the ready queues stay whole (CheckQueues)", TRUE);
  snprintf(label, sizeof label, "  overruns: %u", (unsigned)OSGetOverruns());
  Check(label, OSGetOverruns() == 4);
}
#endif

static void TestTimed(TimedMode mode)
{
  static const char *const what[] = {"their WCET", "a quarter of their WCET to all of it",
                                     "their WCET but one, which ends early",
                                     "their WCET but one, which ends early before an idle time",
                                     "their WCET but the first, which ends early",
                                     "their WCET but one, whose time left is shared",
                                     "their WCET but one, which takes six times it",
                                     "a quarter of their WCET to all of it, a light load",
                                     "their WCET, the processor idle before two arrive together"};
  INT32 duration;
  long long busy = 0;
  unsigned i, misses = 0, earlyStarts = 0;
  char label[80];

  TimedRun = mode;
  if (mode == TIMED_MINSPEED) {
     /* A load of 6 %, which without a minimal speed every policy but DRA would run
     ** partly at 12 MHz at the RP2040's operating points, and every policy partly at
     ** 48 MHz at the STM32U3's, where the minimal speed set is the fastest (2026-12-04).
     ** The first two tasks share a period, so that their deadlines are equal, which EDF*
     ** breaks by arrival, then by address. */
     TimedRun = TIMED_EARLY;
     duration = 240000;
     CreateTimedTask(20, 1000, 1000, 0, -1);
     CreateTimedTask(30, 1000, 1000, 0, -1);
     CreateTimedTask(40, 4000, 4000, 0, -1);
     #if defined(ESCAPEMENT_VERSION_HARD_PA)
        OSSetMinimalProcessorSpeed(HOST_MIN_SPEED);
     #endif
  }
  else if (mode == TIMED_BUSY || mode == TIMED_EARLY) {
     /* Deadline-monotonic scheduling meets these deadlines too: its worst response times
     ** are 200, 500, 1300 and 2700 ticks. The processor is loaded at 70 %. */
     duration = 240000;              /* twenty hyperperiods */
     CreateTimedTask(200, 1000, 1000, 0, -1);
     CreateTimedTask(300, 1500, 1500, 0, -1);
     CreateTimedTask(600, 4000, 4000, 0, -1);
     CreateTimedTask(900, 6000, 6000, 0, -1);
  }
  else if (mode == TIMED_SLACK) {
     /* Worst response times 200, 450 and 1900 ticks under deadline-monotonic scheduling,
     ** against deadlines of 400, 500 and 4000. The first instance of the last task runs
     ** from 450 to 990 and leaves 460 ticks of its WCET, when the two others arrive at
     ** 1000. Given to the first of them, that time stretches its 200 ticks past its
     ** deadline at 1400, which no response time allowed for. */
     duration = 40000;
     CreateTimedTask(200, 1000, 400, 0, -1);
     CreateTimedTask(250, 1000, 500, 0, -1);
     CreateTimedTask(1000, 4000, 4000, 540, -1);
  }
  else if (mode == TIMED_EXPIRY) {
     /* Worst response times 100, 300, 350 and 700 ticks under deadline-monotonic
     ** scheduling, against deadlines of 600, 630, 700 and 720. The third instance of the
     ** first task runs from 1600 to 1651 and leaves 80 ticks of its WCET; the processor
     ** idles from then to 2000, which uses them up. A slack that did not run out would
     ** still be there at 2250 and stretch the 50 ticks of the task of period 750 to 126
     ** at the middle speed; the last task, which has to fit between the three others,
     ** would end at 2776, past its deadline at 2720. A kernel made so passed every other
     ** run; a search over random task sets found this one. */
     duration = 24000;               /* two hyperperiods */
     CreateTimedTask(100, 800, 600, 20, 2);
     CreateTimedTask(200, 1200, 630, 0, -1);
     CreateTimedTask(50, 750, 700, 0, -1);
     CreateTimedTask(350, 2000, 720, 0, -1);
  }
  else if (mode == TIMED_IDLE) {
     /* The first task ends at 1200, and the processor idles until the two others arrive
     ** together at 1500, the second of them with 300 ticks of work within 700: a slack
     ** the first task left would slow it down, and the first, back at 2000, would find
     ** it far from done. Worst response times 200, 500 and 600 ticks. */
     duration = 24000;
     CreateTimedTask(200, 1000, 500, 0, -1);
     CreateTimedTask(300, 1500, 700, 0, -1);
     CreateTimedTask(100, 1500, 1500, 0, -1);
  }
  else if (mode == TIMED_OVERRUN) {
     /* The second task, alone after the first, stretches its 100 ticks to the next
     ** arrival at 500 and runs at the middle speed, doing about 199 of the 600 it takes.
     ** Resumed after the first task at 501 with its WCET used up, it ran at the slowest
     ** speed, 4277 ticks for the 401 left, past its deadline at 2000. */
     duration = 20000;
     CreateTimedTask(1, 500, 500, 0, -1);
     CreateTimedTask(100, 2000, 2000, 600, -1);
  }
  else if (mode == TIMED_REUSE) {
     /* Worst response times 400, 441, 482 and 582 ticks under deadline-monotonic
     ** scheduling, against deadlines of 500, 550, 600 and 2000. The second instance of the
     ** first task ends at 2001 and leaves 399 ticks, which slow the third task down to
     ** 12 MHz. The second arrives at 2201 and may slow down on what is left of them; given
     ** the 399 ticks again, it ran at 12 MHz until 2639, and the third ended at 2662, past
     ** its deadline at 2600. */
     duration = 20000;
     CreateTimedTask(400, 2000, 500, 1, 1);
     CreateTimedTask(41, 2201, 550, 0, -1);
     CreateTimedTask(41, 2000, 600, 0, -1);
     CreateTimedTask(100, 2000, 2000, 0, -1);
  }
  else {
     /* Worst response times 1000, 1200 and 1600 ticks under deadline-monotonic
     ** scheduling, against deadlines of 2000, 2500 and 3000. The first task ends after
     ** 100 of its 1000 ticks and leaves the rest to the two others. OTE slows down only
     ** the last task of a busy period, the third here; the second, which the third
     ** follows, can slow down only on that time, as DM_SLACK gives it: 900 ticks of
     ** slack and 200 of its own run its 200 ticks at the middle speed. A DM_SLACK that
     ** reclaimed nothing picked the speeds of OTE and passed every other run. */
     duration = 40000;
     CreateTimedTask(1000, 4000, 2000, 100, -1);
     CreateTimedTask(200, 4000, 2500, 0, -1);
     CreateTimedTask(400, 4000, 3000, 0, -1);
  }
  StartKernel(NULL, NULL);
  RunTimed(duration);

  printf("\n%d ticks of simulated time, tasks taking %s\n\n", duration, what[mode]);
  for (i = 0; i < NbTimed; i += 1) {
     misses += Timed[i].Misses;
     earlyStarts += Timed[i].EarlyStarts;
     snprintf(label, sizeof label, "  period %5d: %u instances ended (expected %d)",
              Timed[i].Period, Timed[i].Instance, duration / Timed[i].Period);
     Check(label, WithinOne(Timed[i].Instance, (unsigned)(duration / Timed[i].Period)));
  }
  Check("  no instance started before its arrival", earlyStarts == 0);
  snprintf(label, sizeof label, "  no deadline missed: %u", misses);
  Check(label, misses == 0);
  for (i = 0; i < 8; i += 1)
     busy += BusyAt[i];
  #if defined(ESCAPEMENT_VERSION_HARD_PA) && defined(HOST_U3_SPEEDS)
     printf("  busy %.1f %% of the time: %.1f %% at 48 MHz, %.1f %% at 96\n",
            100.0 * busy / duration, 100.0 * BusyAt[0] / duration,
            100.0 * BusyAt[1] / duration);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     printf("  busy %.1f %% of the time: %.1f %% at 12 MHz, %.1f %% at 50, %.1f %% at 125\n",
            100.0 * busy / duration, 100.0 * BusyAt[0] / duration,
            100.0 * BusyAt[1] / duration, 100.0 * BusyAt[2] / duration);
  #endif
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     /* Taking their WCET, the tasks leave DRA nothing to reclaim; the others can still
     ** stretch the last task of a busy period to the next arrival. What the slack, expiry
     ** and reclaim runs check is the deadlines, and under DM_SLACK that reclaim slows the
     ** second task down. */
     if (mode == TIMED_MINSPEED) {
        extern unsigned HostSpeedsUsed, HostInvalidSpeeds;
        Check("  every speed asked for is an operating point", HostInvalidSpeeds == 0);
        Check("  never below the minimal speed", (HostSpeedsUsed & ((1u << HOST_MIN_SPEED) - 1)) == 0);
     }
     else if (mode == TIMED_SLACK || mode == TIMED_EXPIRY || mode == TIMED_RECLAIM ||
         mode == TIMED_REUSE || mode == TIMED_OVERRUN || mode == TIMED_IDLE) {
        extern unsigned HostInvalidSpeeds;
        Check("  every speed asked for is an operating point", HostInvalidSpeeds == 0);
        #if POWER_MANAGEMENT == DM_SLACK
           if (mode == TIMED_RECLAIM) {
              snprintf(label, sizeof label, "  the second task slows down: %d ticks below the fastest",
                       Timed[1].Slow);
              Check(label, Timed[1].Slow > 0);
           }
        #endif
     }
     else
        #if POWER_MANAGEMENT == DRA
           CheckSpeeds(mode == TIMED_EARLY);
        #else
           CheckSpeeds(TRUE);
        #endif
  #else
     printf("  busy %.1f %% of the time\n", 100.0 * busy / duration);
  #endif
}


/* TestEndInside: A timed run with the soft timer interrupt taken at the compiler barriers
** of the kernel, where a task ending or electing the next leaves its stores in the order
** the handler relies on: the handler must complete what it finds half done. The time does
** not move there, so the run must be the one without those interrupts, down to who ran
** when and how fast, which a child process runs first. */
static void TestEndInside(TimedMode mode)
{
  int fds[2];
  UINT32 baseline = 0;
  pid_t child;
  char label[96];
  if (pipe(fds) != 0 || (child = fork()) < 0) {
     Check("  fork", FALSE);
     return;
  }
  if (child == 0) {
     StartChild();
     TestTimed(mode);
     ChildExit(write(fds[1], &TimedTrace, sizeof TimedTrace) == sizeof TimedTrace ? 0 : 1);
  }
  close(fds[1]);
  AtBarriers = TRUE;
  TestTimed(mode);
  if (read(fds[0], &baseline, sizeof baseline) != sizeof baseline)
     Check("  the run without interrupts", FALSE);
  waitpid(child, NULL, 0);
  printf("  %u interrupts at the barriers: %u found a task ending, %u elected another\n",
         BarrierInterrupts, BarrierZombies, BarrierPreemptions);
  snprintf(label, sizeof label, "  the same run as without them: %08x against %08x",
           TimedTrace, baseline);
  Check(label, TimedTrace == baseline);
}

#if defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == DM_SLACK
/* TestSlackAtWrap: Under DM_SLACK a task of 200 every 1000 that takes 50 ends one tick
** before the counter wraps, the wrap taken at each time read or barrier of its end: a
** slack computed and not yet installed when the timer's handler shifts the times keeps
** its time in the new epoch (mutants 143 and 144 of EscapementHardPA.c left it
** unshifted). The handler installs it, and an alarm at its clear turns its loop once
** more, which counts the time since that one: unshifted, 2^30 more slack. A task of
** 2000 every 4000, of lower priority, then runs alone: on the slack the first leaves,
** 150 ticks, it keeps the fastest speed; on 2^30 of it, it would slow to the slowest and
** miss its deadline. */
static BOOL SlackAlarmed;
static void SlackAlarm(void)
{
  extern volatile BOOL _OSComparatorInterruptFlag;
  if (WrapsTaken == 1 && !SlackAlarmed) {
     SlackAlarmed = TRUE;
     _OSComparatorInterruptFlag = TRUE;   /* the handler turns its loop once more */
  }
}

static void TestSlackAtWrapRun(unsigned point)
{
  TimedRun = TIMED_BUSY;
  HostSoftTimerClearHook = SlackAlarm;
  CreateTimedTask(200, 1000, 1000, 50, -1);
  CreateTimedTask(2000, 4000, 4000, 0, -1);
  StartKernel(NULL, NULL);
  TimedPhase = 0x3FFFFFFF - 50;
  WrapsTaken = 0;
  AtWrap = TRUE;
  WrapPoint = point;
  RunTimed(8000);
  if (WrapsTaken == 0)
     ChildExit(2);                     /* past the last point of the end */
  ChildExit(Timed[0].Misses == 0 && Timed[1].Misses == 0 && LateArrivals == 0 ? 0 : 1);
}

static void TestSlackAtWrap(void)
{
  unsigned p, failed = 0, points = 0;
  char label[80];
  printf("\na slack pending at the wrap of the counter, under DM_SLACK\n\n");
  for (p = 0; p < 16; p += 1) {
     int status = 0;
     pid_t child = fork();
     if (child < 0) {
        Check("  fork", FALSE);
        return;
     }
     if (child == 0) {
        StartChild();
        TestSlackAtWrapRun(p);
     }
     waitpid(child, &status, 0);
     if (WIFEXITED(status) && WEXITSTATUS(status) == 2)
        break;
     points += 1;
     if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        failed += 1;
        printf("  the wrap at point %u: FAILED\n", p);
     }
  }
  snprintf(label, sizeof label, "  the wrap at %u points of the end, every deadline kept: %u failed",
           points, failed);
  Check(label, points >= 3 && failed == 0);
}
#endif

/* TestSpuriousTurn: An alarm of the comparator with nothing due, at the handler's clear,
** turns its loop once more: nothing may change. Two runs of four tasks, one with that
** alarm in every pass of the handler and one without, must schedule alike, the same tasks at
** the same instants and speeds (TimedTrace). Under the power-aware kernels the second
** turn updates the work of the task it preempted again, which must count only the time
** since the first (mutant 368 of EscapementHardPA.c left the time of the update behind,
** and counted the time run twice). */
static BOOL SpuriousDone, SpuriousWanted, SpuriousLast;
static void SpuriousAlarm(void)
{
  extern volatile BOOL _OSComparatorInterruptFlag;
  /* Every other clear: one more turn for each pass of the handler. */
  if (SpuriousWanted && !SpuriousLast) {
     SpuriousDone = TRUE;
     _OSComparatorInterruptFlag = TRUE;
  }
  SpuriousLast = !SpuriousLast;
}

static UINT32 SpuriousRun(BOOL alarm)
{
  int fds[2];
  UINT32 trace = 0;
  pid_t child;
  if (pipe(fds) != 0 || (child = fork()) < 0)
     return 0;
  if (child == 0) {
     StartChild();
     TimedRun = TIMED_EARLY;
     CreateTimedTask(200, 1000, 1000, 0, -1);
     CreateTimedTask(300, 1500, 1500, 0, -1);
     CreateTimedTask(600, 4000, 4000, 0, -1);
     CreateTimedTask(900, 6000, 6000, 0, -1);
     StartKernel(NULL, NULL);
     SpuriousWanted = alarm;
     HostSoftTimerClearHook = SpuriousAlarm;
     RunTimed(24000);
     ChildExit(write(fds[1], &TimedTrace, sizeof TimedTrace) == sizeof TimedTrace &&
               (!alarm || SpuriousDone) ? 0 : 1);
  }
  close(fds[1]);
  if (read(fds[0], &trace, sizeof trace) != sizeof trace)
     trace = 0;
  close(fds[0]);
  waitpid(child, NULL, 0);
  return trace;
}

static void TestSpuriousTurn(void)
{
  UINT32 plain = SpuriousRun(FALSE), alarmed = SpuriousRun(TRUE);
  printf("\n24000 ticks of simulated time, with and without an alarm with nothing due\n\n");
  Check("  the same schedule, the same speeds", plain != 0 && plain == alarmed);
}

/* TestTimeWrap: A task ending one tick before the counter wraps, the interrupt of the
** wrap taken at each time read and barrier of its end in turn, where the kernel may hold
** a time read before the shift. A first run, away from the wrap, finds when the instances
** end; the same run is then made to start so that one of them ends at the last tick
** before the wrap, the schedule being the same at any phase of the counter. Each run is a
** child process, the kernel keeping its state in its own variables.
** Then each end at the very tick of the wrap, before the timer's handler has shifted the
** kernel's times: the task reads a time already wrapped, which the power-aware kernel
** once took 2^30 short (tools/differential.py across the wraparound, 2026-10-06).
** Seven points take every one of an end under DM_SLACK: #136 made it compute the slack
** once the task is a zombie, after the two barriers of OSEndTask, and four left the
** points of that computation out, where the line that runs out a slack installed by the
** handler was taken. The ends under DRA and DR_OTE hold more, in their simulation's
** loops (2026-12-03). */
#define WRAP_ENDS   16
#define WRAP_POINTS 7
static void TestTimeWrap(TimedMode mode)
{
  INT32 ends[WRAP_ENDS];
  unsigned e, p, taken = 0, failed = 0;
  char label[96];
  int fds[2];
  pid_t child;
  if (pipe(fds) != 0 || (child = fork()) < 0) {
     Check("  fork", FALSE);
     return;
  }
  if (child == 0) {
     StartChild();
     TimedPhase = 0x20000000;
     TestTimed(mode);
     ChildExit(write(fds[1], Ends, sizeof ends) == sizeof ends ? 0 : 1);
  }
  close(fds[1]);
  if (read(fds[0], ends, sizeof ends) != sizeof ends) {
     Check("  the run away from the wrap", FALSE);
     return;
  }
  waitpid(child, NULL, 0);
  for (e = 0; e < WRAP_ENDS; e += 1)
     for (p = 0; p < WRAP_POINTS; p += 1) {
        int status = 0;
        if (pipe(fds) != 0 || (child = fork()) < 0) {
           Check("  fork", FALSE);
           return;
        }
        if (child == 0) {
           StartChild();
           TimedPhase = 0x3FFFFFFF - ends[e];
           WrapsTaken = 0;
           AtWrap = TRUE;
           WrapPoint = p;
           TestTimed(mode);
           ChildExit(write(fds[1], &WrapsTaken, sizeof WrapsTaken) == sizeof WrapsTaken &&
                 Failures == 0 ? 0 : 1);
        }
        close(fds[1]);
        if (read(fds[0], &WrapsTaken, sizeof WrapsTaken) != sizeof WrapsTaken)
           WrapsTaken = 0;
        close(fds[0]);
        waitpid(child, &status, 0);
        taken += WrapsTaken;
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
           failed += 1;
           printf("  the end at %d, point %u: FAILED\n", ends[e], p);
        }
     }
  for (e = 0; e < WRAP_ENDS; e += 1) {
     int status = 0;
     if ((child = fork()) < 0) {
        Check("  fork", FALSE);
        return;
     }
     if (child == 0) {
        StartChild();
        TimedPhase = 0x40000000 - ends[e];
        TestTimed(mode);
        ChildExit(Failures == 0 ? 0 : 1);
     }
     waitpid(child, &status, 0);
     if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        failed += 1;
        printf("  the end at %d, at the wrap: FAILED\n", ends[e]);
     }
  }
  snprintf(label, sizeof label, "  %u runs, the wrap taken inside %u times, and %u ends at "
           "the wrap: every check held", (unsigned)(WRAP_ENDS * WRAP_POINTS), taken,
           (unsigned)WRAP_ENDS);
  Check(label, failed == 0 && taken >= WRAP_ENDS);
}

/* TestTrace: Runs the tasks read on the standard input, one per line, and prints the trace
** (TraceOut) for tools/differential.py, which checks it against the scheduling algorithm
** the build was made for:
**   P wcet period deadline takes   a periodic task, each instance taking "takes" ticks at
**                                  the fastest speed
**   E takes workload               an event-driven task: its instances take "takes" ticks,
**                                  and come a workload apart at least
**   S time task                    a signal of that event-driven task's event, the signals
**                                  given in the order of their times
**   F wcet period deadline takes m k   an (m,k)-firm task, soft kernel only, its pattern
**                                  starting at instance 0
**   D task instance takes          what that instance of a periodic or (m,k)-firm task
**                                  takes, the others of the task their WCET
** Tasks are numbered in the order of their lines, as the trace numbers them. The run
** starts at phase of the counter, 0 unless given: a phase short of 2^30 takes the run
** across the wraparound of the kernel clock, the trace counting time from the start. */
/* TraceOverrun: The hook of a trace with overruns (line "H"): tells each one, the release
** skipped counted as an instance of the task once the late one ends, and goes on. */
static UINT8 TraceOverrun(void *argument)
{
  TimedTask *task = (TimedTask *)argument;
  if (TraceOut != NULL)
     fprintf(TraceOut, "O %d %d\n", TimedNow(), (int)(task - Timed));
  task->Skipped += 1;
  return OS_OVERRUN_CONTINUE;
}

/* TraceLowOnly: Whether the periodic tasks of a trace count their ends past the deadline
** the kernel gave them (PeriodLowOnly), as the mode fuzz has them. */
static BOOL TraceLowOnly = FALSE;

static void TestTrace(FILE *in, FILE *out, INT32 duration, INT32 phase)
{
  char kind[2];
  long a, b, c, d;
  #if defined(ESCAPEMENT_VERSION_SOFT)
     long m, k;
  #endif
  TraceOut = out;
  TimedRun = TIMED_BUSY;
  while (fscanf(in, "%1s", kind) == 1) {
     if (kind[0] != 'S' && NbTimed == TIMED_TASKS) {
        printf("FAILED: more than %d tasks\n", TIMED_TASKS);   /* not one left out unseen */
        exit(1);
     }
     if (kind[0] == 'P' && fscanf(in, "%ld %ld %ld %ld", &a, &b, &c, &d) == 4 &&
         NbTimed < TIMED_TASKS) {
        CreateTimedTask((INT32)a, (INT32)b, (INT32)c, (INT32)d, -1);
        Timed[NbTimed - 1].PeriodLowOnly = TraceLowOnly;
     }
     #if defined(ESCAPEMENT_VERSION_SOFT)
     else if (kind[0] == 'F' && fscanf(in, "%ld %ld %ld %ld %ld %ld", &a, &b, &c, &d, &m, &k) == 6 &&
              NbTimed < TIMED_TASKS) {
        TimedTask *task = &Timed[NbTimed++];
        task->WCET = (INT32)a;
        task->Period = (INT32)b;
        task->Deadline = (INT32)c;
        task->Takes = (INT32)d;
        task->Only = -1;
        task->Work = NextWork(task);
        OSCreateTask(TimedTaskCode, (INT32)a, 0, (INT32)b, (INT32)c, (UINT8)m, (UINT8)k, 0, task);
     }
     #endif
     else if (kind[0] == 'E' && fscanf(in, "%ld %ld", &a, &b) == 2 && NbTimed < TIMED_TASKS) {
        TimedTask *task = &Timed[NbTimed++];
        task->WCET = (INT32)a;
        task->Takes = 0;
        task->Only = -1;
        task->Work = task->WCET * 256;
        task->Event = OSCreateEventDescriptor();
        #if defined(ESCAPEMENT_VERSION_SOFT)
           OSCreateSynchronousTask(TimedTaskCode, (INT32)a, (INT32)b, 0, task->Event, task);
        #elif defined(ESCAPEMENT_VERSION_HARD_PA)
           OSCreateSynchronousTask(TimedTaskCode, (INT32)a, (INT32)b,
                                   (UINT8)((a * 256 + b - 1) / b), task->Event, task);
        #else
           OSCreateSynchronousTask(TimedTaskCode, (INT32)b, task->Event, task);
        #endif
     }
     else if (kind[0] == 'S' && fscanf(in, "%ld %ld", &a, &b) == 2 && NbSignals < MAX_SIGNALS &&
              b >= 0 && b < (long)NbTimed) {
        SignalAt[NbSignals] = (INT32)a;
        SignalTo[NbSignals++] = Timed[b].Event;
     }
     else if (kind[0] == 'D' && fscanf(in, "%ld %ld %ld", &a, &b, &c) == 3 && a >= 0 &&
              a < (long)NbTimed && Timed[a].Event == NULL && b >= 0 && b < MAX_EACH &&
              c > 0) {
        EachTakes[a][b] = (INT32)c;
        Timed[a].Each = TRUE;
        Timed[a].Work = 0;
     }
     else if (kind[0] == 'H')
        OSSetOverrunHook(TraceOverrun);
     else if (kind[0] == 'B')
        AtBarriers = TRUE;            /* the timer interrupt at the kernel's barriers */
     else {
        printf("FAILED: a line not understood, at \"%s\"\n", kind);
        exit(1);
     }
  }
  StartKernel(NULL, NULL);
  TimedPhase = phase;
  RunTimed(duration);
  if (out != NULL)
     fprintf(out, "T %d\n", duration);
}

/* FuzzRun: What the mode fuzz does with an input, for a fuzzer guided by coverage
** (tools/fuzz.sh, #184). Takes up to FUZZ_BYTES bytes, whatever they are, and makes of
** them a task set the build's algorithm schedules, drawn as tools/differential.py draws
** its own: one to six periodic tasks of period 10 to 600, deadline from half the period
** to all of it and WCET up to a quarter of the deadline, each instance taking 1 tick to
** its WCET; up to two event-driven tasks of workload 20 to 400, signalled at least
** twice the sum of the workloads apart; half the sets started short of the 2^30 wrap,
** which they cross. Tasks are taken off the end until the set passes the test of its
** algorithm: the density at most 1 under EDF, the response times within the deadlines
** under deadline-monotonic scheduling (differential.py's response_times_hold). The set
** is run for FUZZ_DURATION ticks through TestTrace, as differential.py runs one, then
** held to what the binary itself can tell: the run reached its end; no instance of a
** periodic task ended past its deadline, counted from the start of the run (Misses) and
** from the deadline the kernel gave it (LateEnds), across the wrap too; the checks of
** the host test on the way, CheckQueues's among them, the counts RunTimedUntil keeps,
** and those main makes at its end. A failure aborts, which the fuzzer keeps as a crash:
** an exit on the way is turned into one. The kernel's stop on an overrun is a loop,
** which it keeps as a hang. The deadlines of event-driven tasks, who runs and when are
** left to tools/fuzz.py: "fuzz dump" prints the set in TestTrace's lines and its phase
** instead, which it holds to every check of differential.py. */
#define FUZZ_BYTES 512
#define FUZZ_DURATION 6000
#define FUZZ_PERIODIC 6
#define FUZZ_EVENTS 2

typedef struct { const unsigned char *At; size_t Left; } FuzzInput;

/* FuzzDraw: A number from 0 to n - 1 taken from the next two bytes, 0 once they run out. */
static long FuzzDraw(FuzzInput *f, long n)
{
  unsigned value = 0, i;
  for (i = 0; i < 2; i += 1)
     if (f->Left > 0) {
        value = value << 8 | *f->At++;
        f->Left -= 1;
     }
     else
        value <<= 8;
  return n > 0 ? (long)(value % (unsigned long)n) : 0;
}

typedef struct { long WCET, Period, Deadline, Takes; } FuzzTask;

/* FuzzExit: An exit before FuzzRun ends, a check of the host test that failed, made an
** abort, the failure AFL++ sees. */
static BOOL Fuzzing = FALSE;
static void FuzzExit(void)
{
  if (Fuzzing) {
     fflush(stdout);                  /* exit() runs this before it writes the buffers */
     abort();
  }
}

/* FuzzSchedulable: Whether the first n tasks pass the test of the build's algorithm, an
** event-driven task counted as a sporadic one of period and deadline its workload. */
static BOOL FuzzSchedulable(const FuzzTask *t, int n)
{
  int i, j;
  #if BY_DEADLINE
     double density = 0;
     (void)j;
     for (i = 0; i < n; i += 1)
        density += (double)t[i].WCET / (double)t[i].Deadline;
     return density <= 1.0;
  #else
     for (i = 0; i < n; i += 1) {
        long r = t[i].WCET, next;
        while (TRUE) {
           next = t[i].WCET;
           for (j = 0; j < n; j += 1)
              if (j != i && t[j].Deadline <= t[i].Deadline)
                 next += (r + t[j].Period - 1) / t[j].Period * t[j].WCET;
           if (next > t[i].Deadline)
              return FALSE;
           if (next == r)
              break;
           r = next;
        }
     }
     return TRUE;
  #endif
}

static void FuzzRun(const unsigned char *bytes, size_t length, BOOL dump)
{
  FuzzInput f;
  FuzzTask tasks[FUZZ_PERIODIC + FUZZ_EVENTS];
  int periodic, events, n, i;
  long phase, gap = 0, signals[FUZZ_EVENTS][MAX_SIGNALS], nbSignals[FUZZ_EVENTS] = {0};
  char *text = NULL;
  size_t size = 0;
  FILE *lines, *in;
  unsigned misses = 0, lateEnds = 0;

  f.At = bytes;
  f.Left = length < FUZZ_BYTES ? length : FUZZ_BYTES;
  phase = FuzzDraw(&f, 2) ? 0x40000000 - 1 - FuzzDraw(&f, FUZZ_DURATION) : 0;
  periodic = 1 + (int)FuzzDraw(&f, FUZZ_PERIODIC);
  events = (int)FuzzDraw(&f, FUZZ_EVENTS + 1);
  for (i = 0; i < periodic; i += 1) {
     FuzzTask *t = &tasks[i];
     t->Period = 10 + FuzzDraw(&f, 591);
     t->Deadline = (t->Period / 2 > 2 ? t->Period / 2 : 2);
     t->Deadline += FuzzDraw(&f, t->Period - t->Deadline + 1);
     t->WCET = 1 + FuzzDraw(&f, t->Deadline / 4 > 1 ? t->Deadline / 4 : 1);
     t->Takes = 1 + FuzzDraw(&f, t->WCET);
  }
  for (i = periodic; i < periodic + events; i += 1) {
     FuzzTask *t = &tasks[i];
     t->Period = t->Deadline = 20 + FuzzDraw(&f, 381);
     t->WCET = t->Takes = 1 + FuzzDraw(&f, t->Period / 4 > 1 ? t->Period / 4 : 1);
     gap += 2 * t->Period;
  }
  /* The event-driven tasks go first when tasks are taken off, the periodic ones last:
  ** a set of one periodic task always passes. */
  for (n = periodic + events; n > 1 && !FuzzSchedulable(tasks, n); n -= 1)
     ;
  if (n <= periodic) {
     periodic = n;
     events = 0;
  }
  else
     events = n - periodic;
  for (i = 0; i < events; i += 1) {
     long t = 1 + FuzzDraw(&f, 300);
     while (t < FUZZ_DURATION && nbSignals[i] < MAX_SIGNALS / events) {
        signals[i][nbSignals[i]++] = t;
        t += gap + FuzzDraw(&f, gap + 1);
     }
  }

  lines = open_memstream(&text, &size);
  if (lines == NULL)
     abort();
  for (i = 0; i < periodic; i += 1)
     fprintf(lines, "P %ld %ld %ld %ld\n", tasks[i].WCET, tasks[i].Period,
             tasks[i].Deadline, tasks[i].Takes);
  for (i = 0; i < events; i += 1)
     fprintf(lines, "E %ld %ld\n", tasks[periodic + i].Takes, tasks[periodic + i].Period);
  {  /* the signals of both tasks in the order of their times, as TestTrace takes them */
     long at[FUZZ_EVENTS] = {0};
     while (TRUE) {
        int first = -1;
        for (i = 0; i < events; i += 1)
           if (at[i] < nbSignals[i] && (first < 0 || signals[i][at[i]] < signals[first][at[first]]))
              first = i;
        if (first < 0)
           break;
        fprintf(lines, "S %ld %d\n", signals[first][at[first]++], periodic + first);
     }
  }
  fclose(lines);
  if (dump) {
     printf("%s# phase %ld\n", text, phase);
     free(text);
     return;
  }
  in = fmemopen(text, size, "r");
  if (in == NULL)
     abort();
  Fuzzing = TRUE;
  atexit(FuzzExit);
  TraceLowOnly = TRUE;
  TestTrace(in, NULL, FUZZ_DURATION, (INT32)phase);
  fclose(in);
  free(text);
  for (i = 0; i < (int)NbTimed; i += 1) {
     if (Timed[i].Event == NULL)
        misses += Timed[i].Misses;
     lateEnds += Timed[i].LateEnds;
  }
  if (TimedEnd != FUZZ_DURATION || misses != 0 || lateEnds != 0) {
     printf("FAILED: stopped at %d of %d, %u ends past the deadline, %u past the kernel's\n",
            (int)TimedEnd, FUZZ_DURATION, misses, lateEnds);
     fflush(stdout);                  /* abort() leaves the buffer unwritten */
     abort();
  }
  /* main's own checks at its end, TimesBreaks, EndBreaks and HandlerBreaks, and any
  ** Check failed, end in a return of 1, not in an abort: they abort here. So do the
  ** counts RunTimedUntil keeps on the way, which no mode of trace reads: a queue that
  ** does not end (QueueBreaks), a deadline of the simulation queue of DRA and DR_OTE out
  ** of reach, a speed that is no operating point. */
  {
     unsigned speeds = 0;
     #if defined(ESCAPEMENT_VERSION_HARD_PA)
        extern unsigned HostInvalidSpeeds;
        speeds = HostInvalidSpeeds;
     #endif
     if (TimesBreaks != 0 || EndBreaks != 0 || HandlerBreaks != 0 || Failures != 0 ||
         QueueBreaks != 0 || SimDeadlinesOutOfReach != 0 || speeds != 0) {
        printf("FAILED: %u largest times, %u ends, %u handlers broken, %u checks failed, "
               "%u queues broken, %u simulated deadlines out of reach, %u speeds invalid\n",
               TimesBreaks, EndBreaks, HandlerBreaks, Failures, QueueBreaks,
               SimDeadlinesOutOfReach, speeds);
        fflush(stdout);
        abort();
     }
  }
  Fuzzing = FALSE;
}

/* LLVMFuzzerTestOneInput: The entry of libFuzzer, whose name and arguments other fuzzers
** take too: an input run as FuzzRun has it. The kernel's state is in globals nothing
** resets, so that a process runs one input: a second call aborts, rather than run a
** kernel the first left behind. A driver that calls it again and again in one process,
** libFuzzer's or AFL++'s own by default, does not do. */
int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size);
int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
  static BOOL called = FALSE;
  if (called)
     abort();
  called = TRUE;
  FuzzRun(data, size, FALSE);
  return 0;
}

/* TestFuzz: The modes fuzz and fuzz dump, on the bytes of the standard input. */
static void TestFuzz(BOOL dump)
{
  static unsigned char bytes[FUZZ_BYTES];
  size_t length = fread(bytes, 1, sizeof bytes, stdin);
  if (dump)
     FuzzRun(bytes, length, TRUE);
  else
     (void)LLVMFuzzerTestOneInput(bytes, length);
}

/* TestEventAgain: The mode eventagain, busyagain for an event-driven task: a task of WCET
** 30 every 100 runs, and an event-driven task of WCET 10 and deadline 20, signalled at 5,
** 105 and 205, preempts it. The handler is entered 3 ticks after the pass that elects it,
** before the context switch. DM_SLACK took those ticks from its work too (#121). The
** mode suspendedagain enters it instead 3 ticks after the event-driven task suspends,
** and after the ends of the periodic task as endagain does: the periodic task resumes,
** with the work it had when it was preempted (#124). */
static void TestEventAgain(BOOL suspended)
{
  TimedTask *timed;
  char label[80];
  INT32 at;
  TimedRun = TIMED_BUSY;
  CreateTimedTask(30, 100, 100, 30, -1);
  timed = &Timed[NbTimed++];
  timed->WCET = 10;
  timed->Takes = 0;
  timed->Only = -1;
  timed->Work = timed->WCET * 256;
  timed->Event = OSCreateEventDescriptor();
  #if defined(ESCAPEMENT_VERSION_SOFT)
     OSCreateSynchronousTask(TimedTaskCode, 10, 20, 0, timed->Event, timed);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateSynchronousTask(TimedTaskCode, 10, 20, (UINT8)((10 * 256 + 20 - 1) / 20),
                             timed->Event, timed);
  #else
     OSCreateSynchronousTask(TimedTaskCode, 20, timed->Event, timed);
  #endif
  for (at = 5; at < 300; at += 100) {
     SignalAt[NbSignals] = at;
     SignalTo[NbSignals++] = timed->Event;
  }
  if (suspended)
     EndedAgain = TRUE;
  else
     ElectedAgain = TRUE;
  StartKernel(NULL, NULL);
  RunTimed(300);
  printf(suspended ? "\nAn event-driven task suspended, the handler entered again before the switch\n\n"
                   : "\nAn event-driven task elected, the handler entered again before the switch\n\n");
  snprintf(label, sizeof label, "  the event-driven task ran each time: %u of 3", timed->Ends);
  Check(label, timed->Ends == 3);
  if (suspended) {
     snprintf(label, sizeof label, "  the handler entered again after a suspension: %u of 3",
              SuspendedEntries);
     Check(label, SuspendedEntries == 3);
  }
  else {
     snprintf(label, sizeof label, "  the handler entered again after its election: %u of 3",
              ElectedEventEntries);
     Check(label, ElectedEventEntries == 3);
  }
  snprintf(label, sizeof label, "  the run stopped at its end: %d of 300", (int)TimedEnd);
  Check(label, TimedEnd == 300);
  #ifdef ESCAPEMENT_VERSION_HARD_PA
     snprintf(label, sizeof label, "  each instance started with its whole work: %u not",
              ElectedCharged);
     Check(label, ElectedCharged == 0);
     if (suspended) {
        snprintf(label, sizeof label, "  the periodic task resumed with its work: %u not of %u",
                 ResumedCharged, ResumedChecked);
        Check(label, ResumedChecked == 3 && ResumedCharged == 0);
     }
  #endif
}

#if defined(ESCAPEMENT_VERSION_HARD_PA) && SCHEDULER_REAL_TIME_MODE == EARLIEST_DEADLINE_FIRST_STAR
/* TestWrapTie: EDF*'s tie between equal deadlines across the wraparound (#118). From 100
** ticks before it, a task of WCET 10, deadline 80, every 120, and one of WCET 150,
** deadline 170, run first. An event-driven task of WCET 50 and workload 200, signalled at
** the start, waits behind them, due at 200. At 120, past the wraparound, the first task's
** second instance is released, due at 200 too: EDF* puts the instance released last
** first, in the ready queue and, under DRA and DR_OTE, in the simulation. The handler
** shifted the releases of the periodic tasks back by 2^30, and left the event-driven
** task's: it read as released after the new instance, and stayed ahead of it.
** The mode wraptiezombie, under DRA and DR_OTE: a task of WCET 10, deadline 100, every
** 500, and an event-driven task of WCET 560 and workload 600, which takes 5 and ends at
** 15. It stays a zombie in the simulation, due at 600, across the wraparound. At 500 the
** periodic task's second instance is released, due at 600 too, and must go ahead of it
** in the simulation. */
static void TestWrapTie(BOOL zombie)
{
  TimedTask *timed;
  HostTCB *task;
  int place = 0, readyP = -1, readyE = -1;
  #if POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE
     int simP = -1, simE = -1;
  #endif
  char label[96];
  TimedRun = TIMED_BUSY;
  if (zombie)
     CreateTimedTask(10, 500, 100, 10, -1);
  else {
     CreateTimedTask(10, 120, 80, 10, -1);
     CreateTimedTask(150, 1000, 170, 150, -1);
  }
  timed = &Timed[NbTimed++];
  timed->WCET = zombie ? 560 : 50;
  timed->Takes = zombie ? 5 : 50;
  timed->Only = -1;
  timed->Work = timed->Takes * 256;
  timed->Event = OSCreateEventDescriptor();
  if (zombie)
     OSCreateSynchronousTask(TimedTaskCode, 560, 600, (UINT8)((560 * 256 + 600 - 1) / 600),
                             timed->Event, timed);
  else
     OSCreateSynchronousTask(TimedTaskCode, 50, 200, (UINT8)((50 * 256 + 200 - 1) / 200),
                             timed->Event, timed);
  SignalAt[NbSignals] = 0;
  SignalTo[NbSignals++] = timed->Event;
  StartKernel(NULL, NULL);
  TimedPhase = 0x40000000 - 100;
  RunTimed(zombie ? 501 : 121);
  for (task = _OSQueueHead; (task = task->Next[0]) != IdleTCB && place <= MAX_TASKS;
       place += 1) {
     if (task->Argument == &Timed[0])
        readyP = place;
     if (task->Argument == timed)
        readyE = place;
  }
  #if POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE
     place = 0;
     for (task = _OSQueueHead; (task = task->NextSim) != IdleTCB && place <= MAX_TASKS;
          place += 1) {
        if (task->Argument == &Timed[0])
           simP = place;
        if (task->Argument == timed)
           simE = place;
     }
  #endif
  printf("\nA tie between equal deadlines across the wraparound, under EDF*%s\n\n",
         zombie ? ", the event-driven task a zombie in the simulation" : "");
  Check("  the counter wrapped once", HostClockWraps == 1);
  if (zombie) {
     snprintf(label, sizeof label, "  it ended, and is in no queue: ready at %d", readyE);
     Check(label, readyE == -1 && timed->Ends == 1);
  }
  else {
     snprintf(label, sizeof label,
              "  the instance released last goes first: ready %d before %d", readyP, readyE);
     Check(label, readyP >= 0 && readyE >= 0 && readyP < readyE);
  }
  #if POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE
     snprintf(label, sizeof label, "  and in the simulation: %d before %d", simP, simE);
     Check(label, simP >= 0 && simE >= 0 && simP < simE);
  #endif
}

#endif

#if defined(ESCAPEMENT_VERSION_HARD_PA) && (POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE)
/* TestSuspendSim: An event-driven task of WCET 10 and workload 20, signaled at 36 and
** 37, runs 4 ticks, is preempted at 40 by two periodic tasks of 6 and 4 that end at 46
** and 50, and ends at its deadline, 56, its next instance released in the same pass. The
** update at 40 left the instance ended 6 in the simulation; charged at 56 to the
** CompletionTime the handler had just reset, the new instance entered the simulation
** with 4 (#102). */
static void TestSuspendSim(void)
{
  TimedTask *task;
  char label[80];
  TimedRun = TIMED_BUSY;
  CreateTimedTask(6, 40, 6, 6, -1);
  CreateTimedTask(4, 40, 10, 4, -1);
  task = &Timed[NbTimed++];
  task->WCET = 10;
  task->Only = -1;
  task->Work = task->WCET * 256;
  task->Event = OSCreateEventDescriptor();
  OSCreateSynchronousTask(TimedTaskCode, 10, 20, (UINT8)((10 * 256 + 20 - 1) / 20),
                          task->Event, task);
  SignalAt[NbSignals] = 36;
  SignalTo[NbSignals++] = task->Event;
  SignalAt[NbSignals] = 37;
  SignalTo[NbSignals++] = task->Event;
  StartKernel(NULL, NULL);
  RunTimed(58);
  printf("\nAn event-driven task released again at its deadline, the simulation behind it\n\n");
  snprintf(label, sizeof label, "  the new instance enters the simulation whole: %d of %d",
           (int)_OSActiveTask->CompletionTime, (int)_OSActiveTask->WCET);
  Check(label, (_OSActiveTask->TaskState & TASKTYPE_BLOCKING) && Timed[2].Ends == 1 &&
               _OSActiveTask->CompletionTime == _OSActiveTask->WCET);
}

/* TestSimOrder: A task of WCET 10 every 100 takes 55 at its second instance, released at
** 100 while a task of WCET 200, deadline 1000, ended after 5 is still a zombie in the
** simulation queue. At 150 a task of WCET 60 and deadline 150 arrives behind the first,
** still running: the head of the ready queue does not change. The 50 ticks since 100
** belong to the first task's 10, then to the zombie. The handler brought the simulation
** up to date only after the insertion, where the new instance sorts ahead of the zombie:
** it entered with 20 of its 60, the zombie kept 170 in place of 130 (#108). The mode
** simorderevent signals an event-driven task of the same WCET and workload 150 at 150,
** released by the list of tasks to reschedule. */
static void TestSimOrder(BOOL event)
{
  HostTCB *task, *released = NULL, *zombie = NULL;
  char label[96];
  unsigned steps;
  BOOL inSim = FALSE;
  TimedRun = TIMED_BUSY;
  CreateTimedTask(10, 100, 100, 55, 1);
  if (event) {
     TimedTask *timed = &Timed[NbTimed++];
     timed->WCET = 60;
     timed->Only = -1;
     timed->Work = timed->WCET * 256;
     timed->Event = OSCreateEventDescriptor();
     OSCreateSynchronousTask(TimedTaskCode, 60, 150, (UINT8)((60 * 256 + 150 - 1) / 150),
                             timed->Event, timed);
     SignalAt[NbSignals] = 150;
     SignalTo[NbSignals++] = timed->Event;
  }
  else
     CreateTimedTask(60, 150, 150, 0, -1);
  CreateTimedTask(200, 1000, 1000, 5, -1);
  StartKernel(NULL, NULL);
  RunTimed(event ? 151 : 150);
  for (task = _OSQueueHead; (task = task->Next[0]) != IdleTCB; )
     if (task->Argument == &Timed[1])
        released = task;
  task = _OSQueueHead;
  for (steps = 0; steps <= MAX_TASKS + 1 && (task = task->NextSim) != IdleTCB; steps += 1) {
     if (task == released)
        inSim = TRUE;
     if (task->Argument == &Timed[2])
        zombie = task;
  }
  printf("\nA release behind a task past its WCET, a zombie behind both in the simulation\n\n");
  snprintf(label, sizeof label, "  the new instance enters the simulation whole: %d of 60",
           released != NULL ? (int)released->CompletionTime : -1);
  Check(label, released != NULL && _OSActiveTask->Argument == &Timed[0] && inSim &&
               steps <= MAX_TASKS + 1 && released->CompletionTime == released->WCET);
  /* The event-driven task's server drains part of that time as its excess. */
  if (!event) {
     snprintf(label, sizeof label, "  the zombie charged the 40 past the first task: %d of 130",
              zombie != NULL ? (int)zombie->CompletionTime : -1);
     Check(label, zombie != NULL && zombie->CompletionTime == 130);
  }
}

/* SimTaskOf: The instance of a timed task in DRA's simulation queue, NULL if none; a
** queue that does not end is counted in QueueBreaks. */
static HostTCB *SimTaskOf(TimedTask *timed)
{
  HostTCB *task = _OSQueueHead;
  unsigned steps;
  for (steps = 0; steps <= MAX_TASKS + 1 && (task = task->NextSim) != IdleTCB; steps += 1)
     if (task->Argument == timed)
        return task;
  if (steps > MAX_TASKS + 1)
     QueueBreaks += 1;
  return NULL;
}

/* TestSimLate: DRA's simulation at a release the handler serves late (#117). A task of
** WCET 20, deadline 100, every 300, and one of WCET 600 every 1000 that takes 50 run at
** 0; the simulation holds 550 of the second at 299. The release at 300 is served at 330.
** The simulation, last brought up to date at 70 when the second ended, is brought to
** 330: that takes 260 ticks from the second, the 30 since the release among them, 290
** left. The new instance enters whole, 20. Released at 300 in the simulation, it would
** have run there first: 0 left, the second 310. The two hold 310 together either way,
** and the second ends at 640 in the simulation either way. The new instance gets up to
** the gap more, and needs it: it ends at 350, where it would at the fastest speed with
** its WCET from 330. Under DR_OTE, alone until 600, OTE slows it down further: it ends
** by its deadline, 400. */
static void TestSimLate(void)
{
  HostTCB *late, *other;
  char label[96];
  TimedRun = TIMED_BUSY;
  CreateTimedTask(20, 300, 100, 20, -1);
  CreateTimedTask(600, 1000, 1000, 50, -1);
  StartKernel(NULL, NULL);
  RunTimed(299);
  other = SimTaskOf(&Timed[1]);
  printf("\nA release the timer's handler serves late, in DRA's simulation\n\n");
  snprintf(label, sizeof label, "  at 299 the simulation holds %d of the second task's 600",
           other != NULL ? (int)other->CompletionTime : -1);
  Check(label, other != NULL && other->CompletionTime == 550);
  HostAdvanceBy(330 - TimedNow());
  TimerHandler();                     /* the release at 300, served late */
  late = SimTaskOf(&Timed[0]);
  other = SimTaskOf(&Timed[1]);
  snprintf(label, sizeof label, "  served at 330: the new instance %d of 20, the second %d of 290",
           late != NULL ? (int)late->CompletionTime : -1,
           other != NULL ? (int)other->CompletionTime : -1);
  Check(label, late != NULL && other != NULL && late->CompletionTime == 20 &&
               other->CompletionTime == 290 && _OSActiveTask == late);
  #if POWER_MANAGEMENT == DRA
     RunTimedUntil(350, NULL);
     snprintf(label, sizeof label, "  it ends by 350, at the fastest speed: %u ends, %d ticks",
              Timed[0].Ends, (int)Timed[0].Got);
     Check(label, Timed[0].Ends == 2 && Timed[0].Misses == 0 && Timed[0].Got == 40);
  #else
     RunTimedUntil(350, NULL);
     snprintf(label, sizeof label, "  slowed down by OTE, it runs on past 350: %u ends",
              Timed[0].Ends);
     Check(label, Timed[0].Ends == 1);
     RunTimedUntil(400, NULL);
     snprintf(label, sizeof label, "  it ends by its deadline, 400: %u ends, %u missed",
              Timed[0].Ends, Timed[0].Misses);
     Check(label, Timed[0].Ends == 2 && Timed[0].Misses == 0);
  #endif
  Check("  the simulation queue ends", QueueBreaks == 0);
}

/* TestExcessRelease: DRA's excess at the release of an event-driven task (#116). A task
** of WCET 800 every 1000 ends at once and stays in the simulation, and an event-driven
** task of WCET 10 and workload 100 has a share of 26/256. At 300 a signal releases it:
** the server had nothing pending since 0, past its deadline of 0, an excess of 30 ticks
** that drains no instance. The handler set the server's deadline to 400 before the
** update, which then found none, and drained the 300 ticks from the first task: 500 left
** of its 800, not 530. At 360 a signal comes before the deadline of 400: the task waits
** in the arrival queue. The handler serves it late, at 650, the simulation last updated
** at 360: of those 290 ticks, the excess from 400 to 650, 25, was lost the same way. */
static void TestExcessRelease(void)
{
  TimedTask *timed;
  HostTCB *first, *waiting, *released;
  INT32 before, after;
  char label[96];
  TimedRun = TIMED_BUSY;
  CreateTimedTask(800, 1000, 1000, 0, -1);
  timed = &Timed[NbTimed++];
  timed->WCET = 10;
  timed->Only = -1;
  timed->Work = timed->WCET * 256;
  timed->Event = OSCreateEventDescriptor();
  OSCreateSynchronousTask(TimedTaskCode, 10, 100, (UINT8)((10 * 256 + 100 - 1) / 100),
                          timed->Event, timed);
  SignalAt[NbSignals] = 300;
  SignalTo[NbSignals++] = timed->Event;
  SignalAt[NbSignals] = 360;
  SignalTo[NbSignals++] = timed->Event;
  StartKernel(NULL, NULL);
  RunTimed(301);
  first = SimTaskOf(&Timed[0]);
  printf("\nDRA's excess at the release of an event-driven task\n\n");
  snprintf(label, sizeof label, "  served at its signal: the first task keeps %d of 530",
           first != NULL ? (int)first->CompletionTime : -1);
  Check(label, first != NULL && first->CompletionTime == 530);
  RunTimedUntil(390, NULL);
  for (waiting = _OSQueueHead->Next[1]; waiting != IdleTCB && waiting != NULL;
       waiting = waiting->Next[1])
     if (waiting->Argument == timed)
        break;
  snprintf(label, sizeof label, "  signalled at 360, it waits to arrive at 400: %d",
           waiting != IdleTCB && waiting != NULL ? (int)waiting->NextArrivalTimeLow : -1);
  Check(label, waiting != IdleTCB && waiting != NULL && waiting->NextArrivalTimeLow == 400);
  first = SimTaskOf(&Timed[0]);
  before = first != NULL ? first->CompletionTime : -1;
  HostAdvanceBy(650 - TimedNow());
  TimerHandler();                     /* the arrival at 400, served late */
  first = SimTaskOf(&Timed[0]);
  after = first != NULL ? first->CompletionTime : -1;
  released = SimTaskOf(timed);
  snprintf(label, sizeof label, "  served at 650, due at 750 in the simulation: %d",
           released != NULL ? (int)released->NextDeadline : -1);
  Check(label, released != NULL && released->NextDeadline == 750);
  snprintf(label, sizeof label, "  served late from the arrival queue: drained %d of 265",
           before >= 0 && after >= 0 ? (int)(before - after) : -1);
  Check(label, before >= 0 && after >= 0 && before - after == 265);
  Check("  the simulation queue ends", QueueBreaks == 0);
}

/* TestExcessWrap: DRA's excess across a wraparound served late. A task of WCET 0x20000
** every 0x3FFF0000 takes its WCET, and an event-driven task never signalled has a share
** of 26/256: past its deadline of 0, the server's time is excess, which drains no
** instance. The task's second instance, released 0x10000 before the wrap, still runs at
** it, in the simulation brought up to date at its release. The interrupt of the wrap is
** served 50 after it. The shift floors the time of the excess's last update at 0, as it
** does the deadline, and the excess before the wrap is lost: the update then made counts
** only the 50 after it, 5, and drains the instance by the 0x10032 elapsed less those 5.
** Left unshifted, that time stood 2^30 ahead, and the excess came out negative: the
** update drained the instance by the whole 0x10032. */
static void TestExcessWrap(void)
{
  TimedTask *timed;
  HostTCB *task;
  INT32 before, after;
  char label[96];
  TimedRun = TIMED_BUSY;
  CreateTimedTask(0x20000, 0x3FFF0000, 0x3FFF0000, 0, -1);
  timed = &Timed[NbTimed++];
  timed->WCET = 10;
  timed->Only = -1;
  timed->Work = timed->WCET * 256;
  timed->Event = OSCreateEventDescriptor();
  OSCreateSynchronousTask(TimedTaskCode, 10, 100, (UINT8)((10 * 256 + 100 - 1) / 100),
                          timed->Event, timed);
  StartKernel(NULL, NULL);
  RunTimed(0x40000000 - 100);
  task = SimTaskOf(&Timed[0]);
  before = task != NULL ? task->CompletionTime : -1;
  HostOverflowHeld = TRUE;
  HostAdvanceBy(150);                 /* 50 past the wrap, its interrupt not yet taken */
  HostOverflowHeld = FALSE;
  HostRaiseOverflow();
  TimerHandler();
  task = SimTaskOf(&Timed[0]);
  after = task != NULL ? task->CompletionTime : -1;
  printf("\nDRA's excess across a wraparound served late\n\n");
  Check("  the counter wrapped once", HostClockWraps == 1);
  snprintf(label, sizeof label, "  the instance drained by %d, the excess left out",
           before >= 0 && after >= 0 ? (int)(before - after) : -1);
  Check(label, before >= 0 && after >= 0 && before - after == 0x10032 - 5);
  Check("  the simulation queue ends", QueueBreaks == 0);
}

/* TestSimBehind: The simulation keeps an instance past the release of the next one only
** when it misses that instance's deadline: the WCETs declared overload the processor,
** which the kernel does not refuse. A task of WCET 80, deadline 90 every 1000, and one
** of WCET 30 every 100 ask 110 of the first 100 ticks; each takes 5. At 100 the second
** task's previous instance still has 10 in the simulation: the insertion must take it
** out on the way rather than link the task twice, which loops the queue. */
static void TestSimBehind(void)
{
  HostTCB *task, *released = NULL;
  char label[96];
  unsigned steps, seen = 0;
  TimedRun = TIMED_BUSY;
  CreateTimedTask(30, 100, 100, 5, -1);
  CreateTimedTask(80, 1000, 90, 5, -1);
  StartKernel(NULL, NULL);
  RunTimed(100);
  for (task = _OSQueueHead; (task = task->Next[0]) != IdleTCB; )
     if (task->Argument == &Timed[0])
        released = task;
  task = _OSQueueHead;
  for (steps = 0; steps <= MAX_TASKS + 1 && (task = task->NextSim) != IdleTCB; steps += 1)
     if (task == released)
        seen += 1;
  printf("\nAn instance released while the simulation still holds the one before\n\n");
  snprintf(label, sizeof label, "  the new instance once in the simulation, whole: %u, %d of 30",
           seen, released != NULL ? (int)released->CompletionTime : -1);
  Check(label, released != NULL && steps <= MAX_TASKS + 1 && seen == 1 &&
               released->CompletionTime == released->WCET);
}
#endif

#if defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == DM_SLACK
/* TestSuspendSlack: Under DM_SLACK an event-driven task of WCET 10, released by a
** signal, takes 4 and suspends itself, no signal pending: it leaves a slack of 6, dated
** from its end. The soft timer interrupt it raises is taken 3 ticks later, the entry of
** the interrupt and the handler's prologue, which raises the speed. The handler installs
** the slack and elects a periodic task of WCET 3 of lower priority, another one ready
** behind it: its speed comes from the slack alone, the slack plus its work as the time
** it may take. The slack runs out with the time elapsed since the task's end: 3 left,
** the work of 3 needs the fastest speed; the 6 of the end, never reduced, slowed it to
** 50 MHz, which does that work in 7.5 ticks out of 6 (#102). The speed expected is
** computed by the kernel's rule from the time the periodic task starts at. At the
** STM32U3's operating points, the 3 left and the 6 of #102 both give 48 MHz: there these
** modes no longer tell the two apart, and suspendslackgone and TestSlackTick check the
** slack's end (#142).
** The mode suspendslack1 takes the interrupt 1 tick after the end: 5 left, the
** periodic task runs at 50 MHz, where a slack taken whole, a sum of the two times in
** place of their difference, gave the fastest. The mode suspendslackturn also turns
** the handler's loop once more, at the same instant, which takes nothing more: the
** slack's date, left in place of the handler's time, made that turn take the tick
** again, 4 left. The mode suspendslackturns takes the interrupt at the end, and the
** turn that installs the slack is followed by two more, the time 1 tick on for both.
** The first of these takes that tick, the second nothing: 5 left, 50 MHz. When the
** task that ran ended or was suspended, the handler's time stored in each turn alone
** dates the slack: without it, the second took the tick again, 4 left, the fastest
** speed (a mutant marked as equivalent until 2026-12-04). At the STM32U3's operating
** points, both give 48 MHz. The mode suspendslackgone takes the interrupt 7 ticks
** after the end, past the slack, and gives the task of lower priority a WCET of 1:
** the slack is gone, the fastest speed. At the STM32U3's operating points, a slack
** of 1 left there slowed that task down to 48 MHz (#142). */
extern UINT8 HostSpeed;
extern const UINT8 _OSSlowdownRatios[];
#define SLACK_EVENT_WCET 10
#define SLACK_EVENT_TAKES 4
static INT32 SlackLowWCET = 3;
static INT32 SlackDelay = 3;
static int SlackTurn = 0;   /* extra turns of the handler, the clock 1 tick on with 2 */
static Signaler ToSlack;
static INT32 SlackEventEnd = -1;
static int SlackSpeedSeen = -1, SlackSpeedExpected = -1;
static BOOL SlackTurned = FALSE;   /* the extra turns done before the task below starts */
static void SlackSignaler(void *argument)
{
  Signaler *signaler = (Signaler *)argument;
  signaler->Runs += 1;
  OSScheduleSuspendedTask(signaler->Event);
  OSEndTask();
}
static void SlackTurnOnce(void)
{
  HostTimeReadHook = NULL;
  _OSComparatorInterruptFlag = TRUE;   /* the handler turns its loop once more */
}
static void SlackTurnTwice(void)
{
  HostTimeReadHook = SlackTurnOnce;
  _OSComparatorInterruptFlag = TRUE;
  HostAdvanceBy(1);                    /* the second turn reads the time 1 tick later */
}
static void SlackDelayedSoftTimer(void)
{
  HostAdvanceBy(SlackDelay);
  if (SlackTurn)
     HostTimeReadHook = SlackTurn == 2 ? SlackTurnTwice : SlackTurnOnce;
  SoftTimerNow();
}
static void SlackEventTask(void *argument)
{
  (void)argument;
  HostAdvanceBy(SLACK_EVENT_TAKES);
  SlackEventEnd = HostClockNow();
  HostSoftTimerHook = SlackDelayedSoftTimer;
  OSSuspendSynchronousTask();
  HostSoftTimerHook = NULL;
}
static void SlackLowTask(void *argument)
{
  (void)argument;
  if (SlackSpeedSeen < 0 && SlackEventEnd >= 0) {
     INT32 slack = SLACK_EVENT_WCET - SLACK_EVENT_TAKES -
                   (HostClockNow() - SlackEventEnd);
     INT32 time = slack > 0 ? slack + SlackLowWCET : 0;
     int speed = OS_MAX_SPEED;
     SlackSpeedSeen = HostSpeed;
     SlackTurned = HostTimeReadHook == NULL;
     if (time > SlackLowWCET)
        while (speed > 0 &&
               SlackLowWCET <= ((time * _OSSlowdownRatios[speed - 1]) >> 8))
           speed -= 1;
     SlackSpeedExpected = speed;
  }
  OSEndTask();
}
static void SlackBehindTask(void *argument)
{
  (void)argument;
  OSEndTask();
}

static void TestSuspendSlack(void)
{
  char label[80];
  ToSlack.Event = OSCreateEventDescriptor();
  OSCreateTask(SlackSignaler, 1, 0, 1000, 50, &ToSlack);
  OSCreateTask(SlackLowTask, SlackLowWCET, 0, 1000, 100, NULL);
  OSCreateTask(SlackBehindTask, 1, 0, 1000, 200, NULL);
  OSCreateSynchronousTask(SlackEventTask, SLACK_EVENT_WCET, 20, 0, ToSlack.Event, NULL);
  StartKernel(NULL, NULL);
  RunFor(100);
  printf("\nAn event-driven task leaves a slack, the handler %d ticks after its end%s"
         "\n\n", (int)SlackDelay,
         SlackTurn == 2 ? ", turning thrice" : SlackTurn ? ", turning twice" : "");
  Check("  the event-driven task, then the one of lower priority",
        SlackEventEnd >= 0 && SlackSpeedSeen >= 0);
  if (SlackTurn)
     Check("  the handler's loop turned again", SlackTurned);
  snprintf(label, sizeof label, "  the slack runs out from its task's end: speed %d for %d",
           SlackSpeedSeen, SlackSpeedExpected);
  Check(label, SlackSpeedSeen == SlackSpeedExpected);
}

/* TestSlackTick: Under DM_SLACK, a periodic task of WCET 1 that starts with another ready
** behind it: OTE gives it no time, and its speed comes from the slack alone. At the
** RP2040's operating points, a slack of 1 tick never slows it down. At the STM32U3's,
** where the slow point does half the work, a slack of 1 doubles its time and slows it
** to 48 MHz: the host builds pa_dmslack_u3 to see it (#142). The speed expected is
** computed by the kernel's rule from the slack the test knows. Each mode has a task of
** higher priority, which alone may leave the two a slack:
**   slacktickstart   that task, event-driven, is never signalled: no slack at the start,
**                    the first pass of the handler at time 0, as RunTimed has it.
**   slacktick1       that task, periodic, of WCET 2, ends after 1 tick: a slack of 1.
**   slacktickover    that task ends after 3, past its WCET: no slack.
**   slacktickgone    that task, event-driven, of WCET 3, is signalled at 5, as by an
**                    interrupt, and ends after 1. The two, of period 20, start again at
**                    20: the timer's handler ran the slack of 2 out meanwhile. */
static INT32 TickTakes = 1, TickWCET = 2, TickEnd = -1;
static int TickMode = 0;     /* 0 slacktickstart, 1 slacktick1 and slacktickover, 2 gone */
static int TickSpeedSeen = -1, TickSpeedExpected = -1;
static void TickHighTask(void *argument)
{
  (void)argument;
  HostAdvanceBy(TickTakes);
  TickEnd = HostClockNow();
  if (TickMode == 1)
     OSEndTask();
  else
     OSSuspendSynchronousTask();
}
static void TickOneTask(void *argument)
{
  (void)argument;
  if (TickSpeedSeen < 0 && (TickMode != 2 || TickEnd >= 0)) {
     INT32 slack = 0, time;
     int speed = OS_MAX_SPEED;
     if (TickEnd >= 0) {
        slack = TickWCET - TickTakes - (HostClockNow() - TickEnd);
        if (slack < 0)
           slack = 0;
     }
     time = slack > 0 ? slack + 1 : 0;
     TickSpeedSeen = HostSpeed;
     if (time > 1)
        while (speed > 0 && 1 <= ((time * _OSSlowdownRatios[speed - 1]) >> 8))
           speed -= 1;
     TickSpeedExpected = speed;
  }
  OSEndTask();
}

static void TestSlackTick(void)
{
  char label[80];
  void *high = NULL;
  INT32 period = TickMode == 2 ? 20 : 1000;
  if (TickMode == 1)
     OSCreateTask(TickHighTask, TickWCET, 0, 1000, 10, NULL);
  else {
     high = OSCreateEventDescriptor();
     OSCreateSynchronousTask(TickHighTask, TickWCET, 10, 0, high, NULL);
  }
  OSCreateTask(TickOneTask, 1, 0, period, 15, NULL);
  OSCreateTask(SlackBehindTask, 1, 0, period, 18, NULL);
  StartKernel(NULL, NULL);
  if (TickMode == 0) {
     TimerHandler();
     RunElected(NULL);
  }
  if (TickMode == 2) {
     RunFor(5);
     OSScheduleSuspendedTask(high);
  }
  RunFor(100);
  if (TickMode == 0)
     printf("\nA task of WCET 1, another behind it, at the start\n\n");
  else
     printf("\nA task of WCET 1, another behind it, after one of WCET %d that took %d%s\n\n",
            (int)TickWCET, (int)TickTakes, TickMode == 2 ? ", 15 ticks before" : "");
  Check("  the task of WCET 1 ran", TickSpeedSeen >= 0);
  snprintf(label, sizeof label, "  its speed from the slack: %d for %d",
           TickSpeedSeen, TickSpeedExpected);
  Check(label, TickSpeedSeen == TickSpeedExpected);
}
#endif

/* TestEventSpacing: An event-driven task of workload 300, alone, signalled at 50, 150 and
** 400. The first signal releases it at once; the second waits in the arrival queue until
** 350, a workload after the first release, and the third until 650, a workload after the
** release from that queue. Each instance takes 10 ticks; at the fastest speed it ends 10
** after its release, and under the power-aware kernel, which may stretch it, by its
** deadline. */
static void TestEventSpacing(void)
{
  TimedTask *events = &Timed[0];
  static const INT32 release[3] = {50, 350, 650};
  unsigned i;
  char label[96];

  TimedRun = TIMED_BUSY;
  events->WCET = 10;
  events->Work = events->WCET * 256;
  events->Event = SignalEvent = OSCreateEventDescriptor();
  NbTimed = 1;
  #if defined(ESCAPEMENT_VERSION_SOFT)
     OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 0, SignalEvent, events);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 9, SignalEvent, events);
  #else
     OSCreateSynchronousTask(TimedTaskCode, 300, SignalEvent, events);
  #endif
  SignalAt[0] = 50;
  SignalAt[1] = 150;
  SignalAt[2] = 400;
  NbSignals = 3;
  StartKernel(NULL, NULL);
  RunTimed(2000);

  printf("\n2000 ticks of simulated time, an event-driven task signalled sooner than its workload\n\n");
  snprintf(label, sizeof label, "  the task ran for each signal: %u of 3", NbEventEnds);
  Check(label, NbEventEnds == 3);
  for (i = 0; i < NbEventEnds && i < 3; i += 1) {
     #if defined(ESCAPEMENT_VERSION_HARD_PA)
        BOOL ok = EventEnds[i] >= release[i] + 10 && EventEnds[i] <= release[i] + 300;
     #else
        BOOL ok = EventEnds[i] == release[i] + 10;
     #endif
     snprintf(label, sizeof label, "  instance %u, released at %d, ended at %d", i, release[i],
              EventEnds[i]);
     Check(label, ok);
  }
}

#ifdef ESCAPEMENT_MEASURE_WCET
/* TestTimes: What each instance holds the processor (ESCAPEMENT_MEASURE_WCET). A task of
** 100 every 500 preempts one every 1000 whose instances take 600, 800, 300 and so on, up
** to 800: with the two instances of the first, 1000 ticks, and those of 800 end at the
** instant their task is released again, which the context switch that follows starts
** STATE_RUNNING as the one ended. Each instance must be charged what it was given, never
** the instances that preempt it, and those ended counted once. A task whose figures find
** no memory is refused, periodic or event-driven, and leaves no figures behind. */
extern int HostMallocBudget;
static void TestTimes(void)
{
  static const INT32 takes[10] = {600, 800, 300, 700, 800, 100, 500, 800, 200, 400};
  unsigned i, found = 0;
  BOOL refused, refusedEvent, idle;
  void *event = OSCreateEventDescriptor();
  OSTASKTIME *time;
  char label[96];

  BOOL before = OSGetTaskMaxTime() == 0;   /* no task holds the processor yet */
  HostMallocBudget = 1;          /* the task's block, not its figures */
  refused = !CREATE_TIMED_TASK(TimedTaskCode, 100, 500, 500, NULL);
  HostMallocBudget = 1;
  #if defined(ESCAPEMENT_VERSION_SOFT)
     refusedEvent = !OSCreateSynchronousTask(TimedTaskCode, 10, 300, 0, event, NULL);
  #else
     refusedEvent = !OSCreateSynchronousTask(TimedTaskCode, 300, event, NULL);
  #endif
  HostMallocBudget = -1;
  TimedRun = TIMED_BUSY;
  CreateTimedTask(100, 500, 500, 0, -1);
  CreateTimedTask(800, 1000, 1000, 0, -1);
  for (i = 0; i < 10; i += 1)
     EachTakes[1][i] = takes[i];
  Timed[1].Each = TRUE;
  Timed[1].Work = 0;
  StartKernel(NULL, NULL);
  idle = _OSActiveTask == IdleTCB && OSGetTaskMaxTime() == 0;   /* the idle task's: none */
  RunTimed(10000);
  MeasurePause();          /* a timer interrupt closes the instances ended last */

  printf("\n10000 ticks of simulated time, the execution times measured\n\n");
  Check("  read before the kernel starts: 0", before);
  Check("  read from the idle task: 0", idle);
  Check("  a task whose figures find no memory: refused", refused);
  Check("  an event-driven one too", refusedEvent);
  for (time = _OSTaskTimes; time != NULL; time = time->Next) {
     TimedTask *task = (TimedTask *)time->Argument;
     if (time->TaskCodePtr == NULL)   /* a block of the pool (ESCAPEMENT_LIVE_TASKS) */
        continue;
     found += 1;
     snprintf(label, sizeof label, "  task %d: the largest %u of %d, %u instances of %u",
              (int)(task - Timed), time->MaxHeld, task->MaxGot, time->Instances, task->Ends);
     Check(label, time->MaxHeld == (UINT32)task->MaxGot && time->Instances == task->Ends &&
                  time->Held == 0 && time->TaskCodePtr == TimedTaskCode);
  }
  snprintf(label, sizeof label, "  every task measured: %u of 2", found);
  Check(label, found == 2 && Timed[1].MaxGot == 800 && Timed[0].MaxGot == 100);
}
#endif

/* TestSimStale: Under DRA and DR_OTE a task ending early leaves its entry in the simulation
** queue until the simulation, which runs every instance for its WCET, has used it up. A
** task of 30 every 100 ends after 5, then a task of 140 every 1000, deadline 150, runs
** on: at 100 the first arrives behind it. The simulation was brought up to date at an
** arrival only if the head of the ready queue changed, and the previous instance was
** still in the simulation queue, which the insertion must take out rather than link it
** twice; brought up to date before each insertion since #108, it has used that instance
** up, and simbehind takes that path. Both tasks keep their deadlines under every kernel,
** and under DRA and DR_OTE the simulation queue stays whole. */
static void TestSimStale(void)
{
  char label[96];

  TimedRun = TIMED_BUSY;
  CreateTimedTask(30, 100, 100, 5, -1);
  CreateTimedTask(140, 1000, 150, 0, -1);
  StartKernel(NULL, NULL);
  RunTimed(3000);
  CheckSimQueue();

  printf("\n3000 ticks of simulated time, an arrival behind a task running on\n\n");
  snprintf(label, sizeof label, "  the short task: %u of 30 instances", Timed[0].Instance);
  Check(label, Timed[0].Instance == 30);
  snprintf(label, sizeof label, "  the long one: %u of 3", Timed[1].Instance);
  Check(label, Timed[1].Instance == 3);
  snprintf(label, sizeof label, "  no deadline missed: %u", Timed[0].Misses + Timed[1].Misses);
  Check(label, Timed[0].Misses + Timed[1].Misses == 0);
  Check("  the simulation queue stays whole", QueueBreaks == 0);
}

/* TestEventRelease: An event-driven task's next instance may be released a workload after
** the previous one was, whatever happened to that one since. The task, 100 ticks every
** 300 at least, is signalled at 151 and 451, beside a periodic task of 110 every 250 and
** higher priority under deadline-monotonic scheduling. Its first instance is preempted at
** 250 and elected again at 360. The soft kernel set the next release again at each
** election, 300 after 360: the second instance waited from 451 to 660, was preempted at
** 750, and ended at 870, 419 ticks after its signal (2026-10-04). Released at 451, it
** ends at 661 under either algorithm, its response by analysis 210. */
static void TestEventRelease(void)
{
  TimedTask *events = &Timed[1];
  unsigned i;
  char label[96];

  TimedRun = TIMED_BUSY;
  CreateTimedTask(110, 250, 250, 0, -1);
  events->WCET = 100;
  events->Work = events->WCET * 256;
  events->Event = SignalEvent = OSCreateEventDescriptor();
  NbTimed = 2;
  #if defined(ESCAPEMENT_VERSION_SOFT)
     OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 0, SignalEvent, events);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 86, SignalEvent, events);
  #else
     OSCreateSynchronousTask(TimedTaskCode, 300, SignalEvent, events);
  #endif
  SignalAt[0] = 151;
  SignalAt[1] = 451;
  NbSignals = 2;
  StartKernel(NULL, NULL);
  RunTimed(2000);

  printf("\n2000 ticks of simulated time, an event-driven task signalled a workload apart\n\n");
  snprintf(label, sizeof label, "  the event-driven task ran for each signal: %u of %u",
           NbEventEnds, NbSignals);
  Check(label, NbEventEnds == NbSignals);
  for (i = 0; i < NbEventEnds && i < NbSignals; i += 1) {
     snprintf(label, sizeof label, "  instance %u ended %d after its signal, at most 300",
              i, EventEnds[i] - SignalAt[i]);
     Check(label, EventEnds[i] - SignalAt[i] <= 300);
  }
  snprintf(label, sizeof label, "  the periodic task missed no deadline: %u", Timed[0].Misses);
  Check(label, Timed[0].Misses == 0);
}

/* TestSignalZero: Under EDF, an event-driven task of WCET 200 and workload 300 signalled
** at time 0 gets the deadline 300, the server's first, which starts from 0 (mutant 0 of
** EscapementHard.c started it from 1). A periodic task of 1 every 151, deadline 150, runs
** first, then arrives again at 151 with the deadline 301: one tick behind the event-driven
** task, it must wait for its end rather than preempt it. */
static void TestSignalZero(void)
{
  TimedTask *events = &Timed[1];
  char label[96];

  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     printf("\nthe server's first deadline: under EDF only\n");
     return;
  #endif
  TimedRun = TIMED_BUSY;
  CreateTimedTask(1, 151, 150, 0, -1);
  events->WCET = 200;
  events->Work = events->WCET * 256;
  events->Event = SignalEvent = OSCreateEventDescriptor();
  NbTimed = 2;
  #if defined(ESCAPEMENT_VERSION_SOFT)
     OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 0, SignalEvent, events);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 171, SignalEvent, events);
  #else
     OSCreateSynchronousTask(TimedTaskCode, 300, SignalEvent, events);
  #endif
  SignalAt[0] = 0;
  NbSignals = 1;
  StartKernel(NULL, NULL);
  RunTimed(300);

  printf("\n300 ticks of simulated time, an event-driven task signalled at time 0\n\n");
  snprintf(label, sizeof label, "  the event-driven task ran once: %u", NbEventEnds);
  Check(label, NbEventEnds == 1);
  snprintf(label, sizeof label, "  the periodic task ran twice: %u", NbEnds);
  Check(label, NbEnds == 2);
  if (NbEventEnds == 1 && NbEnds == 2) {
     snprintf(label, sizeof label, "  its instance of deadline 301 ended at %d, after the"
              " one of 300, at %d", Ends[1], EventEnds[0]);
     Check(label, Ends[1] > EventEnds[0]);
  }
}

/* TestWindowAlarm: The comparator's alarm in the few instructions between the timer
** handler arming it and its PENDSTCLR, as when the next arrival is a tick away: the clear
** drops the soft timer interrupt the alarm raised, and the handler must find the alarm in
** its flag and run again (mutant 130 of EscapementHard.c looked at the flag only with an
** event-driven task to reschedule). Missed, the arrival would wait for the next interrupt,
** the wraparound. Nor may the request stay pending once served, which would run the
** handler again for nothing (mutant 127 left the clear out). Two tasks of 5, every 100
** and every 101: at 100 the handler arms 101, and the alarm comes in the window. */
static BOOL WindowTaken;
static unsigned WindowRequest;
static void WindowAlarm(void)
{
  if (!WindowTaken && TimedNow() == 100 && HostTicksToNextEvent() == 1) {
     WindowTaken = TRUE;
     HostAdvanceBy(1);                 /* the comparator's flag rises */
     HostSoftTimerRequests += 1;       /* and its handler asks for the soft interrupt */
     WindowRequest = HostSoftTimerRequests;
  }
}

static void TestWindowAlarm(void)
{
  char label[96];

  TimedRun = TIMED_BUSY;
  CreateTimedTask(5, 100, 100, 0, -1);
  CreateTimedTask(5, 101, 101, 0, -1);
  StartKernel(NULL, NULL);
  HostSoftTimerClearHook = WindowAlarm;
  RunTimed(300);
  HostSoftTimerClearHook = NULL;

  printf("\n300 ticks of simulated time, the comparator's alarm before the handler's clear\n\n");
  Check("  the alarm came in the window", WindowTaken);
  snprintf(label, sizeof label, "  every instance ran: %u + %u of 3 + 3", Timed[0].Instance,
           Timed[1].Instance);
  Check(label, Timed[0].Instance == 3 && Timed[1].Instance == 3);
  snprintf(label, sizeof label, "  no deadline missed: %u + %u", Timed[0].Misses, Timed[1].Misses);
  Check(label, Timed[0].Misses == 0 && Timed[1].Misses == 0);
  Check("  the request the alarm raised cleared by the handler that served it",
        WindowTaken && (int)(HostSoftTimerCleared - WindowRequest) >= 0);
}

#if defined(ESCAPEMENT_VERSION_SOFT)
/* (m,k)-FIRM TASKS -------------------------------------------------------------------- */
/* The soft kernel splits the instances of an (m,k)-firm task into mandatory ones, always
** run, and optional ones, run only if a schedulability test on the declared execution
** times says they will meet their deadline. That test reads the clock and the declared
** times, not the time a task actually takes, so a task set whose declared load exceeds the
** processor makes it drop instances even though the tasks here run in zero time. */

#define MK_INSTANCES 400

typedef struct FirmTask {
  INT32 Period;
  UINT8 M, K;
  UINT8 Ran[MK_INSTANCES];   /* which instances ran, numbered from the first arrival */
  unsigned Runs;
} FirmTask;

static FirmTask Firm[4];

static void FirmTaskCode(void *argument)
{
  FirmTask *task = (FirmTask *)argument;
  INT32 instance = HostClockNow() / task->Period;
  if (instance < MK_INSTANCES)
     task->Ran[instance] = 1;
  task->Runs += 1;
  OSEndTask();
}

static void CreateFirmTask(FirmTask *task, INT32 wcet, INT32 period, UINT8 m, UINT8 k)
{
  task->Period = period;
  task->M = m;
  task->K = k;
  OSCreateTask(FirmTaskCode, wcet, 0, period, period, m, k, 0, task);
}

/* ExactlyMandatory: Whether each aligned window of k instances has exactly m that ran,
** which is what remains when no optional instance can run. */
static BOOL ExactlyMandatory(const FirmTask *task, unsigned instances)
{
  unsigned i, j, ran;
  for (i = 0; i + task->K <= instances; i += task->K) {
     for (ran = 0, j = i; j < i + task->K; j += 1)
        ran += task->Ran[j];
     if (ran != task->M)
        return FALSE;
  }
  return TRUE;
}

/* FirmHolds: Whether every window of k consecutive instances, among the first ones, has at
** least m that ran. */
static BOOL FirmHolds(const FirmTask *task, unsigned instances)
{
  unsigned i, j, ran;
  for (i = 0; i + task->K <= instances; i += 1) {
     for (ran = 0, j = i; j < i + task->K; j += 1)
        ran += task->Ran[j];
     if (ran < task->M)
        return FALSE;
  }
  return TRUE;
}

static void TestFirm(void)
{
  INT32 duration = 30000;
  unsigned a = duration / 100, b = duration / 150, c = duration / 1000, d = duration / 1000;
  char label[80];

  /* Declared loads of 60 %, 60 % and 100 %, 220 % in all; 15 %, 20 % and 60 % for the
  ** mandatory instances alone. */
  CreateFirmTask(&Firm[0], 60, 100, 1, 4);
  CreateFirmTask(&Firm[1], 90, 150, 1, 3);
  /* Declaring its whole period as execution time, this task can never start an optional
  ** instance in time, so only its mandatory ones run: exactly 3 in each aligned window of
  ** 5, which ExactlyMandatory checks. */
  CreateFirmTask(&Firm[3], 1000, 1000, 3, 5);
  /* A task small enough for its optional instances to fit whatever the others do. */
  CreateFirmTask(&Firm[2], 1, 1000, 1, 2);

  StartKernel(NULL, NULL);
  RunFor(duration);

  printf("\n%d ticks of simulated time, (m,k)-firm tasks declaring 220 %% of the processor\n\n",
         duration);
  snprintf(label, sizeof label, "  (1,4) task: %u of %u instances, 1 in every 4 at least", Firm[0].Runs, a);
  Check(label, FirmHolds(&Firm[0], a));
  snprintf(label, sizeof label, "  (1,3) task: %u of %u instances, 1 in every 3 at least", Firm[1].Runs, b);
  Check(label, FirmHolds(&Firm[1], b));
  snprintf(label, sizeof label, "  (3,5) task: %u of %u instances, its mandatory ones only", Firm[3].Runs, d);
  Check(label, FirmHolds(&Firm[3], d) && ExactlyMandatory(&Firm[3], d));
  snprintf(label, sizeof label, "  the overload drops optional instances of the first two: %u",
           a + b - Firm[0].Runs - Firm[1].Runs);
  Check(label, Firm[0].Runs + Firm[1].Runs + 2 < a + b);
  snprintf(label, sizeof label, "  an optional instance that fits still runs: %u of %u", Firm[2].Runs, c);
  Check(label, WithinOne(Firm[2].Runs, c) && FirmHolds(&Firm[2], c) && Firm[2].Runs >= c);
  Check("  no deadline missed", LateArrivals == 0);
  /* Optional instances dropped are what the kernel is for, no overrun. */
  snprintf(label, sizeof label, "  no overrun counted: %u", (unsigned)OSGetOverruns());
  Check(label, OSGetOverruns() == 0);
}

/* TestFirmInstance: The first instance of an (m,k)-firm task is instance 0, as
** OSGetTaskInstance tells it, whatever k: at 255 a start of k + 1 wrapped the byte to 0,
** and the first arrival made it 1 (mutant 63 of EscapementSoft.c); left unset, the start
** was what OSMalloc held, 0xA5 here, below a k of 200 (65). */
static BOOL FirstSeen[2];
static UINT8 FirstInstance[2];
static void FirstInstanceTask(void *argument)
{
  int which = (int)(UINTPTR)argument;
  if (!FirstSeen[which]) {
     FirstSeen[which] = TRUE;
     FirstInstance[which] = OSGetTaskInstance();
  }
  OSEndTask();
}

static void TestFirmInstance(void)
{
  char label[80];
  OSCreateTask(FirstInstanceTask, 1, 0, 100, 100, 1, 255, 0, (void *)0);
  // cppcheck-suppress intToPointerCast ; the argument is a number, the task casts it back
  OSCreateTask(FirstInstanceTask, 1, 0, 100, 100, 1, 200, 0, (void *)1);
  StartKernel(NULL, NULL);
  RunFor(300);

  printf("\n300 ticks of simulated time, the first instance of (1,255) and (1,200) tasks\n\n");
  snprintf(label, sizeof label, "  k of 255: instance %u first", FirstInstance[0]);
  Check(label, FirstSeen[0] && FirstInstance[0] == 0);
  snprintf(label, sizeof label, "  k of 200: instance %u first", FirstInstance[1]);
  Check(label, FirstSeen[1] && FirstInstance[1] == 0);
}

/* TestFirmStart: An (m,k)-firm task whose first instance is two periods of 0x30000000
** away, 0x60000000 ticks, a turn of 2^30 and a remainder: the product carries a turn,
** which a carry subtracted turned into 2^32 - 1 turns, and the creation refused (mutant
** 87 of EscapementSoft.c); under DM the turns of that first arrival left out of the
** start, the task arrived a turn early (468). */
static long long FirstRunAt = -1;
static void StartTask(void *argument)
{
  (void)argument;
  if (FirstRunAt < 0)
     FirstRunAt = (long long)HostClockWraps * 0x40000000 + HostClockNow();
  OSEndTask();
}

static void TestFirmStart(void)
{
  char label[80];
  BOOL created = OSCreateTask(StartTask, 1, 0, 0x30000000, 100, 1, 1, 2, NULL);
  StartKernel(NULL, NULL);
  RunAcross(0x60000000LL + 1000);

  printf("\n0x60000000 ticks and 1000, a first instance two periods of 0x30000000 away\n\n");
  Check("  created", created);
  snprintf(label, sizeof label, "  first run at 0x%llx, due at 0x60000000", FirstRunAt);
  Check(label, FirstRunAt == 0x60000000LL);
}

/* TestFirmMandatoryAtWrap: Under DM, the next mandatory instance of a (1,2)-firm task
** computed to arrive at 0x3FFFFFFF, the last tick before the counter wraps: a bound of
** >= rather than > took it for a turn later (mutant 294 of EscapementSoft.c), and the
** test of another task's optional instance, due after it, left it out. Run from 1000
** ticks before that tick: task 1's optional instance at 600, due at 1200, admitted at
** 701, preempted at 1000 by task 0's mandatory instance, ends at 1202. It must be
** dropped, as the kernel does, and no admitted instance end late. */
static void TestFirmMandatoryAtWrap(void)
{
  static const INT32 wcet[2] = {200, 301}, period[2] = {500, 600};
  unsigned i;
  char label[80];

  TimedRun = TIMED_BUSY;
  for (i = 0; i < 2; i += 1) {
     TimedTask *task = &Timed[NbTimed++];
     task->WCET = task->Takes = wcet[i];
     task->Period = task->Deadline = period[i];
     task->Only = -1;
     task->PeriodLowOnly = TRUE;
     task->Work = NextWork(task);
     OSCreateTask(TimedTaskCode, wcet[i], 0, period[i], period[i], 1, 2, 0, task);
  }
  StartKernel(NULL, NULL);
  TimedPhase = 0x3FFFFFFF - 1000;
  RunTimed(1600);

  printf("\n1600 ticks of simulated time, a mandatory instance at the last tick of 2^30\n\n");
  snprintf(label, sizeof label, "  no instance ended late: %u and %u", Timed[0].LateEnds,
           Timed[1].LateEnds);
  Check(label, Timed[0].LateEnds == 0 && Timed[1].LateEnds == 0);
}

/* TestFirmEventsDM: Under DM the test of an optional instance counts the event-driven
** tasks of higher priority as released at the earliest and every workload after, the
** last one in part. A (1,2)-firm task of period P, its optional instance tested at P and
** due at 2P, and an event-driven task of 40 every 100 signalled from then on, as late as
** that bound allows. In the first three the instance cannot end in time and must be
** dropped: no instance of the firm task may end late; the events whole (0), their last
** one in part, past its WCET (1) and below it (2). In the last it fits, and must run
** (a reading of the surviving mutants, 2026-10-10: the events' instances left out,
** subtracted or counted too much, 180 to 197 of EscapementSoft.c). */
static const struct {
  INT32 WCET, Period, Signal[4];
  BOOL Fits;
} FirmEvents[] = {
  {200, 300, {300, 400, 500, 0}, FALSE},
  {220, 370, {371, 471, 571, 671}, FALSE},
  {200, 330, {331, 431, 531, 631}, FALSE},
  {170, 330, {331, 431, 531, 631}, TRUE},
};
static void TestFirmEventsDM(unsigned which)
{
  #if BY_DEADLINE
     (void)FirmEvents[which].Fits;
     printf("\nthe events in the test of an optional instance: under DM only\n");
  #else
     TimedTask *firm = &Timed[0], *events = &Timed[1];
     INT32 period = FirmEvents[which].Period;
     unsigned i;
     char label[96];

     TimedRun = TIMED_BUSY;
     firm->WCET = firm->Takes = FirmEvents[which].WCET;
     firm->Period = firm->Deadline = period;
     firm->Only = -1;
     firm->PeriodLowOnly = TRUE;
     firm->Work = NextWork(firm);
     OSCreateTask(TimedTaskCode, firm->WCET, 0, period, period, 1, 2, 0, firm);
     events->WCET = 40;
     events->Only = -1;
     events->Work = events->WCET * 256;
     events->Event = SignalEvent = OSCreateEventDescriptor();
     OSCreateSynchronousTask(TimedTaskCode, 40, 100, 0, SignalEvent, events);
     NbTimed = 2;
     for (i = 0; i < 4 && FirmEvents[which].Signal[i] != 0; i += 1)
        SignalAt[NbSignals++] = FirmEvents[which].Signal[i];
     StartKernel(NULL, NULL);
     RunTimed(FirmEvents[which].Fits ? 2 * period : 3 * period);

     printf("\nan optional instance of %d every %d among events under DM\n\n", firm->WCET,
            period);
     snprintf(label, sizeof label, "  no instance of the firm task ended late: %u", firm->LateEnds);
     Check(label, firm->LateEnds == 0);
     if (FirmEvents[which].Fits) {
        snprintf(label, sizeof label, "  its optional instance fits, and ran: %u instances", NbEnds);
        Check(label, NbEnds == 2);
     }
  #endif
}

/* TestFirmEventsLonger: Under DM an event-driven task of a longer deadline than an optional
** instance cannot delay it, but the instance delays it, and through it a mandatory task of
** a longer deadline still. The set keeps every deadline at its worst without the optional
** instances: 30 + 60 before 150, 30 + 60 + 59 before 155. Tested at 200, the instance due
** at 300 has 30 of its own and 59 of the mandatory task of 231: admitted, it put the event
** of 201 off to 230, and that task, still there when the event came again at 351, ended at
** 439 for a deadline of 386. It must be dropped. That of 100, which leaves the event room,
** must run. */
static void TestFirmEventsLonger(void)
{
  #if BY_DEADLINE
     printf("\nthe events in the test of an optional instance: under DM only\n");
  #else
     static const INT32 wcet[2] = {30, 59}, period[2] = {100, 231}, deadline[2] = {100, 155};
     TimedTask *events = &Timed[2];
     unsigned i;
     char label[96];

     TimedRun = TIMED_BUSY;
     for (i = 0; i < 2; i += 1) {
        TimedTask *task = &Timed[i];
        task->WCET = task->Takes = wcet[i];
        task->Period = period[i];
        task->Deadline = deadline[i];
        task->Only = -1;
        task->PeriodLowOnly = TRUE;
        task->Work = NextWork(task);
        OSCreateTask(TimedTaskCode, wcet[i], 0, period[i], deadline[i], 1, i == 0 ? 3 : 1, 0,
                     task);
     }
     events->WCET = 60;
     events->Only = -1;
     events->Work = events->WCET * 256;
     events->Event = SignalEvent = OSCreateEventDescriptor();
     OSCreateSynchronousTask(TimedTaskCode, 60, 150, 0, SignalEvent, events);
     NbTimed = 3;
     SignalAt[NbSignals++] = 201;
     SignalAt[NbSignals++] = 351;
     StartKernel(NULL, NULL);
     RunTimed(460);

     printf("\nan optional instance and an event-driven task of a longer deadline under DM\n\n");
     snprintf(label, sizeof label, "  no mandatory instance ended late: %u and %u",
              Timed[0].LateEnds, Timed[1].LateEnds);
     Check(label, Timed[0].LateEnds == 0 && Timed[1].LateEnds == 0);
     snprintf(label, sizeof label, "  the events ended at %d and %d, due at 351 and 501",
              EventEnds[0], EventEnds[1]);
     Check(label, NbEventEnds == 2 && EventEnds[0] <= 351 && EventEnds[1] <= 501);
     snprintf(label, sizeof label, "  the optional instance of 100 ended at %d, and that of "
              "200 was dropped: the next end at %d", Ends[2], Ends[3]);
     Check(label, NbEnds > 3 && Ends[2] == 130 && Ends[3] == 330);
  #endif
}

/* TestFirmHeavyEvents: The test of an optional instance under DM against an event-driven
** task of higher priority whose load nearly fills a turn: a (1,2)-firm task of 100 ticks
** every 2^30 - 1, and an event-driven task of 2^30 - 256 in as much, never signalled but
** counted as released now. Its share alone takes the sum past 2^30, which the periodic
** tasks' sum was bounded at and the event-driven tasks' was not, two of them overflowing
** INT32 (a review, 2026-10-11): the optional instance is refused, only the mandatory ones
** run (1). Without the event-driven task, every instance runs (0). */
static void TestFirmHeavyEvents(unsigned withEvent)
{
  #if BY_DEADLINE
     (void)withEvent;
     printf("\nthe events in the test of an optional instance: under DM only\n");
  #else
     long long duration = 3LL * 0x3FFFFFFF + 1000;
     char label[96];
     OSCreateTask(CountingTask, 100, 0, 0x3FFFFFFF, 0x3FFFFFFF, 1, 2, 0, (void *)0);
     if (withEvent)
        OSCreateSynchronousTask(FirstTask, 0x3FFFFF00, 0x3FFFFF00, 0,
                                OSCreateEventDescriptor(), NULL);
     StartKernel(NULL, NULL);
     RunAcross(duration);
     printf("\na (1,2)-firm task every 2^30 - 1, %s\n\n",
            withEvent ? "an event-driven load of nearly a turn above it" : "alone");
     snprintf(label, sizeof label, "  its instances that ran: %u of 4", Activations[0]);
     Check(label, Activations[0] == (withEvent ? 2u : 4u));
     Check("  no deadline missed", LateArrivals == 0);
  #endif
}

/* TestFirmEventsEDF: Under EDF the test of an optional instance reserves the event-driven
** tasks' share of the processor for the work that would end after the server's last
** deadline. A (1,2)-firm task, its optional instance tested at its first period, due at
** the second, and an event-driven task of 50 every 200. Signalled at 290, the server's
** deadline at 490: of a WCET of 200 every 300 only 10 ticks lie past it, and the instance
** fits and must run (0); of 280 every 300 it would end at 620, and must be dropped (1).
** Signalled at 300 and 500, the second instance due at 700, before the optional one's
** 800: of 360 every 400, tested at 410, it would end at 820, and must be dropped (2) (a
** reading of the surviving mutants, 2026-10-10: 202 and 203 of EscapementSoft.c added
** the time to that deadline, or left the share out when it lay ahead). */
static const struct {
  INT32 WCET, Period, Signal[2];
  BOOL Fits;
} FirmEventsEDF[] = {
  {200, 300, {290, 0}, TRUE},
  {280, 300, {290, 0}, FALSE},
  {360, 400, {300, 500}, FALSE},
};
static void TestFirmEventsEDF(unsigned which)
{
  #if !BY_DEADLINE
     (void)FirmEventsEDF[which].Fits;
     printf("\nthe events' share in the test of an optional instance: under EDF only\n");
  #else
     TimedTask *firm = &Timed[0], *events = &Timed[1];
     INT32 period = FirmEventsEDF[which].Period;
     unsigned i;
     char label[96];

     TimedRun = TIMED_BUSY;
     firm->WCET = firm->Takes = FirmEventsEDF[which].WCET;
     firm->Period = firm->Deadline = period;
     firm->Only = -1;
     firm->PeriodLowOnly = TRUE;
     firm->Work = NextWork(firm);
     OSCreateTask(TimedTaskCode, firm->WCET, 0, period, period, 1, 2, 0, firm);
     events->WCET = 50;
     events->Only = -1;
     events->Work = events->WCET * 256;
     events->Event = SignalEvent = OSCreateEventDescriptor();
     OSCreateSynchronousTask(TimedTaskCode, 50, 200, 0, SignalEvent, events);
     NbTimed = 2;
     for (i = 0; i < 2 && FirmEventsEDF[which].Signal[i] != 0; i += 1)
        SignalAt[NbSignals++] = FirmEventsEDF[which].Signal[i];
     StartKernel(NULL, NULL);
     RunTimed(FirmEventsEDF[which].Fits ? 2 * period : 3 * period);

     printf("\nan optional instance of %d every %d among events under EDF\n\n", firm->WCET,
            period);
     snprintf(label, sizeof label, "  no instance of the firm task ended late: %u", firm->LateEnds);
     Check(label, firm->LateEnds == 0);
     if (FirmEventsEDF[which].Fits) {
        snprintf(label, sizeof label, "  its optional instance fits, and ran: %u instances", NbEnds);
        Check(label, NbEnds == 2);
     }
  #endif
}

/* TestFirmLong: The schedulability test of an optional instance counts work in ticks,
** and under EDF scales it by 256 for the bandwidth of the event-driven tasks: with a
** WCET of 2^23 ticks, eight seconds at 1 MHz, and events whose deadlines run 2^25 ticks
** ahead, the products left 32 bits. A (1,2)-firm task of period 2^25 is tested at its
** second instance, while a task of period 2^24 keeps signalling an event-driven one. */
static void TestFirmLong(void)
{
  long long duration = 4LL << 25;
  void *event = OSCreateEventDescriptor();

  ToLull.Event = event;
  CreateFirmTask(&Firm[0], 1 << 23, 1 << 25, 1, 2);
  CREATE_TASK(SignalerTask, 1 << 24, &ToLull);
  CREATE_SYNCHRONOUS_TASK(SignaledTask, 1 << 25, event, NULL);

  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, an optional instance of 2^23 ticks\n\n", duration);
  Check("  every instance fits: all of them ran", WithinOne(Firm[0].Runs, 4));
  Check("  no deadline missed", LateArrivals == 0);
}

/* TestFirmEvents: (m,k)-firm tasks alongside an event-driven task, which the test of
** optional instances must count: under deadline-monotonic scheduling by its instances,
** under EDF by the bandwidth set aside for it. The event-driven task
** gives no workload, so the kernel computes it from its WCET and that bandwidth. Each
** task also reads where it stands in its pattern with OSGetTaskInstance. */
static unsigned InstanceMismatches;
static void FirmInstanceTask(void *argument)
{
  FirmTask *task = (FirmTask *)argument;
  if (OSGetTaskInstance() != (HostClockNow() / task->Period) % task->K)
     InstanceMismatches += 1;
  FirmTaskCode(argument);
}

static void TestFirmEvents(void)
{
  INT32 duration = 30000;
  unsigned a = duration / 100, b = duration / 150;
  char label[80];

  ToSignaled.Event = OSCreateEventDescriptor();
  Firm[0].Period = 100; Firm[0].M = 1; Firm[0].K = 3;
  OSCreateTask(FirmInstanceTask, 40, 0, 100, 100, 1, 3, 0, &Firm[0]);
  Firm[1].Period = 150; Firm[1].M = 2; Firm[1].K = 3;
  OSCreateTask(FirmInstanceTask, 40, 0, 150, 150, 2, 3, 0, &Firm[1]);
  CREATE_TASK(SignalerTask, 300, &ToSignaled);
  #if BY_DEADLINE
     Check("  a WCET above its workload: refused",
           !OSCreateSynchronousTask(SignaledTask, 130, 120, 64, ToSignaled.Event, NULL));
     Check("  an event-driven task given a WCET and a bandwidth, no workload",
           OSCreateSynchronousTask(SignaledTask, 30, 0, 64, ToSignaled.Event, NULL));
  #else
     /* Deadline-monotonic scheduling has no bandwidth to compute a workload from. */
     Check("  no workload under deadline-monotonic scheduling: refused",
           !OSCreateSynchronousTask(SignaledTask, 30, 0, 64, ToSignaled.Event, NULL));
     OSCreateSynchronousTask(SignaledTask, 30, 120, 64, ToSignaled.Event, NULL);
  #endif

  StartKernel(NULL, NULL);
  RunFor(duration);

  printf("\n%d ticks of simulated time, (m,k)-firm tasks and an event-driven task\n\n",
         duration);
  snprintf(label, sizeof label, "  (1,3) task: %u of %u instances, 1 in every 3 at least", Firm[0].Runs, a);
  Check(label, FirmHolds(&Firm[0], a));
  snprintf(label, sizeof label, "  (2,3) task: %u of %u instances, 2 in every 3 at least", Firm[1].Runs, b);
  Check(label, FirmHolds(&Firm[1], b));
  snprintf(label, sizeof label, "  one wake-up per signal: %u for %u", SignaledRuns, ToSignaled.Runs);
  Check(label, WithinOne(SignaledRuns, ToSignaled.Runs));
  Check("  each task knows its place in its pattern", InstanceMismatches == 0);
  Check("  no deadline missed", LateArrivals == 0);
}

/* TestFirmWrap: Under EDF the soft kernel keeps optional instances in the ready queue
** after its tail sentinel, and their deadlines must follow the clock at the 2^30 wrap as
** the others do. Two tasks of period 2^29 - 100 arrive together 200 ticks short of each
** of the first wraparounds, and RunAcross calls them only after it: the hard one first,
** while the other waits behind the sentinel at instances 2 and 4 of its (1,3) pattern. */
#define FIRM_WRAP_PERIOD 536870812
/* TestFirmWait: Tasks taking time, the mandatory instances keeping the processor busy
** across a whole period of an optional one: the optional instance, never at the head of
** the ready queue, is still there when its task arrives again, and the kernel must take
** it out before it inserts the next. */
static BOOL Mandatory(unsigned j, unsigned m, unsigned k)
{
  j %= k;
  return j == (j * m + k - 1) / k * k / m;
}

static void TestFirmWait(void)
{
  INT32 duration = 24000;
  unsigned j, missing = 0, optional = 0, twice = 0, misses;
  char label[96];
  TimedTask *first = &Timed[0], *second = &Timed[1];

  TimedRun = TIMED_FIRMWAIT;
  /* The first task runs 1800 ticks of each 2000, the second 100 of each 1000 with
  ** instances 0 and 1 of each 3 mandatory: 96.7 % of the processor for the mandatory
  ** instances. From 2000 the first task keeps the processor to 3800 or later, under EDF
  ** as under deadline-monotonic scheduling, and the optional instance 2 of the second
  ** never reaches the head before 3000. */
  first->Period = first->Deadline = 2000;
  first->WCET = 1800;
  second->WCET = 100;
  second->Period = second->Deadline = 1000;
  NbTimed = 2;
  first->Work = first->WCET * 256;
  second->Work = second->WCET * 256;
  OSCreateTask(TimedTaskCode, first->WCET, 0, first->Period, first->Deadline, 1, 1, 0, first);
  OSCreateTask(TimedTaskCode, second->WCET, 0, second->Period, second->Deadline, 2, 3, 0, second);
  StartKernel(NULL, NULL);
  RunTimed(duration);

  printf("\n%d ticks of simulated time, an optional instance waiting past its period\n\n",
         duration);
  for (j = 0; j < (unsigned)(duration / second->Period); j += 1) {
     if (second->Ran[j] > 1)
        twice += 1;
     if (Mandatory(j, 2, 3) && second->Ran[j] == 0)
        missing += 1;
     if (!Mandatory(j, 2, 3) && second->Ran[j] == 0)
        optional += 1;
  }
  misses = first->Misses + second->Misses;
  snprintf(label, sizeof label, "  the first task: %u of %d instances", first->Instance,
           duration / first->Period);
  Check(label, first->Instance == (unsigned)(duration / first->Period));
  snprintf(label, sizeof label, "  the second: every mandatory instance ran, %u missing", missing);
  Check(label, missing == 0);
  snprintf(label, sizeof label, "  optional instances found still ready at their arrival: %u",
           StillReady);
  Check(label, StillReady > 0 && optional >= StillReady);
  Check("  no instance ran twice", twice == 0);
  Check("  the ready queue stays whole", QueueBreaks == 0);
  snprintf(label, sizeof label, "  no deadline missed: %u", misses);
  Check(label, misses == 0);
}

/* TestFirmOnce: The kernel tests an optional instance once, when it first reaches the
** head, and drops it for good if the test fails. An (m,k)-firm task of WCET 35 and period
** 100, (1,2), its mandatory instance 0 taking 1 tick, and a periodic task of WCET 50,
** period 60, taking 1. At 100 the optional instance 1 fails the test: its WCET and the
** periodic task's instances released at 120 and 180, counted up to 200, end past it
** (100 + 35 + 50 + 20 = 205). The periodic task then ends at 121 in 1 tick, and from there
** the instance would pass (121 + 35 + 20 = 176) and end by 156 at worst; it is not tested
** again. What this pins is what the kernel does, not what it should: tools/differential.py
** counts such instances (docs/method.md), and testing them again would change the kernel. */
static void TestFirmOnce(void)
{
  INT32 duration = 300;
  char label[96];
  TimedTask *firm = &Timed[0], *periodic = &Timed[1];

  firm->WCET = firm->Takes = 35;
  firm->Period = firm->Deadline = 100;
  firm->Each = TRUE;
  EachTakes[0][0] = 1;
  periodic->WCET = 50;
  periodic->Takes = 1;
  periodic->Period = periodic->Deadline = 60;
  periodic->Only = -1;
  periodic->Work = NextWork(periodic);
  NbTimed = 2;
  OSCreateTask(TimedTaskCode, firm->WCET, 0, firm->Period, firm->Deadline, 1, 2, 0, firm);
  OSCreateTask(TimedTaskCode, periodic->WCET, 0, periodic->Period, periodic->Deadline,
               1, 1, 0, periodic);
  StartKernel(NULL, NULL);
  RunTimed(duration);

  printf("\n%d ticks of simulated time, an optional instance tested once\n\n", duration);
  snprintf(label, sizeof label, "  mandatory instances 0 and 2 ran: %u, %u", firm->Ran[0],
           firm->Ran[2]);
  Check(label, firm->Ran[0] == 1 && firm->Ran[2] == 1);
  snprintf(label, sizeof label, "  optional instance 1, dropped at 100, never ran: %u",
           firm->Ran[1]);
  Check(label, firm->Ran[1] == 0);
  snprintf(label, sizeof label, "  the periodic task: %u of %d instances", periodic->Instance,
           duration / periodic->Period);
  Check(label, periodic->Instance == (unsigned)(duration / periodic->Period));
  snprintf(label, sizeof label, "  no deadline missed: %u", firm->Misses + periodic->Misses);
  Check(label, firm->Misses + periodic->Misses == 0);
}

/* TestFirmEventWait: An optional instance started, then delayed by an event-driven task
** whose load the schedulability test must count. Under EDF it declares its WCET and
** workload but no bandwidth: 700 ticks due within 750 of its signal, 94 % of the
** processor while it runs. */
static void TestFirmEventWait(void)
{
  INT32 duration = 8000;
  TimedTask *optional = &Timed[0], *events = &Timed[1];
  char label[96];

  TimedRun = TIMED_FIRMWAIT;
  optional->WCET = 400;
  optional->Period = optional->Deadline = 1000;
  optional->Work = optional->WCET * 256;
  events->WCET = 700;
  events->Work = events->WCET * 256;
  events->Event = SignalEvent = OSCreateEventDescriptor();
  NbTimed = 2;
  OSCreateTask(TimedTaskCode, optional->WCET, 0, optional->Period, optional->Deadline, 1, 2,
               0, optional);
  Check("  an event-driven task given a WCET and a workload, no bandwidth",
        OSCreateSynchronousTask(TimedTaskCode, events->WCET, 750, 0, SignalEvent, events));
  /* After the start of an optional instance, the odd ones, at 1000 and 3000. */
  SignalAt[0] = 1100;
  SignalAt[1] = 3100;
  NbSignals = 2;
  StartKernel(NULL, NULL);
  RunTimed(duration);

  printf("\n%d ticks of simulated time, an optional instance and an event\n\n", duration);
  snprintf(label, sizeof label, "  the event-driven task ran for each signal: %u of %u",
           events->Instance, NbSignals);
  Check(label, events->Instance == NbSignals);
  snprintf(label, sizeof label, "  no deadline missed: %u", optional->Misses);
  Check(label, optional->Misses == 0);
}

/* TestFirmEventQueued: An event-driven task signalled again while it runs waits in the
** arrival queue until it may be released, a workload after its release under DM, its
** deadline under EDF. The test of an optional instance walks that queue for the periodic
** tasks released before its deadline, and must step over the event-driven task, whose
** smaller control block has none of their fields; it counts it apart. The task, 100 ticks
** within 300, is signalled at 950, ends at 1050, and is signalled again at 1060: it waits
** in the arrival queue until 1250, and the optional instance of 1100-2200 is tested at
** its arrival with the task there. */
static void TestFirmEventQueued(void)
{
  INT32 duration = 4000;
  TimedTask *optional = &Timed[0], *events = &Timed[1];
  char label[96];

  TimedRun = TIMED_FIRMWAIT;
  optional->WCET = 400;
  optional->Period = optional->Deadline = 1100;
  optional->Work = optional->WCET * 256;
  events->WCET = 100;
  events->Work = events->WCET * 256;
  events->Event = SignalEvent = OSCreateEventDescriptor();
  NbTimed = 2;
  OSCreateTask(TimedTaskCode, optional->WCET, 0, optional->Period, optional->Deadline, 1, 2,
               0, optional);
  OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 0, SignalEvent, events);
  SignalAt[0] = 950;
  SignalAt[1] = 1060;
  NbSignals = 2;
  StartKernel(NULL, NULL);
  RunTimed(duration);

  printf("\n%d ticks of simulated time, an optional instance tested with an event queued\n\n",
         duration);
  snprintf(label, sizeof label, "  the event-driven task ran for each signal: %u of %u",
           NbEventEnds, NbSignals);
  Check(label, NbEventEnds == NbSignals);
  snprintf(label, sizeof label, "  its second instance waited for 1250: ended at %d",
           NbEventEnds > 1 ? EventEnds[1] : 0);
  Check(label, NbEventEnds > 1 && EventEnds[1] >= 1350);
  snprintf(label, sizeof label, "  optional instance 1 (1100-2200) ran: %u", optional->Ran[1]);
  Check(label, optional->Ran[1] == 1);
  snprintf(label, sizeof label, "  no deadline missed: %u", optional->Misses);
  Check(label, optional->Misses == 0);
}

#if defined(ESCAPEMENT_VERSION_SOFT) && !BY_DEADLINE
/* TestFirmEventAhead: Under deadline-monotonic scheduling, an optional instance tested
** while an event-driven task of higher priority cannot be released again before its
** minimal inter-arrival time: its interference counts from that release, not from now, and
** the instances that do not fit whole count their WCET only. The event-driven task, WCET
** 100 every 300 at least, is signalled at 950 and ends at 1050, where the optional instance
** of 1000-2000, WCET 640, is tested. Releases at 1250, 1550 and 1850 take 2 * 100 + 100
** of the 750 ticks to 2000: 640 + 300 from 1050 ends at 1990, and the instance fits. Counted
** from 1050, or with the last 150 ticks counted whole, they take 350, and it is dropped.
** The signals then come at those releases, the worst case, and the instance ends at 1990. */
static void TestFirmEventAhead(void)
{
  INT32 duration = 4000;
  TimedTask *optional = &Timed[0], *events = &Timed[1];
  unsigned i, end = 0;
  char label[96];

  TimedRun = TIMED_FIRMWAIT;
  optional->WCET = 640;
  optional->Period = optional->Deadline = 1000;
  optional->Work = optional->WCET * 256;
  events->WCET = 100;
  events->Work = events->WCET * 256;
  events->Event = SignalEvent = OSCreateEventDescriptor();
  NbTimed = 2;
  OSCreateTask(TimedTaskCode, optional->WCET, 0, optional->Period, optional->Deadline, 1, 2,
               0, optional);
  OSCreateSynchronousTask(TimedTaskCode, events->WCET, 300, 0, SignalEvent, events);
  SignalAt[0] = 950;
  SignalAt[1] = 1250;
  SignalAt[2] = 1550;
  SignalAt[3] = 1850;
  NbSignals = 4;
  StartKernel(NULL, NULL);
  RunTimed(duration);

  for (i = 0; i < NbEnds; i += 1)
     if (Ends[i] > 1000 && Ends[i] <= 2000)
        end = (unsigned)Ends[i];
  printf("\n%d ticks of simulated time, an optional instance and an event that cannot come"
         " yet\n\n", duration);
  snprintf(label, sizeof label, "  the event-driven task ran for each signal: %u of %u",
           events->Instance, NbSignals);
  Check(label, events->Instance == NbSignals);
  snprintf(label, sizeof label, "  optional instance 1 (1000-2000) ran: %u", optional->Ran[1]);
  Check(label, optional->Ran[1] == 1);
  snprintf(label, sizeof label, "  and ended at 1990: %u", end);
  Check(label, end == 1990);
  snprintf(label, sizeof label, "  no deadline missed: %u", optional->Misses);
  Check(label, optional->Misses == 0);
}
#endif

#if defined(ESCAPEMENT_VERSION_SOFT) && BY_DEADLINE
/* TestFirmDiscount: An optional instance that cannot fit beside the mandatory instances
** released before its deadline, while an event-driven task, signalled earlier, holds a
** server deadline far beyond that of the optional instance. The event cannot interfere
** (its deadline is later), so the answer must come from the mandatory work alone: 400 of
** the optional instance plus 300 of the periodic task at 1500, 700 ticks in the 690 left
** at 1310: the instance must be dropped. */
static void TestFirmDiscount(INT32 workload, INT32 duration)
{
  TimedTask *periodic = &Timed[0], *optional = &Timed[1], *events = &Timed[2];
  unsigned j, twice = 0, missingMandatory = 0;
  char label[96];

  TimedRun = TIMED_FIRMWAIT;
  periodic->WCET = 300; periodic->Period = periodic->Deadline = 500;
  periodic->Takes = 300; periodic->Only = -1;
  periodic->Work = periodic->WCET * 256;
  optional->WCET = 400; optional->Period = optional->Deadline = 1000;
  optional->Takes = 400; optional->Only = -1;
  optional->Work = optional->WCET * 256;
  events->WCET = 10; events->Takes = 10; events->Only = -1;
  events->Work = events->WCET * 256;
  events->Event = SignalEvent = OSCreateEventDescriptor();
  NbTimed = 3;
  OSCreateTask(TimedTaskCode, periodic->WCET, 0, periodic->Period, periodic->Deadline, 1, 1, 0, periodic);
  OSCreateTask(TimedTaskCode, optional->WCET, 0, optional->Period, optional->Deadline, 1, 2, 0, optional);
  Check("  an event-driven task with a bandwidth of 128/256 and a long workload",
        OSCreateSynchronousTask(TimedTaskCode, events->WCET, workload, 128, SignalEvent, events));
  SignalAt[0] = 1000;
  NbSignals = 1;
  StartKernel(NULL, NULL);
  RunTimed(duration);

  printf("\n%d ticks of simulated time, an optional instance that cannot fit, an event due in %d\n\n",
         duration, workload);
  for (j = 0; j < (unsigned)(duration / optional->Period); j += 1) {
     if (optional->Ran[j] > 1)
        twice += 1;
     if (Mandatory(j, 1, 2) && optional->Ran[j] == 0)
        missingMandatory += 1;
  }
  snprintf(label, sizeof label, "  the periodic task: %u of %d instances", periodic->Instance,
           duration / periodic->Period);
  Check(label, periodic->Instance == (unsigned)(duration / periodic->Period));
  snprintf(label, sizeof label, "  the event-driven task ran once: %u", events->Instance);
  Check(label, events->Instance == 1);
  snprintf(label, sizeof label, "  every mandatory instance of the (1,2) task ran, %u missing", missingMandatory);
  Check(label, missingMandatory == 0);
  snprintf(label, sizeof label, "  optional instance 1 (1000-2000) not started: ran %u", optional->Ran[1]);
  Check(label, optional->Ran[1] == 0);
  Check("  no instance ran twice", twice == 0);
  Check("  the ready queue stays whole", QueueBreaks == 0);
  snprintf(label, sizeof label, "  no deadline missed: %u", periodic->Misses + optional->Misses);
  Check(label, periodic->Misses + optional->Misses == 0);
}
#endif

/* TestFirmWrapMandatory: An optional instance tested just before the wrap, its deadline
** beyond it, while a periodic task's next mandatory instance arrives beyond the wrap too:
** its arrival is then 2^30 plus its low part, which the test must take off before it
** compares it with the deadline. A (1,3)-firm task of period 2^29 - 500 and WCET 2^29 -
** 2000 has its optional instance 2 at 2^30 - 1000; a task of 1000 every 2^29 + 250 arrives
** at 2^30 + 500, once in the window. The instance fits by 499 ticks; counted 2^30 too
** early, that task's instances would take it over and drop it. */
#if BY_DEADLINE
static void TestFirmWrapEnd(void);
#endif
static void TestFirmWrapMandatory(void)
{
  long long duration = 0x40000000LL + 1000000;

  CreateFirmTask(&Firm[0], (1 << 29) - 2000, (1 << 29) - 500, 1, 3);
  CreateFirmTask(&Firm[1], 1000, (1 << 29) + 250, 1, 1);

  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, a mandatory arrival beyond the wrap\n\n", duration);
  Check("  the kernel clock wrapped", HostClockWraps == 1);
  /* Counted in all: after the wrap the instances are numbered from it. */
  Check("  optional instance 2 of the (1,3) task, at 2^30 - 1000, ran: 3 runs",
        Firm[0].Runs == 3);
  Check("  the other task: every instance ran", WithinOne(Firm[1].Runs, 3));
  Check("  no deadline missed", LateArrivals == 0);
}

#if BY_DEADLINE
/* TestFirmWrapEnd: A set of tools/differential.py (soft_edf, seed 2, set 785, its tasks
** taking less than their WCET) whose third task ends at the very tick of the wraparound,
** before the timer's handler has shifted the kernel's times. Reading a time already
** wrapped, the end saw every deadline some 2^30 ahead, admitted an optional instance that
** could not end in time, and the scheduler never returned (2026-10-06). Run as the trace
** of differential.py, in a child process, its input on the standard input. */
static void TestFirmWrapEnd(void)
{
  static const char input[] = "F 10 57 57 7 1 3\nF 6 33 33 4 1 1\nF 2 43 43 2 3 5\n"
                              "F 51 202 202 38 3 3\nF 76 177 177 50 2 4\n";
  int fds[2], status = 0;
  pid_t child;
  printf("\nAn instance ending at the tick of the wraparound\n\n");
  if (pipe(fds) != 0 || (child = fork()) < 0) {
     Check("  fork", FALSE);
     return;
  }
  if (child == 0) {
     StartChild();
     close(fds[1]);
     dup2(fds[0], 0);
     TestTrace(stdin, stdout, 6000, 0x40000000 - 5503);
     ChildExit(Failures == 0 ? 0 : 1);
  }
  close(fds[0]);
  Check("  the input written", write(fds[1], input, sizeof input - 1) == (ssize_t)(sizeof input - 1));
  close(fds[1]);
  waitpid(child, &status, 0);
  Check("  the run ended, every check held", WIFEXITED(status) && WEXITSTATUS(status) == 0);
}
#endif

/* TestFirmOverload: The test of an optional instance sums in 32 bits the work released
** before its deadline, and gives up once the sum passes 2^30: the instance cannot fit, and
** summing on would overflow. A (1,2)-firm task of period 2^29 is tested at its optional
** instance 1, while tasks of WCET up to 2^29 arrive 10, 20 and 30 ticks later. With three,
** the second takes the sum of their work past 2^30, and the third, added with the time,
** would take it past 2^31. Under EDF the event-driven tasks then take their share of
** what is left: at 200 / 256 that share alone, counted in 56ths, would pass 2^31; at
** 128 / 256, from 7/8 of 2^30, it passes 2^30, and the sum with the time 2^31. Each guard
** taken out shows in UndefinedBehaviorSanitizer. */
static void TestFirmOverload(int share)
{
  long long duration = 0x40000000LL + 1000000;
  unsigned tasks = share == 0 ? 3 : share == 200 ? 1 : 2;
  INT32 last = share == 128 ? 402653184 : 1 << 29;   /* 3/8 of 2^30 */
  char label[96];
  unsigned i;
  BOOL ran = TRUE;

  CreateFirmTask(&Firm[0], 100, 1 << 29, 1, 2);
  for (i = 1; i <= tasks; i += 1)
     CreateFirmTask(&Firm[i], i == tasks ? last : 1 << 29, (1 << 29) + 10 * (INT32)i, 1, 1);
  if (share != 0)
     OSCreateSynchronousTask(EventTask, 1, 1000, (UINT8)share, OSCreateEventDescriptor(), NULL);

  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, more than 2^30 ticks of work declared\n\n", duration);
  Check("  optional instance 1 dropped: the (1,2) task ran instances 0 and 2",
        Firm[0].Runs == 2);
  for (i = 1; i <= tasks; i += 1)
     ran = ran && Firm[i].Runs == 3;
  snprintf(label, sizeof label, "  every mandatory instance of the other %u ran", tasks);
  Check(label, ran);
}

/* TestFirmOverloadInstances: The same test, a task whose whole instances fall before the
** deadline: their work, instances times WCET, is checked against what is left of 2^30
** before it is added. The (1,2)-firm task declares 2^28, a task arriving 10 ticks after
** its optional instance almost 2^29, and a third task of 2^27 - 1000 every 2^27 - 1000
** has three whole instances before the deadline, where what is left of 2^30 holds two.
** Its period puts no arrival on the wrap, where RunAcross would hold the instance before.
** The sum stays below 2^31 even unchecked, and the check after it would drop the
** instance as well: that check alone does not show in any run. */
static void TestFirmOverloadInstances(void)
{
  long long duration = 0x40000000LL + 1000000;
  char label[96];

  CreateFirmTask(&Firm[0], 1 << 28, 1 << 29, 1, 2);
  CreateFirmTask(&Firm[1], 1 << 29, (1 << 29) + 10, 1, 1);
  CreateFirmTask(&Firm[2], (1 << 27) - 1000, (1 << 27) - 1000, 1, 1);

  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, whole instances past what 2^30 holds\n\n", duration);
  Check("  optional instance 1 dropped: the (1,2) task ran instances 0 and 2",
        Firm[0].Runs == 2);
  snprintf(label, sizeof label, "  every mandatory instance ran: %u of 3 and %u of 9",
           Firm[1].Runs, Firm[2].Runs);
  Check(label, Firm[1].Runs == 3 && Firm[2].Runs == 9);
}

static void TestFirmWrap(void)
{
  long long duration = 3LL * 0x40000000 + 1000000;
  unsigned expected = (unsigned)(duration / FIRM_WRAP_PERIOD);

  CreateFirmTask(&Firm[0], 1000, FIRM_WRAP_PERIOD, 1, 3);
  CreateFirmTask(&Firm[1], 1000, FIRM_WRAP_PERIOD, 1, 1);

  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, (m,k)-firm tasks across the wraparound\n\n", duration);
  Check("  the kernel clock wrapped three times", HostClockWraps == 3);
  Check("  every instance fits: all of them ran",
        WithinOne(Firm[0].Runs, expected) && WithinOne(Firm[1].Runs, expected));
  Check("  no deadline missed", LateArrivals == 0);
  Check("  every deadline shifted with the clock", DeadlinesOutOfReach == 0);
}
#endif


/* A kernel that mishandles time can loop forever inside its interrupt handler, where the
** test has no say; the slowest run seen took 7.4 s of user time,
** built as tools/coverage.py builds it, at macOS's background priority (2026-12-22). */
static void Timeout(int signal)
{
  static const char message[] = "\nFAILED: the scheduler did not return in 20 s "
                                "of user time\n";
  (void)signal;
  write(STDOUT_FILENO, message, sizeof message - 1);
  _exit(1);
}

#ifdef ESCAPEMENT_LIVE_TASKS
/* TASKS CREATED AND DELETED WHILE THE KERNEL RUNS (ESCAPEMENT_LIVE_TASKS=4, the builds
** *_live). A task of the pool records its releases; the controller, a task of 1000 made
** by OSCreateTask, creates and deletes them at chosen instances. */
enum { LIVE_A, LIVE_B, LIVE_C, LIVE_D, LIVE_E, LIVE_F, LIVE_G, LIVE_W, LIVE_X, LIVE_Y, LIVE_Z, LIVE_K, LIVE_L,
       LIVE_COUNT };
static void *LiveHandle[LIVE_COUNT];
static unsigned LiveRuns[LIVE_COUNT];
static INT32 LiveFirst[LIVE_COUNT];
static UINT32 LiveFirstOverruns[LIVE_COUNT];   /* its own, as its first instance reads them */
static unsigned LiveFirstOutOfReach = 0;
static unsigned ControllerRuns = 0;
static unsigned LiveChecks = 0, LiveFailures = 0;
static void *LiveKept = NULL;

static void LiveCheck(int ok)
{
  LiveChecks += 1;
  if (!ok)
     LiveFailures += 1;
}

static BOOL DeleteLive(void *task);
static void LiveTask(void *argument);

#ifdef ESCAPEMENT_MEASURE_WCET
   typedef OSTASKTIME TCB_TIME;
   /* LiveTime: The figures of the task of the pool whose argument is k, NULL if none. */
   static OSTASKTIME *LiveTime(unsigned k)
   {
     OSTASKTIME *time;
     for (time = _OSTaskTimes; time != NULL; time = time->Next)
        if (time->TaskCodePtr == LiveTask && time->Argument == (void *)(UINTPTR)k)
           return time;
     return NULL;
   }
#endif

static void LiveTask(void *argument)
{
  unsigned k = (unsigned)(UINTPTR)argument;
  if (LiveRuns[k]++ == 0) {
     LiveFirst[k] = HostClockNow();
     LiveFirstOverruns[k] = OSGetTaskOverruns();
     if (_OSActiveTask->NextDeadline - HostClockNow() != _OSActiveTask->Deadline)
        LiveFirstOutOfReach += 1;
  }
  #ifdef ESCAPEMENT_MEASURE_WCET
     /* A's figures as if its instances had taken time: E, which takes its block, must
     ** start from none. */
     if (k == LIVE_A)
        ((TCB_TIME *)LiveTime(k))->MaxHeld = 12345;
  #endif
  /* Y deletes itself in its first instance, which then runs past its next release, at
  ** 100: an overrun, the block kept until the instance has ended and the release after,
  ** at 200, is due. */
  if (k == LIVE_Y) {
     LiveCheck(DeleteLive(LiveHandle[LIVE_Y]));
     HostAdvanceBy(150);
     HookedTicks += 150;
     HostSoftTimerRequests += 1;     /* the timer's interrupt at 100, taken late */
     SoftTimerNow();
     LiveCheck(OSGetOverruns() == 1);
     LiveKept = OSCreateTaskLive(LiveTask, 0, 1000, 1000, (void *)(UINTPTR)LIVE_A);
  }
  /* B deletes itself at its fifth release, inside its instance. */
  if (k == LIVE_B && LiveRuns[k] == 5)
     LiveCheck(DeleteLive(LiveHandle[LIVE_B]));
  OSEndTask();
}

/* Each call takes the soft timer interrupt it raises at once, inside the caller, as the
** target does: a task created with an earlier deadline runs on top of it, and a block
** given back is in the pool when the call returns. */
static void *CreateLive(unsigned k, INT32 period)
{
  HostSoftTimerHook = SoftTimerNow;
  return OSCreateTaskLive(LiveTask, 0, period, period, (void *)(UINTPTR)k);
}

static BOOL DeleteLive(void *task)
{
  BOOL asked;
  HostSoftTimerHook = SoftTimerNow;
  asked = OSDeleteTaskLive(task);
  HostSoftTimerHook = NULL;     /* a call refused raises none */
  return asked;
}
#define CREATE_LIVE(k, period) CreateLive(k, period)

/* The controller at 0, 1000, ...: at 2000 it fills the pool, which then refuses a fifth;
** at 3000 it deletes A, which ran before it, a zombie: the block comes back at once, and
** E takes it; at 4000 it deletes D, released with it but due later, not yet started: D
** runs that instance, its block comes back at its next release, 6000, where G takes it.
** B, deleting itself at 3200, gives its block back at 3500, which F takes at 4000. */
static void LiveController(void *argument)
{
  INT32 now = HostClockNow();
  (void)argument;
  ControllerRuns += 1;
  if (now == 2000) {
     LiveHandle[LIVE_B] = CREATE_LIVE(LIVE_B, 300);
     LiveHandle[LIVE_C] = CREATE_LIVE(LIVE_C, 700);
     LiveHandle[LIVE_D] = CREATE_LIVE(LIVE_D, 2000);
     LiveCheck(LiveHandle[LIVE_B] && LiveHandle[LIVE_C] && LiveHandle[LIVE_D]);
     LiveCheck(CREATE_LIVE(LIVE_E, 400) == NULL);           /* the pool is empty */
  }
  else if (now == 3000) {
     LiveCheck(DeleteLive(LiveHandle[LIVE_A]));
     LiveHandle[LIVE_E] = CREATE_LIVE(LIVE_E, 400);
     LiveCheck(LiveHandle[LIVE_E] == LiveHandle[LIVE_A]);   /* A's block, back at once */
  }
  else if (now == 4000) {
     LiveCheck(DeleteLive(LiveHandle[LIVE_D]));
     LiveCheck(!DeleteLive(LiveHandle[LIVE_D]));            /* asked for already */
     LiveCheck(!DeleteLive(NULL) && !DeleteLive(&ControllerRuns) &&
               !DeleteLive(_OSActiveTask));                 /* not from the pool */
     LiveCheck(!DeleteLive(LiveHandle[LIVE_B]));            /* back in the pool */
     LiveHandle[LIVE_F] = CREATE_LIVE(LIVE_F, 600);
     LiveCheck(LiveHandle[LIVE_F] == LiveHandle[LIVE_B]);   /* B's, back at 3500 */
     LiveCheck(CREATE_LIVE(LIVE_G, 800) == NULL);           /* D's not yet */
  }
  else if (now == 6000) {
     LiveHandle[LIVE_G] = CREATE_LIVE(LIVE_G, 800);
     LiveCheck(LiveHandle[LIVE_G] == LiveHandle[LIVE_D]);
  }
  OSEndTask();
}

/* ArrivalQueueLength: The tasks between the head of the arrival queue and its tail, the
** idle task, or MAX_TASKS + 1 if it does not lead there. */
static unsigned ArrivalQueueLength(void)
{
  HostTCB *task = _OSQueueHead;
  unsigned n = 0;
  while ((task = task->Next[1]) != IdleTCB && n <= MAX_TASKS)
     n += 1;
  return n;
}

static void TestLive(void)
{
  static const unsigned expected[LIVE_G + 1] = {7, 5, 9, 2, 13, 7, 3};
  static const INT32 first[LIVE_G + 1] = {0, 2000, 2000, 2000, 3000, 4000, 6000};
  unsigned k;
  char label[96];
  BOOL refused, early;

  refused = OSCreateTaskLive(LiveTask, 0, 0, 0, NULL) == NULL;  /* OSCreateTask's checks */
  /* The controller's block filled as if marked for deletion: OSCreateTask clears it. */
  HostMallocFill = 2;                                    /* LIVE_DELETE */
  CREATE_TASK(LiveController, 1000, NULL);
  HostMallocFill = 0xA5;
  /* Before the start: released at 0, by the handler's first pass, and not deleted before. */
  LiveHandle[LIVE_A] = OSCreateTaskLive(LiveTask, 0, 500, 500, (void *)(UINTPTR)LIVE_A);
  early = !OSDeleteTaskLive(LiveHandle[LIVE_A]) && HostSoftTimerRequests == 0 && !HostMasked;
  StartKernel(NULL, NULL);
  RunAcross(8000);

  printf("\n8000 ticks of simulated time, tasks created and deleted as the kernel runs\n\n");
  Check("  a timing OSCreateTask refuses: refused", refused);
  Check("  before the start, no interrupt raised nor masked, no deletion yet", early);
  snprintf(label, sizeof label, "  the controller's checks: %u of %u", LiveChecks - LiveFailures,
           LiveChecks);
  Check(label, LiveFailures == 0 && LiveChecks == 12);
  Check("  the controller ran at each of its releases", ControllerRuns == 9);
  for (k = LIVE_A; k <= LIVE_G; k += 1) {
     snprintf(label, sizeof label, "  task %c: %u releases from %d (expected %u from %d)",
              'A' + k, LiveRuns[k], LiveFirst[k], expected[k], first[k]);
     Check(label, LiveRuns[k] == expected[k] && LiveFirst[k] == first[k]);
  }
  Check("  each first instance due a deadline after its release", LiveFirstOutOfReach == 0);
  Check("  no deadline missed", LateArrivals == 0 && DeadlinesOutOfReach == 0);
  Check("  the ready queue whole", QueueBreaks == 0);
  #ifdef ESCAPEMENT_MEASURE_WCET
     MeasurePause();          /* a timer interrupt closes the instances ended last */
     for (k = LIVE_C; k <= LIVE_G; k += 1) {
        OSTASKTIME *time = LiveTime(k);
        if (k == LIVE_D)
           continue;          /* its block is G's */
        snprintf(label, sizeof label, "  task %c's figures: %u instances, the largest %u",
                 'A' + k, time ? time->Instances : 0, time ? time->MaxHeld : 0);
        Check(label, time != NULL && time->Instances == LiveRuns[k] && time->MaxHeld < 12345);
     }
  #endif
  snprintf(label, sizeof label, "  the arrival queue: the controller, C, E, F, G: %u",
           ArrivalQueueLength());
  Check(label, ArrivalQueueLength() == 5);
}

/* The controller of livewrap, every 100,000: at its last release before the wraparound it
** creates W, then runs on past the wrap. The handler serves the request after it has
** shifted the times: W is released then, its deadline a period ahead, not at the time the
** caller read before the wrap, which the shift would not have brought back. */
/* LiveClearHook: Asks for X inside the handler, as an interrupt handler would, just before
** the handler drops the soft timer interrupts raised so far: it must serve the request in
** the same pass, at the same instant. */
static INT32 LiveAskedAt = -1;
static void LiveClearHook(void)
{
  HostSoftTimerClearHook = NULL;
  LiveAskedAt = HostClockNow();
  LiveHandle[LIVE_X] = OSCreateTaskLive(LiveTask, 0, 50000, 50000, (void *)(UINTPTR)LIVE_X);
}

static void LiveWrapController(void *argument)
{
  INT32 now = HostClockNow();
  (void)argument;
  ControllerRuns += 1;
  if (LiveRuns[LIVE_W] > 0 && LiveAskedAt < 0 && HostSoftTimerClearHook == NULL)
     HostSoftTimerClearHook = LiveClearHook;     /* at the next pass of the handler */
  if (now + 100000 > 0x40000000) {
     /* Served once the controller returns, after the wrap. */
     LiveHandle[LIVE_W] = OSCreateTaskLive(LiveTask, 0, 30000, 30000, (void *)(UINTPTR)LIVE_W);
     LiveCheck(LiveHandle[LIVE_W] != NULL);
     HookedTicks += 0x40000000 + 5 - now;
     HostAdvanceBy(0x40000000 + 5 - now);
  }
  OSEndTask();
}

static void TestLiveWrap(void)
{
  long long duration = 0x40000000LL + 100000;
  char label[96];
  /* Due 1000 after its release, which RunAcross does not hold over the wrap. */
  OSCreateTask(LiveWrapController, 0, 100000, 1000, NULL);
  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, a task created just before the wraparound\n\n",
         duration);
  Check("  the kernel clock wrapped once", HostClockWraps == 1);
  Check("  the creation accepted", LiveFailures == 0 && LiveChecks == 1);
  snprintf(label, sizeof label, "  W: %u releases from %d (expected 4 from 5)",
           LiveRuns[LIVE_W], LiveFirst[LIVE_W]);
  Check(label, LiveRuns[LIVE_W] == 4 && LiveFirst[LIVE_W] == 5);
  snprintf(label, sizeof label, "  X, asked inside the handler at %d: released at %d",
           LiveAskedAt, LiveFirst[LIVE_X]);
  Check(label, LiveHandle[LIVE_X] != NULL && LiveRuns[LIVE_X] > 0 && LiveAskedAt > 0 &&
               LiveFirst[LIVE_X] == LiveAskedAt);
  Check("  its first instance due a deadline after its release", LiveFirstOutOfReach == 0);
  Check("  no deadline missed", LateArrivals == 0 && DeadlinesOutOfReach == 0);
}

/* TestLiveOverrun: Y, deleted inside its first instance, which overruns (LiveTask): the
** hook goes on, Y is not released again, and its block comes back at 200, not before. */
static UINT8 LiveContinue(void *argument)
{
  (void)argument;
  return OS_OVERRUN_CONTINUE;
}

static void TestLiveOverrun(void)
{
  void *again;
  char label[96];
  #ifdef ESCAPEMENT_MEASURE_WCET
     BOOL cleared;
  #endif
  OSSetOverrunHook(LiveContinue);
  LiveHandle[LIVE_Y] = OSCreateTaskLive(LiveTask, 0, 100, 100, (void *)(UINTPTR)LIVE_Y);
  StartKernel(NULL, NULL);
  RunAcross(250);
  again = OSCreateTaskLive(LiveTask, 0, 1000, 1000, (void *)(UINTPTR)LIVE_B);
  #ifdef ESCAPEMENT_MEASURE_WCET
     /* Y held its instance 150 ticks: B, in its block, starts from no figure. */
     cleared = LiveTime(LIVE_B) != NULL && LiveTime(LIVE_B)->Held == 0 &&
               LiveTime(LIVE_B)->MaxHeld == 0 && LiveTime(LIVE_B)->Instances == 0;
  #endif
  RunAcross(0);

  printf("\n250 ticks of simulated time, a task deleted inside an instance that overruns\n\n");
  snprintf(label, sizeof label, "  Y's checks: %u of 2, released %u times (expected 1)",
           LiveChecks - LiveFailures, LiveRuns[LIVE_Y]);
  Check(label, LiveChecks == 2 && LiveFailures == 0 && LiveRuns[LIVE_Y] == 1);
  Check("  its block kept past the overrun", LiveKept != NULL && LiveKept != LiveHandle[LIVE_Y]);
  Check("  and given back at 200", again == LiveHandle[LIVE_Y]);
  snprintf(label, sizeof label, "  B, in Y's block: %u releases, its first counting %u "
           "overruns", LiveRuns[LIVE_B], (unsigned)LiveFirstOverruns[LIVE_B]);
  Check(label, LiveRuns[LIVE_B] == 1 && LiveFirstOverruns[LIVE_B] == 0);
  #ifdef ESCAPEMENT_MEASURE_WCET
     Check("  and no figure of Y's", cleared);
  #endif
}

/* TestLiveHook: The overrun hook, run by the handler as it releases the tasks due, asks
** for the deletion of Z, a zombie due in the same pass: Z must be released as any task
** there, its block coming back at its next release, once that instance has ended. V, of
** the same period but a later deadline, runs its first instance past its release at 100
** and overruns. */
static UINT8 LiveHookDeletes(void *argument)
{
  (void)argument;
  LiveCheck(OSDeleteTaskLive(LiveHandle[LIVE_Z]));
  return OS_OVERRUN_CONTINUE;
}

static void LiveOverrunning(void *argument)
{
  (void)argument;
  if (HostClockNow() < 100) {
     HostAdvanceBy(150);
     HookedTicks += 150;
     HostSoftTimerRequests += 1;     /* the timer's interrupt at 100, taken late */
     SoftTimerNow();
  }
  OSEndTask();
}

static void TestLiveHook(void)
{
  void *again;
  char label[96];
  OSSetOverrunHook(LiveHookDeletes);
  LiveHandle[LIVE_Z] = OSCreateTaskLive(LiveTask, 0, 100, 50, (void *)(UINTPTR)LIVE_Z);
  (void)OSCreateTaskLive(LiveOverrunning, 0, 100, 100, NULL);
  StartKernel(NULL, NULL);
  RunAcross(400);
  again = OSCreateTaskLive(LiveTask, 0, 1000, 1000, (void *)(UINTPTR)LIVE_A);

  printf("\n400 ticks of simulated time, a task deleted by the overrun hook\n\n");
  Check("  the deletion asked for, one overrun", LiveChecks == 1 && LiveFailures == 0 &&
                                                OSGetOverruns() == 1);
  snprintf(label, sizeof label, "  Z: %u releases (expected 2)", LiveRuns[LIVE_Z]);
  Check(label, LiveRuns[LIVE_Z] == 2);
  Check("  its block given back", again == LiveHandle[LIVE_Z]);
  Check("  the arrival queue: V alone", ArrivalQueueLength() == 1);
}

/* TestLiveWrapRace: The counter wraps once the handler has found no overflow and before
** it reads the time, as in wrapinside, while a creation waits: the handler must serve it
** only once it has shifted the times, or the task, released at the time read, would be
** shifted again. With late, the overflow interrupt is taken later still, after the handler
** has read the time: the time read, below the one read before, tells the wrap. */
static BOOL LiveWrapLate;
static INT32 LiveWrapPast = 3;   /* how far past 2^30 the handler reads the time */
static void LiveWrapRaise(void)
{
  HostOverflowCheckHook = NULL;
  HostOverflowHeld = FALSE;
  HostRaiseOverflow();
}

static void LiveWrapOnce(void)
{
  INT32 now = HostClockNow();
  HostOverflowCheckHook = LiveWrapLate ? LiveWrapRaise : NULL;
  HostOverflowHeld = LiveWrapLate;
  HookedTicks += 0x40000000 + LiveWrapPast - now;
  HostAdvanceBy(0x40000000 + LiveWrapPast - now);
}

static void LiveWrapRaceController(void *argument)
{
  INT32 now = HostClockNow();
  (void)argument;
  if (now + 100000 > 0x40000000) {
     HostOverflowCheckHook = LiveWrapOnce;
     LiveHandle[LIVE_W] = CREATE_LIVE(LIVE_W, 30000);
     LiveCheck(LiveHandle[LIVE_W] != NULL);
  }
  OSEndTask();
}

static void TestLiveWrapRace(BOOL late)
{
  long long duration = 0x40000000LL + 100000;
  char label[96];
  LiveWrapLate = late;
  OSSetOverrunHook(LiveContinue);
  OSCreateTask(LiveWrapRaceController, 0, 100000, 1000, NULL);
  StartKernel(NULL, NULL);
  RunAcross(duration);

  printf("\n%lld ticks of simulated time, a creation waiting as the counter wraps inside the "
         "handler%s\n\n", duration, late ? ", its interrupt late" : "");
  Check("  the kernel clock wrapped once", HostClockWraps == 1 && HostOverflowCheckHook == NULL);
  Check("  the creation accepted", LiveFailures == 0 && LiveChecks == 1);
  snprintf(label, sizeof label, "  W: %u releases from %d (expected 4 from 3), %u overruns",
           LiveRuns[LIVE_W], LiveFirst[LIVE_W], (unsigned)OSGetOverruns());
  Check(label, LiveRuns[LIVE_W] == 4 && LiveFirst[LIVE_W] == 3 && OSGetOverruns() == 0);
  Check("  its first instance due a deadline after its release", LiveFirstOutOfReach == 0);
  Check("  no deadline missed", LateArrivals == 0 && DeadlinesOutOfReach == 0);
}

/* TestLiveWrapFirst: The same race at the first wraparound, W asked for as an interrupt
** handler would, with no other task: the handler last read the time at 0, and the time it
** reads after the wrap, 0 again, is not below it. The overflow's flag, raised already,
** tells the wrap; once the times are shifted, W is released at that 0. */
static void TestLiveWrapFirst(void)
{
  char label[96];
  OSSetOverrunHook(LiveContinue);
  LiveWrapPast = 0;
  StartKernel(NULL, NULL);
  RunAcross(0);
  HostSetClock(0x40000000 - 10);
  HostOverflowCheckHook = LiveWrapOnce;
  LiveHandle[LIVE_W] = OSCreateTaskLive(LiveTask, 0, 30000, 30000, (void *)(UINTPTR)LIVE_W);
  RunAcross(100000);

  printf("\n100000 ticks of simulated time, a creation waiting as the counter wraps inside the "
         "handler for the first time\n\n");
  Check("  the kernel clock wrapped once", HostClockWraps == 1 && HostOverflowCheckHook == NULL);
  snprintf(label, sizeof label, "  W: %u releases from %d (expected 4 from 0), %u overruns",
           LiveRuns[LIVE_W], LiveFirst[LIVE_W], (unsigned)OSGetOverruns());
  Check(label, LiveHandle[LIVE_W] != NULL && LiveRuns[LIVE_W] == 4 && LiveFirst[LIVE_W] == 0 &&
               OSGetOverruns() == 0);
  Check("  no deadline missed", LateArrivals == 0 && DeadlinesOutOfReach == 0);
}

/* TestLiveOnly: No task made by OSCreateTask, none in the pool at the start: the timer
** must run all the same, for tasks created later, here as an interrupt handler would
** create them while the processor idles, its interrupts masked. A, of 300, and K, of
** 2^30 + 300, at 1000; at 1900 K deleted, its request alone on the list, A going on; at
** 2800 L takes K's block, released though K left its next arrival a whole period ahead;
** at 3700 A and L deleted, after which the pool holds four again. */
static void TestLiveOnly(void)
{
  char label[96];
  void *block[ESCAPEMENT_LIVE_TASKS];
  unsigned firstA, secondA, k, j, made = 0;
  BOOL masked, distinct = TRUE;
  StartKernel(NULL, NULL);
  RunAcross(1000);
  HostSetClock(1000);
  HostMasked = 1;     /* inside a section of its own, which the calls must not end */
  LiveHandle[LIVE_A] = OSCreateTaskLive(LiveTask, 0, 300, 300, (void *)(UINTPTR)LIVE_A);
  LiveHandle[LIVE_K] = OSCreateTaskLive(LiveTask, 1, 300, 300, (void *)(UINTPTR)LIVE_K);
  masked = HostMasked;
  HostUnmask();
  RunAcross(1000);
  firstA = LiveRuns[LIVE_A];
  HostMasked = 1;
  masked = masked && OSDeleteTaskLive(LiveHandle[LIVE_K]) &&
           !OSDeleteTaskLive(LiveHandle[LIVE_K]) && HostMasked;   /* asked for already */
  HostUnmask();
  RunAcross(1000);
  secondA = LiveRuns[LIVE_A] - firstA;
  LiveHandle[LIVE_L] = OSCreateTaskLive(LiveTask, 0, 400, 400, (void *)(UINTPTR)LIVE_L);
  RunAcross(1000);
  HostMasked = 1;
  masked = masked && OSDeleteTaskLive(LiveHandle[LIVE_A]) &&
           OSDeleteTaskLive(LiveHandle[LIVE_L]) && HostMasked;
  HostUnmask();
  RunAcross(0);       /* the handler serves both */
  for (k = 0; k < ESCAPEMENT_LIVE_TASKS; k += 1) {
     block[k] = OSCreateTaskLive(LiveTask, 0, 1000, 1000, (void *)(UINTPTR)LIVE_Z);
     made += block[k] != NULL;
     for (j = 0; j < k; j += 1)
        distinct = distinct && block[k] != block[j];
  }

  printf("\nFrom 1000 to 3700 in simulated time, tasks created with no other\n\n");
  snprintf(label, sizeof label, "  A: %u, %u, then %u releases from %d (expected 4, 3, 3 "
           "from 1000)", firstA, secondA, LiveRuns[LIVE_A] - firstA - secondA, LiveFirst[LIVE_A]);
  Check(label, LiveHandle[LIVE_A] != NULL && firstA == 4 && secondA == 3 &&
               LiveRuns[LIVE_A] == 10 && LiveFirst[LIVE_A] == 1000);
  snprintf(label, sizeof label, "  K, of 2^30 + 300: %u releases from %d (expected 1 from 1000)",
           LiveRuns[LIVE_K], LiveFirst[LIVE_K]);
  Check(label, LiveHandle[LIVE_K] != NULL && LiveRuns[LIVE_K] == 1 && LiveFirst[LIVE_K] == 1000);
  snprintf(label, sizeof label, "  L, in K's block: %u releases from %d (expected 3 from 2800)",
           LiveRuns[LIVE_L], LiveFirst[LIVE_L]);
  Check(label, LiveHandle[LIVE_L] == LiveHandle[LIVE_K] && LiveRuns[LIVE_L] == 3 &&
               LiveFirst[LIVE_L] == 2800);
  Check("  created and deleted with interrupts masked, left so", masked);
  snprintf(label, sizeof label, "  then four blocks, distinct, and no fifth: %u", made);
  Check(label, made == 4 && distinct &&
               OSCreateTaskLive(LiveTask, 0, 1000, 1000, (void *)(UINTPTR)LIVE_Z) == NULL);
  Check("  no deadline missed", LateArrivals == 0 && DeadlinesOutOfReach == 0);
}
#endif

int main(int argc, char *argv[])
{
  setvbuf(stdout, NULL, _IOLBF, 0);   /* keep what was printed if the kernel crashes */
  HostAwaitHook = AwaitSoftTimer;
  TestProcess = getpid();
  Watchdog(Timeout, 20);
  if (argc > 1 && strcmp(argv[1], "wrap") == 0)
     TestWrap();
  else if (argc > 1 && strcmp(argv[1], "wrapinside") == 0)
     TestWrapInside();
  else if (argc > 1 && strcmp(argv[1], "priority") == 0)
     TestPriority();
  else if (argc > 1 && strcmp(argv[1], "ties") == 0)
     TestTies();
  else if (argc > 1 && strcmp(argv[1], "create") == 0)
     TestCreate();
  else if (argc > 1 && strcmp(argv[1], "suspend") == 0)
     TestSuspend();
  else if (argc > 1 && strcmp(argv[1], "suspendalone") == 0)
     TestSuspendAlone();
  else if (argc > 1 && strcmp(argv[1], "suspendturn") == 0) {
     SuspendSecondTurn = TRUE;
     TestSuspend();
  }
  else if (argc > 1 && strcmp(argv[1], "suspendaloneturn") == 0) {
     SuspendSecondTurn = TRUE;
     TestSuspendAlone();
  }
  else if (argc > 1 && strcmp(argv[1], "suspendagain") == 0) {
     BeforeSwitchHook = SoftTimerAgain;
     TestSuspend();
  }
  else if (argc > 1 && strcmp(argv[1], "suspendaloneagain") == 0) {
     BeforeSwitchHook = SoftTimerAgain;
     TestSuspendAlone();
  }
#if defined(ESCAPEMENT_VERSION_HARD_PA) && SCHEDULER_REAL_TIME_MODE == EARLIEST_DEADLINE_FIRST_STAR
  else if (argc > 1 && strcmp(argv[1], "wraptie") == 0)
     TestWrapTie(FALSE);
  else if (argc > 1 && strcmp(argv[1], "wraptiezombie") == 0)
     TestWrapTie(TRUE);
#endif
#if defined(ESCAPEMENT_VERSION_HARD_PA) && (POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE)
  else if (argc > 1 && strcmp(argv[1], "suspendsim") == 0)
     TestSuspendSim();
  else if (argc > 1 && strcmp(argv[1], "simorder") == 0)
     TestSimOrder(FALSE);
  else if (argc > 1 && strcmp(argv[1], "simorderevent") == 0)
     TestSimOrder(TRUE);
  else if (argc > 1 && strcmp(argv[1], "simbehind") == 0)
     TestSimBehind();
  else if (argc > 1 && strcmp(argv[1], "excessrelease") == 0)
     TestExcessRelease();
  else if (argc > 1 && strcmp(argv[1], "simlate") == 0)
     TestSimLate();
  else if (argc > 1 && strcmp(argv[1], "excesswrap") == 0)
     TestExcessWrap();
#endif
  else if (argc > 1 && strcmp(argv[1], "signalinside") == 0)
     TestSignalInside();
  else if (argc > 1 && strcmp(argv[1], "wrapsim") == 0)
     TestWrapSim();
  else if (argc > 1 && strcmp(argv[1], "wrapevents") == 0)
     TestWrapEvents();
  else if (argc > 1 && strcmp(argv[1], "events") == 0)
     TestEvents();
  else if (argc > 1 && strcmp(argv[1], "eventturns") == 0) {
     HostMallocFill = HOST_FILL_COUNT;
     TestEventTurns();
  }
  else if (argc > 1 && strcmp(argv[1], "lull") == 0)
     TestLull();
  else if (argc > 1 && strcmp(argv[1], "busy") == 0)
     TestTimed(TIMED_BUSY);
  else if (argc > 1 && strcmp(argv[1], "busyagain") == 0) {
     char label[80];
     ElectedAgain = TRUE;
     TestTimed(TIMED_BUSY);
     snprintf(label, sizeof label, "  the handler entered again before the switch: %u times",
              ElectedEntries);
     Check(label, ElectedEntries >= 300);
     snprintf(label, sizeof label, "  the run stopped at its end: %d of %d", (int)TimedEnd,
              (int)TimedDuration);
     Check(label, TimedEnd == TimedDuration);
     #ifdef ESCAPEMENT_VERSION_HARD_PA
        snprintf(label, sizeof label, "  each instance started with its whole work: %u not",
                 ElectedCharged);
        Check(label, ElectedCharged == 0);
     #endif
  }
  else if (argc > 1 && strcmp(argv[1], "endagain") == 0) {
     char label[80];
     EndedAgain = TRUE;
     TestTimed(TIMED_BUSY);
     snprintf(label, sizeof label, "  the handler entered again after an end: %u times",
              EndedEntries);
     Check(label, EndedEntries >= 400);
     snprintf(label, sizeof label, "  the run stopped at its end: %d of %d", (int)TimedEnd,
              (int)TimedDuration);
     Check(label, TimedEnd == TimedDuration);
     #ifdef ESCAPEMENT_VERSION_HARD_PA
        snprintf(label, sizeof label, "  each instance started with its whole work: %u not",
                 ElectedCharged);
        Check(label, ElectedCharged == 0);
        snprintf(label, sizeof label, "  each task resumed with its work: %u not of %u",
                 ResumedCharged, ResumedChecked);
        Check(label, ResumedChecked >= 100 && ResumedCharged == 0);
     #endif
  }
  else if (argc > 1 && strcmp(argv[1], "eventagain") == 0)
     TestEventAgain(FALSE);
  else if (argc > 1 && strcmp(argv[1], "suspendedagain") == 0)
     TestEventAgain(TRUE);
  else if (argc > 1 && strcmp(argv[1], "early") == 0)
     TestTimed(TIMED_EARLY);
  else if (argc > 1 && strcmp(argv[1], "slack") == 0)
     TestTimed(TIMED_SLACK);
  else if (argc > 1 && strcmp(argv[1], "expiry") == 0)
     TestTimed(TIMED_EXPIRY);
  else if (argc > 1 && strcmp(argv[1], "reclaim") == 0)
     TestTimed(TIMED_RECLAIM);
  else if (argc > 1 && strcmp(argv[1], "reuse") == 0)
     TestTimed(TIMED_REUSE);
  else if (argc > 1 && strcmp(argv[1], "overrun") == 0)
     TestTimed(TIMED_OVERRUN);
  else if (argc > 1 && strcmp(argv[1], "overrunskip") == 0)
     TestOverrunSkip();
  else if (argc > 1 && strcmp(argv[1], "overrunstop") == 0)
     TestOverrunStop();
  else if (argc > 1 && strcmp(argv[1], "overrunlate") == 0)
     TestOverrunLate();
  #if defined(ESCAPEMENT_VERSION_SOFT) && SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
  else if (argc > 1 && strcmp(argv[1], "overrunadmitted") == 0)
     TestOverrunAdmitted();
  else if (argc > 1 && strcmp(argv[1], "optionalbehind") == 0)
     TestOptionalBehind();
  #endif
  else if (argc > 1 && strcmp(argv[1], "minspeed") == 0)
     TestTimed(TIMED_MINSPEED);
  else if (argc > 1 && strcmp(argv[1], "endinside") == 0)
     TestEndInside(TIMED_EARLY);
  else if (argc > 1 && strcmp(argv[1], "endinsidebusy") == 0)
     TestEndInside(TIMED_BUSY);
  else if (argc > 1 && strcmp(argv[1], "timewrap") == 0)
     TestTimeWrap(TIMED_EARLY);
  else if (argc > 1 && strcmp(argv[1], "timewrapbusy") == 0)
     TestTimeWrap(TIMED_BUSY);
  else if (argc > 1 && strcmp(argv[1], "signals") == 0)
     TestSignals();
  else if (argc > 1 && strcmp(argv[1], "notask") == 0)
     TestNoTask();
  else if (argc > 2 && strcmp(argv[1], "trace") == 0)
     TestTrace(stdin, stdout, (INT32)strtol(argv[2], NULL, 10),
               argc > 3 ? (INT32)strtol(argv[3], NULL, 10) : 0);
  else if (argc > 1 && strcmp(argv[1], "fuzz") == 0)
     TestFuzz(argc > 2 && strcmp(argv[2], "dump") == 0);
  else if (argc > 1 && strcmp(argv[1], "createbounds") == 0)
     TestCreateBounds();
  #if defined(ESCAPEMENT_VERSION_SOFT)
     else if (argc > 1 && strcmp(argv[1], "createevents") == 0)
        TestCreateEventBounds();
  #endif
  else if (argc > 1 && strcmp(argv[1], "longperiod") == 0)
     TestLongPeriod();
  else if (argc > 1 && strcmp(argv[1], "longidle") == 0)
     TestLongIdle();
  else if (argc > 1 && strcmp(argv[1], "twosignals") == 0)
     TestTwoSignals();
  else if (argc > 1 && strcmp(argv[1], "eventspacing") == 0)
     TestEventSpacing();
  else if (argc > 1 && strcmp(argv[1], "simstale") == 0)
     TestSimStale();
  else if (argc > 1 && strcmp(argv[1], "eventrelease") == 0)
     TestEventRelease();
  else if (argc > 1 && strcmp(argv[1], "signalzero") == 0)
     TestSignalZero();
  else if (argc > 1 && strcmp(argv[1], "windowalarm") == 0)
     TestWindowAlarm();
  #if defined(ESCAPEMENT_VERSION_HARD_PA) && POWER_MANAGEMENT == DM_SLACK
     else if (argc > 1 && strcmp(argv[1], "slackatwrap") == 0)
        TestSlackAtWrap();
     else if (argc > 1 && strcmp(argv[1], "suspendslack") == 0)
        TestSuspendSlack();
     else if (argc > 1 && strcmp(argv[1], "suspendslack1") == 0) {
        SlackDelay = 1;
        TestSuspendSlack();
     }
     else if (argc > 1 && strcmp(argv[1], "suspendslackturn") == 0) {
        SlackDelay = 1;
        SlackTurn = 1;
        TestSuspendSlack();
     }
     else if (argc > 1 && strcmp(argv[1], "suspendslackturns") == 0) {
        SlackDelay = 0;
        SlackTurn = 2;
        TestSuspendSlack();
     }
     else if (argc > 1 && strcmp(argv[1], "suspendslackgone") == 0) {
        SlackDelay = 7;
        SlackLowWCET = 1;
        TestSuspendSlack();
     }
     else if (argc > 1 && strcmp(argv[1], "slacktickstart") == 0)
        TestSlackTick();
     else if (argc > 1 && strcmp(argv[1], "slacktick1") == 0) {
        TickMode = 1;
        TestSlackTick();
     }
     else if (argc > 1 && strcmp(argv[1], "slacktickover") == 0) {
        TickMode = 1;
        TickTakes = 3;
        TestSlackTick();
     }
     else if (argc > 1 && strcmp(argv[1], "slacktickgone") == 0) {
        TickMode = 2;
        TickWCET = 3;
        TestSlackTick();
     }
  #endif
  else if (argc > 1 && strcmp(argv[1], "spuriousturn") == 0)
     TestSpuriousTurn();
  else if (argc > 1 && strcmp(argv[1], "timewrapidle") == 0)
     TestTimeWrap(TIMED_IDLE);
  #if defined(ESCAPEMENT_VERSION_SOFT)
     else if (argc > 1 && strcmp(argv[1], "firm") == 0)
        TestFirm();
     else if (argc > 2 && strcmp(argv[1], "firmeventsedf") == 0 &&
              (unsigned)atoi(argv[2]) < sizeof FirmEventsEDF / sizeof FirmEventsEDF[0])
        TestFirmEventsEDF((unsigned)atoi(argv[2]));
     else if (argc > 2 && strcmp(argv[1], "firmeventsdm") == 0 &&
              (unsigned)atoi(argv[2]) < sizeof FirmEvents / sizeof FirmEvents[0])
        TestFirmEventsDM((unsigned)atoi(argv[2]));
     else if (argc > 1 && strcmp(argv[1], "firmeventslonger") == 0)
        TestFirmEventsLonger();
     else if (argc > 2 && strcmp(argv[1], "firmheavy") == 0)
        TestFirmHeavyEvents((unsigned)atoi(argv[2]));
     else if (argc > 1 && strcmp(argv[1], "firmatwrap") == 0)
        TestFirmMandatoryAtWrap();
     else if (argc > 1 && strcmp(argv[1], "firmstart") == 0)
        TestFirmStart();
     else if (argc > 1 && strcmp(argv[1], "firminstance") == 0)
        TestFirmInstance();
     else if (argc > 1 && strcmp(argv[1], "firmzero") == 0) {
        /* Blocks of zeros, where a field left unset reads FALSE: the first instance is
        ** mandatory all the same (mutant 66 of EscapementSoft.c). */
        HostMallocFill = -1;
        TestFirm();
     }
     else if (argc > 1 && strcmp(argv[1], "firmwrap") == 0)
        TestFirmWrap();
     else if (argc > 1 && strcmp(argv[1], "firmoverload") == 0)
        TestFirmOverload(0);
     else if (argc > 1 && strcmp(argv[1], "firmoverloadinstances") == 0)
        TestFirmOverloadInstances();
     #if BY_DEADLINE
        else if (argc > 1 && strcmp(argv[1], "firmoverloadshare") == 0)
           TestFirmOverload(200);
        else if (argc > 1 && strcmp(argv[1], "firmoverloadsum") == 0)
           TestFirmOverload(128);
     #endif
     else if (argc > 1 && strcmp(argv[1], "firmwrapmandatory") == 0)
        TestFirmWrapMandatory();
     #if BY_DEADLINE
        else if (argc > 1 && strcmp(argv[1], "firmwrapend") == 0)
           TestFirmWrapEnd();
     #endif
     else if (argc > 1 && strcmp(argv[1], "firmlong") == 0)
        TestFirmLong();
     else if (argc > 1 && strcmp(argv[1], "firmevents") == 0)
        TestFirmEvents();
     else if (argc > 1 && strcmp(argv[1], "firmwait") == 0)
        TestFirmWait();
     else if (argc > 1 && strcmp(argv[1], "firmonce") == 0)
        TestFirmOnce();
     else if (argc > 1 && strcmp(argv[1], "firmeventwait") == 0)
        TestFirmEventWait();
     else if (argc > 1 && strcmp(argv[1], "firmeventqueued") == 0)
        TestFirmEventQueued();
     #if !BY_DEADLINE
        else if (argc > 1 && strcmp(argv[1], "firmeventahead") == 0)
           TestFirmEventAhead();
     #endif
     #if BY_DEADLINE
        else if (argc > 1 && strcmp(argv[1], "firmdiscount") == 0)
           TestFirmDiscount(20000, 6000);
        else if (argc > 1 && strcmp(argv[1], "firmdiscountnear") == 0)
           TestFirmDiscount(1500, 6000);
     #endif
  #endif
  #ifdef ESCAPEMENT_MEASURE_WCET
     else if (argc > 1 && strcmp(argv[1], "wcet") == 0)
        TestTimes();
  #endif
  #ifdef ESCAPEMENT_LIVE_TASKS
     else if (argc > 1 && strcmp(argv[1], "live") == 0)
        TestLive();
     else if (argc > 1 && strcmp(argv[1], "livewrap") == 0)
        TestLiveWrap();
     else if (argc > 1 && strcmp(argv[1], "liveonly") == 0)
        TestLiveOnly();
     else if (argc > 1 && strcmp(argv[1], "liveoverrun") == 0)
        TestLiveOverrun();
     else if (argc > 1 && strcmp(argv[1], "livehook") == 0)
        TestLiveHook();
     else if (argc > 1 && strcmp(argv[1], "livewraprace") == 0)
        TestLiveWrapRace(FALSE);
     else if (argc > 1 && strcmp(argv[1], "livewraplate") == 0)
        TestLiveWrapRace(TRUE);
     else if (argc > 1 && strcmp(argv[1], "livewrapfirst") == 0)
        TestLiveWrapFirst();
  #endif
  else
     TestTaskSet();

  if (TimesBreaks != 0) {
     char label[96];
     snprintf(label, sizeof label, "  ends where the task read a largest time other than "
              "given: %u", TimesBreaks);
     Check(label, FALSE);
  }
  if (EndBreaks != 0 || HandlerBreaks != 0) {
     char label[96];
     snprintf(label, sizeof label, "  ends without a switch or a context left unsaved: %u, "
              "handlers: %u", EndBreaks, HandlerBreaks);
     Check(label, FALSE);
  }
  printf("\n%s\n", Failures ? "FAILURES" : "all checks passed");
  return Failures ? 1 : 0;
}
