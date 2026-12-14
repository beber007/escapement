/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File Escapement_Processor.c: Clock tree setup for the RP2350, transposed from the RP2040
** port. The clocks, the crystal oscillator and the PLLs are the same blocks at other
** addresses, with the same registers at the same offsets (RP2350 datasheet; pico-sdk,
** hardware/regs/clocks.h, xosc.h, pll.h, resets.h): the sequence is the RP2040's.
**
** The bootrom leaves the chip on its ring oscillator. The crystal is started and the
** whole tree switched onto it: the 1 us tick of the timer and the UART both need a
** precise reference. The system clock then goes to 150 MHz, the nominal
** frequency of the RP2350, which its core voltage after reset, 1.10 V, supports. The
** reference and peripheral clocks stay on the crystal.
**
** The power-aware variant moves the system clock between three operating points, as on
** the RP2040. The voltage stays at 1.10 V at every point, and the driver changes the
** frequency alone: the datasheet warns that the chip might not run reliably with its core
** at another voltage than 1.1 V (6.3.2), though its operating conditions give 1.05 to
** 1.16 V (14.9.5).
**
** Platform version: RP2350 (Raspberry Pi Pico 2).
*/

#include "Escapement.h"

#define XOSC_BASE            0x40048000
#define XOSC_CTRL            *((volatile UINT32 *)(XOSC_BASE + 0x00))
#define XOSC_STATUS          *((volatile UINT32 *)(XOSC_BASE + 0x04))
#define XOSC_STARTUP         *((volatile UINT32 *)(XOSC_BASE + 0x0C))
#define XOSC_FREQ_RANGE_1_15 0xAA0
#define XOSC_ENABLE          (0xFAB << 12)
#define XOSC_STABLE          (1u << 31)

#define CLOCKS_BASE          0x40010000
#define CLK_REF_CTRL         *((volatile UINT32 *)(CLOCKS_BASE + 0x30))
#define CLK_REF_SELECTED     *((volatile UINT32 *)(CLOCKS_BASE + 0x38))
#define CLK_SYS_CTRL         *((volatile UINT32 *)(CLOCKS_BASE + 0x3C))
#define CLK_SYS_SELECTED     *((volatile UINT32 *)(CLOCKS_BASE + 0x44))
#define CLK_REF_DIV          *((volatile UINT32 *)(CLOCKS_BASE + 0x34))
#define CLK_SYS_DIV          *((volatile UINT32 *)(CLOCKS_BASE + 0x40))
#define CLK_PERI_DIV         *((volatile UINT32 *)(CLOCKS_BASE + 0x4C))
#define CLK_DIV_1            0x00010000u   /* INT = 1, FRAC = 0, as after reset */
#define CLK_PERI_CTRL        *((volatile UINT32 *)(CLOCKS_BASE + 0x48))
#define CLOCKS_SLEEP_EN0     *((volatile UINT32 *)(CLOCKS_BASE + 0xB4))
#define CLOCKS_SLEEP_EN1     *((volatile UINT32 *)(CLOCKS_BASE + 0xB8))
#define CLK_PERI_ENABLE      (1u << 11)

#define CLK_REF_SRC_XOSC     2
#define CLK_SYS_SRC_REF      0
#define CLK_SYS_SRC_AUX      1
#define CLK_SYS_AUXSRC_PLL   (0u << 5)
#define CLK_PERI_AUXSRC_XOSC (4u << 5)

#define RESETS_CLR           *((volatile UINT32 *)(0x40020000 + 0x3000))
#define RESETS_DONE          *((volatile UINT32 *)(0x40020000 + 0x08))
#define RESETS_PLL_SYS_BIT   (1u << 14)

#define PLL_SYS_BASE         0x40050000
#define PLL_CS               *((volatile UINT32 *)(PLL_SYS_BASE + 0x00))
#define PLL_PWR              *((volatile UINT32 *)(PLL_SYS_BASE + 0x04))
#define PLL_FBDIV_INT        *((volatile UINT32 *)(PLL_SYS_BASE + 0x08))
#define PLL_PRIM             *((volatile UINT32 *)(PLL_SYS_BASE + 0x0C))
#define PLL_CS_LOCK          (1u << 31)
#define PLL_PWR_PD           (1u << 0)
#define PLL_PWR_POSTDIVPD    (1u << 3)
#define PLL_PWR_VCOPD        (1u << 5)
#define PLL_PRIM_150MHZ      ((5u << 16) | (2u << 12))
#define PLL_PRIM_75MHZ       ((5u << 16) | (4u << 12))

