/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File BudgetPico2.c: The budgets of cycles of the kernel on Xh3edf (EscapementHard.h,
** "BUDGETS"), counted by the unit itself, which the host's model cannot check (#238).
** Built by make ARCH=riscv KERNEL=XH3EDF BUDGET=1 alone, for escapement-core's SoC.
**
** Derived from that repository's sw/edf/CheckBudget.c, under the Apache License 2.0
** there, which its author, Escapement's, puts under Escapement's terms here (NOTICE):
** the tasks, their budgets and the names of what they leave are its, for its
** tools/check_budget.py to read, whose option --chained its PR 10 adds:
** - task 0, of period 2000 ticks and no budget, spins the same loop each instance, and
**   the others preempt it a varying number of times: its count must stay the same
**   within a few cycles, the preemptions left out;
** - task 1, of period 70, is preempted by none: its count must be the cycles from its
**   first instruction to its last, and the handler's few before it, 16 fewer when it
**   starts at the end of another task, the registers pushed already (--chained 16);
**   with WINDOWS=1, which pushes 4 alone, 6 fewer; with LEAD=1, 27 fewer once
**   released early, as all are but the first (--chained 20; docs/riscv.md);
** - task 2, of period 1000 and budget 100 ticks, runs 250 at its third instance. Its
**   fourth sets the budget to 20 as it runs 50: only the fifth, of 50 too, goes past,
**   and sets it back to 100;
** - task 3, event-driven, which task 1 signals, of budget 10, runs 30 at its sixth.
** Each instance past its budget calls the hook once, which reads the count: past the
** budget by the few cycles the core takes to enter the interrupt.
*/

#include "Escapement.h"

#define N0    4
#define N1    40
#define HOOKS 4
#define SLOT(n) ((void *)(UINTPTR)(n))   /* the argument of the task of slot n */

/* The tick in 31:16, and in 7:0 the early release (ESCAPEMENT_LEAD), 255 at most. */
volatile UINT32 CheckConfig;
volatile UINT32 Used0[N0], Preempted0[N0], Instances0;
volatile UINT32 Used1[N1], Elapsed1[N1], Instances1;
volatile UINT32 HookArgument[HOOKS], HookRun[HOOKS], HookCalls;
volatile UINT32 MaxCycles[4], BudgetOverruns, Overruns;

static volatile UINT32 Starts;   /* instances begun of the tasks that preempt task 0 */
static void *Event;

static void Task0(void *argument);
static void Task1(void *argument);
static void Task2(void *argument);
static void Task3(void *argument);
static UINT8 PastBudget(void *argument);

#define CYCLES() __extension__ ({ UINT32 c; \
           __asm volatile ("csrr %0, mcycle" : "=r"(c) :: "memory"); c; })


int main(void)
{
  OSInitializeSystemClocks();
  CheckConfig = (UINT32)XH3EDF_TICK_CYCLES << 16;   /* or the link drops it, unread */
  #ifdef ESCAPEMENT_LEAD
     CheckConfig |= ESCAPEMENT_LEAD < 255 ? ESCAPEMENT_LEAD : 255;
  #endif
  Event = OSCreateEventDescriptor();
  OSCreateTask(Task0,0,2000,2000,SLOT(0));
  OSCreateTask(Task1,0,70,70,SLOT(1));
  OSCreateTask(Task2,0,1000,1000,SLOT(2));
  OSCreateSynchronousTask(Task3,200,Event,SLOT(3));
  OSSetBudget(2,100);
  OSSetBudget(3,10);
  OSSetBudgetHook(PastBudget);
  return OSStartMultitasking(NULL,NULL);
} /* end of main */


/* Spin: About a tick's cycles for each tick, the same loop each time. */
static void Spin(UINT32 ticks)
{
  volatile UINT32 i;
  for (i = 0; i < ticks * XH3EDF_TICK_CYCLES / 7; i++);
} /* end of Spin */


/* PastBudget: The hook, whose argument is the task's slot. */
static UINT8 PastBudget(void *argument)
{
  UINT32 n = HookCalls;
  if (n < HOOKS) {
     HookArgument[n] = (UINT32)argument;
     HookRun[n] = OSGetTaskCycles((INT32)argument);
  }
  HookCalls = n + 1;
  return OS_OVERRUN_CONTINUE;
} /* end of PastBudget */


static void Task0(void *argument)
{
  UINT32 k = Instances0, starts = Starts, i;
  (void)argument;
  Spin(300);
  if (k < N0) {
     Used0[k] = OSGetTaskCycles(OS_THIS_TASK);
     Preempted0[k] = Starts - starts;
  }
  Instances0 = k + 1;
  if (k == N0 - 1) {
     for (i = 0; i < 4; i++)
        MaxCycles[i] = OSGetMaxCycles((INT32)i);
     BudgetOverruns = OSGetBudgetOverruns();
     Overruns = OSGetOverruns();
  }
  OSEndTask();
} /* end of Task0 */


/* Task1: Its own cycles are read before the unit's count of them, which so holds the
** handler's cycles before the task and those of the call that reads it. */
static void Task1(void *argument)
{
  UINT32 start = CYCLES(), k = Instances1, elapsed;
  (void)argument;
  Starts += 1;
  Spin(5);
  OSScheduleSuspendedTask(Event);
  if (k < N1) {
     elapsed = CYCLES() - start;
     Used1[k] = OSGetTaskCycles(OS_THIS_TASK);
     Elapsed1[k] = elapsed;
  }
  Instances1 = k + 1;
  OSEndTask();
} /* end of Task1 */


static void Task2(void *argument)
{
  static UINT32 k;
  (void)argument;
  Starts += 1;
  if (k == 3)
     OSSetBudget(OS_THIS_TASK,20);   /* for the next instance: this one keeps 100 */
  Spin(k == 2 ? 250 : 50);
  if (k == 4)
     OSSetBudget(OS_THIS_TASK,100);
  k += 1;
  OSEndTask();
} /* end of Task2 */


static void Task3(void *argument)
{
  static UINT32 k;
  (void)argument;
  Starts += 1;
  Spin(k == 5 ? 30 : 3);
  k += 1;
  OSSuspendSynchronousTask();
} /* end of Task3 */
