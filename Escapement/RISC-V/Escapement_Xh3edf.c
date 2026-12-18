/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File Escapement_Xh3edf.c: The part in C of the RISC-V layer of the kernel on Xh3edf
** (EscapementXh3edf.h, #207): the unit's lines, and the idle loop. The handlers and the
** end of a task are in Escapement_Xh3edf_a.S.
** Platform version: Hazard3 (RV32IMAC) of escapement-core, with Xh3edf.
*/

#include "Escapement.h"
#include "EscapementXh3edf.h"

#ifdef ESCAPEMENT_VERSION_HARD_XH3EDF

void _OSXh3edfIdleLoop(void);   // called by _OSXh3edfIdle (Escapement_Xh3edf_a.S)

#define OS_CSR_WRITE(csr,value) \
   __asm volatile ("csrw " OS_CSR_XSTR(csr) ", %0" :: "r"((UINT32)(value)) : "memory")

/* _OSXh3edfInitialize: Called by OSStartMultitasking, interrupts off. Line d of the unit,
** interrupt XH3EDF_IRQ_BASE + d, at priority d, four a window of meipra, sixteen a window
** of meiea and meifa (RP2350 datasheet, 3.8.6.1), as escapement-core's sw/edf/edf.c sets
** them: the line of a deeper task higher, so that it preempts the shallower ones only,
** and the devices above them all (_OSIRQSetPriority, Escapement_RISCV.h). The timer
** interrupt, which the overruns raise, is enabled interrupts off: OSStartMultitasking
** clears the bits an image before this one left in EDFOVR before it unmasks them. */
void _OSXh3edfInitialize(void)
{
  UINT32 d;
  for (d = 0; d < XH3EDF_SLOTS; d += 4)
     OS_CSR_WRITE(OS_CSR_MEIPRA, (d | (d + 1) << 4 | (d + 2) << 8 | (d + 3) << 12) << 16 |
                                 (XH3EDF_IRQ_BASE + d) / 4);
  _OSCSRClear(OS_CSR_MEIFA, ((1u << XH3EDF_SLOTS) - 1) << 16 | XH3EDF_IRQ_BASE / 16);
  _OSCSRSet(OS_CSR_MEIEA, ((1u << XH3EDF_SLOTS) - 1) << 16 | XH3EDF_IRQ_BASE / 16);
  __asm volatile ("csrs mie, %0" :: "r"(1u << 7) : "memory");   // MTIE
} /* end of _OSXh3edfInitialize */


/* _OSXh3edfIdleLoop: The idle loop, on the stack _OSXh3edfIdle set: _OSSleep, which takes
** the port's _OSIdleHook (Escapement_Processor.h). */
void _OSXh3edfIdleLoop(void)
{
  _OSSleep();
} /* end of _OSXh3edfIdleLoop */

#endif /* ESCAPEMENT_VERSION_HARD_XH3EDF */
