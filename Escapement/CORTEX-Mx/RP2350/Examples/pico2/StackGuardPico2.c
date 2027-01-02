/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File StackGuardPico2.c: A task that overflows core 0's stack, on purpose.
**
** The stack grows down toward the globals. _OSResetHandler sets MSPLIM at their end
** (Escapement_CortexMx.c), so the overflow must fault there, a HardFault with STKOF set
** in the CFSR, the main stack pointer still above the end of the globals; Depth says how
** deep the task went. Without the limit the stack ran through the globals and into the
** code, on the board on 2026-10-04 (docs/roadmap.md, Done, "A stack that faults").
** Sentinel kept its value both times there: it is no witness of the overrun, the stack
** pointer is. Sentinel is not the last of the globals: on the Cortex-M33 Depth follows
** it, and on the Hazard3 Depth, then the larger globals of the port and of the kernel
** (built with GCC 16.2 on 2026-12-20).
**
** On the Hazard3 cores (make ARCH=riscv) the guard is a region of the PMP, no access,
** over the 1 KB the linker script keeps between the globals and the stack
** (Escapement_RISCV.c), as the MPU's on the RP2040. A store of the recursion into it is
** refused: an exception, which the port's handler records in _OSFault, cause 7 (a store
** refused) and the address of the instruction, before it stops there. The address
** refused is not recorded: the Hazard3's mtval reads 0. On escapement-core's simulated
** SoC, which runs the Hazard3's RTL with 64 KB of SRAM, on 2026-12-17: Depth 112,
** _OSFault 7 at Recurse's store to frame[0], Sentinel kept. With the region left open,
** the stack went three levels further, Sentinel was written over (0x73737373, level
** 115) and the core ended on an illegal instruction, its code run over. On a Pico 2
** the same day (tools/pico2_check.py, docs/riscv.md): Depth 996, cause 7 in Recurse,
** Sentinel kept; under make, on the Cortex-M33, Depth 513, STKOF.
** Platform version: RP2350 (Raspberry Pi Pico 2).
*/

#include "Escapement.h"

#define VTOR *((volatile UINT32 *)0xE000ED08)

volatile UINT32 Depth;
volatile UINT32 Sentinel;

static void OverflowTask(void *argument);
#ifdef __riscv
   #define FRAME_BYTES 512
   static UINT32 Recurse(UINT32 level) __attribute__((noinline));
#else
   #define FRAME_BYTES 1024
   static UINT32 Recurse(UINT32 level);
#endif

int main(void)
{
  #ifndef __riscv
     extern void (* const CortexMxVectorTable[])(void);
     VTOR = (UINT32)CortexMxVectorTable;
  #endif
  OSInitializeSystemClocks();
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     OSInitProcessorSpeed();
  #endif
  Sentinel = 0xA5A5A5A5u;
  /* A period of 100 s: the kernel's overload check would stop it at the next arrival of
  ** a task still running, long before the stack runs out. */
  #if defined(ESCAPEMENT_VERSION_SOFT) || defined(ESCAPEMENT_FIRM)
     OSCreateTask(OverflowTask,0,0,100000000,100000000,1,1,0,NULL);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateTask(OverflowTask,100000000,0,100000000,100000000,NULL);
  #else
     OSCreateTask(OverflowTask,0,100000000,100000000,NULL);
  #endif
  return OSStartMultitasking(NULL,NULL);
} /* end of main */


/* Recurse: Takes a little over FRAME_BYTES a level, its array written whole, so that a
** stack run past its end writes over whatever lies below; and never returns.
** On the Hazard3, an array of 512 bytes a level (528 with ra, aligned) and not inlined,
** as StackGuardPico: a frame well under the guard's 1 KB does not step over it. */
static UINT32 Recurse(UINT32 level)
{
  volatile UINT8 frame[FRAME_BYTES];
  UINT32 i;
  for (i = 0; i < sizeof frame; i += 1)
     frame[i] = (UINT8)level;
  Depth = level;
  /* Bounded only so that GCC sees an end: the stack, over 500 KB on the RP2350, is
  ** gone long before. */
  return (level < 100000u ? Recurse(level + 1) : 0) + frame[0] + frame[sizeof frame - 1];
} /* end of Recurse */


static void OverflowTask(void *argument)
{
  (void)argument;
  Recurse(1);
  OSEndTask();
} /* end of OverflowTask */
