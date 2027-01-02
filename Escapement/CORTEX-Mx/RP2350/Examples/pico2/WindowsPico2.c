/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File WindowsPico2.c: The registers of each task and handler interrupted, kept by the
** core's windows (Escapement_Xh3edf_a.S, #238), which nothing on the host has.
** Built by make ARCH=riscv KERNEL=XH3EDF WINDOWS=1 alone, for escapement-core's SoC.
**
** The deepest nesting the kernel lets happen, but the overruns' interrupt, a fault and,
** with FIRM=1, the test of an optional instance:
** the unit's 8 slots, then a peripheral's interrupt at each level. Task i has the
** period 200 + 5i ticks and the deadline 200 - 24i: all released together at 0, they
** arrive 5 ticks apart from the first period on, 10 from the second, each of an earlier
** deadline than the one before, which it preempts (event-driven tasks would not: the
** unit's server gives each a deadline after the last one's). Each fills the registers
** with a pattern of its own, lets the next interrupt it there alone, the interrupts
** masked from its first check to its last but in that window, and checks them once it
** is back. After ROUNDS periods, the arrivals would no longer nest: the tasks then end
** at once. The peripherals' interrupts are lines escapement-core's SoC has, whose
** peripheral this image does not use, forced pending in the Xh3irq. For a debugger or
** escapement-core's soc_sim to read, 150,000 cycles after the start: Rounds, which must
** be ROUNDS; Deepest, the times the highest level ran with the 8 tasks and the other
** levels' handlers under way, ROUNDS too; Wrong, the checks that found a register
** changed; Missed, the tasks whose next came before their first check or not at all,
** and Overflow, the core's own bit for traps nested past its windows, which must stay
** 0.
*/

#include "Escapement.h"

#ifndef ESCAPEMENT_WINDOWS
   #error "WindowsPico2 checks the core's windows: build it with WINDOWS=1"
#endif

#define DEVICES   (OS_IRQ_LOWEST_LEVEL + 1u)        /* one a level */
#define ROUNDS    4
#define CHECKS    100   /* at most, waiting for the next task */
/* What to write to MEIFA to force interrupt irq pending: its window of 16, its bit. */
#define FORCE(irq) ((irq) >> 4 | 1u << (16 + ((irq) & 15u)))

volatile UINT32 Rounds, Deepest, Wrong, Missed, Overflow;

typedef struct DEVICE {
  void (*Handler)(struct DEVICE *);
  UINT32 Number;            /* 0 at the lowest level */
} DEVICE;

static DEVICE Devices[DEVICES];
/* The spare lines, then UART0's and the pins': 5 levels need the first 5. */
static const UINT8 Lines[8] = { 51, 50, 49, 48, 47, 46, 33, 21 };
static volatile UINT32 Depth;                   /* the tasks under way */
static volatile UINT32 Handling;                /* the devices' handlers under way */
static volatile UINT32 Started[XH3EDF_SLOTS];   /* the instances begun of each */

static void Task(void *argument);
static void DeviceHandler(DEVICE *device);

/* CheckRegisters: Fills every register but sp, gp and tp, which the windows share, with
** seed plus its number, x5 with force, written to MEIFA. Called interrupts off, it lets
** them come in its nops alone. Returns 0 if each register then holds what it did. */
UINT32 CheckRegisters(UINT32 seed, UINT32 force);
#define OTHERS "1,6,7,8,9,11,12,13,14,15,16,17,18,19," \
               "20,21,22,23,24,25,26,27,28,29,30,31"
