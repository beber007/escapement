/* Copyright (c) 2006-2012 MIS Institute of the HEIG-VD affiliated to the University of
** Applied Sciences of Western Switzerland. All rights reserved.
** Permission to use, copy, modify, and distribute this software and its documentation
** for any purpose, without fee, and without written agreement is hereby granted, pro-
** vided that the above copyright notice, the following three sentences and the authors
** appear in all copies of this software and in the software where it is used.
** IN NO EVENT SHALL THE MIS INSTITUTE NOR THE HEIG-VD NOR THE UNIVERSITY OF APPLIED
** SCIENCES OF WESTERN SWITZERLAND BE LIABLE TO ANY PARTY FOR DIRECT, INDIRECT, SPECIAL,
** INCIDENTAL, OR CONSEQUENTIAL DAMAGES ARISING OUT OF THE USE OF THIS SOFTWARE AND ITS
** DOCUMENTATION, EVEN IF THE MIS INSTITUTE OR THE HEIG-VD OR THE UNIVERSITY OF APPLIED
** SCIENCES OF WESTERN SWITZERLAND HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
** THE MIS INSTITUTE, THE HEIG-VD AND THE UNIVERSITY OF APPLIED SCIENCES OF WESTERN SWIT-
** ZERLAND SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
** IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE. THE SOFT-
** WARE PROVIDED HEREUNDER IS ON AN "AS IS" BASIS, AND THE MIS INSTITUTE NOR THE HEIG-VD
** AND NOR THE UNIVERSITY OF APPLIED SCIENCES OF WESTERN SWITZERLAND HAVE NO OBLIGATION
** TO PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.
** Authors: MIS-TIC
**
** Escapement - Lightweight Power-Aware Real-Time OS, derived from ZottaOS.
** Modifications Copyright (c) 2026 Bertrand Hurst, distributed under the same terms;
** see LICENSE and NOTICE at the root of this repository.
*/
/* File EscapementHardXh3edf.c: The hard real-time kernel on Xh3edf, the unit of
** escapement-core's Hazard3 that schedules by earliest deadline first, or by
** deadline-monotonic priorities.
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
** This version holds the periodic and the event-driven tasks, the tasks created and
** deleted while the kernel runs, their overruns and their budgets, the FIFO queues and
** the slot buffers, the start and the idle loop. The queues and the buffers, and the
** event-driven tasks' queue, are EscapementHard.c's, byte for byte
** (tools/check_shared.py). What it needs of its port, besides what every kernel needs,
** is in EscapementXh3edf.h.
**
** Under ESCAPEMENT_FIRM its API is EscapementSoft.h's: of k consecutive instances of a
** task m are mandatory, and the unit, built with EDF_MK, holds the pattern. It raises
** its last line while an optional instance waits and nothing runs; _OSXh3edfAdmit tests
** it there, by the sum of IsTaskSchedulable in EscapementSoft.c, and the unit releases
** it or drops it. What differs from EscapementSoft.c is in docs/api.md too.
*/
#include "Escapement.h"           /* Insert the user API with the specific kernel */
#include "Escapement_Processor.h" /* Architecture dependent defines */
#include "Escapement_Timer.h"     /* Timer HAL definitions */
#include "EscapementXh3edf.h"     /* What the kernel and its port share */

#ifdef ESCAPEMENT_VERSION_HARD_XH3EDF

#if defined(ESCAPEMENT_MEASURE_WCET) || defined(ESCAPEMENT_TRACE)
   #error "The kernel on Xh3edf measures no execution times and gives no trace"
#endif
/* The unit's lines 0 to 7 take the priorities 0 to 7, the devices' 8 to 15,
** or 11 to 15 under ESCAPEMENT_WINDOWS, each one more under ESCAPEMENT_FIRM
** (EscapementXh3edf.h): a ninth slot would take a device's priority, or a window more
** than the core has. */
#if XH3EDF_SLOTS < 1 || XH3EDF_SLOTS > 8
   #error "The kernel on Xh3edf takes 1 to 8 slots"
#endif
/* The pool of the tasks created while the kernel runs takes the last slots, the tasks
** made by OSCreateTask and OSCreateSynchronousTask the FIXED_SLOTS first. */
#ifdef ESCAPEMENT_LIVE_TASKS
   #if ESCAPEMENT_LIVE_TASKS < 1 || ESCAPEMENT_LIVE_TASKS > XH3EDF_SLOTS
      #error "ESCAPEMENT_LIVE_TASKS is not a pool of this kernel, 1 to its slots"
   #endif
   #define FIXED_SLOTS (XH3EDF_SLOTS - ESCAPEMENT_LIVE_TASKS)
#else
   #define FIXED_SLOTS XH3EDF_SLOTS
#endif
/* What orders the unit's slots. Under EDF, ties: an arrival of the running task's
** deadline preempts it, as the ready queue of EscapementHard.c puts a task arriving
** before those of its deadline. Under deadline-monotonic scheduling the unit has the
** lowest slot first among equal deadlines, the task created first, as EscapementHard.c.
*/
#if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
   #define SLOTS_ORDER XH3EDF_CTRL_DM
#else
   #define SLOTS_ORDER XH3EDF_CTRL_TIES
#endif
/* EDFCTRL holds the cycles of a tick less one in 16 bits. */
#if XH3EDF_TICK_CYCLES < 1 || XH3EDF_TICK_CYCLES > 65536
   #error "The kernel on Xh3edf takes a tick of 1 to 65536 cycles"
#endif


/* The early release (EDFLEAD, 16 bits): a period no longer than it would have a task
** released as it ends, and the processor wait for its next arrival at its deadline. */
#ifdef ESCAPEMENT_LEAD
   #if ESCAPEMENT_LEAD < 1 || ESCAPEMENT_LEAD > 65535
      #error "ESCAPEMENT_LEAD is not an early release of this kernel, 1 to 65535 ticks"
   #endif
   #define OrWithinLead(periodCycles,periodOffset) \
           || ((periodCycles) == 0 && (periodOffset) <= ESCAPEMENT_LEAD)
#else
   #define OrWithinLead(periodCycles,periodOffset)
#endif


#ifdef ESCAPEMENT_FIRM
/* The instances of a task: its m, k and accumulator as EDFMK takes them, its declared
** execution, its first arrival, startInstance periods after the start, and the number of
** an instance within k, with its arrival (TrackInstance). */
static UINT32 Firm[XH3EDF_SLOTS];
static UINT32 Execution[XH3EDF_SLOTS];
static UINT32 FirstArrival[XH3EDF_SLOTS];
static UINT32 TrackedArrival[XH3EDF_SLOTS];
static UINT8 TrackedInstance[XH3EDF_SLOTS];
static void TrackInstance(UINT32 slot, UINT32 arrival);
#if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
   static UINT8 AperiodicUtilization = 0;   // the event-driven tasks' share, in 1/256
#endif
/* FIRM_MARGIN: Ticks the test keeps between the end it foresees and the deadline: the
** tick under way as it reads the time, and the cycles from there to the task's start,
** at most 105 measured on the kernel of escapement-core's sw/edf (2027-01-01) and kept
** as 150: 2 ticks at 150 cycles a tick. */
#ifndef FIRM_MARGIN
   #define FIRM_MARGIN (1 + (150 + XH3EDF_TICK_CYCLES - 1) / XH3EDF_TICK_CYCLES)
#endif
#endif


/* CompilerBarrier: Keeps the compiler from moving memory accesses across it, where an
** interrupt on this core may come in between and must find them in program order.
** _OSMemoryBarrier orders them for the other core too. */
#ifndef CompilerBarrier   /* the host test takes an interrupt there (test/host) */
   #define CompilerBarrier() __asm volatile ("" ::: "memory")
#endif

/* The task of each slot, which the port's handler calls: its code and argument. */
XH3EDF_TASK _OSXh3edfTasks[XH3EDF_SLOTS];

/* The slots OSCreateTask and OSCreateSynchronousTask made, filled in order, and what
** EDFPER and EDFDL take: the creations fill them, OSCreateTaskLive for a slot of the
** pool, an event-driven task's Deadline alone, its workload; the start writes them to
** the unit, an event-driven task's EDFDL alone, and ArmSlot those of a slot of the
** pool. */
static UINT32 Slots = 0;
static UINT32 Period[XH3EDF_SLOTS];
static UINT32 Deadline[XH3EDF_SLOTS];
static BOOL Started = FALSE;

/* TASK EXECUTION STACK
** _OSStackBasePointer: The allocation pointer of the target's OSMalloc
** (Escapement_Port.c), NULL until its first call. */
void *_OSStackBasePointer;


/* BadTiming: Whether a period and a deadline are ones the unit cannot count with. It
** counts a period in 32 bits and compares times by their difference, so a period is
** below 2^31 ticks: periodCycles is 0, or 1 with any offset. The other bounds are
** EscapementHard.c's (ValidTiming there). */
#define BadTiming(periodCycles,periodOffset,deadline) \
        ((periodCycles) > 1 || (periodOffset) < 0 || (periodOffset) >= 0x40000000 || \
         (deadline) <= 0 || (deadline) >= 0x40000000 || \
         ((periodCycles) == 0 && (deadline) > (periodOffset)) \
         OrWithinLead(periodCycles,periodOffset))


#ifdef ESCAPEMENT_BUDGET
/* ClearBudget: A slot handed to a task starts with no budget and no longest instance,
** whatever the task before it in the slot, or an image before this one, left there. */
static void ClearBudget(UINT32 slot)
{
  UINT32 mstatus = _OSMaskInterrupts();
  _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
  _OSXh3edfWrite(XH3EDF_EDFBUD, 0);
  _OSXh3edfWrite(XH3EDF_EDFMAX, 0);
  _OSRestoreInterrupts(mstatus);
} /* end of ClearBudget */
#endif


/* OSCreateTask: Fills a slot's record; the start writes it to the unit. Once the kernel
** has started, a task cannot be created. Under ESCAPEMENT_FIRM the bounds of m, k and
** the wcet are EscapementSoft.c's, and the first arrival, startInstance periods, must
** come before 2^31 ticks. */
#ifdef ESCAPEMENT_FIRM
BOOL OSCreateTask(void task(void *), INT32 wcet, UINT16 periodCycles, INT32 periodOffset,
                  INT32 deadline, UINT8 m, UINT8 k, UINT8 startInstance, void *argument)
#else
BOOL OSCreateTask(void task(void *), UINT16 periodCycles, INT32 periodOffset,
                  INT32 deadline, void *argument)
