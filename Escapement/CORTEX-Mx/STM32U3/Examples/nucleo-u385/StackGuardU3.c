/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File StackGuardU3.c: A task that overflows the one stack, on purpose.
**
** The stack grows down toward the globals. _OSResetHandler sets MSPLIM at their end
** (Escapement_CortexMx.c), so the overflow must fault there, a HardFault with STKOF set
** in the CFSR, the main stack pointer still above the end of the globals; Depth says how
** deep the task went. As StackGuardPico2, which showed it on the Pico 2 on 2026-10-04.
** Renode does not model MSPLIM: only the board can run it.
** Platform version: STM32U385 (NUCLEO-U385RG-Q).
*/

#include "Escapement.h"

volatile UINT32 Depth;
volatile UINT32 Sentinel;

static void OverflowTask(void *argument);
static UINT32 Recurse(UINT32 level);

int main(void)
{
  OSInitializeSystemClocks();
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     OSInitProcessorSpeed();
  #endif
  Sentinel = 0xA5A5A5A5u;
  /* A period of 100 s: the kernel's overload check would stop it at the next arrival of
  ** a task still running, long before the stack runs out. */
  #if defined(ESCAPEMENT_VERSION_SOFT)
     OSCreateTask(OverflowTask,0,0,100000000,100000000,1,1,0,NULL);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateTask(OverflowTask,100000000,0,100000000,100000000,NULL);
  #else
     OSCreateTask(OverflowTask,0,100000000,100000000,NULL);
  #endif
  return OSStartMultitasking(NULL,NULL);
} /* end of main */


/* Recurse: Takes 1 KB of stack a level, every byte of it written, so that a stack run
** past its end writes over whatever lies below; and never returns. GCC 16.2 puts three
** levels in one frame of 3,080 bytes (read on 2026-12-22: push {r4, lr}, then sub.w sp,
** #3072). MSPLIM stops that sub whatever its size, before the frame is written; a guard
** of the MPU of 1 KB, as the RP2040's, could be stepped over, the frame's lowest bytes
** written first (StackGuardPico.c). */
static UINT32 Recurse(UINT32 level)
{
  volatile UINT8 frame[1024];
  UINT32 i;
  for (i = 0; i < sizeof frame; i += 1)
     frame[i] = (UINT8)level;
  Depth = level;
  /* Bounded only so that GCC sees an end: the stack, some 250 KB, is gone long before. */
  return (level < 100000u ? Recurse(level + 1) : 0) + frame[0] + frame[sizeof frame - 1];
} /* end of Recurse */


static void OverflowTask(void *argument)
{
  (void)argument;
  Recurse(1);
  OSEndTask();
} /* end of OverflowTask */