/* Start-up delay of the crystal, in batches of 256 cycles: the millisecond of a 12 MHz
** crystal, 47, times the 6 the pico-sdk applies by default for slow-starting oscillators
** (PICO_XOSC_STARTUP_DELAY_MULTIPLIER, hardware/xosc.h), where the RP2040 port took 1. */
#define XOSC_STARTUP_DELAY   (47 * 6)


void (*_OSIdleHook)(void) = NULL;


/* OSInitializeSystemClocks: Switches the reference, system and peripheral clocks onto the
** 12 MHz crystal, then the system clock onto the PLL at 150 MHz. Must be called before
** anything that depends on time, which includes _OSInitializeTimer and the UART. */
void OSInitializeSystemClocks(void)
{
  volatile UINT32 i;
  /* Every clock on through SLEEP, as after a power-on, as on the RP2040: a debugger's
  ** reset leaves the CLOCKS block alone, and an image loaded after one that gated them
  ** (Escapement_SleepGate.c) slept with the bus gated, the debugger reading zeros from
  ** all of it (2026-10-04). */
  CLOCKS_SLEEP_EN0 = 0xFFFFFFFFu;
  CLOCKS_SLEEP_EN1 = 0x7FFFFFFFu;
  /* Start the crystal and wait for it to settle. */
  XOSC_STARTUP = XOSC_STARTUP_DELAY;
  XOSC_CTRL = XOSC_FREQ_RANGE_1_15 | XOSC_ENABLE;
  while ((XOSC_STATUS & XOSC_STABLE) == 0);
  /* Reference clock onto the crystal, then system clock onto the reference. Each switch
  ** is acknowledged by a bit of the SELECTED register. */
  CLK_REF_CTRL = CLK_REF_SRC_XOSC;
  while ((CLK_REF_SELECTED & (1u << CLK_REF_SRC_XOSC)) == 0);
  /* SRC alone: the RP2350 comes out of reset with clk_sys on the auxiliary mux, itself on
  ** the ring oscillator (RP2350 datasheet, CLK_SYS_CTRL, SRC 1 and AUXSRC 2 at reset),
  ** and the auxiliary source may change only once the glitchless mux has left it
  ** (8.1.3.2). Writing 0 to the whole register, as the RP2040's port once did, there the
  ** reset value, would turn the auxiliary mux to the PLL, still in reset, while clk_sys
  ** runs through it. */
  CLK_SYS_CTRL &= ~(UINT32)CLK_SYS_SRC_AUX;
  while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_REF)) == 0);
  /* Both dividers back to 1: a firmware run before may have changed them, and a reset of
  ** the cores by the debugger leaves the clocks as they were. The pico-sdk's left clk_ref
  ** divided by 2 on the Pico 2 of the bench, and TIMER0, which counts microseconds of
  ** it, ran at half speed under SleepPico2 (2026-10-03). */
  CLK_REF_DIV = CLK_DIV_1;
  CLK_SYS_DIV = CLK_DIV_1;
  /* Peripheral clock straight onto the crystal, so the UART keeps dividing a known 12 MHz
  ** whatever the system clock does afterwards. */
  /* Its aux mux changes only with the generator stopped, some cycles of the clock it ran
  ** on given for that (datasheet, "Clock generators"): an image started without a reset
  ** of the chip finds clk_peri on and on clk_sys, as the pico-sdk leaves it. */
  CLK_PERI_CTRL = 0;
  for (i = 0; i < 4; i += 1);
  CLK_PERI_DIV = CLK_DIV_1;              // the RP2040's clk_peri has no divider
  CLK_PERI_CTRL = CLK_PERI_AUXSRC_XOSC;
  CLK_PERI_CTRL = CLK_PERI_ENABLE | CLK_PERI_AUXSRC_XOSC;
  /* System clock to 150 MHz: the 12 MHz crystal multiplied by 125 gives a 1500 MHz VCO,
  ** divided by 5 then by 2, as the pico-sdk does for the RP2350. */
  RESETS_CLR = RESETS_PLL_SYS_BIT;
  while ((RESETS_DONE & RESETS_PLL_SYS_BIT) == 0);
  /* Off first, in case a firmware before left it running with other dividers, as the
  ** pico-sdk does (pll_init): its lock would otherwise be read from the old ones. */
  PLL_PWR = 0xFFFFFFFFu;
  PLL_FBDIV_INT = 0;
  PLL_CS = 1;                      /* REFDIV = 1 */
  PLL_FBDIV_INT = 125;
  PLL_PWR &= ~(PLL_PWR_PD | PLL_PWR_VCOPD);
  while ((PLL_CS & PLL_CS_LOCK) == 0);
  PLL_PRIM = PLL_PRIM_150MHZ;
  PLL_PWR &= ~PLL_PWR_POSTDIVPD;
  /* Switch glitchlessly: park on the reference, select the PLL as auxiliary source, then
  ** take the auxiliary. */
  CLK_SYS_CTRL = CLK_SYS_SRC_REF;
  while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_REF)) == 0);
  CLK_SYS_CTRL = CLK_SYS_AUXSRC_PLL | CLK_SYS_SRC_REF;
  CLK_SYS_CTRL = CLK_SYS_AUXSRC_PLL | CLK_SYS_SRC_AUX;
  while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_AUX)) == 0);
} /* end of OSInitializeSystemClocks */