#endif
{
  if (BadTiming(periodCycles,periodOffset,deadline))
     return FALSE;
  #ifdef ESCAPEMENT_FIRM
     if (m == 0 || k < m || wcet < 0 || wcet > deadline ||
         (startInstance > 0 && ((UINT32)periodCycles << 30 | (UINT32)periodOffset) >
                               0x7FFFFFFFu / startInstance))
        return FALSE;
  #endif
  if (Started || Slots == FIXED_SLOTS)
     return FALSE;
  #ifdef ESCAPEMENT_UMODE
     if (((UINTPTR)task & 1) && _OSXh3edfUserTop == NULL)
        return FALSE;   /* no stack to run on: OSSetUserMemory first */
  #endif
  _OSXh3edfTasks[Slots].Entry = task;
  _OSXh3edfTasks[Slots].Argument = argument;
  Period[Slots] = (UINT32)periodCycles << 30 | (UINT32)periodOffset;
  Deadline[Slots] = (UINT32)deadline;
  #ifdef ESCAPEMENT_FIRM
     /* The accumulator at k - 1: the first instance is mandatory. */
     Firm[Slots] = (UINT32)(k - 1) << 16 | (UINT32)k << 8 | m;
     Execution[Slots] = (UINT32)wcet;
     /* Counted up to the one before the first, whose end then needs no division. */
     FirstArrival[Slots] = startInstance * Period[Slots];
     TrackedArrival[Slots] = FirstArrival[Slots] - Period[Slots];
     TrackedInstance[Slots] = k - 1;
  #endif
  #ifdef ESCAPEMENT_BUDGET
     ClearBudget(Slots);
  #endif
  Slots += 1;
  return TRUE;
} /* end of OSCreateTask */


/* OSEndTask: The port's handler ends the instance on top, the caller's, and claims the
** next: it never returns here. The interrupts are masked until then, the end and the
** claim being the handler's. */
void OSEndTask(void)
{
  #ifdef ESCAPEMENT_FIRM
     /* Interrupts on: the test counts the instances of slots that wait alone, and this
     ** one is active; a task that preempts has ended once this one reads the unit. */
     TrackInstance(_OSXh3edfRead(XH3EDF_EDFDONE) >> 8 & 15,
                   _OSXh3edfRead(XH3EDF_EDFSTART));
  #endif
  _OSDisableInterrupts();
  _OSXh3edfEndTask();
} /* end of OSEndTask */


#ifdef ESCAPEMENT_FIRM
/* InstanceAt: The number of a task's instance of that arrival, from the last counted. */
static UINT8 InstanceAt(UINT32 slot, UINT32 arrival)
{
  UINT32 k = Firm[slot] >> 8 & 255, passed = arrival - TrackedArrival[slot];
  /* The next one, most often, or the same again, without the divisions. */
  if (passed != 0)
     passed = passed == Period[slot] ? 1 : passed / Period[slot] % k;
  passed += TrackedInstance[slot];
  return (UINT8)(passed >= k ? passed - k : passed);
} /* end of InstanceAt */


/* TrackInstance: Counts a task's instances up to the one of that arrival, from the last
** counted. The arrivals have 32 bits: an instance counted at least each 2^32 ticks is
** never missed. Each that ends is, and each that is tested. */
static void TrackInstance(UINT32 slot, UINT32 arrival)
{
  UINT8 instance = InstanceAt(slot,arrival);
  TrackedArrival[slot] = arrival;
  TrackedInstance[slot] = instance;
} /* end of TrackInstance */


/* OSGetTaskInstance: The number of the instance that runs, the caller's: 0 for an event-
** driven task, which has no k, and while no task runs. */
UINT8 OSGetTaskInstance(void)
{
  UINT32 done = _OSXh3edfRead(XH3EDF_EDFDONE), slot = done >> 8 & 15;
  if ((done & 31) == 0 || Firm[slot] == 0)
     return 0;
  TrackInstance(slot,_OSXh3edfRead(XH3EDF_EDFSTART));
  return TrackedInstance[slot];
} /* end of OSGetTaskInstance */
#endif /* ESCAPEMENT_FIRM */


/* The overruns (EscapementHard.h, "OVERRUNS"): the hook the application gave, the count
** of all tasks and those of each slot, written by _OSXh3edfOverrun, and set back to 0
** by OSCreateTaskLive for the slot it hands out, interrupts masked. */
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


#ifdef ESCAPEMENT_BUDGET
/* The budgets (EscapementHard.h, "BUDGETS"), which the unit counts, in cycles. */
static UINT8 (*volatile BudgetHook)(void *argument) = NULL;
static volatile UINT32 BudgetOverruns = 0;

void OSSetBudgetHook(UINT8 (*hook)(void *argument))
{
  BudgetHook = hook;
} /* end of OSSetBudgetHook */

UINT32 OSGetBudgetOverruns(void)
{
  return BudgetOverruns;
} /* end of OSGetBudgetOverruns */

/* SelectSlot: Selects in EDFSEL the slot a call names, OS_THIS_TASK the one on top of
** the unit's stack; FALSE for none. Interrupts off, until the slot's register is used:
** an interrupt may select another. The unit's registers are each core's: from core 1 a
** budget would go to its unit, which runs no task; DEBUG_MODE stops there. */
static BOOL SelectSlot(INT32 slot)
{
  #ifdef DEBUG_MODE
     if (_OSXh3edfCore() != 0)
        while (TRUE);  // COVERAGE-LINE: an assertion of DEBUG_MODE
  #endif
  if (slot == OS_THIS_TASK) {
     UINT32 done = _OSXh3edfRead(XH3EDF_EDFDONE);
     if ((done & 31) == 0)
        return FALSE;
     slot = (INT32)(done >> 8 & 15);
  }
  else if (slot < 0 || (UINT32)slot >= Slots)
     return FALSE;
  _OSXh3edfWrite(XH3EDF_EDFSEL, (UINT32)slot);
  return TRUE;
} /* end of SelectSlot */

/* OSSetBudget: The most the unit counts is all ones, read back at its width. */
BOOL OSSetBudget(INT32 slot, UINT32 ticks)
{
  BOOL set = FALSE;
  UINT32 mstatus = _OSMaskInterrupts();
  if (SelectSlot(slot)) {
     _OSXh3edfWrite(XH3EDF_EDFBUD, 0xFFFFFFFFu);
     set = ticks <= _OSXh3edfRead(XH3EDF_EDFBUD) / XH3EDF_TICK_CYCLES;
     _OSXh3edfWrite(XH3EDF_EDFBUD, set ? ticks * XH3EDF_TICK_CYCLES : 0);
  }
  _OSRestoreInterrupts(mstatus);
  return set;
} /* end of OSSetBudget */

UINT32 OSGetMaxCycles(INT32 slot)
{
  UINT32 cycles = 0, mstatus = _OSMaskInterrupts();
  if (SelectSlot(slot))
     cycles = _OSXh3edfRead(XH3EDF_EDFMAX);
  _OSRestoreInterrupts(mstatus);
  return cycles;
} /* end of OSGetMaxCycles */

UINT32 OSGetTaskCycles(INT32 slot)
{
  UINT32 cycles = 0, mstatus = _OSMaskInterrupts();
  if (SelectSlot(slot))
     cycles = _OSXh3edfRead(XH3EDF_EDFUSED);
  _OSRestoreInterrupts(mstatus);
  return cycles;
} /* end of OSGetTaskCycles */
#endif /* ESCAPEMENT_BUDGET */


#ifdef ESCAPEMENT_UMODE
/* User mode (EscapementHard.h, "USER MODE"): the faults, and what the port's handler
** reads (EscapementXh3edf.h). */
volatile OSUSERFAULT OSUserFault;
volatile UINT32 _OSXh3edfCut;
static void (*volatile UserFaultHook)(INT32 slot) = NULL;

void OSSetUserFaultHook(void (*hook)(INT32 slot))
{
  UserFaultHook = hook;
} /* end of OSSetUserFaultHook */

void _OSXh3edfUserFault(UINT32 cause, UINT32 address)
{
  UINT32 done = _OSXh3edfRead(XH3EDF_EDFDONE);
  INT32 slot = (done & 31) == 0 ? -1 : (INT32)(done >> 8 & 15);
  void (*hook)(INT32) = UserFaultHook;
  OSUserFault.Count += 1;
  OSUserFault.Cause = cause;
  OSUserFault.Address = address;
  OSUserFault.Slot = slot;
  if (hook != NULL)
     hook(slot);
} /* end of _OSXh3edfUserFault */
#endif /* ESCAPEMENT_UMODE */


#ifdef ESCAPEMENT_LIVE_TASKS
/* The overruns _OSXh3edfOverrun has read and not yet counted, a bit a slot: a hook it
** calls may create a task of the pool, which must not take one of those slots
** (SlotEnded). None before the first, .bss's 0. BudgetsUncounted, those of the budgets:
** a task that ends masked past its budget leaves its bit, and the cycle counted for the
** task below before the interrupt is taken may set another. */
static UINT32 Uncounted;
#ifdef ESCAPEMENT_BUDGET
   static UINT32 BudgetsUncounted;
#endif
#endif

/* _OSXh3edfOverrun: Called by the port's handler of the timer interrupt, interrupts off,
** while EDFOVR has a bit set: the slots whose arrival found their instance unfinished.
** The unit has already skipped that release. Each bit is cleared before its hook is
** called, so that an overrun meanwhile raises the interrupt again. The high half,
** the overruns of the budgets of cycles (EDFBUD), raises it too. Under
** ESCAPEMENT_BUDGET they are counted and told to their hook, before the others. Else
** the kernel sets no budget, but one an image before left stays, and its bit, never
** cleared, would have the interrupt taken again at once, for ever (#217). It is
** cleared and counted nowhere. EDFBUD itself is not written: a unit built without
** budgets traps on it, and EDFOVR takes the write either way. */
#ifdef ESCAPEMENT_UMODE
UINT32 _OSXh3edfOverrun(UINT32 user)
#else
void _OSXh3edfOverrun(void)
#endif
{
  #ifdef ESCAPEMENT_UMODE
     UINT32 end = FALSE, done = _OSXh3edfRead(XH3EDF_EDFDONE);
  #endif
  UINT32 ovr = _OSXh3edfRead(XH3EDF_EDFOVR);
  UINT32 bits = ovr & ((1u << XH3EDF_SLOTS) - 1);
  UINT32 slot;
  _OSXh3edfWrite(XH3EDF_EDFOVR, bits | (ovr & 0xFFFF0000u));
  #ifdef ESCAPEMENT_LIVE_TASKS
     Uncounted = bits;
  #endif
  #ifdef ESCAPEMENT_BUDGET
     UINT32 budgets = ovr >> 16 & ((1u << XH3EDF_SLOTS) - 1);
     #ifdef ESCAPEMENT_LIVE_TASKS
        BudgetsUncounted = budgets;
     #endif
     for (slot = 0; budgets != 0; slot++, budgets >>= 1) {
        UINT8 (*hook)(void *) = BudgetHook;
        if (!(budgets & 1))
           continue;
        BudgetOverruns += 1;
        #ifdef ESCAPEMENT_LIVE_TASKS
           BudgetsUncounted &= ~(1u << slot);
        #endif
        #ifdef ESCAPEMENT_UMODE
           /* A user task ends, whatever the hook says: here, or as the handler goes
           ** back to it when another interrupt came first. */
           if ((UINTPTR)_OSXh3edfTasks[slot].Entry & 1) {
              if (user && (done & 31) != 0 && (done >> 8 & 15) == slot)
                 end = TRUE;
              else
                 _OSXh3edfCut |= 1u << slot;
              if (hook != NULL)
                 (void)hook(_OSXh3edfTasks[slot].Argument);
              continue;
           }
        #endif
        if (hook != NULL &&
            hook(_OSXh3edfTasks[slot].Argument) != OS_OVERRUN_CONTINUE) {
           _OSDisableInterrupts();
           while (TRUE);  // the stop, as at an overrun below
        }
     }
  #endif
  for (slot = 0; bits != 0; slot++, bits >>= 1) {
     UINT8 (*hook)(void *) = OverrunHook;
     if (!(bits & 1))
        continue;
     TotalOverruns += 1;
     TaskOverruns[slot] += 1;
     #ifdef ESCAPEMENT_LIVE_TASKS
        Uncounted &= ~(1u << slot);
     #endif
     if (hook == NULL || hook(_OSXh3edfTasks[slot].Argument) != OS_OVERRUN_CONTINUE) {
        _OSDisableInterrupts();
        while (TRUE);  // the stop, which the host test meets in a child process
     }
  }
  #ifdef ESCAPEMENT_UMODE
     return end;
  #endif
} /* end of _OSXh3edfOverrun */


