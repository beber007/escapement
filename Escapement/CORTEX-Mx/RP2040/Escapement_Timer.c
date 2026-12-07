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
/* File Escapement_Timer.c: Hardware abstract timer layer for the RP2040.
**
** The RP2040 timer is a free running 64-bit counter fed by a fixed 1 us tick derived from
** clk_ref, and therefore independent of the core clock. Changing the core frequency, as
** the power-aware variant does, does not move the kernel's time base — unlike the STM32,
** where the timer clock follows the core clock through the APB prescaler.
**
** Escapement expects a counter that wraps at 2^30 and signals each wraparound, so that it
** can shift all its time values back. The RP2040 counter never wraps within any practical
** run, so the wraparound is reproduced with a second alarm armed on each 2^30 boundary:
**   ALARM0 carries the deadline set by _OSSetTimer;
**   ALARM1 marks the 2^30 boundary and plays the role of the overflow interrupt.
**
** Platform version: RP2040 (Raspberry Pi Pico).
*/

#include "Escapement.h"
#include "Escapement_Timer.h"

#define TIMER_BASE          0x40054000
#define TIMER_ALARM0        *((volatile UINT32 *)(TIMER_BASE + 0x10))
#define TIMER_ALARM1        *((volatile UINT32 *)(TIMER_BASE + 0x14))
#define TIMER_ARMED         *((volatile UINT32 *)(TIMER_BASE + 0x20))
#define TIMER_DBGPAUSE      *((volatile UINT32 *)(TIMER_BASE + 0x2C))
#define TIMER_TIMERAWL      *((volatile UINT32 *)(TIMER_BASE + 0x28))
#define TIMER_INTR          *((volatile UINT32 *)(TIMER_BASE + 0x34))
/* INTE and INTF are shared with the alarms of Escapement_TimerEvent.c: each side sets and
** clears its own bits through the atomic aliases of the register block, which a read-
** modify-write interrupted by the other side would not be. */
#define TIMER_INTE_SET      *((volatile UINT32 *)(TIMER_BASE + 0x2000 + 0x38))
#define TIMER_INTE_CLR      *((volatile UINT32 *)(TIMER_BASE + 0x3000 + 0x38))
#define TIMER_INTF_SET      *((volatile UINT32 *)(TIMER_BASE + 0x2000 + 0x3C))
#define TIMER_INTF_CLR      *((volatile UINT32 *)(TIMER_BASE + 0x3000 + 0x3C))

#define RESETS_BASE         0x4000C000
#define RESETS_CLR        *((volatile UINT32 *)(RESETS_BASE + 0x3000))   /* atomic clear alias */
#define RESETS_RESET_DONE   *((volatile UINT32 *)(RESETS_BASE + 0x08))
#define RESETS_TIMER_BIT    (1u << 21)

/* The 1 us tick of the timer is produced by the watchdog tick generator, which must be
** told how many clk_ref cycles make a microsecond. On a Raspberry Pi Pico clk_ref is the
** 12 MHz crystal. */
#define WATCHDOG_TICK       *((volatile UINT32 *)(0x40058000 + 0x2C))
#define WATCHDOG_TICK_ENABLE (1u << 9)

#define NVIC_ISER           *((volatile UINT32 *)0xE000E100)
#define NVIC_ICPR           *((volatile UINT32 *)0xE000E280)
#define NVIC_IPR            ((volatile UINT32 *)0xE000E400)

#define ALARM0_BIT          0x1
#define ALARM1_BIT          0x2
#define TIME_MASK           0x3FFFFFFFu   /* Escapement counts modulo 2^30 */

/* Value of the counter when the kernel started. The RP2040 counter is free running since
** power-up and is never reset, whereas Escapement expects its clock to start near zero: on
** a board that has been running for a while the kernel would otherwise believe every
** deadline already missed. All kernel times are therefore counted from this origin. */
static UINT32 TimeOrigin = 0;

volatile UINT32 _OSAlarmTime[4];

/* Interrupt cause marked by the ISR and processed by the lower priority handler
** _OSTimerInterruptHandler. */
volatile BOOL _OSOverflowInterruptFlag = FALSE;
volatile BOOL _OSComparatorInterruptFlag = FALSE;

#ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
   /* Cost of a scheduling round, in microseconds: from the hardware timer interrupt
   ** that signals an arrival, to the next call of _OSSetTimer, which arms the next
   ** deadline or finds it passed. Covers the interrupt, the software timer handler, the
   ** transfer of arrivals to the ready queue and the election of the next task. Read
   ** over SWD. The alarm can preempt _OSSetTimer: CostRound tells the round it opens
   ** from the one the call closes (issue #154). */
   volatile UINT32 _OSCostLast = 0;
   volatile UINT32 _OSCostMax = 0;
   volatile UINT32 _OSCostSum = 0;
   volatile UINT32 _OSCostCount = 0;
   static volatile UINT32 CostStart = 0;
   static volatile BOOL CostPending = FALSE;
   static volatile UINT32 CostRound = 0;
   /* The same rounds in cycles of the core: the timer's microsecond holds 125 of them at
   ** 125 MHz, and a few cycles more can move its reading by a whole one (issue #76). The
   ** Cortex-M0+ has no cycle counter; SysTick's counter stands for one, on the
   ** processor's clock, with no interrupt: the port only pends its exception by hand. It
   ** counts down, on 24 bits (ARMv6-M Architecture Reference Manual, B3.3).
   ** _OSCostCyclesSum wraps after some 34 s of rounds alone at 125 MHz:
   ** tools/measure_cost.sh leaves the cycles out of a run that could reach it. */
   volatile UINT32 _OSCostCyclesLast = 0;
   volatile UINT32 _OSCostCyclesMax = 0;
   volatile UINT32 _OSCostCyclesMin = 0xFFFFFFFF;
   volatile UINT32 _OSCostCyclesSum = 0;
   static volatile UINT32 CostStartCycles = 0;
   #define SYST_CSR         *((volatile UINT32 *)0xE000E010)
   #define SYST_RVR         *((volatile UINT32 *)0xE000E014)
   #define SYST_CVR         *((volatile UINT32 *)0xE000E018)
#endif


#ifdef ESCAPEMENT_TRACE
   volatile OS_TRACE_ENTRY _OSTrace[OS_TRACE_SIZE];
   volatile UINT32 _OSTraceCount = 0;
   volatile UINT32 _OSTraceFrozen = 0;

   /* _OSTraceEvent: Appends an event to the ring buffer, interrupts masked for the few
   ** instructions it takes, since interrupts of every priority leave events too. */
   void _OSTraceEvent(UINT8 event, UINT8 arg, UINT16 extra)
   {
     UINT32 primask;
     volatile OS_TRACE_ENTRY *entry;
     __asm volatile ("MRS %0, PRIMASK" : "=r" (primask) :: "memory");
     _OSDisableInterrupts();
     if (_OSTraceFrozen) {
        __asm volatile ("MSR PRIMASK, %0" :: "r" (primask) : "memory");
        return;
     }
     entry = &_OSTrace[_OSTraceCount & (OS_TRACE_SIZE - 1)];
     entry->Time = TIMER_TIMERAWL;
     entry->Event = event;
     entry->Arg = arg;
     entry->Extra = extra;
     _OSTraceCount += 1;
     __asm volatile ("MSR PRIMASK, %0" :: "r" (primask) : "memory");
   } /* end of _OSTraceEvent */
#endif


/* Minimal descriptor retrieved by _OSIOHandler; its first field is the handler. */
typedef struct TIMER_ISR_DATA {
  void (*TimerIntHandler)(struct TIMER_ISR_DATA *);
} TIMER_ISR_DATA;

static TIMER_ISR_DATA Alarm0Descriptor;
static TIMER_ISR_DATA Alarm1Descriptor;

static void Alarm0Handler(struct TIMER_ISR_DATA *descriptor);
static void Alarm1Handler(struct TIMER_ISR_DATA *descriptor);


#ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
/* CloseCostRound: Counts the round the alarm opened, if it is still round number round
** and still open, up to end and endCycles, which _OSSetTimer read. An alarm since then
** opened a later one: the round before goes uncounted, and a later call closes the new
** one. The state of the round is read and cleared with the interrupts masked, so that
** the alarm cannot change it in between. */
static void CloseCostRound(UINT32 round, UINT32 end, UINT32 endCycles)
{
  UINT32 saved, cost = 0, cycles = 0;
  BOOL closed = FALSE;
  saved = _OSMaskInterrupts();
  if (CostPending && CostRound == round) {
     cycles = (CostStartCycles - endCycles) & 0xFFFFFF;
     cost = end - CostStart;
     CostPending = FALSE;
     closed = TRUE;
  }
  _OSRestoreInterrupts(saved);
  if (closed) {
     _OSCostCyclesLast = cycles;
     _OSCostCyclesSum += cycles;
     if (cycles > _OSCostCyclesMax)
        _OSCostCyclesMax = cycles;
     if (cycles < _OSCostCyclesMin)
        _OSCostCyclesMin = cycles;
     _OSCostLast = cost;
     _OSCostSum += cost;
     _OSCostCount += 1;
     if (cost > _OSCostMax)
        _OSCostMax = cost;
  }
} /* end of CloseCostRound */
#endif


