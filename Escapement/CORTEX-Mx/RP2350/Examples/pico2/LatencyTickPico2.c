/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File LatencyTickPico2.c: The cycles from the tick of an arrival to the first
** instruction of the task it releases, under the kernel on Xh3edf, to price its early
** release (make ARCH=riscv KERNEL=XH3EDF LEAD=1, #285).
**
** The task reads the unit's time and the cycles since its last tick (EDFTIME,
** EDFPHASE), and the arrival of its own instance (EDFSTART). LatencyPico2 times the
** same path from the idle loop's last stamp, which an early release interrupts before
** the arrival: its figure then holds the wait. The task, alone, has a period of 1,000
** ticks, LEAD more, over the idle loop of LatencyPico2. After escapement-core's
** sw/edf/LatencyTick.c, under the Apache License 2.0 there, which its author,
** Escapement's, puts under Escapement's terms here.
**
** Results holds the instances, then the sum, the least and the most of their latencies,
** the first ten left out, the last one, and the instances started before their arrival.
** escapement-core's soc_sim prints them with --no-stop --dump Results 6.
** Platform version: Hazard3 (RV32IMAC) of escapement-core, with Xh3edf.
*/

#include "Escapement.h"
#include "EscapementXh3edf.h"

#ifndef ESCAPEMENT_VERSION_HARD_XH3EDF
   #error "LatencyTickPico2 is an example of KERNEL=XH3EDF"
#endif

volatile struct {
  UINT32 Count, Sum, Min, Max, Last, Early;
} Results = {0, 0, 0xFFFFFFFF, 0, 0, 0};

static volatile UINT32 IdleStamp;

static void Stamp(void);
static void LatencyTask(void *argument);

#define XH3EDF_EDFPHASE 0xbce     /* the cycles since the last tick */
#define SKIPPED         10        /* the first instances, before the loop settles */
#ifdef ESCAPEMENT_LEAD            /* a period of the lead or less is refused */
   #define PERIOD (1000 + ESCAPEMENT_LEAD)
#else
   #define PERIOD 1000
#endif


int main(void)
{
  OSInitializeSystemClocks();
  #if defined(ESCAPEMENT_FIRM)
     OSCreateTask(LatencyTask,0,0,PERIOD,PERIOD,1,1,0,NULL);
  #else
     OSCreateTask(LatencyTask,0,PERIOD,PERIOD,NULL);
  #endif
  _OSIdleHook = Stamp;
  return OSStartMultitasking(NULL,NULL);
} /* end of main */


/* Stamp: The idle task's loop, that of LatencyPico2. */
static void Stamp(void)
{
  while (TRUE)
     __asm volatile ("csrr t0, mcycle\n\tsw t0, %0" : "=m"(IdleStamp) :: "t0");
} /* end of Stamp */


/* LatencyTask: The time since the instance's arrival, in cycles, counted. The time is
** read again after its phase: a tick between the two would mix two ticks. */
static void LatencyTask(void *argument)
{
  UINT32 time, phase, again, start, latency;
  do {
     time = _OSXh3edfRead(XH3EDF_EDFTIME);
     phase = _OSXh3edfRead(XH3EDF_EDFPHASE);
     again = _OSXh3edfRead(XH3EDF_EDFTIME);
  } while (again != time);
  start = _OSXh3edfRead(XH3EDF_EDFSTART);
  (void)argument;
  if ((INT32)(time - start) < 0)
     Results.Early += 1;
  latency = (time - start) * XH3EDF_TICK_CYCLES + phase;
  Results.Last = latency;
  Results.Count += 1;
  if (Results.Count > SKIPPED) {
     Results.Sum += latency;
     if (latency < Results.Min)
        Results.Min = latency;
     if (latency > Results.Max)
        Results.Max = latency;
  }
  OSEndTask();
} /* end of LatencyTask */