#ifdef ESCAPEMENT_LIVE_TASKS
/* TASKS CREATED AND DELETED WHILE THE KERNEL RUNS (EscapementHard.h, "LIVE TASKS")
** The pool is the last ESCAPEMENT_LIVE_TASKS slots, the state of each the task's
** handle. No handler serves them. A creation arms the slot, its first arrival at the
** time it reads, and the unit releases it at once. A deletion clears the slot's
** periodic bit: no arrival comes after it, and the instance under way, ready or
** running, ends as any (hazard3_edf.v). The slot comes back once that instance has
** ended, its active bit fallen, which a creation reads, and an overrun the unit set for
** it before has been counted. That overrun is no longer in EDFOVR by then: the end and
** the next claim are made masked, and the port's handler unmasks before any code of C,
** where the core takes the timer's interrupt unless an external one, which unmasks so
** too, comes first (Escapement_Xh3edf_a.S). It may still be among those
** _OSXh3edfOverrun has read and not yet counted, when a hook it calls creates a task
** (Uncounted, and BudgetsUncounted for those of the budgets). The states are changed
** with interrupts masked, on core 0, whose unit this is. */
#define LIVE_FREE    0   // Never handed out, or found ended by a creation
#define LIVE_CREATE  1   // Created before the start or in f; the start arms it after f
#define LIVE_ARMED   2   // Released: its slot armed
#define LIVE_DELETED 3   // Its slot disarmed, its last instance perhaps under way
static UINT8 LiveState[ESCAPEMENT_LIVE_TASKS];

/* ArmSlot: Writes a periodic task's slot of the pool to the unit, its first arrival at
** the time given, as the start writes the others; the unit releases it once that time
** has come. Interrupts off: EDFSEL is selected for the four writes. */
static void ArmSlot(UINT32 slot, UINT32 arrival)
{
  _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
  _OSXh3edfWrite(XH3EDF_EDFPER, Period[slot]);
  _OSXh3edfWrite(XH3EDF_EDFDL, Deadline[slot]);
  _OSXh3edfWrite(XH3EDF_EDFARR, arrival);
  _OSXh3edfWrite(XH3EDF_EDFCFG, XH3EDF_CFG_PERIODIC);
} /* end of ArmSlot */

/* SlotEnded: Whether a slot of the pool has no instance left, nor an overrun to count.
** Interrupts off. */
static BOOL SlotEnded(UINT32 slot)
{
  #ifdef ESCAPEMENT_BUDGET
     if (BudgetsUncounted >> slot & 1)
        return FALSE;
  #endif
  _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
  return !(_OSXh3edfRead(XH3EDF_EDFCFG) & XH3EDF_CFG_ACTIVE) &&
         !(Uncounted >> slot & 1);
} /* end of SlotEnded */


/* OSCreateTaskLive: Takes a slot of the pool, a free one or one deleted and ended, and
** arms it, its first arrival now; before the start or in f, the start arms it after f,
** at the arrival 0 of the others. The bounds of the timing are OSCreateTask's. */
void *OSCreateTaskLive(void task(void *), UINT16 periodCycles, INT32 periodOffset,
                       INT32 deadline, void *argument)
{
  UINT8 *live = NULL;
  UINT32 mstatus, i, slot;
  if (BadTiming(periodCycles,periodOffset,deadline))
     return NULL;
  #ifdef ESCAPEMENT_UMODE
     if ((UINTPTR)task & 1)   // a user task is OSCreateTask's
        return NULL;
  #endif
  #ifdef DEBUG_MODE
     if (_OSXh3edfCore() != 0)
        while (TRUE);  // COVERAGE-LINE: an assertion of DEBUG_MODE
  #endif
  mstatus = _OSMaskInterrupts();
  for (i = 0; i < ESCAPEMENT_LIVE_TASKS; i += 1) {
     if (LiveState[i] == LIVE_DELETED && SlotEnded(FIXED_SLOTS + i))
        LiveState[i] = LIVE_FREE;
     if (LiveState[i] == LIVE_FREE)
        break;
  }
  if (i < ESCAPEMENT_LIVE_TASKS) {
     slot = FIXED_SLOTS + i;
     live = &LiveState[i];
     _OSXh3edfTasks[slot].Entry = task;
     _OSXh3edfTasks[slot].Argument = argument;
     Period[slot] = (UINT32)periodCycles << 30 | (UINT32)periodOffset;
     Deadline[slot] = (UINT32)deadline;
     TaskOverruns[slot] = 0;
     #ifdef ESCAPEMENT_BUDGET
        ClearBudget(slot);
     #endif
     if (Started) {
        ArmSlot(slot,_OSXh3edfRead(XH3EDF_EDFTIME));
        *live = LIVE_ARMED;
     }
     else
        *live = LIVE_CREATE;
  }
  _OSRestoreInterrupts(mstatus);
  return live;
} /* end of OSCreateTaskLive */


/* OSDeleteTaskLive: Disarms the slot of a task released from the pool. */
BOOL OSDeleteTaskLive(void *task)
{
  BOOL deleted = FALSE;
  UINT32 mstatus, i;
  for (i = 0; i < ESCAPEMENT_LIVE_TASKS && task != &LiveState[i]; i += 1);
  if (i == ESCAPEMENT_LIVE_TASKS)
     return FALSE;
  #ifdef DEBUG_MODE
     if (_OSXh3edfCore() != 0)
        while (TRUE);  // COVERAGE-LINE: an assertion of DEBUG_MODE
  #endif
  mstatus = _OSMaskInterrupts();
  if (LiveState[i] == LIVE_ARMED) {
     _OSXh3edfWrite(XH3EDF_EDFSEL, FIXED_SLOTS + i);
     _OSXh3edfWrite(XH3EDF_EDFCFG, 0);
     LiveState[i] = LIVE_DELETED;
     deleted = TRUE;
  }
  _OSRestoreInterrupts(mstatus);
  return deleted;
} /* end of OSDeleteTaskLive */
#endif /* ESCAPEMENT_LIVE_TASKS */


/* ARRAY-BASED DEFINITION OF A WAITFREE FIFO QUEUE USED TO STORE EVENT-DRIVEN TASKS */
typedef struct FIFOQUEUE {
  UINTPTR *Q;              // Array of queued items
  void *PendingOp;         // Posted operation for the queue (dequeue or enqueue op.)
  UINT32 Head, Tail;       // Current head and tail indices
  UINT32 MaxIndex;         // Value of Head or Tail at wrap-around
  UINT8 QueueLength;       // Circular array queue size
} FIFOQUEUE;

typedef struct DEQUEUE_DESCRIPTOR {
  UINTPTR SlotPropose, SlotReturn;
  UINT32 HeadPropose, Head;
  volatile BOOL Done;
} DEQUEUE_DESCRIPTOR;

typedef struct ENQUEUE_DESCRIPTOR {
  UINTPTR SlotPropose, SlotReturn;
  UINTPTR Item;
  UINT32 TailPropose, Tail;
  volatile BOOL Done;
} ENQUEUE_DESCRIPTOR;

static UINT32 GetFIFOArrayMaxIndex(UINT16 queueSize);
static UINTPTR FIFODequeue(FIFOQUEUE *queue, UINTPTR signal);
static void FIFODequeueHelper(FIFOQUEUE *queue, UINTPTR signal, DEQUEUE_DESCRIPTOR *des);
static BOOL FIFOEnqueue(FIFOQUEUE *queue, UINTPTR signal, UINTPTR item);
static void FIFOEnqueueHelper(FIFOQUEUE *queue, ENQUEUE_DESCRIPTOR *des);
static void IncrementFifoQueueIndex(UINT32 *index, UINT32 oldValue, UINT32 moduloBase);


/* The FIFO queue of suspended tasks associated with an event may also contain a special
** marker called SIGNAL. When a task signals another but there is no waiting event-driven
** task at that moment, SIGNAL is inserted into the queue where the next enqueue takes
** place. The next event-driven task that becomes blocked (and enqueues itself) can then
** immediately restart a new instance of itself. */
#define SIGNAL 0xFFFFu

/* EnqueueEventTask: Adds an event-driven task TCB into a FIFO list of tasks that are
** suspended for a particular event. If the slot where the task is to be stored holds a
** SIGNAL marker, the queue was empty when the event occurred; the task is not inserted
** as it is already signaled.
** Parameters:
**   (1) (FIFOQUEUE *) event descriptor with the queue of suspended tasks;
**   (2) (ETCB *) TCB to enqueue.
** Returned value: (BOOL) TRUE if the caller is not queued and should be rescheduled.
**    Otherwise the task is added at the end of the event queue. */
#define EnqueueEventTask(eventQueue,etcb) FIFOEnqueue(eventQueue,SIGNAL,etcb)

/* DequeueEventTask: Returns the first task in the FIFO list of tasks that is suspended
** and waiting for a particular event. If no such task exists, the event is marked so
** that the next time that a task suspends itself in the FIFO list it catches the event.
** This function is called by the task that generated an event.
** Parameter: (FIFOQUEUE *) event to signal and holding suspended tasks for it.
** Returned value: (ETCB *) Suspended task to schedule or NULL if none exist. */
#define DequeueEventTask(eventQueue) (ETCB *)FIFODequeue(eventQueue,SIGNAL)


