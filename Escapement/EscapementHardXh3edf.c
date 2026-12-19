/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File EscapementHardXh3edf.c: The hard real-time kernel on Xh3edf, the unit of
** escapement-core's Hazard3 that schedules by earliest deadline first.
**
** The API is EscapementHard.h's; the unit keeps what EscapementHard.c keeps in queues.
** Each periodic task takes a slot of the unit, its period and deadline in the slot's
** registers. The unit releases it, raises the line of the depth its stack of running
** tasks has reached while a slot preempts, and sets a slot's bit in EDFOVR when its
** arrival finds an instance unfinished. The port's handler of those lines claims the
** slot (EDFNEXT), calls the task of _OSXh3edfTasks, and ends it (EDFDONE); its handler
** of the core's timer interrupt, which EDFOVR raises, calls _OSXh3edfOverrun. Tasks run
** inside the handler, one stack for all. What the unit does and what this kernel does
** differently from EscapementHard.c is in docs/api.md ("On escapement-core's Hazard3").
**
** This version holds the periodic tasks, their overruns, the start and the idle loop.
** Event-driven tasks, the FIFO queues, the slot buffers and the tasks created while the
** kernel runs come later (#207): the event-driven tasks', the queues' and the buffers'
** functions are not defined, and a program that calls one does not link; the tasks
** created as it runs stop its compilation. What it needs of its port, besides what every
** kernel needs, is in EscapementXh3edf.h.
*/
#include "Escapement.h"           /* Insert the user API with the specific kernel */
#include "Escapement_Processor.h" /* Architecture dependent defines */
#include "Escapement_Timer.h"     /* Timer HAL definitions */
#include "EscapementXh3edf.h"     /* What the kernel and its port share */

#ifdef ESCAPEMENT_VERSION_HARD_XH3EDF

#if SCHEDULER_REAL_TIME_MODE != EARLIEST_DEADLINE_FIRST
   #error "SCHEDULER_REAL_TIME_MODE is not a scheduler of this kernel: EDF only"
#endif
#ifdef ESCAPEMENT_LIVE_TASKS
   #error "The kernel on Xh3edf has no live tasks yet (#207)"
#endif
#if defined(ESCAPEMENT_MEASURE_WCET) || defined(ESCAPEMENT_TRACE)
   #error "The kernel on Xh3edf measures no execution times and gives no trace"
#endif
/* The unit's lines 0 to 7 take the priorities 0 to 7, the devices' 8 to 15
** (EscapementXh3edf.h): a ninth slot would take a device's priority. */
#if XH3EDF_SLOTS < 1 || XH3EDF_SLOTS > 8
   #error "The kernel on Xh3edf takes 1 to 8 slots"
#endif
/* EDFCTRL holds the cycles of a tick less one in 16 bits. */
#if XH3EDF_TICK_CYCLES < 1 || XH3EDF_TICK_CYCLES > 65536
   #error "The kernel on Xh3edf takes a tick of 1 to 65536 cycles"
#endif


/* The task of each slot, which the port's handler calls: its code and argument. */
XH3EDF_TASK _OSXh3edfTasks[XH3EDF_SLOTS];

/* The slots created, filled in order, and what the start writes to each. */
static UINT32 Slots = 0;
static UINT32 Period[XH3EDF_SLOTS];
static UINT32 Deadline[XH3EDF_SLOTS];
static BOOL Started = FALSE;

/* TASK EXECUTION STACK
** _OSStackBasePointer: The allocation pointer of the target's OSMalloc
** (Escapement_Port.c), NULL until its first call. */
void *_OSStackBasePointer;


/* OSCreateTask: Fills a slot's record; the start writes it to the unit. The unit counts
** a period in 32 bits and compares times by their difference, so a period is below 2^31
** ticks: periodCycles is 0, or 1 with any offset. The other bounds are EscapementHard.c's
** (ValidTiming there). Once the kernel has started, a task cannot be created. */
BOOL OSCreateTask(void task(void *), UINT16 periodCycles, INT32 periodOffset,
                  INT32 deadline, void *argument)
{
  if (periodCycles > 1 || periodOffset < 0 || periodOffset >= 0x40000000 ||
      deadline <= 0 || deadline >= 0x40000000 ||
      (periodCycles == 0 && deadline > periodOffset))
     return FALSE;
  if (Started || Slots == XH3EDF_SLOTS)
     return FALSE;
  _OSXh3edfTasks[Slots].Entry = task;
  _OSXh3edfTasks[Slots].Argument = argument;
  Period[Slots] = (UINT32)periodCycles << 30 | (UINT32)periodOffset;
  Deadline[Slots] = (UINT32)deadline;
  Slots += 1;
  return TRUE;
} /* end of OSCreateTask */


/* OSEndTask: The port's handler ends the instance on top, the caller's, and claims the
** next: it never returns here. The interrupts are masked until then, the end and the
** claim being the handler's. */
void OSEndTask(void)
{
  _OSDisableInterrupts();
  _OSXh3edfEndTask();
} /* end of OSEndTask */


/* The overruns (EscapementHard.h, "OVERRUNS"): the hook the application gave, the count
** of all tasks and those of each slot, written by _OSXh3edfOverrun alone. */
static UINT8 (*volatile OverrunHook)(void *argument) = NULL;
static volatile UINT32 TotalOverruns = 0;
static volatile UINT32 TaskOverruns[XH3EDF_SLOTS];

void OSSetOverrunHook(UINT8 (*hook)(void *argument))
{
  OverrunHook = hook;
} /* end of OSSetOverrunHook */

UINT32 OSGetOverruns(void)
{
  return TotalOverruns;
} /* end of OSGetOverruns */

/* OSGetTaskOverruns: The slot on top of the unit's stack is the caller's: a task above
** it would be running instead. EDFDONE reads the depth in 4:0, that slot in 11:8. */
UINT32 OSGetTaskOverruns(void)
{
  UINT32 done = _OSXh3edfRead(XH3EDF_EDFDONE);
  if ((done & 31) == 0)
     return 0;
  return TaskOverruns[done >> 8 & 15];
} /* end of OSGetTaskOverruns */


/* _OSXh3edfOverrun: Called by the port's handler of the timer interrupt, interrupts off,
** while EDFOVR has a bit set: the slots whose arrival found their instance unfinished.
** The unit has already skipped that release. Each bit is cleared before its hook is
** called, so that an overrun meanwhile raises the interrupt again. */
void _OSXh3edfOverrun(void)
{
  UINT32 bits = _OSXh3edfRead(XH3EDF_EDFOVR) & ((1u << XH3EDF_SLOTS) - 1);
  UINT32 slot;
  _OSXh3edfWrite(XH3EDF_EDFOVR, bits);
  for (slot = 0; bits != 0; slot++, bits >>= 1) {
     UINT8 (*hook)(void *) = OverrunHook;
     if (!(bits & 1))
        continue;
     TotalOverruns += 1;
     TaskOverruns[slot] += 1;
     if (hook == NULL || hook(_OSXh3edfTasks[slot].Argument) != OS_OVERRUN_CONTINUE) {
        _OSDisableInterrupts();
        while (TRUE);  // the stop, which the host test meets in a child process
     }
  }
} /* end of _OSXh3edfOverrun */


/* SlotsMatch: Whether the unit has XH3EDF_SLOTS slots, the lines and priorities the port
** gives them being that many: the last slot keeps a deadline written to it, the one
** after, which the unit does not have, reads 0. EDFSEL itself reads back what is written
** to it (hazard3_edf.v of escapement-core), so the slot's registers are what tells. It
** leaves EDFSEL written, and 1 in the deadlines of slots XH3EDF_SLOTS - 1 and
** XH3EDF_SLOTS, those of them the unit has. */
static BOOL SlotsMatch(void)
{
  BOOL last;
  _OSXh3edfWrite(XH3EDF_EDFSEL, XH3EDF_SLOTS - 1);
  _OSXh3edfWrite(XH3EDF_EDFDL, 1);
  last = _OSXh3edfRead(XH3EDF_EDFDL) == 1;
  _OSXh3edfWrite(XH3EDF_EDFSEL, XH3EDF_SLOTS);
  _OSXh3edfWrite(XH3EDF_EDFDL, 1);
  return last && _OSXh3edfRead(XH3EDF_EDFDL) == 0;
} /* end of SlotsMatch */


/* OSStartMultitasking: The unit releases a slot whose arrival has come whether its time
** runs or not, and a second arrival counts an overrun: so f runs with the time stopped
** at 0 and nothing armed, the tasks' slots are armed after it at the arrival 0, and the
** time then starts, the first releases waiting for the interrupts to be unmasked. The
** enable and the time are written whatever an image before this one left in them, every
** slot of the unit disarmed before the time is, and those of the tasks, f's among them,
** armed after. The overruns are cleared once no arrival can set one, the time stopped
** and no slot armed: one that image's slots set would be counted as the interrupts are
** unmasked. An instance that image released and did not end stays, no write ending it;
** that, and the rest of the unit, its stack of tasks claimed, EDFLEAD and the budgets,
** is taken as its reset leaves it. Returns FALSE when the unit's slots are not the
** kernel's; never returns otherwise. */
BOOL OSStartMultitasking(void (*f)(void *), void *arg)
{
  UINT32 slot;
  _OSDisableInterrupts();
  if (!SlotsMatch())
     return FALSE;
  /* Timer events take TIMER0's tick (Escapement_TimerEvent.c), the unit's time aside. */
  _OSInitializeTimer();
  _OSXh3edfInitialize();
  _OSXh3edfWrite(XH3EDF_EDFCTRL, 0);
  for (slot = 0; slot < XH3EDF_SLOTS; slot++) {   /* f may create tasks: all of them */
     _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
     _OSXh3edfWrite(XH3EDF_EDFCFG, 0);
  }
  _OSXh3edfWrite(XH3EDF_EDFTIME, 0);
  _OSXh3edfWrite(XH3EDF_EDFOVR, 0xFFFFFFFFu);
  if (f != NULL) f(arg);
  Started = TRUE;
  for (slot = 0; slot < Slots; slot++) {
     _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
     _OSXh3edfWrite(XH3EDF_EDFPER, Period[slot]);
     _OSXh3edfWrite(XH3EDF_EDFDL, Deadline[slot]);
     _OSXh3edfWrite(XH3EDF_EDFARR, 0);
     _OSXh3edfWrite(XH3EDF_EDFCFG, XH3EDF_CFG_PERIODIC);
  }
  /* Ties: an arrival of the running task's deadline preempts it, as the ready queue of
  ** EscapementHard.c puts a task arriving before those of its deadline. */
  _OSXh3edfWrite(XH3EDF_EDFCTRL, (UINT32)(XH3EDF_TICK_CYCLES - 1) << 16 |
                 XH3EDF_CTRL_TIES | XH3EDF_CTRL_ENABLE);
  _OSEnableInterrupts();
  _OSXh3edfIdle();
  return FALSE;
} /* end of OSStartMultitasking */

#endif /* ESCAPEMENT_VERSION_HARD_XH3EDF */