__asm (
  ".pushsection .text.CheckRegisters, \"ax\"\n"
  ".globl CheckRegisters\n"
  "CheckRegisters:\n"
  "  addi sp, sp, -80\n"
  "  sw x1, 0(sp)\n   sw x8, 4(sp)\n   sw x9, 8(sp)\n"
  "  .irp n, 18,19,20,21,22,23,24,25,26,27\n"
  "    sw x\\n, (4 * (\\n - 15))(sp)\n"
  "  .endr\n"
  "  sw x10, 52(sp)\n   sw x11, 56(sp)\n"
  "  mv x5, x11\n"
  "  .irp n, " OTHERS "\n"
  "    addi x\\n, x10, \\n\n"
  "  .endr\n"
  "  addi x10, x10, 10\n"
  "  csrs " OS_CSR_XSTR(OS_CSR_MEIFA) ", x5\n"
  "  csrsi mstatus, 8\n"
  "  .rept 32\n   nop\n   .endr\n"
  "  csrci mstatus, 8\n"
  "  sw x5, 60(sp)\n"
  "  lw x5, 52(sp)\n"
  "  .irp n, 10," OTHERS "\n"
  "    sub x\\n, x\\n, x5\n   addi x\\n, x\\n, -\\n\n"
  "  .endr\n"
  "  .irp n, " OTHERS "\n"
  "    or x10, x10, x\\n\n"
  "  .endr\n"
  "  lw x5, 60(sp)\n   lw x6, 56(sp)\n   xor x5, x5, x6\n   or x10, x10, x5\n"
  "  lw x1, 0(sp)\n   lw x8, 4(sp)\n   lw x9, 8(sp)\n"
  "  .irp n, 18,19,20,21,22,23,24,25,26,27\n"
  "    lw x\\n, (4 * (\\n - 15))(sp)\n"
  "  .endr\n"
  "  addi sp, sp, 80\n"
  "  ret\n"
  ".popsection\n");


int main(void)
{
  UINT32 i;
  OSInitializeSystemClocks();
  for (i = 0; i < XH3EDF_SLOTS; i++)
     #if defined(ESCAPEMENT_FIRM)
        OSCreateTask(Task,0,0,200 + 5 * i,200 - 24 * i,1,1,0,(void *)i);
     #else
        OSCreateTask(Task,0,200 + 5 * i,200 - 24 * i,(void *)i);
     #endif
  for (i = 0; i < DEVICES; i++) {
     UINT32 irq = Lines[i];
     Devices[i].Handler = DeviceHandler;
     Devices[i].Number = i;
     OSSetISRDescriptor((UINT16)irq,&Devices[i]);
     _OSIRQSetPriority(irq,DEVICES - 1 - i);
     _OSIRQEnable(_OS_IRQ_WORD(irq),_OS_IRQ_BIT(irq));
  }
  return OSStartMultitasking(NULL,NULL);
} /* end of main */


/* Check: A check of the registers, during which device next, if there is one, is
** forced. Called interrupts off, as CheckRegisters. */
static void Check(UINT32 seed, UINT32 next)
{
  if (CheckRegisters(seed,next < DEVICES ? FORCE((UINT32)Lines[next]) : 0) != 0)
     Wrong += 1;
} /* end of Check */


/* Task: Each of the 8. It checks until the next has come and gone; the last forces the
** interrupt of the lowest level instead. */
static void Task(void *argument)
{
  UINT32 n = (UINT32)argument, round = Started[n], i;
  UINT32 seed = 0x01000000u * (n + 1) + 0x100u * round;
  Started[n] = round + 1;
  if (round > 0 && round <= ROUNDS) {
     UINT32 mstatus = _OSMaskInterrupts();
     Depth += 1;
     if (n == XH3EDF_SLOTS - 1)
        Check(seed,0);
     else {
        for (i = 0; i < CHECKS && Started[n + 1] <= round; i++)
           Check(seed,DEVICES);
        if (i == 0 || Started[n + 1] <= round)
           Missed += 1;
     }
     Depth -= 1;
     if (n == 0) {
        Overflow = _OSXh3edfRead(XH3EDF_MWINDOWS) & XH3EDF_MWINDOWS_OVERFLOW;
        Rounds += 1;
     }
     _OSRestoreInterrupts(mstatus);
  }
  OSEndTask();
} /* end of Task */


/* DeviceHandler: Checks in its turn, interrupted by the level above. */
static void DeviceHandler(DEVICE *device)
{
  UINT32 mstatus = _OSMaskInterrupts();
  Handling += 1;
  Check(0x10000000u * (device->Number + 1),device->Number + 1);
  if (Handling == DEVICES && Depth == XH3EDF_SLOTS)
     Deepest += 1;
  Handling -= 1;
  _OSRestoreInterrupts(mstatus);
} /* end of DeviceHandler */
