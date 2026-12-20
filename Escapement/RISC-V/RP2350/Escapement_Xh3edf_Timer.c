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
/* File Escapement_Xh3edf_Timer.c: The timer of the kernel on Xh3edf (#207), linked in
** place of CORTEX-Mx/RP2350/Escapement_Timer.c, which this target does not build. The
** unit counts the kernel's time, in EDFTIME: TIMER0 keeps no alarm of the kernel, its
** 1 us tick left to the timer events (Escapement_TimerEvent.c); the other kernels also
** take two of its alarms. What brings it up is Escapement_Timer.c's
** _OSInitializeTimer, the alarms left out; a fix there goes here too.
** Platform version: RP2350, on escapement-core's Hazard3 with Xh3edf.
*/

#include "Escapement.h"
#include "Escapement_Timer.h"

#ifdef ESCAPEMENT_VERSION_HARD_XH3EDF

/* Escapement_Timer.c measures a round from TIMER0's alarm; here the unit releases the
** tasks, and no alarm opens a round. */
#ifdef ESCAPEMENT_MEASURE_SCHEDULING_COST
   #error "The kernel on Xh3edf has no scheduling cost build (#207)"
#endif

#define TIMER_BASE         0x400B0000   /* TIMER0 */
#define TIMER_DBGPAUSE      *((volatile UINT32 *)(TIMER_BASE + 0x2C))

#define RESETS_BASE         0x40020000
#define RESETS_CLR        *((volatile UINT32 *)(RESETS_BASE + 0x3000))   /* atomic clear alias */
#define RESETS_RESET_DONE   *((volatile UINT32 *)(RESETS_BASE + 0x08))
#define RESETS_TIMER_BIT    (1u << 23)   /* TIMER0 */

/* The 1 us tick of TIMER0, from its generator in the TICKS block (Escapement_Timer.c). */
#define TICKS_TIMER0_CTRL   *((volatile UINT32 *)(0x40108000 + 0x18))
#define TICKS_TIMER0_CYCLES *((volatile UINT32 *)(0x40108000 + 0x1C))
#define TICKS_ENABLE        (1u << 0)

#define TIME_MASK           0x3FFFFFFFu   /* Escapement counts modulo 2^30 */

/* _OSAlarmTime: Escapement_Timer.h's, which Escapement_TimerEvent.c writes as it arms the
** timer events' alarm; the kernel arms none of TIMER0's. */
volatile UINT32 _OSAlarmTime[4];


/* _OSInitializeTimer: Brings TIMER0 out of reset, its tick running and paused while a
** core is halted by the debugger, as Escapement_Timer.c leaves it. */
void _OSInitializeTimer(void)
{
  RESETS_CLR = RESETS_TIMER_BIT;
  while ((RESETS_RESET_DONE & RESETS_TIMER_BIT) == 0);
  TICKS_TIMER0_CTRL = 0;
  TICKS_TIMER0_CYCLES = 12;
  TICKS_TIMER0_CTRL = TICKS_ENABLE;
  TIMER_DBGPAUSE = 0x6;
} /* end of _OSInitializeTimer */


/* _OSGetActualTime: The unit's time, counted modulo 2^30 as on the other kernels: 0 at
** the first arrivals (OSStartMultitasking). */
INT32 _OSGetActualTime(void)
{
  return (INT32)(_OSXh3edfRead(XH3EDF_EDFTIME) & TIME_MASK);
} /* end of _OSGetActualTime */

#endif /* ESCAPEMENT_VERSION_HARD_XH3EDF */