#ifdef ESCAPEMENT_VERSION_HARD_PA

/* The core's regulator in POWMAN: VSEL in 50 mV steps from 0.55 V, 11 for 1.10 V. Its
** register is written with the key of POWMAN, once VREG_CTRL has unlocked it (RP2350
** datasheet, POWMAN; pico-sdk, hardware/regs/powman.h). */
#define POWMAN_VREG_CTRL_SET *((volatile UINT32 *)(0x40100000 + 0x2000 + 0x04))
#define POWMAN_VREG          *((volatile UINT32 *)(0x40100000 + 0x0C))
#define POWMAN_KEY           0x5AFE0000u
#define VREG_UNLOCK          (1u << 13)
#define VREG_UPDATING        (1u << 15)
#define VREG_VSEL_MASK       (0x1Fu << 4)
#define VSEL_1_10V           11u

/* Work done at each operating point relative to the fastest, times 256, the fastest left
** out. Rounded down, so that the kernel never credits a task with more work than it did. */
const UINT8 _OSSlowdownRatios[] = {20,    /*  12 / 150 * 256 = 20.48 */
                                   128};  /*  75 / 150 * 256 = 128   */

static UINT8 CurrentSpeed = OS_MAX_SPEED;

static void SetSystemClock(UINT8 speed);


/* OSInitProcessorSpeed: Sets the core voltage to 1.10 V, that of every operating point.
** It is the value after reset, but an image run before may have left another: SleepPico2
** built with RUN_VSEL=9 leaves 1.00 V. */
void OSInitProcessorSpeed(void)
{
  POWMAN_VREG_CTRL_SET = POWMAN_KEY | VREG_UNLOCK;
  while (POWMAN_VREG & VREG_UPDATING);
  POWMAN_VREG = POWMAN_KEY | (POWMAN_VREG & ~VREG_VSEL_MASK & 0xFFFFu) | (VSEL_1_10V << 4);
  while (POWMAN_VREG & VREG_UPDATING);
  CurrentSpeed = OS_MAX_SPEED;
} /* end of OSInitProcessorSpeed */


UINT8 OSGetProcessorSpeed(void)
{
  return CurrentSpeed;
} /* end of OSGetProcessorSpeed */


/* OSSetProcessorSpeed: Moves to another operating point. The kernel calls it from tasks
** and from the timer handler alike, so the change is done with interrupts masked. There
** is no lock of the PLL to wait for: it keeps running at 1500 MHz. */
void OSSetProcessorSpeed(UINT8 speed)
{
  UINT32 primask = _OSMaskInterrupts();
  if (speed != CurrentSpeed && speed <= OS_MAX_SPEED) {
     OSTrace(OS_TRACE_SPEED,speed,CurrentSpeed);
     SetSystemClock(speed);
     CurrentSpeed = speed;
  }
  _OSRestoreInterrupts(primask);
} /* end of OSSetProcessorSpeed */


