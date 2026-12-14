/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File BenchDVFSPico2.c: Times the changes of operating point of the DVFS driver of the
** RP2350, without the kernel, as BenchDVFSPico.c does on the RP2040. Built with make
** KERNEL=PA.
**
** Each measurement repeats one change BENCH_REPS times, reading the 1 us counter of
** TIMER0 before and after it, and adds up the differences: the sum over many repetitions
** gives the mean well below the microsecond, provided the phase of the counter is
** unrelated to the change. At 12 MHz the core and the counter run off the same crystal,
** and a loop of fixed length meets the counter at the same phase every time: Dither()
** waits a pseudo-random 0 to 31 turns of a loop before each measurement. Two reads of
** the counter with nothing between them are timed too, at each speed, to be subtracted.
**
** Results holds Done, which becomes 1 at the end, then the sums, in the order listed
** above its definition, over BENCH_REPS repetitions each. tools/pico2_check.py loads the
** image and reads it.
** Platform version: RP2350 (Raspberry Pi Pico 2).
*/

#include "Escapement.h"

#define BENCH_REPS 10000

#define TIMER_TIMERAWL      *((volatile UINT32 *)(0x400B0000 + 0x28))
#define TIMER_DBGPAUSE      *((volatile UINT32 *)(0x400B0000 + 0x2C))
#define RESETS_CLR          *((volatile UINT32 *)(0x40020000 + 0x3000))
#define RESETS_RESET_DONE   *((volatile UINT32 *)(0x40020000 + 0x08))
#define RESETS_TIMER_BIT    (1u << 23)   /* TIMER0 */
#define TICKS_TIMER0_CTRL   *((volatile UINT32 *)(0x40108000 + 0x18))
#define TICKS_TIMER0_CYCLES *((volatile UINT32 *)(0x40108000 + 0x1C))
#define VTOR                *((volatile UINT32 *)0xE000ED08)

/* Sums[0-5]: OSSetProcessorSpeed from one operating point to another, as in Pairs
** Sums[6-8]: two reads of the counter, at 12, 75 and 150 MHz
** Sums[9-10]: _OSRaiseSpeedOnWake from 12 and from 75 MHz, the wake-up path of a slow
**             idle task */
volatile struct {
  UINT32 Done;
  UINT32 Sums[11];
} Results;

static const UINT8 Pairs[6][2] = {{0,2},{2,0},{1,2},{2,1},{0,1},{1,0}};

static void Dither(void)
{
  static UINT32 lfsr = 0xACE1u;
  volatile UINT32 n;
  lfsr = (lfsr >> 1) ^ (-(lfsr & 1u) & 0xB400u);   /* 16-bit Galois LFSR */
  for (n = lfsr & 31; n > 0; n -= 1);
} /* end of Dither */


int main(void)
{
  extern void (* const CortexMxVectorTable[])(void);
  UINT32 i, k, t, sum;
  VTOR = (UINT32)CortexMxVectorTable;
  OSInitializeSystemClocks();
  OSInitProcessorSpeed();
  /* TIMER0 and its 1 us tick, as _OSInitializeTimer sets them (Escapement_Timer.c):
  ** without the kernel, the bench would find them as the image before left them. */
  RESETS_CLR = RESETS_TIMER_BIT;
  while ((RESETS_RESET_DONE & RESETS_TIMER_BIT) == 0);
  TICKS_TIMER0_CTRL = 0;
  TICKS_TIMER0_CYCLES = 12;
  TICKS_TIMER0_CTRL = 1;
  TIMER_DBGPAUSE = 0;   /* the loader leaves core 1 halted: let the counter run anyway */

  for (k = 0; k < 6; k += 1) {
     sum = 0;
     for (i = 0; i < BENCH_REPS; i += 1) {
        OSSetProcessorSpeed(Pairs[k][0]);
        Dither();
        t = TIMER_TIMERAWL;
        OSSetProcessorSpeed(Pairs[k][1]);
        sum += TIMER_TIMERAWL - t;
     }
     Results.Sums[k] = sum;
  }
  for (k = 0; k < 3; k += 1) {
     OSSetProcessorSpeed(k);
     sum = 0;
     for (i = 0; i < BENCH_REPS; i += 1) {
        Dither();
        t = TIMER_TIMERAWL;
        sum += TIMER_TIMERAWL - t;
     }
     Results.Sums[6 + k] = sum;
  }
  for (k = 0; k < 2; k += 1) {
     sum = 0;
     for (i = 0; i < BENCH_REPS; i += 1) {
        OSSetProcessorSpeed(k);
        _OSIdleAsleep = TRUE;
        Dither();
        t = TIMER_TIMERAWL;
        _OSRaiseSpeedOnWake();
        sum += TIMER_TIMERAWL - t;
     }
     Results.Sums[9 + k] = sum;
  }
  Results.Done = 1;
  while (TRUE)
     __asm("WFI");
} /* end of main */