/* OSCreateEventDescriptor: Creates and returns a descriptor with all the needed informa-
** tion to block (suspend) and wake-up an event-driven task instance. The implementation
** requires a circular list that can be created and completed once the number of tasks
** that can be blocked is known. */
void *OSCreateEventDescriptor(void)
{
  FIFOQUEUE *eventQueue;
  if ((eventQueue = (FIFOQUEUE *)OSMalloc(sizeof(FIFOQUEUE))) != NULL) {
     eventQueue->Head = eventQueue->Tail = eventQueue->QueueLength = 0;
     eventQueue->Q = NULL;
     eventQueue->PendingOp = NULL;
  }
  return eventQueue;
} /* end of OSCreateEventDescriptor */


/* FUNCTIONS FOR EVENT-DRIVEN TASKS */
/* An event-driven task takes a slot of the unit, not armed: EDFREL releases it, the
** unit giving its deadline, its server's under EDF, and keeps one release that comes
** while the instance runs or waits for its deadline, which EDFDONE makes (docs/api.md,
** "On escapement-core's Hazard3"). Its record is what the event's queue holds; the
** start enqueues each. */
typedef struct ETCB {
  FIFOQUEUE *EventQueue;         // The event the task waits for
  struct ETCB *NextETCB;         // Link to the next created ETCB
  UINT32 Slot;                   // Its slot of the unit
} ETCB;
static ETCB EventTasks[XH3EDF_SLOTS];
static ETCB *SynchronousTaskList = NULL;

/* The event queues are built once the start has begun: from then on, no task joins one. */
static BOOL QueuesBuilt = FALSE;

/* OSCreateSynchronousTask: Like OSCreateTask() but applied to event-driven tasks: a slot
** whose relative deadline is the workload. The bounds are EscapementHard.c's. Once the
** start has built the event queues, f's turn included, a task cannot be created. Under
** ESCAPEMENT_FIRM the workload and the share are EscapementSoft.c's. */
#ifdef ESCAPEMENT_FIRM
BOOL OSCreateSynchronousTask(void task(void *), INT32 wcet, INT32 workLoad,
                             UINT8 aperiodicUtilization, void *event, void *arg)
#else
BOOL OSCreateSynchronousTask(void task(void *), INT32 workLoad, void *event, void *arg)
#endif
{
  ETCB *etcb;
  #if defined(ESCAPEMENT_FIRM) && \
      SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
     /* The workload is given, or wcet * 256 / utilization, without the overflow of the
     ** product; the share kept covers at least wcet / workload, rounded up to a 256th
     ** (EscapementSoft.c). */
     UINT8 utilization = AperiodicUtilization < aperiodicUtilization ?
                                              aperiodicUtilization : AperiodicUtilization;
     UINT16 needed;
     if (workLoad <= 0) {
        if (utilization == 0 || wcet <= 0 || wcet / utilization >= (0x40000000 >> 8))
           return FALSE;
        workLoad = wcet / utilization * 256 + wcet % utilization * 256 / utilization;
     }
     if (wcet > workLoad)
        return FALSE;
     for (needed = 0; wcet > needed * (workLoad >> 8) + ((needed * (workLoad & 0xFF)) >> 8);
          needed += 1);
     if (needed > 255)
        return FALSE;
     if (utilization < needed)
        utilization = (UINT8)needed;
  #elif defined(ESCAPEMENT_FIRM)
     (void)aperiodicUtilization;
  #endif
  #ifdef ESCAPEMENT_FIRM
     if (wcet < 0 || wcet > workLoad)
        return FALSE;
  #endif
  if (event == NULL || ((FIFOQUEUE *)event)->QueueLength == 0xFF ||
      workLoad <= 0 || workLoad >= 0x40000000)
     return FALSE;
  #ifdef ESCAPEMENT_UMODE
     if ((UINTPTR)task & 1)   // a user task is periodic
        return FALSE;
  #endif
  if (QueuesBuilt || Slots == FIXED_SLOTS)
     return FALSE;
  etcb = &EventTasks[Slots];
  etcb->EventQueue = (FIFOQUEUE *)event;
  etcb->EventQueue->QueueLength++;
  etcb->Slot = Slots;
  etcb->NextETCB = SynchronousTaskList;
  SynchronousTaskList = etcb;
  _OSXh3edfTasks[Slots].Entry = task;
  _OSXh3edfTasks[Slots].Argument = arg;
  Deadline[Slots] = (UINT32)workLoad;
  #ifdef ESCAPEMENT_FIRM
     Execution[Slots] = (UINT32)wcet;
     #if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
        AperiodicUtilization = utilization;
     #endif
  #endif
  #ifdef ESCAPEMENT_BUDGET
     ClearBudget(Slots);
  #endif
  Slots += 1;
  return TRUE;
} /* end of OSCreateSynchronousTask */


/* OSSuspendSynchronousTask: The very last instruction of an event-driven task, the slot
** on top of the unit's stack (OSGetTaskOverruns). Masked, the task enqueues itself on its
** event; a signal that found no task left the marker there, and the task releases its
** own slot, which the unit keeps until EDFDONE, as one that comes while it runs. No
** interrupt comes between the enqueue and the end, which is the port's: a signal of
** this core dequeues the task only once it has ended, and the other core signals none
** (OSScheduleSuspendedTask). */
void OSSuspendSynchronousTask(void)
{
  UINT32 slot;
  _OSDisableInterrupts();
  slot = _OSXh3edfRead(XH3EDF_EDFDONE) >> 8 & 15;
  if (EnqueueEventTask(EventTasks[slot].EventQueue,(UINTPTR)&EventTasks[slot]))
     _OSXh3edfWrite(XH3EDF_EDFREL, slot);
  _OSXh3edfEndTask();
} /* end of OSSuspendSynchronousTask */


/* OSScheduleSuspendedTask: Dequeues a task that waits for the event and releases its
** slot. The unit's registers are each core's: from core 1 the release would go to its
** unit, and the task be lost; DEBUG_MODE stops there. */
void OSScheduleSuspendedTask(void *eq)
{
  ETCB *etcb;
  #ifdef DEBUG_MODE
     if (_OSXh3edfCore() != 0)
        while (TRUE);  // COVERAGE-LINE: an assertion of DEBUG_MODE
  #endif
  if ((etcb = DequeueEventTask((FIFOQUEUE *)eq)) != NULL)
     _OSXh3edfWrite(XH3EDF_EDFREL, etcb->Slot);
} /* end of OSScheduleSuspendedTask */


/* BuildEventQueues: The FIFO array of tasks of each event, then each task enqueued on its
** event, as EscapementHard.c's start does. FALSE when the memory runs out. */
static BOOL BuildEventQueues(void)
{
  ETCB *etcb;
  FIFOQUEUE *eq;
  UINT8 i;
  QueuesBuilt = TRUE;
  for (etcb = SynchronousTaskList; etcb != NULL; etcb = etcb->NextETCB) {
     if (etcb->EventQueue->Q == NULL) {
        eq = etcb->EventQueue;
        if ((eq->Q = (UINTPTR *)OSMalloc(eq->QueueLength*sizeof(UINTPTR))) == NULL)
           return FALSE;
        for (i = 0; i < eq->QueueLength; i += 1)
           eq->Q[i] = NULL;
        eq->MaxIndex = GetFIFOArrayMaxIndex(eq->QueueLength);
     }
     EnqueueEventTask(etcb->EventQueue,(UINTPTR)etcb);
  }
  return TRUE;
} /* end of BuildEventQueues */


#ifdef ESCAPEMENT_FIRM
/* THE OPTIONAL INSTANCES. The sums count in ticks, MOST_WORK or more being too much. */
#define MOST_WORK 0x3FFFFFFFu

/* Mandatory: Of the next n arrivals of a slot, those mandatory, EDFMK read: the floor of
** (accumulator + n * m) / k, without the overflow of the product. */
static UINT32 Mandatory(UINT32 firm, UINT32 n)
{
  UINT32 m = firm & 255, k = firm >> 8 & 255, acc = firm >> 16 & 255;
  return n / k * m + (acc + n % k * m) / k;
} /* end of Mandatory */

/* MandatoryWork: The work of a periodic slot's mandatory instances released before the
** deadline, each cut at it. */
static UINT32 MandatoryWork(UINT32 slot, UINT32 deadline)
{
  UINT32 arrival, firm, n, count, tail, wcet = Execution[slot];
  INT32 left;
  _OSDisableInterrupts();
  _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
  /* An arrival moves both the next one and the accumulator, on the unit between two
  ** reads too. */
  do {
     arrival = _OSXh3edfRead(XH3EDF_EDFARR);
     firm = _OSXh3edfRead(XH3EDF_EDFMK);
  } while (arrival != _OSXh3edfRead(XH3EDF_EDFARR));
  _OSEnableInterrupts();
  left = (INT32)(deadline - arrival);
  if (left <= 0 || wcet == 0)
     return 0;
  n = ((UINT32)left - 1) / Period[slot] + 1;
  count = Mandatory(firm,n);
  if (count > MOST_WORK / wcet)
     return MOST_WORK;
  tail = (UINT32)left - (n - 1) * Period[slot];
  if (tail < wcet && count != Mandatory(firm,n - 1))
     return (count - 1) * wcet + tail;
  return count * wcet;
} /* end of MandatoryWork */

#if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
/* EventWork: The work, added to that given, of the event-driven tasks, each released now
** and then once a deadline. Those of a later deadline than the instance tested count too:
** put off by it, one would put off a mandatory task of a later deadline still. All the
** work released before the deadline then ends before it, and nothing after it is put off.
** Their last deadline may put the first release off, but is not read: 2^31 ticks old, it
** would pass for one to come. */
static UINT32 EventWork(UINT32 deadline, UINT32 work)
{
  UINT32 s, now = _OSXh3edfRead(XH3EDF_EDFTIME);
  INT32 left = (INT32)(deadline - now);
  for (s = 0; s < Slots && work < MOST_WORK && left > 0; s++) {
     UINT32 wcet = Execution[s], count;
     if (EventTasks[s].EventQueue == NULL || wcet == 0)
        continue;
     count = ((UINT32)left - 1) / Deadline[s] + 1;
     work = count > MOST_WORK / wcet ? MOST_WORK : work + count * wcet;
  }
  return work;
} /* end of EventWork */
#endif

