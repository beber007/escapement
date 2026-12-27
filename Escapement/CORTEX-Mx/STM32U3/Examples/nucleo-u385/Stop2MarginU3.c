/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File Stop2MarginU3.c: The idle task in Stop 2 with the largest margin, for
** escapement_u3.robot (#283).
**
** OSSetStop2Wake takes a margin of up to a microsecond under OS_STOP2_MIN_US, the
** shortest wait slept in Stop 2. With that margin and an event just past the shortest
** wait, LPTIM1's alarm is a tick away or none: it was met before the idle task slept,
** its flag then cleared, and the chip slept until LPTIM1 came round, 2 s later. The
** count of LPTIM1 being the same then, the kernel's clock lost these 2 s, and nothing
** was counted late: the events that did not come tell it (Escapement_Stop2.c).
**
** Here a periodic task sets a timer event, whose delay grows by 5 us an instance from
** just under OS_STOP2_MIN_US to some ten ticks of LPTIM1 over it, a tick being 30.5 us,
** then starts again. The event signals a task, which reads by how much it is off on
** TIM2, the kernel's time. Nothing else wakes the chip before the next period.
**
** Results, in words: 0 marker, 1 events measured, 2 the most an event was off, in us,
** 3 entries into Stop 2, 4 wake-ups past the next event, 5 1 if Stop 2 could not be set
** up (no LSE).
** Platform version: STM32U385 (NUCLEO-U385RG-Q).
*/

#include "Escapement.h"
#include "Escapement_Timer.h"
#include "Escapement_Stop2.h"
#include "Escapement_TimerEvent.h"

#define MARKER      0x534D5247u          /* "SMRG" */
#define PERIOD      20000                /* us */
#define DELAY_MIN   (OS_STOP2_MIN_US - 50u)
#define DELAY_MAX   (OS_STOP2_MIN_US + 350u)
#define DELAY_STEP  5u

volatile struct {
  UINT32 Marker, Events, OffMax, Entries, Late, NoLSE;
} Results;

static INT32 EventDue;                   // TIM2's time the event is due at

static void EventTask(void *argument);
static void StartTask(void *argument);


int main(void)
{
  void *event;
  OSInitializeSystemClocks();
  #if defined(ESCAPEMENT_VERSION_HARD_PA)
     OSInitProcessorSpeed();
  #endif
  Results.Marker = MARKER;
  OSInitTimerEvent(1,1,OS_IO_TIM4);
  Results.NoLSE = !OSInitStop2();
  OSSetStop2Wake(OS_STOP2_MIN_US);       // brought down to the largest taken
  event = OSCreateEventDescriptor();
  #if defined(ESCAPEMENT_VERSION_SOFT)
     OSCreateSynchronousTask(EventTask,0,1000,0,event,NULL);
     OSCreateTask(StartTask,50,0,PERIOD,PERIOD,1,1,0,event);
  #elif defined(ESCAPEMENT_VERSION_HARD_PA)
     OSCreateSynchronousTask(EventTask,20,1000,5,event,NULL);
     OSCreateTask(StartTask,100,0,PERIOD,PERIOD,event);
  #else
     OSCreateSynchronousTask(EventTask,1000,event,NULL);
     OSCreateTask(StartTask,0,PERIOD,PERIOD,event);
  #endif
  return OSStartMultitasking(NULL,NULL);
} /* end of main */


/* StartTask: The next delay. */
static void StartTask(void *argument)
{
  static UINT32 delay = DELAY_MIN;
  EventDue = _OSGetActualTime() + (INT32)delay;
  OSScheduleTimerEvent(argument,delay,OS_IO_TIM4);
  delay = delay < DELAY_MAX ? delay + DELAY_STEP : DELAY_MIN;
  OSEndTask();
} /* end of StartTask */


/* EventTask: How far off the event is, early or late, within the period and across the 2^30 wrap. */
static void EventTask(void *argument)
{
  static BOOL started = FALSE;
  INT32 off = (INT32)((UINT32)(_OSGetActualTime() - EventDue) << 2) >> 2;
  OS_STOP2_COUNTS counts;
  (void)argument;
  if (started) {
     if (off < 0)
        off = -off;
     if (off > (INT32)Results.OffMax)
        Results.OffMax = (UINT32)off;
     Results.Events += 1;
     OSGetStop2Counts(&counts);
     Results.Entries = counts.Entries;
     Results.Late = counts.Late;
  }
  started = TRUE;
  OSSuspendSynchronousTask();
} /* end of EventTask */
