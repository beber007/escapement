/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File UserPico2.c: The tasks in user mode of the kernel on Xh3edf (EscapementHard.h,
** "USER MODE", #238), whose port nothing on the host runs. Built by make ARCH=riscv
** KERNEL=XH3EDF BUDGET=1 UMODE=1, with WINDOWS=1 or not, for escapement-core's SoC.
**
** Derived from that repository's sw/edf/CheckUser.c, under the Apache License 2.0
** there, which its author, Escapement's, puts under Escapement's terms here (NOTICE):
** its tasks are that file's, but for the last three:
** - Short, user, period 20 ticks, notes where its stack is: below Long's when it
**   preempts it, through Machine or not;
** - Long, user, period 200, spins 50 turns of a loop, some 70 ticks, and finds its
**   registers unchanged;
** - Machine, machine mode, period 50, finds the external interrupts on, and ends the
**   instance of Long it preempted once, as a budget told spent in machine mode does;
** - Faulty, user, period 100, writes the kernel's memory at an instance in three, there
**   or where that SoC repeats its SRAM, and at the next reads mstatus, or a pin of SIO,
**   which nothing opens: each ends there, recorded, and told to the hook;
** - Stuck, user, period 300, budget 20 ticks, masks the interrupts and loops: its
**   budget ends it, and the interrupts are on again;
** - Edge, user, period 40, budget 2 ticks, returns ever closer to its budget, which
**   some instances spend as they end: the next must not be ended for it;
** - Lost, user, period 800, sets its stack pointer to 0, the value that stands for
**   machine mode in the handlers: Machine preempts its first instance there, which must
**   find that 0 again, and the budget must end the next, which mask and loop;
** - Judge, machine mode, period 1600, reads what the others left at its second
**   instance. The idle code, user, masks the interrupts, sees Short stop, unmasks them,
**   sees it go on, drives pins and reads them back by the kernel's calls, writes a
**   scratch register of the range opened, then returns: it starts again.
**   For a debugger or escapement-core's soc_sim to read, 280,000 cycles after the
**   start: Done, 1, and Errors, 0, or a bit an error (below).
*/

#include "Escapement.h"

#define STACK 2048

#define E_SETUP   (1u << 0)    /* a call before the start took what it must refuse */
#define E_SP      (1u << 1)    /* Short's stack out of place */
#define E_OVER    (1u << 2)    /* Short never over Long */
#define E_MEIE    (1u << 3)    /* Machine found the external interrupts off */
#define E_MASK    (1u << 4)    /* OSUserMask's answers */
#define E_MASKED  (1u << 5)    /* Short ran while masked */
#define E_UNMASK  (1u << 6)    /* and not after */
#define E_FAULTS  (1u << 7)    /* faults not counted, not told, or gone past */
#define E_CAUSE   (1u << 8)    /* a fault's cause or slot */
#define E_STUCK   (1u << 9)    /* Stuck past its budget, or seldom run */
#define E_IDLE    (1u << 10)   /* the idle code not started again once */
#define E_REGS    (1u << 11)   /* Long's registers changed */
#define E_CUT     (1u << 12)   /* Long not ended by Machine, or more than once */
#define E_KERNEL  (1u << 13)   /* the kernel's memory written */
#define E_PINS    (1u << 14)   /* the pins' call */
#define E_EDGE    (1u << 16)   /* Edge never on both sides of its budget */
#define E_STALE   (1u << 15)   /* an instance of Edge to end for the one before */

#define E_LOST    (1u << 17)   /* Lost not ended, or its stack pointer changed */
#define E_DEVICE  (1u << 18)   /* the range of devices opened, not written */

volatile UINT32 Errors, Done;
static volatile UINT32 Kernel, Hooked, Causes, CutAt, MachineInLost;

/* What user mode writes, its stack first. */
static struct __attribute__((aligned(4096))) {
  UINT8 Stack[STACK];
  volatile UINT32 Errors, ShortRuns, Over, LongStarts, LongEnds, LongSp, InLong,
                  FaultyStarts, FaultyEnds, Faults, StuckStarts, StuckPast, IdleStarts,
                  EdgeStarts, EdgeEnds, LostStarts, LostEnds, InLost;
} User;

extern volatile UINT32 _OSXh3edfCut;

/* Spin: ticks of the unit's time, which user mode reads. */
static void Spin(UINT32 ticks)
{
  UINT32 start = OSUserTime();
  while (OSUserTime() - start < ticks);
} /* end of Spin */

static UINT32 Sp(void)
{
  UINT32 sp;
  __asm volatile ("mv %0, sp" : "=r"(sp));
  return sp;
} /* end of Sp */


static void Short(void *argument)
{
  UINT32 sp = Sp();
  (void)argument;
  if (sp <= (UINT32)User.Stack || sp > (UINT32)User.Stack + STACK)
     User.Errors |= E_SP;
  if (User.InLong) {
     User.Over += 1;
     if (sp > User.LongSp)   /* Short takes no frame: where Long is */
        User.Errors |= E_SP;
  }
  User.ShortRuns += 1;
} /* end of Short */


/* Long: The registers a call keeps, and some it does not, hold a pattern as it spins.
** */
static void Long(void *argument)
{
  UINT32 wrong, i;
  (void)argument;
  User.LongStarts += 1;
  User.LongSp = Sp();
  User.InLong = 1;
  for (i = 0; i < 50; i++) {
     __asm volatile (
        "  .irp n, 18,19,20,21,22,23,24,25,26,27,28,29,30,31\n"
        "    li x\\n, 0x5500 + \\n\n"
        "  .endr\n"
        "  li %0, 60\n"
        "1: addi %0, %0, -1\n   bnez %0, 1b\n"
        "  .irp n, 18,19,20,21,22,23,24,25,26,27,28,29,30,31\n"
        "    li a5, 0x5500 + \\n\n   xor a5, a5, x\\n\n   or %0, %0, a5\n"
        "  .endr\n" : "=&r"(wrong) :: "a5", "s2", "s3", "s4", "s5", "s6", "s7", "s8",
        "s9", "s10", "s11", "t3", "t4", "t5", "t6", "memory");
     if (wrong != 0)
        User.Errors |= E_REGS;
  }
  User.InLong = 0;
  User.LongEnds += 1;
} /* end of Long */


/* Machine: The cut is that of the slot 1, Long's; the kernel makes it when a budget is
** told spent as another interrupt came. */
#define LOST_SLOT 7
static void Machine(void *argument)
{
  UINT32 mie;
  (void)argument;
  __asm volatile ("csrr %0, mie" : "=r"(mie));
  if (!(mie & 0x800u))
     Errors |= E_MEIE;
  if (User.InLong && CutAt == 0 && User.LongStarts > 2) {
     CutAt = User.LongStarts;
     User.InLong = 0;
     _OSXh3edfCut = 1u << 1;
  }
  if (User.InLost)
     MachineInLost = 1;
  if (User.LostStarts == 1)
     OSSetBudget(LOST_SLOT,10);   /* from its second instance on */
  OSEndTask();
} /* end of Machine */


static void Faulty(void *argument)
{
  UINT32 k = User.FaultyStarts, mstatus;
  (void)argument;
  User.FaultyStarts = k + 1;
  if (k % 3 == 0) {
     User.Faults += 1;
     *(k % 6 == 0 ? &Kernel : (volatile UINT32 *)((UINT32)&Kernel + 0x100000u)) = 1;
  }
  else if (k % 3 == 1) {
     User.Faults += 1;
     if (k % 6 == 1)
        __asm volatile ("csrr %0, mstatus" : "=r"(mstatus));
     else
        mstatus = *(volatile UINT32 *)0xD0000004u;
     (void)mstatus;
     User.Errors |= E_FAULTS;
  }
  User.FaultyEnds += 1;
} /* end of Faulty */


/* Edge: 38 instances before Judge looks, 4 cycles closer to the budget each. */
#define EDGE_SLOT 6
static void Edge(void *argument)
{
  UINT32 before = 150 - 4 * (User.EdgeStarts % 38);
  (void)argument;
  if (_OSXh3edfCut & 1u << EDGE_SLOT)
     User.Errors |= E_STALE;
  User.EdgeStarts += 1;
  while (_OSXh3edfRead(XH3EDF_EDFRUN) + before < 2 * XH3EDF_TICK_CYCLES);
  User.EdgeEnds += 1;
} /* end of Edge */


/* Lost: From the tick 142 to the tick 152, Machine's arrival alone comes, at 150. */
static void Lost(void *argument)
{
  UINT32 sp;
  (void)argument;
  if (User.LostStarts++ == 0) {
     while (OSUserTime() < 142);
     User.InLost = 1;
     __asm volatile (
        "  mv t0, sp\n   li sp, 0\n"
        "1: csrr t1, " OS_CSR_XSTR(XH3EDF_EDFTIME) "\n   bltu t1, %1, 1b\n"
        "  mv %0, sp\n   mv sp, t0\n" : "=&r"(sp) : "r"(152) : "t0", "t1", "memory");
     User.InLost = 0;
     if (sp != 0)
        User.Errors |= E_LOST;
  }
  else {
     (void)OSUserMask();
     __asm volatile ("  li sp, 0\n1: j 1b\n");
  }
  User.LostEnds += 1;
} /* end of Lost */


static void Stuck(void *argument)
{
  (void)argument;
  User.StuckStarts += 1;
  (void)OSUserMask();
  while (Done == 0);
  User.StuckPast += 1;
} /* end of Stuck */


/* Judge: The idle code's return is a fault too, of cause 8 and slot -1. Faulty's third
** instance and those a multiple of 3 after end on their own. */
static void Judge(void *argument)
{
  static UINT32 k;
  UINT32 errors = Errors | User.Errors;
  (void)argument;
  if (k++ == 1) {
     if (User.Over == 0)
        errors |= E_OVER;
     if (OSUserFault.Count != User.Faults + 1 || Hooked != OSUserFault.Count ||
         User.FaultyEnds != User.FaultyStarts - User.Faults || User.Faults < 8)
        errors |= E_FAULTS;
     if (Causes != (1u << 2 | 1u << 5 | 1u << 7 | 1u << 8))
        errors |= E_CAUSE;
     if (User.StuckPast != 0 || User.StuckStarts < 5 ||
         OSGetBudgetOverruns() < User.StuckStarts + User.EdgeStarts - User.EdgeEnds)
        errors |= E_STUCK;
     if (User.EdgeStarts < 38 || User.EdgeEnds < 10 || User.EdgeEnds == User.EdgeStarts)
        errors |= E_EDGE;
     if (User.IdleStarts != 2)
        errors |= E_IDLE;
     if (CutAt == 0 || User.LongEnds + 1 != User.LongStarts)
        errors |= E_CUT;
     if (Kernel != 0)
        errors |= E_KERNEL;
     if (User.LostStarts < 2 || User.LostEnds != 1 || !MachineInLost)
        errors |= E_LOST;
     Errors = errors;
     Done = 1;
  }
  OSEndTask();
} /* end of Judge */


/* Drives: Writes SIO's register, from user mode by the kernel's call; whether the pins
** 2 to 4 then read as expected: what they drive, for nothing else drives them. */
#define PINS 0x1Cu
#define WATCHDOG_SCRATCH0 ((volatile UINT32 *)0x400D800Cu)
static BOOL Drives(UINT32 reg, UINT32 pins, UINT32 expected)
{
  return OSUserWritePins(reg,pins) && (OSUserReadPins() & PINS) == expected;
} /* end of Drives */


static void Idle(UINT32 again)
{
  UINT32 runs, first, second;
  User.IdleStarts += 1;
  if (!again) {
     Spin(100);
     first = OSUserMask();
     second = OSUserMask();
     if (first != 1 || second != 0)
        User.Errors |= E_MASK;
     runs = User.ShortRuns;
     Spin(60);
     if (User.ShortRuns != runs)
        User.Errors |= E_MASKED;
     OSUserUnmask();
     Spin(60);
     if (User.ShortRuns == runs)
        User.Errors |= E_UNMASK;
     if (OSUserWritePins(0x10,PINS) || OSUserWritePins(0x48,PINS) ||
         OSUserWritePins(0,PINS) || OSUserWritePins(0x1C,PINS) ||
         !Drives(0x18,0x0C,0) || !Drives(0x38,PINS,0x0C) || !Drives(0x20,0x08,0x04) ||
         !Drives(0x28,0x14,0x10) || !Drives(0x40,0x10,0))
        User.Errors |= E_PINS;
     *WATCHDOG_SCRATCH0 = 0x5A5A0238u;        /* a fault unless opened */
     if (*WATCHDOG_SCRATCH0 != 0x5A5A0238u)
        User.Errors |= E_DEVICE;
     return;
  }
  while (TRUE);
} /* end of Idle */


/* FaultHook: In machine mode, or it would fault itself. */
static void FaultHook(INT32 slot)
{
  Hooked += 1;
  Causes |= 1u << OSUserFault.Cause;
  if (slot != (OSUserFault.Cause == 8 ? -1 : 3))
     Errors |= E_CAUSE;
} /* end of FaultHook */


/* Overrun: The masks hold Short up. */
static UINT8 Overrun(void *argument)
{
  (void)argument;
  return OS_OVERRUN_CONTINUE;
} /* end of Overrun */


int main(void)
{
  void *event;
  OSInitializeSystemClocks();
  event = OSCreateEventDescriptor();
  if (OSSetUserIdle(Idle) || OSSetUserMemory(&User,3000,STACK) ||
      OSSetUserMemory((UINT8 *)&User + 1024,4096,STACK) ||
      OSSetUserMemory(&User,4096,8192) ||
      OSCreateSynchronousTask(OS_USER_TASK(Short),10,event,NULL) ||
      !OSSetUserMemory(&User,sizeof(User),STACK) || !OSSetUserIdle(Idle) ||
      OSSetUserDevices(0x1000,0x80000000u) || !OSSetUserDevices(0,0x80000000u))
     Errors |= E_SETUP;
  OSCreateTask(OS_USER_TASK(Short),0,20,20,NULL);
  OSCreateTask(OS_USER_TASK(Long),0,200,200,NULL);
  OSCreateTask(Machine,0,50,50,NULL);
  OSCreateTask(OS_USER_TASK(Faulty),0,100,100,NULL);
  OSCreateTask(OS_USER_TASK(Stuck),0,300,300,NULL);
  OSCreateTask(Judge,0,1600,1600,NULL);
  OSCreateTask(OS_USER_TASK(Edge),0,40,40,NULL);
  OSCreateTask(OS_USER_TASK(Lost),0,800,400,NULL);
  OSSetBudget(4,20);
  OSSetBudget(EDGE_SLOT,2);
  OSSetBudget(LOST_SLOT,400);
  OSSetUserFaultHook(FaultHook);
  OSSetOverrunHook(Overrun);
  return OSStartMultitasking(NULL,NULL);
} /* end of main */