/* _OSRaiseSpeedOnWake: OSSetProcessorSpeed(OS_MAX_SPEED) for the interrupt that wakes the
** idle task, everything of which runs at the sleep speed: only the tests the way up
** needs, and from 12 MHz no parking of clk_sys on the reference, where it already is. The
** flag of the idle task is tested and cleared with interrupts masked, so that an
** interrupt of higher priority arriving meanwhile raises the speed itself rather than run
** slow. */
void _OSRaiseSpeedOnWake(void)
{
  UINT32 primask = _OSMaskInterrupts();
  if (_OSIdleAsleep) {
     _OSIdleAsleep = FALSE;
     if (CurrentSpeed != OS_MAX_SPEED) {
        OSTrace(OS_TRACE_SPEED,OS_MAX_SPEED,CurrentSpeed);
        if (CurrentSpeed == OS_12MHZ_SPEED) {
           /* clk_sys runs from the reference, with the PLL already its auxiliary source. */
           PLL_PRIM = PLL_PRIM_150MHZ;
           CLK_SYS_CTRL = CLK_SYS_AUXSRC_PLL | CLK_SYS_SRC_AUX;
           while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_AUX)) == 0);
        }
        else
           SetSystemClock(OS_MAX_SPEED);
        CurrentSpeed = OS_MAX_SPEED;
     }
  }
  _OSRestoreInterrupts(primask);
} /* end of _OSRaiseSpeedOnWake */


/* SetSystemClock: The PLL keeps running at 1500 MHz. clk_sys is parked on clk_ref, which
** already is the 12 MHz operating point, then for the others the post divider is changed
** while nothing uses it and the auxiliary source taken back, glitchlessly both ways, as
** on the RP2040. */
static void SetSystemClock(UINT8 speed)
{
  CLK_SYS_CTRL = CLK_SYS_AUXSRC_PLL | CLK_SYS_SRC_REF;
  while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_REF)) == 0);
  if (speed == OS_12MHZ_SPEED)
     return;
  PLL_PRIM = (speed == OS_75MHZ_SPEED) ? PLL_PRIM_75MHZ : PLL_PRIM_150MHZ;
  CLK_SYS_CTRL = CLK_SYS_AUXSRC_PLL | CLK_SYS_SRC_AUX;
  while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_AUX)) == 0);
} /* end of SetSystemClock */

#endif /* ESCAPEMENT_VERSION_HARD_PA */


/* _OSLowerSystemClock: clk_sys onto clk_ref, the crystal, through the glitchless mux, the
** auxiliary one left on the PLL, then PLL_SYS powered down, its dividers kept. SLEEP with
** PLL_SYS running drew 4.5 mA on the Pico 2 at 5 V, 2.0 with it stopped (SleepPico2,
** 2026-10-03). */
void _OSLowerSystemClock(void)
{
  CLK_SYS_CTRL = CLK_SYS_AUXSRC_PLL | CLK_SYS_SRC_REF;
  while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_REF)) == 0);
  PLL_PWR = 0xFFFFFFFFu;
} /* end of _OSLowerSystemClock */


/* _OSRaiseSystemClock: PLL_SYS powered up on the dividers it had, its lock awaited before
** its post-dividers, then clk_sys back onto it, but left on the reference at the
** power-aware kernel's 12 MHz point, which runs from it. */
void _OSRaiseSystemClock(void)
{
  PLL_PWR &= ~(PLL_PWR_PD | PLL_PWR_VCOPD);
  while ((PLL_CS & PLL_CS_LOCK) == 0);
  PLL_PWR &= ~PLL_PWR_POSTDIVPD;
  #ifdef ESCAPEMENT_VERSION_HARD_PA
     if (CurrentSpeed == OS_12MHZ_SPEED)
        return;
  #endif
  CLK_SYS_CTRL = CLK_SYS_AUXSRC_PLL | CLK_SYS_SRC_AUX;
  while ((CLK_SYS_SELECTED & (1u << CLK_SYS_SRC_AUX)) == 0);
} /* end of _OSRaiseSystemClock */