/* ArmOverflowAlarm: Arms ALARM1 on the next 2^30 boundary of the counter. */
static void ArmOverflowAlarm(void)
{
  UINT32 raw = TIMER_TIMERAWL;
  _OSAlarmTime[1] = raw + ((TIME_MASK + 1) - ((raw - TimeOrigin) & TIME_MASK));
  TIMER_ALARM1 = _OSAlarmTime[1];
} /* end of ArmOverflowAlarm */


/* SetIRQPriority: Sets the priority of a peripheral interrupt. The Cortex-M0+ holds 4
** priority levels in the 2 most significant bits of each byte of the IPR words, which
** group 4 interrupts each. */
static void SetIRQPriority(UINT8 irq, UINT8 priority)
{
  UINT32 word = NVIC_IPR[irq >> 2];
  UINT8 shift = (irq & 0x3) << 3;
  word &= ~(0xFFu << shift);
  /* Only the 2 most significant bits of the byte are implemented; masking keeps a
  ** priority above 3 from spilling into the neighbouring interrupt. */
  word |= ((UINT32)((priority << 6) & 0xFF) << shift);
  NVIC_IPR[irq >> 2] = word;
} /* end of SetIRQPriority */


/* _OSInitializeTimer: Brings the timer out of reset and prepares its two alarms, without
** starting to count arrivals. The kernel calls _OSStartTimer later, from the idle task. */
void _OSInitializeTimer(void)
{
  /* Release the timer from reset and wait for it to answer.
  ** Through the atomic clear alias: core 1 may be running already, and a read-
  ** modify-write of RESETS put back in reset what it released meanwhile (pico-sdk,
  ** unreset_block). */
  RESETS_CLR = RESETS_TIMER_BIT;
  while ((RESETS_RESET_DONE & RESETS_TIMER_BIT) == 0);
  /* Produce the 1 us tick from the 12 MHz reference clock. */
  WATCHDOG_TICK = WATCHDOG_TICK_ENABLE | 12;
  /* The RP2040 freezes its timer as soon as a core is halted by the debugger. Keeping that
  ** behaviour is deliberate: without it, every inspection lets the kernel's clock run on
  ** while the tasks are stopped, and on resume the kernel finds every deadline missed —
  ** which trips its overload guard as soon as a task has a short period.
  ** Measuring is the one case that wants the opposite. The probe has to hold a core
  ** halted while it loads the image, which freezes the clock; the kernel then arms a
  ** deadline computed on a stopped clock, and since an alarm of the RP2040 fires on
  ** equality, a deadline the counter has already passed once it resumes is never
  ** reached again. Letting the clock run from the start avoids that dead end. */
  #ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
     TIMER_DBGPAUSE = 0x0;   /* wall time, including across debugger halts */
     SYST_RVR = 0xFFFFFF;
     SYST_CVR = 0;
     SYST_CSR = 0x5;         /* the processor's clock, enabled, no interrupt */
  #else
     TIMER_DBGPAUSE = 0x7;
  #endif
  /* Disarm both alarms and clear any pending cause. */
  TIMER_INTE_CLR = ALARM0_BIT | ALARM1_BIT;
  TIMER_ARMED = ALARM0_BIT | ALARM1_BIT;
  TIMER_INTR = ALARM0_BIT | ALARM1_BIT;
  TIMER_INTF_CLR = ALARM0_BIT | ALARM1_BIT;
  /* Install the two handlers and enable their interrupts. */
  Alarm0Descriptor.TimerIntHandler = Alarm0Handler;
  Alarm1Descriptor.TimerIntHandler = Alarm1Handler;
  OSSetISRDescriptor(OS_IO_TIMER_0, &Alarm0Descriptor);
  OSSetISRDescriptor(OS_IO_TIMER_1, &Alarm1Descriptor);
  SetIRQPriority(OS_IO_TIMER_0, TIMER_PRIORITY);
  SetIRQPriority(OS_IO_TIMER_1, TIMER_PRIORITY);
  /* A reset of the processors alone, as a debugger does to load an image, leaves the timer
  ** as the previous program left it: an alarm still armed fires, and the NVIC keeps its
  ** interrupt pending although it is not enabled. Taken as soon as it is, that interrupt
  ** ran the kernel before the idle task had set the origin of time. The causes are cleared
  ** above; the pending state is cleared here. */
  NVIC_ICPR = (1u << OS_IO_TIMER_0) | (1u << OS_IO_TIMER_1);
  NVIC_ISER = (1u << OS_IO_TIMER_0) | (1u << OS_IO_TIMER_1);
} /* end of _OSInitializeTimer */