/* _OSXh3edfAdmit: Called by the port's handler of the unit's last line, interrupts on,
** and returns with them off. It tests the instance waiting that the scheduler would run
** first, as IsTaskSchedulable of EscapementSoft.c: its execution, the mandatory work
** released before its deadline and the event-driven tasks' must end before it. The line
** is below all others: a task that preempts the test is in the time, read last. The unit
** refuses the admission if another instance has come in its place, or while a slot is
** ready, whose arrival the sums may not hold: the line then calls this again. */
void _OSXh3edfAdmit(void)
{
  UINT32 s, slot = XH3EDF_SLOTS, waiting, work, deadline = 0, now;
  INT32 left;
  UINT8 instance;
  /* The choice, then the count of its instance, interrupts on but for each pair of a
  ** slot and its deadline: a mandatory task that arrives does not wait for them. */
  waiting = _OSXh3edfRead(XH3EDF_EDFOPT) & XH3EDF_OPT_WAITING;
  for (s = 0; s < Slots; s++)
     if (waiting >> s & 1) {
        _OSDisableInterrupts();
        _OSXh3edfWrite(XH3EDF_EDFSEL, s);
        now = _OSXh3edfRead(XH3EDF_EDFABS);
        _OSEnableInterrupts();
        #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
           if (slot == XH3EDF_SLOTS || Deadline[s] < Deadline[slot]) {
        #else
           if (slot == XH3EDF_SLOTS || (INT32)(now - deadline) < 0) {
        #endif
              slot = s;
              deadline = now;
           }
     }
  if (slot == XH3EDF_SLOTS) {
     _OSDisableInterrupts();
     return;   // the line fell after it was seen
  }
  instance = InstanceAt(slot,deadline - Deadline[slot]);
  /* The trial opened, then the deadline read again: before, it could be that of an
  ** instance replaced since. If that one was, or another slot waits since, the choice and
  ** the count are made again: the line stays up. */
  _OSDisableInterrupts();
  _OSXh3edfWrite(XH3EDF_EDFOPT, XH3EDF_OPT_TRY | slot);
  _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
  if (_OSXh3edfRead(XH3EDF_EDFABS) != deadline ||
      (_OSXh3edfRead(XH3EDF_EDFOPT) & XH3EDF_OPT_WAITING) != waiting)
     return;
  TrackedArrival[slot] = deadline - Deadline[slot];
  TrackedInstance[slot] = instance;
  _OSEnableInterrupts();
  work = Execution[slot];
  for (s = 0; s < Slots && work < MOST_WORK; s++)
     if (s != slot && EventTasks[s].EventQueue == NULL)
        work += MandatoryWork(s,deadline);
  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     work = EventWork(deadline,work);
  #endif
  /* No division from here on: a mandatory task that arrives waits. */
  _OSDisableInterrupts();
  now = _OSXh3edfRead(XH3EDF_EDFTIME);
  left = (INT32)(deadline - now) - FIRM_MARGIN - (INT32)work;
  #if SCHEDULER_REAL_TIME_MODE != DEADLINE_MONOTONIC_SCHEDULING
     /* The server takes its share of the work left after its last deadline: EscapementSoft
     ** adds rest * share / (256 - share), which must be less than what is left. */
     if (AperiodicUtilization > 0 && left > 0) {
        INT32 rest = (INT32)(work - (_OSXh3edfRead(XH3EDF_EDFSRV) - now));
        if (rest > 0 && (unsigned long long)(UINT32)rest * AperiodicUtilization >=
                        (unsigned long long)(UINT32)left * (256u - AperiodicUtilization))
           left = 0;
     }
  #endif
  if (work < MOST_WORK && left > 0)
     _OSXh3edfWrite(XH3EDF_EDFOPT, XH3EDF_OPT_ADMIT | slot);
  else
     _OSXh3edfWrite(XH3EDF_EDFOPT, XH3EDF_OPT_DROP | slot);
} /* end of _OSXh3edfAdmit */
#endif /* ESCAPEMENT_FIRM */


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


/* DeadlineMonotonic: Gives the unit deadline-monotonic priorities, its time stopped.
** FALSE on a unit built without them (EDF_DM 0), whose bit reads 0: it would schedule
** by EDF. */
#if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
static BOOL DeadlineMonotonic(void)
{
  _OSXh3edfWrite(XH3EDF_EDFCTRL, XH3EDF_CTRL_DM);
  return _OSXh3edfRead(XH3EDF_EDFCTRL) == XH3EDF_CTRL_DM;
} /* end of DeadlineMonotonic */
#endif


/* OSStartMultitasking: The unit releases a slot whose arrival has come whether its time
** runs or not, and a second arrival counts an overrun: so f runs with the time stopped
** at 0 and nothing armed, the periodic tasks' slots are armed after it, and the time
** then starts, the first releases waiting for the interrupts to be unmasked. The
** event-driven slots are never armed: their deadlines are written before
** f, which may signal, and EDFREL alone releases them. The enable and the time are
** written whatever an image before this one left in them, every slot of the unit
** disarmed before the time is, and the periodic ones of the tasks, f's among them,
** armed after. The overruns are cleared once no arrival can set one, the time stopped
** and no slot armed: one that image's slots set would be counted as the interrupts are
** unmasked. An instance that image released and did not end stays, no write ending it;
** so do an event-driven release it left waiting or kept and a deadline it left to come,
** which no write clears either: a first EDFREL would wait for that deadline, up to 2^31
** ticks with the time restarted at 0, or a release come with no signal run a task its
** queue still holds. That, and the rest of the unit, its stack of tasks claimed and,
** without ESCAPEMENT_LEAD, EDFLEAD, is taken as its reset leaves it. So are the
** budgets, and _OSXh3edfOverrun clears the overruns of one left; under
** ESCAPEMENT_BUDGET the creations have cleared those of the tasks' slots, f may give
** others, and it counts their overruns and tells them to the hook. Returns FALSE when
** the unit's slots are not the kernel's, when it lacks the deadline-monotonic
** priorities of the scheduler, when the core has no windows of registers under
** ESCAPEMENT_WINDOWS or when the memory runs out for the events' queues; never returns
** otherwise. */
BOOL OSStartMultitasking(void (*f)(void *), void *arg)
{
  UINT32 slot;
  _OSDisableInterrupts();
  #if SCHEDULER_REAL_TIME_MODE == DEADLINE_MONOTONIC_SCHEDULING
     if (!DeadlineMonotonic())
        return FALSE;
  #endif
  if (!SlotsMatch() || !BuildEventQueues())
     return FALSE;
  #ifdef ESCAPEMENT_WINDOWS
     if (!_OSXh3edfWindows())
        return FALSE;
  #endif
  /* Timer events take TIMER0's tick (Escapement_TimerEvent.c), the unit's time aside. */
  _OSInitializeTimer();
  _OSXh3edfInitialize();
  /* The scheduler's mode from here on: a release takes the order it finds, and f may
  ** signal. */
  _OSXh3edfWrite(XH3EDF_EDFCTRL, SLOTS_ORDER & XH3EDF_CTRL_DM);
  for (slot = 0; slot < XH3EDF_SLOTS; slot++) {   /* f may create tasks: all of them */
     _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
     _OSXh3edfWrite(XH3EDF_EDFCFG, 0);
  }
  _OSXh3edfWrite(XH3EDF_EDFTIME, 0);
  _OSXh3edfWrite(XH3EDF_EDFOVR, 0xFFFFFFFFu);
  #ifdef ESCAPEMENT_LEAD
     _OSXh3edfWrite(XH3EDF_EDFLEAD, ESCAPEMENT_LEAD);
  #endif
  /* The event-driven slots' deadlines before f, which may signal an event: EDFREL
  ** releases a slot with the time stopped, its line waiting for the interrupts to be
  ** unmasked. */
  for (slot = 0; slot < Slots; slot++)
     if (EventTasks[slot].EventQueue != NULL) {
        _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
        _OSXh3edfWrite(XH3EDF_EDFDL, Deadline[slot]);
     }
  if (f != NULL) f(arg);
  Started = TRUE;
  for (slot = 0; slot < Slots; slot++) {
     if (EventTasks[slot].EventQueue != NULL)
        continue;
     _OSXh3edfWrite(XH3EDF_EDFSEL, slot);
     _OSXh3edfWrite(XH3EDF_EDFPER, Period[slot]);
     _OSXh3edfWrite(XH3EDF_EDFDL, Deadline[slot]);
     #ifdef ESCAPEMENT_FIRM
        _OSXh3edfWrite(XH3EDF_EDFMK, Firm[slot]);
        _OSXh3edfWrite(XH3EDF_EDFARR, FirstArrival[slot]);
     #else
        _OSXh3edfWrite(XH3EDF_EDFARR, 0);
     #endif
     _OSXh3edfWrite(XH3EDF_EDFCFG, XH3EDF_CFG_PERIODIC);
  }
  #ifdef ESCAPEMENT_LIVE_TASKS
     for (slot = 0; slot < ESCAPEMENT_LIVE_TASKS; slot++)
        if (LiveState[slot] == LIVE_CREATE) {
           ArmSlot(FIXED_SLOTS + slot,0);
           LiveState[slot] = LIVE_ARMED;
        }
  #endif
  #ifdef ESCAPEMENT_UMODE
     _OSXh3edfWrite(XH3EDF_EDFCTRL, (UINT32)(XH3EDF_TICK_CYCLES - 1) << 16 |
                    XH3EDF_CTRL_USER | SLOTS_ORDER | XH3EDF_CTRL_ENABLE);
  #else
     _OSXh3edfWrite(XH3EDF_EDFCTRL, (UINT32)(XH3EDF_TICK_CYCLES - 1) << 16 |
                    SLOTS_ORDER | XH3EDF_CTRL_ENABLE);
  #endif
  _OSEnableInterrupts();
  _OSXh3edfIdle();
  return FALSE;
} /* end of OSStartMultitasking */

/* WAITFREE FIFO QUEUE IMPLEMENTATION THAT IS USED INTERNALLY */
/* Addresses in a waitfree or non-blocking algorithm can also contain a marker so that an
** atomic operation can be done. The following define macros to test, insert and remove a
** marker. Note that these macros could have been defined as in-line functions but macros
** are as simple.
** On Cortex-M the marker is the most significant bit (MARKEDBIT, Escapement_CortexMx.h):
** every marked address must lie below 0x80000000, as RAM does. */

/* IsMarkedReference: Determines whether an address is marked.
** Parameter: Address to test.
** Returned value: Non-zero for TRUE and 0 for FALSE. */
#define IsMarkedReference(node) ((UINTPTR)node & MARKEDBIT)

/* GetMarkedReference: Inserts a marker into an address and returns it.
** Parameter: Address to mark.
** Returned value: Marked address. */
#define GetMarkedReference(node) (UINTPTR)((UINTPTR)node | MARKEDBIT)

/* GetUnmarkedReference: Returns a valid address from a marked one. When using an address
** that can be marked, it is necessary to first remove the marker before referring to
** that address.
** Parameter: An address, usually a node in some data structure.
** Returned value: (UINTPTR) a valid address. */
#define GetUnmarkedReference(node) (UINTPTR)((UINTPTR)node & UNMARKEDBIT)


/* GetFIFOArrayMaxIndex: Returns the value at which Head and Tail wrap around: the smallest
** multiple of the array size S not below 0xFFFFFFFF - S. Being a multiple of S keeps
** index % S continuous across the wrap, and 0xFFFFFFFF itself is never reached: it marks
** an index not yet read in the operation descriptors (FIFODequeue, FIFOEnqueue). The
** indices have 32 bits: an operation completed by the one preempting it may still move
** an index it read before, if that index has come back to the same value meanwhile.
** With 16 bits, 65,000 operations during one preemption brought it back, and the queue
** lost an item (test/host, test_ipc, 2026-09-25); with 32, it takes 2^32. */
UINT32 GetFIFOArrayMaxIndex(UINT16 queueSize)
{
  UINT32 tmp, maxIndex = 0xFFFFFFFFu - queueSize;
  if ((tmp = maxIndex % queueSize) != 0)
     maxIndex += queueSize - tmp;
  return maxIndex;
} /* end of GetFIFOArrayMaxIndex */


/* FIFODequeue: Returns and dequeues the first item of a FIFO queue. If there is no such
** item, i.e. the queue is empty at the time of the call, and the signal marker (used to
** implement event queues) is passed as parameter, the marker is inserted into the array
** entry that will be read by the next enqueue operation.
** Parameters:
**   (1) (FIFOQUEUE *) array-based queue descriptor;
**   (2) (UINTPTR) signal marker: can be NULL or SIGNAL.
** Return value: (UINTPTR) the oldest enqueued item or NULL if none exist. */
UINTPTR FIFODequeue(FIFOQUEUE *queue, UINTPTR signal)
{
  DEQUEUE_DESCRIPTOR des;
  void *op;
  if (queue == NULL || queue->Q == NULL) // Test if fifo is initialized
     return NULL;
  /* Initialize the fields of the descriptor to uninitialized markers. */
  des.HeadPropose = des.Head = 0xFFFFFFFFu;
  /* The descriptor points to itself: cppcheck takes the address of a structure whose
  ** other fields are set on the lines around for a read of them. */
  // cppcheck-suppress uninitvar
  des.SlotPropose = des.SlotReturn = (UINTPTR)&des;
  des.Done = FALSE;
  /* Complete the pending operation before the current dequeue. */
  if ((op = queue->PendingOp) != NULL) { // Is an operation pending?
     if (IsMarkedReference(op))          // Is pending operation a dequeue?
        FIFODequeueHelper(queue,signal,(DEQUEUE_DESCRIPTOR *)GetUnmarkedReference(op));
     else
        FIFOEnqueueHelper(queue,(ENQUEUE_DESCRIPTOR *)op);
  }
  /* Post current dequeue operation and do it: an interrupt that helps it must find the
  ** descriptor written, and the queue is read only once the operation is posted. */
  CompilerBarrier();
  queue->PendingOp = (void *)GetMarkedReference(&des);
  CompilerBarrier();
  FIFODequeueHelper(queue,signal,&des);  // Do the operation
  CompilerBarrier();
  queue->PendingOp = NULL;               // Assert that no other task does this operation
  if (des.SlotReturn == (UINTPTR)SIGNAL) // Was there already a signal?
     return NULL;                        // Do not return the signal
  else
     return des.SlotReturn;              // Returns NULL or the dequeued item
} /* end of FIFODequeue */


/* FIFODequeueHelper: Performs a pending dequeue on the FIFO array. If there is no item
** to dequeue, a special marker (SIGNAL) can be inserted into the slot pointed by Tail
** (=Head) so that the next posted enqueue operation receives the signal and does not add
** the item it would otherwise enqueue. This feature is used in conjunction with events
** so that a dequeue operation posts an event or dequeues the blocked task waiting for
** the event.
** Parameters:
**   (1) (FIFOQUEUE *) array-based queue descriptor;
**   (2) (UINTPTR) signal marker: can be NULL or SIGNAL;
**   (3) (DEQUEUE_DESCRIPTOR *) parameters of pending dequeue operation.
** Return value: None, but the result of the operation is stored in field SlotReturn. */
void FIFODequeueHelper(FIFOQUEUE *queue, UINTPTR signal, DEQUEUE_DESCRIPTOR *des)
{
  UINT16 h;
  UINTPTR slot;
  if (des->HeadPropose == 0xFFFFFFFFu)
     des->HeadPropose = queue->Head;
  if (des->Head == 0xFFFFFFFFu)
     des->Head = des->HeadPropose;
  h = des->Head % queue->QueueLength;
  if (des->SlotPropose == (UINTPTR)des)
     des->SlotPropose = queue->Q[h];
  if (des->SlotReturn == (UINTPTR)des)
     des->SlotReturn = des->SlotPropose;
  if (des->SlotReturn != signal)
     while (TRUE) {
        slot = OSUINTPTR_LL(&queue->Q[h]);
        if (des->Done)
           break;
        else if (slot == SIGNAL) {
           /* The signal this dequeue left: mark it done, or a helper coming later, once
           ** an enqueue has taken the signal, would leave a second one
           ** (test/model/fifo.py). */
           /* COVERAGE-OFF: a helper finding its work done takes two nested interrupts,
           ** which the host never makes; test/model/fifo.py explores them */
           des->Done = TRUE;
           break;
        }  /* COVERAGE-ON */
        else if (slot == NULL)
           if (des->SlotReturn == NULL) {
              if (OSUINTPTR_SC(&queue->Q[h],SIGNAL)) {
                 des->Done = TRUE;
                 break;
              }
           }
           else {
              IncrementFifoQueueIndex(&queue->Head,des->Head,queue->MaxIndex);
              des->Done = TRUE;
              break;
           }
        else if (OSUINTPTR_SC(&queue->Q[h],NULL)) {
           IncrementFifoQueueIndex(&queue->Head,des->Head,queue->MaxIndex);
           des->Done = TRUE;
           break;
        }
     }
} /* end of FIFODequeueHelper */


/* FIFOEnqueue: Inserts an item into a FIFO array-based queue. If the array entry holds
** the optional SIGNAL marker, the queue was empty when a dequeue operation occurred and
** the item is not inserted into the queue. This feature is used together with events so
** that a task is not inserted into an event queue when it is already signaled.
** Parameters:
**   (1) (FIFOQUEUE *) array-based queue descriptor;
**   (2) (UINTPTR) signal marker: can be NULL or SIGNAL;
**   (3) (UINTPTR) item to enqueue.
** Returned value: (BOOL) TRUE when the tail slot held the marker passed as parameter:
**    with SIGNAL, the queue held a signal and the item was not inserted; with NULL, the
**    slot was free and the item was inserted. FALSE otherwise: with SIGNAL, the item was
**    inserted; with NULL, the queue was full. */
BOOL FIFOEnqueue(FIFOQUEUE *queue, UINTPTR signal, UINTPTR item)
{
  ENQUEUE_DESCRIPTOR des;
  void *op;
  /* Initialize all fields with uninitialized markers and insert the item to enqueue. */
  des.TailPropose = des.Tail = 0xFFFFFFFFu;
  /* The descriptor points to itself: cppcheck takes the address of a structure whose
  ** other fields are set on the lines around for a read of them. */
  // cppcheck-suppress uninitvar
  des.SlotPropose = des.SlotReturn = (UINTPTR)&des;
  des.Item = item;
  des.Done = FALSE;
  /* Finish all pending operations before enqueueing the item. */
  if ((op = queue->PendingOp) != NULL) { // Is there any pending operations?
     if (IsMarkedReference(op))          // Is pending operation a dequeue?
        FIFODequeueHelper(queue,signal,(DEQUEUE_DESCRIPTOR *)GetUnmarkedReference(op));
     else
        FIFOEnqueueHelper(queue,(ENQUEUE_DESCRIPTOR *)op);
  }
  /* Post and do this enqueue operation, as FIFODequeue does. */
  CompilerBarrier();
  queue->PendingOp = &des;
  CompilerBarrier();
  FIFOEnqueueHelper(queue,&des);
  CompilerBarrier();
  queue->PendingOp = NULL;           // Assert that no other task does this operation
  return des.SlotReturn == signal;   // Extract the value to return.
} /* end of FIFOEnqueue */


/* FIFOEnqueueHelper: Performs a pending enqueue in the array-based FIFO queue.
** Parameters:
**   (1) (FIFOQUEUE *) array-based queue descriptor;
**   (2) (ENQUEUE_DESCRIPTOR *) parameters of pending enqueue operation.
** Return value: None, but the result of the operation is stored in field SlotReturn. */
void FIFOEnqueueHelper(FIFOQUEUE *queue, ENQUEUE_DESCRIPTOR *des)
{
  UINT16 t;
  UINTPTR slot;
  if (des->TailPropose == 0xFFFFFFFFu)
     des->TailPropose = queue->Tail;
  if (des->Tail == 0xFFFFFFFFu)
     des->Tail = des->TailPropose;
  t = des->Tail % queue->QueueLength;
  if (des->SlotPropose == (UINTPTR)des)
     des->SlotPropose = queue->Q[t];
  if (des->SlotReturn == (UINTPTR)des)
     des->SlotReturn = des->SlotPropose;
  if (des->SlotReturn == NULL || des->SlotReturn == SIGNAL)
     while (TRUE) {
        slot = OSUINTPTR_LL(&queue->Q[t]);
        if (des->Done)
           break;
        else if (slot == SIGNAL) {
           if (OSUINTPTR_SC(&queue->Q[t],NULL)) {
              des->Done = TRUE;
              break;
           }
        }
        else if (slot == NULL) {
           if (des->SlotReturn == SIGNAL) {
              /* COVERAGE-OFF: as in FIFODequeueHelper, two nested interrupts */
              des->Done = TRUE;
              break;
           }  /* COVERAGE-ON */
           else if (OSUINTPTR_SC(&queue->Q[t],des->Item)) {
              IncrementFifoQueueIndex(&queue->Tail,des->Tail,queue->MaxIndex);
              des->Done = TRUE;
              break;
           }
        }
        else {
           IncrementFifoQueueIndex(&queue->Tail,des->Tail,queue->MaxIndex);
           des->Done = TRUE;
           break;
        }
     }
} /* end of FIFOEnqueueHelper */


/* IncrementFifoQueueIndex: Increments an index (Head or Tail) of a circular array-based
** FIFO queue.
** Parameters:
**   (1) (UINT32 *) address of the index to increment;
**   (2) (UINT32) current value of the index;
**   (3) (UINT32) value whereby the index wraps-around. */
void IncrementFifoQueueIndex(UINT32 *index, UINT32 oldValue, UINT32 moduloBase)
{
  UINT32 tmp = oldValue + 1;
  if (tmp == moduloBase)
     tmp = 0;
  while (OSUINT32_LL(index) == oldValue)
     if (OSUINT32_SC(index,tmp))
        break;
} /* end of IncrementFifoQueueIndex */


/* USER CONCURRENT FIFO QUEUE IMPLEMENTATION BASED ON THE INTERNAL WAITFREE QUEUE AND
** THAT CAN BE USED FOR INTER-TASK COMMUNICATIONS */
typedef struct NODE {      // User nodes stored into the FIFO queue
  UINT16 size;             // Encapsulated useful size of the node
  UINTPTR info;            // Starting field of the node's content
} NODE;
/* The application's part of a node starts at info, which the compiler aligns for a
** pointer: a word written there whole must not fault, as an unaligned one does on the
** Cortex-M0+. */
#define NODE_INFO_OFFSET __builtin_offsetof(NODE,info)

/* Its first fields are those of FIFOQUEUE, in the same order: OSEnqueueFIFO and
** OSDequeueFIFO hand it to FIFOEnqueue and FIFODequeue as one. */
typedef struct BUFFER_DESCRIPTOR_FIFO {
  NODE **Q;                // Array of queued items
  void *PendingOp;         // Posted operation for the queue (dequeue or enqueue op.)
  UINT32 Head, Tail;       // Current head and tail indices
  UINT32 MaxIndex;         // Value of Head or Tail at wrap-around
  UINT8 QueueLength;       // Circular array queue size
  FIFOQUEUE *FreeList;     // List of free blocks
} BUFFER_DESCRIPTOR_FIFO;


/* OSInitFIFOQueue: Creates a circular array-based FIFO queue that can be used for inter-
** task communication by the application. This function creates a FIFO descriptor with an
** initialized empty queue along with its initial pool of free buffers. */
void *OSInitFIFOQueue(UINT8 maxNodes, UINT8 maxNodeSize)
{
  UINT8 i;
  BUFFER_DESCRIPTOR_FIFO *desc;
  /* Initialize FIFO; a queue of no node would take every index modulo 0 */
  if (maxNodes == 0 ||
      (desc = (BUFFER_DESCRIPTOR_FIFO *)OSMalloc(sizeof(BUFFER_DESCRIPTOR_FIFO))) == NULL)
     return NULL;
  desc->Head = desc->Tail = 0;
  desc->QueueLength = maxNodes;
  desc->MaxIndex = GetFIFOArrayMaxIndex(maxNodes);
  desc->PendingOp = NULL;
  if ((desc->Q = (NODE **)OSMalloc(maxNodes * sizeof(NODE *))) == NULL)
     return NULL;
  for (i = 0; i < maxNodes; i++)
     desc->Q[i] = NULL;
  /* Create blocks and initialize the free list */
  if ((desc->FreeList = (FIFOQUEUE *)OSCreateEventDescriptor()) == NULL)
     return NULL;
  desc->FreeList->QueueLength = maxNodes;
  desc->FreeList->MaxIndex = GetFIFOArrayMaxIndex(maxNodes);
  if ((desc->FreeList->Q = (UINTPTR *)OSMalloc(maxNodes * sizeof(NODE *))) == NULL)
     return NULL;
  for (i = 0; i < maxNodes; i++)
     if ((desc->FreeList->Q[i] = (UINTPTR)OSMalloc(NODE_INFO_OFFSET + maxNodeSize)) == NULL)
        return NULL;
  return (void *)desc;
} /* OSInitFIFOQueue */


/* OSEnqueueFIFO: Inserts a node into a FIFO queue. The size parameter (user input) is
** stored into the node so that it can be transferred to the dequeuer task. */
BOOL OSEnqueueFIFO(void *queue, void *node, UINT16 size)
{
  NODE *tmpNode = (NODE *)(((UINTPTR)node) - NODE_INFO_OFFSET);
  tmpNode->size = size;
  return FIFOEnqueue((FIFOQUEUE *)queue,NULL,(UINTPTR)tmpNode);
} /* end of OSEnqueueFIFO */


/* OSDequeueFIFO: Retrieves a node from the FIFO queue. The size parameter (an output
** parameter) receives the value that was stored by the enqueue function. */
void *OSDequeueFIFO(void *queue, UINT16 *size)
{
  NODE *node;
  if ((node = (NODE *)FIFODequeue((FIFOQUEUE *)queue,NULL)) != NULL) {
     *size = node->size;
     node = (NODE *)&node->info;
  }
  return node;
} /* end of OSDequeueFIFO */


/* OSGetFreeNodeFIFO: Returns a node from the free pool of a FIFO queue. */
void *OSGetFreeNodeFIFO(void *descriptor)
{
  NODE *tmp = (NODE *)FIFODequeue(((BUFFER_DESCRIPTOR_FIFO *)descriptor)->FreeList,NULL);
  if (tmp == NULL)
     return NULL;
  else
     return &tmp->info;
} /* end of OSGetFreeNodeFIFO */


/* OSReleaseNodeFIFO: Inserts a node into the free pool of nodes associated with a FIFO
** queue. */
void OSReleaseNodeFIFO(void *descriptor, void *node)
{
  node = (void *)((UINTPTR)node - NODE_INFO_OFFSET);
  FIFOEnqueue(((BUFFER_DESCRIPTOR_FIFO *)descriptor)->FreeList,NULL,(UINTPTR)node);
} /* end OSReleaseNodeFIFO */


/* 3 and 4 SLOT BUFFER IMPLEMENTATIONS USED TO COMMUNICATE A WAITFREE VARIABLE THAT IS
** READ ACCORDING TO A LIFO POLICY. */
typedef struct {      // Defines one slot that can be used with either slot schemes
  UINT8 *Data;        // buffer that holds a data
  UINT8 BufferItems;  // number of bytes currently used in the buffer
  UINT32 Sequence;    // number of the slot among those written, from 1
} BUFFER_DATA;

typedef struct {              // 4-slotted buffer descriptor
  BUFFER_DATA *CurrentWriter; // current writer task's slot
  BUFFER_DATA Slot[2][2];     // slots used by the writer and reader tasks
  BOOL Reading, Latest;       // 4-slot selection specifics
  BOOL CurrentWriterPair, CurrentWriterIndex, Index[2];
} BUFFER_4_SLOT;

typedef struct {              // 3-slotted buffer descriptor
  BUFFER_DATA *CurrentWriter; // current writer task's slot
  BUFFER_DATA Slot[3];        // slots used by the writer and reader tasks
  UINT8 Reading, Latest;      // 3-slot selection specifics
  UINT8 CurrentWriterIndex;   // current slot index being filled by the writer task
} BUFFER_3_SLOT;

/* General structure suitable for both 3- or 4-slot reader-writer protocols. This struc-
** ture can also be used by an interrupt handler defining the I/O buffers */
typedef struct {
  void *Buffer;               // 3- or 4-slot mechanism descriptor
  UINT8 BufferSize;           // number of bytes composing a full data item
  UINT8 Status;               // one of {BUFFER_INIT,BUFFER_UNREAD}
  UINT8 BufferSlotType;       // one of {OS_BUFFER_TYPE_3_SLOT,OS_BUFFER_TYPE_4_SLOT}
  void *EventQueue;           // optional event associated with the buffer
  UINT32 Written;             // slots written so far, by the one writer
  UINT32 LastRead;            // Sequence of the slot last read with OS_READ_ONLY_ONCE
} BUFFER_DESCRIPTOR;

/* Internal slot-buffer function prototypes */
static BUFFER_DATA *GetReadyBuffer3Slot(BUFFER_DESCRIPTOR *descriptor);
static BUFFER_DATA *GetReadyBuffer4Slot(BUFFER_DESCRIPTOR *descriptor);


/* 3 or 4 Slot-buffer states:
** BUFFER_INIT indicates an unfilled buffer. This is the initial state of the buffer and
** its sole purpose is to distinguish an unfilled buffer from one holding a slot to read.
** It can no longer be re-entered once exited.
** BUFFER_UNREAD indicates that a full slot has been handed over to the reader.
** Whether that slot is new to a reader taking each slot once is told by its Sequence:
** a status set apart from the slot cannot tell which slot it speaks of. Set before the
** slot is handed over, a reader preempting the writer in between took the slot it had
** read as new and the new one then counted as read; set after, it took the new slot
** early, the status still saying unread from the slot before, and again once the
** writer had said it unread (SoakPico). */
#define BUFFER_INIT   0x1
#define BUFFER_UNREAD 0x2


/* OSInitBuffer: Creates a 3- or 4-slot buffer that can be used for I/Os and inter-task
** communications. Note that the scheme only applies to a single writer/reader task pair.
** Parameters:
**   (1) (UINT8) required buffer size;
**   (2) (UINT8) buffer slot type: this can either be OS_BUFFER_TYPE_3_SLOT or
**               OS_BUFFER_TYPE_4_SLOT;
**   (3) (void *) an optional event queue, which when specified can be used to signal a
**                task.
** Returned value: (void *) On success, the function returns a descriptor holding all
** state and buffer information that can be used for a device or for task communications.
** On memory allocation failure, the function returns NULL. */
void *OSInitBuffer(UINT8 bufferSize, UINT8 bufferSlotType, void *eventQueue)
{
  UINT8 i;
  BUFFER_DESCRIPTOR *descriptor;
  BUFFER_4_SLOT *buffer4;
  BUFFER_3_SLOT *buffer3;
  if ((bufferSlotType != OS_BUFFER_TYPE_4_SLOT && bufferSlotType != OS_BUFFER_TYPE_3_SLOT) ||
      (descriptor = (BUFFER_DESCRIPTOR *)OSMalloc(sizeof(BUFFER_DESCRIPTOR))) == NULL)
     return NULL;
  descriptor->Status = BUFFER_INIT;
  descriptor->Written = descriptor->LastRead = 0;
  descriptor->BufferSize = bufferSize;
  descriptor->BufferSlotType = bufferSlotType;
  descriptor->EventQueue = eventQueue;
  switch (bufferSlotType) {
     case OS_BUFFER_TYPE_4_SLOT:
        if ((descriptor->Buffer = OSMalloc(sizeof(BUFFER_4_SLOT))) == NULL)
           return NULL;
        buffer4 = (BUFFER_4_SLOT *)descriptor->Buffer;
        buffer4->Reading = 0;  buffer4->Latest = 0;
        /* OSMalloc does not clear what it hands out: an index read before the writer
        ** set it would name a slot outside the buffer. */
        buffer4->Index[0] = buffer4->Index[1] = 0;
        buffer4->CurrentWriterPair = 1;
        buffer4->CurrentWriterIndex = !(buffer4->Index[1]);
        buffer4->CurrentWriter = &buffer4->Slot[1][buffer4->CurrentWriterIndex];
        for (i = 0; i < 2; i++)  // Allocate the buffer of each slot
           for (bufferSize = 0; bufferSize < 2; bufferSize++) {
              buffer4->Slot[i][bufferSize].BufferItems = 0;
              buffer4->Slot[i][bufferSize].Sequence = 0;
              if ((buffer4->Slot[i][bufferSize].Data = (UINT8 *)OSMalloc(descriptor->BufferSize)) == NULL)
                 return NULL;
           }
        break;
     case OS_BUFFER_TYPE_3_SLOT:
        if ((descriptor->Buffer = OSMalloc(sizeof(BUFFER_3_SLOT))) == NULL)
           return NULL;
        buffer3 = (BUFFER_3_SLOT *)descriptor->Buffer;
        buffer3->Reading = 3;  buffer3->Latest = 0;
        buffer3->CurrentWriterIndex = 2;
        buffer3->CurrentWriter = &buffer3->Slot[2];
        for (i = 0; i < 3; i++) {  // Allocate the buffer of each slot
           buffer3->Slot[i].BufferItems = 0;
           buffer3->Slot[i].Sequence = 0;
           if ((buffer3->Slot[i].Data = (UINT8 *)OSMalloc(descriptor->BufferSize)) == NULL)
              return NULL;
        }
        break;
  }
  return descriptor;
} /* end of OSInitBuffer */


/* OSWriteBuffer: Copies the data to the current writer slot and truncates what exceeds
** the buffer size.
** Parameters:
**   (1) (void *) a buffer descriptor created by OSInitBuffer();
**   (2) (UINT8 *) data to copy into the writer buffer;
**   (3) (UINT8) number of data bytes to consider.
** Returned value: (UINT8 ) number of bytes accepted into the buffer. */
UINT8 OSWriteBuffer(void *descriptor, UINT8 *data, UINT8 size)
{
  /* next[Reading][Latest]: a slot that is neither the one being read nor the latest; in
  ** row 3, a reader still asking for a slot, only the latest is avoided (Chen and Burns,
  ** 1997). */
  static const UINT8 next [4][3] = {{1,2,1},{2,2,0},{1,0,0},{1,2,0}};
  BUFFER_DESCRIPTOR *descript = (BUFFER_DESCRIPTOR *)descriptor;
  BUFFER_DATA *element;
  UINT8 i = 0;
  if (descript != NULL) {
     // CurrentWriter comes first in both slot structures
     element = ((BUFFER_4_SLOT *)descript->Buffer)->CurrentWriter;
     for ( ; i < size && i < descript->BufferSize &&
                                      element->BufferItems != descript->BufferSize; i++)
        element->Data[element->BufferItems++] = data[i]; // copy the byte
     if (element->BufferItems == descript->BufferSize) {
        /* Number the full slot, with its data; hand it over, then get a new one for the
        ** next time the writer is invoked. */
        element->Sequence = ++descript->Written;
        if (descript->BufferSlotType == OS_BUFFER_TYPE_4_SLOT) {
           BOOL wpair;
           BUFFER_4_SLOT *buf = (BUFFER_4_SLOT*)((BUFFER_DESCRIPTOR*)descriptor)->Buffer;
           wpair = buf->CurrentWriterPair;      // Continue with the previous buffer pair
           /* A reader on the other core must see the slot filled before it is named, and
           ** its index before its pair (test/model/fourslot.py, explore_weak). */
           _OSMemoryBarrier();
           buf->Index[wpair] = buf->CurrentWriterIndex; // Writer indicates slot
           _OSMemoryBarrier();
           buf->Latest = wpair;                         // Writer indicates pair
           /* Prepare for the next time the writer gets a new byte. */
           buf->CurrentWriterPair = !buf->Reading;
           /* As in Simpson's writer, the slot of the chosen pair that is not its latest. */
           buf->CurrentWriterIndex = !buf->Index[buf->CurrentWriterPair];
           buf->CurrentWriter = &buf->Slot[buf->CurrentWriterPair][buf->CurrentWriterIndex];
           buf->CurrentWriter->BufferItems = 0;
        }
        else {
           UINT8 windex;
           BUFFER_3_SLOT *buffer;
           buffer = (BUFFER_3_SLOT*)((BUFFER_DESCRIPTOR*)descriptor)->Buffer;
           /* A reader on the other core must see the slot filled before it is named, and
           ** named before it is handed over (test/model/threeslot.py, explore_weak). */
           _OSMemoryBarrier();
           buffer->Latest = windex = buffer->CurrentWriterIndex;
           _OSMemoryBarrier();
           /* Hand the slot to a reader that asks for one (Reading == 3), retrying until
           ** the SC succeeds or the reader has taken a slot itself: an SC also fails when
           ** an interrupt merely came between it and its LL. On one core that interrupt
           ** also clears the reader's reservation, so one try would do; across two cores
           ** the reader's survives, its SC gives it a Latest older than this one, and the
           ** slot chosen below would be the one it reads (test/model/threeslot.py). */
           while (OSUINT8_LL(&buffer->Reading) == 3)
              if (OSUINT8_SC(&buffer->Reading,windex))
                 break;
           /* Prepare for the next time the writer gets a new byte. */
           buffer->CurrentWriterIndex = windex = next[buffer->Reading][buffer->Latest];
           buffer->CurrentWriter = &buffer->Slot[windex];
           buffer->CurrentWriter->BufferItems = 0;
        }
        /* A full slot is there to read from now on; on two cores, it must be seen handed
        ** over before this. */
        _OSMemoryBarrier();
        descript->Status = BUFFER_UNREAD;
        /* Unblock a task if there is an event associated with a full buffer */
        if (descript->EventQueue != NULL)
           OSScheduleSuspendedTask(descript->EventQueue);
     }
  }
  return i;
} /* end of OSWriteBuffer */


/* OSGetReferenceBuffer: Returns a pointer to the most recent data buffer held in the
** descriptor.
** Parameters:
**   (1) (void *) general buffer descriptor created and returned by OSInitBuffer();
**   (2) (UINT8) read mode: this can be OS_READ_ONLY_ONCE or OS_READ_MULTIPLE;
**   (3) (UINT8 **) pointer to the data buffer.
** Returned value: (UINT8) On success, the number of bytes that are available in the 3rd
** argument is returned. On failure or when there is nothing to read, 0 is returned and
** the data buffer is set to NULL. */
UINT8 OSGetReferenceBuffer(void *descriptor, UINT8 readMode, UINT8 **data)
{
  BUFFER_DESCRIPTOR *descript = (BUFFER_DESCRIPTOR *)descriptor;
  BUFFER_DATA *buffer;
  /* Check that the buffer was created and that there is something to read. */
  if (descript != NULL && descript->Status != BUFFER_INIT) {
     /* Get the slot holding the most recent written data. */
     if (descript->BufferSlotType == OS_BUFFER_TYPE_4_SLOT)
        buffer = GetReadyBuffer4Slot(descript);
     else
        buffer = GetReadyBuffer3Slot(descript);
     /* The latest slot, if not the one last read once: see its Sequence. */
     if (!readMode) {
        if (buffer->Sequence == descript->LastRead)
           goto fail;
        descript->LastRead = buffer->Sequence;
     }
     if (buffer->BufferItems > 0) {
        *data = buffer->Data;
        return buffer->BufferItems;
     }
  }
fail:
  *data = NULL;
  return 0;
} /* end of OSGetReferenceBuffer */


/* OSGetCopyBuffer: Returns a copy of the data held in the current buffer descriptor.
** Parameters:
**   (1) (void *) general buffer descriptor created and returned by OSInitBuffer();
**   (2) (UINT8) read mode: This can be OS_READ_ONLY_ONCE or OS_READ_MULTIPLE;
**   (3) (UINT8 *) data buffer where data is to be copied. This buffer should be greater
**          or equal to the buffer size specified when the general buffer descriptor was
**          created by OSInitBuffer().
** Returned value: (UINT8) Number of bytes copied into the specified data buffer. */
UINT8 OSGetCopyBuffer(void *descriptor, UINT8 readMode, UINT8 *data)
{
  UINT8 i;
  BUFFER_DESCRIPTOR *descript = (BUFFER_DESCRIPTOR *)descriptor;
  BUFFER_DATA *buffer;
  /* Check that the buffer was created and that there is something to read. */
  if (descript != NULL && descript->Status != BUFFER_INIT) {
     if (descript->BufferSlotType == OS_BUFFER_TYPE_4_SLOT)
        buffer = GetReadyBuffer4Slot(descript);
     else
        buffer = GetReadyBuffer3Slot(descript);
     if (!readMode) {   // as OSGetReferenceBuffer
        if (buffer->Sequence == descript->LastRead)
           goto fail;
        descript->LastRead = buffer->Sequence;
     }
     for(i = 0; i < buffer->BufferItems; i++)
        data[i] = buffer->Data[i];
     return buffer->BufferItems;
  }
fail:
  return 0;
} /* end of OSGetCopyBuffer */


/* GetReadyBuffer4Slot: Returns the next and most recent slot for the reader. This func-
** tion should be called each time an application task requests a copy or a reference to
** some shared data.
** Parameter: (void *) General buffer descriptor created and returned by OSInitBuffer().
** Returned value: Next available buffer slot to read from. */
BUFFER_DATA *GetReadyBuffer4Slot(BUFFER_DESCRIPTOR *descriptor)
{
  BOOL rpair, rindex;
  BUFFER_4_SLOT *buffer = (BUFFER_4_SLOT *)descriptor->Buffer;
  rpair = buffer->Latest;         // Reader chooses pair
  /* With the writer on the other core: the previous slot read before the new pair is
  ** announced, and the pair announced before its slot is chosen and read
  ** (test/model/fourslot.py, explore_weak). */
  _OSMemoryBarrier();
  buffer->Reading = rpair;        // Reader indicates pair
  _OSMemoryBarrier();
  rindex = buffer->Index[rpair];  // Reader chooses slot
  return &buffer->Slot[rpair][rindex];
} /* end of GetReadyBuffer4Slot */


/* GetReadyBuffer3Slot: Same as GetReadyBuffer4Slot() but applied to a 3-slot mechanism.
** Parameter: (void *) General buffer descriptor created and returned by OSInitBuffer().
** Returned value: Next available buffer slot to read from. */
BUFFER_DATA *GetReadyBuffer3Slot(BUFFER_DESCRIPTOR *descriptor)
{
  BUFFER_3_SLOT *buffer = (BUFFER_3_SLOT *)descriptor->Buffer;
  /* With the writer on the other core: the previous slot read before a new one is asked
  ** for, and the request seen before the slot is read (test/model/threeslot.py,
  ** explore_weak). */
  _OSMemoryBarrier();
  buffer->Reading = 3;
  _OSMemoryBarrier();
  /* Unlike the compare-and-swap of Chen and Burns (1997), an SC also fails when an
  ** interrupt merely came between it and its LL, with Reading still 3: try again until
  ** the SC succeeds or the writer has chosen for the reader (test/model/threeslot.py). */
  while (OSUINT8_LL(&buffer->Reading) == 3)
     if (OSUINT8_SC(&buffer->Reading,buffer->Latest))
        break;
  return &buffer->Slot[buffer->Reading];
} /* end of GetReadyBuffer3Slot */

#endif /* ESCAPEMENT_VERSION_HARD_XH3EDF */