/* _OSStartTimer: Starts scheduling arrivals. The counter is already running, so this only
** arms the wraparound alarm and forces a first comparator interrupt, which gives the
** kernel the opportunity to compute its first deadline. */
void _OSStartTimer(void)
{
  TimeOrigin = TIMER_TIMERAWL;
  ArmOverflowAlarm();
  TIMER_INTE_SET = ALARM0_BIT | ALARM1_BIT;
  TIMER_INTF_SET = ALARM0_BIT;   // force the first comparator interrupt
} /* end of _OSStartTimer */


/* _OSGetActualTime: Returns the current time, counted modulo 2^30. */
INT32 _OSGetActualTime(void)
{
  return (INT32)((TIMER_TIMERAWL - TimeOrigin) & TIME_MASK);
} /* end of _OSGetActualTime */


/* _OSTimerIsOverflow: Tells whether the counter passed a 2^30 boundary since the last
** call, in which case the kernel shifts all its time values back by that amount. */
BOOL _OSTimerIsOverflow(INT32 shiftTimeLimit)
{
  if (_OSOverflowInterruptFlag) {
     _OSOverflowInterruptFlag = FALSE;
     return TRUE;
  }
  return FALSE;
} /* end of _OSTimerIsOverflow */


/* _OSSetTimer: Arms the comparator on the next arrival time.
** Returned value: TRUE when the deadline lies ahead, FALSE when it already passed, in
**   which case the caller processes it immediately. */
BOOL _OSSetTimer(INT32 nextArrivalTime)
{
  #ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
     /* Read before the time: a round opened after it is not this call's. */
     UINT32 costRound = CostRound;
  #endif
  UINT32 raw = TIMER_TIMERAWL;
  #ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
     UINT32 endCycles = SYST_CVR;
  #endif
  UINT32 now = raw - TimeOrigin;
  UINT32 target = (UINT32)nextArrivalTime;
  #ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
     CloseCostRound(costRound, raw, endCycles);
  #endif
  if (target > (now & TIME_MASK)) {
     /* Keep the armed value: reading ALARM0 back does not return it, the register is
     ** cleared as soon as the alarm fires. */
     UINT32 deadline = raw + (target - (now & TIME_MASK));
     _OSAlarmTime[0] = deadline;
     TIMER_ALARM0 = deadline;
     /* The counter may have moved past the deadline while it was being armed. */
     if ((INT32)(deadline - TIMER_TIMERAWL) > 0) {
        OSTrace(OS_TRACE_SET_TIMER,1,(UINT16)(deadline - raw));
        return TRUE;
     }
  }
  OSTrace(OS_TRACE_SET_TIMER,0,0);
  /* Disarm, then drop any cause the alarm may have raised while it was being set: the
  ** caller is told the deadline has passed and processes the arrival itself. The NVIC
  ** may hold the interrupt pending already; the handler then finds nothing due and
  ** only runs a round for nothing. */
  TIMER_ARMED = ALARM0_BIT;
  TIMER_INTR = ALARM0_BIT;
  return FALSE;
} /* end of _OSSetTimer */


/* Alarm0Handler: Comparator interrupt, a task arrival is due. */
static void Alarm0Handler(struct TIMER_ISR_DATA *descriptor)
{
  #ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
     CostStart = TIMER_TIMERAWL;
     CostStartCycles = SYST_CVR;
     CostRound += 1;
     CostPending = TRUE;
  #endif
  OSTrace(OS_TRACE_ALARM0,0,0);
  TIMER_INTF_CLR = ALARM0_BIT; // release a possibly forced interrupt
  TIMER_INTR = ALARM0_BIT;     // acknowledge
  _OSComparatorInterruptFlag = TRUE;
  _OSGenerateSoftTimerInterrupt();
} /* end of Alarm0Handler */


/* Alarm1Handler: The counter passed a 2^30 boundary; rearm for the next one. */
static void Alarm1Handler(struct TIMER_ISR_DATA *descriptor)
{
  OSTrace(OS_TRACE_ALARM1,0,0);
  TIMER_INTR = ALARM1_BIT;     // acknowledge
  ArmOverflowAlarm();
  _OSOverflowInterruptFlag = TRUE;
  _OSGenerateSoftTimerInterrupt();
} /* end of Alarm1Handler */
