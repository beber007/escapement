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
** interrupt XH3EDF_IRQ_BASE + d, at priority d, or d + 1 under ESCAPEMENT_FIRM, whose
** last line is at 0; four a window of meipra, sixteen a window
** of meiea and meifa (RP2350 datasheet, 3.8.6.1), as escapement-core's sw/edf/edf.c sets
** them: the line of a deeper task higher, so that it preempts the shallower ones only,
** and the devices above them all (_OSIRQSetPriority, Escapement_RISCV.h). The timer
** interrupt, which the overruns raise, is enabled interrupts off: OSStartMultitasking
** clears the bits an image before this one left in EDFOVR before it unmasks them.
** Under ESCAPEMENT_FIRM the last line, of the tests of optional instances, takes priority
** 0 and the others one more each: any task preempts a test. */
#ifdef ESCAPEMENT_FIRM
   #define ABOVE_ADMIT 0x1111u
#else
   #define ABOVE_ADMIT 0u
#endif
void _OSXh3edfInitialize(void)
{
  UINT32 d;
  for (d = 0; d < XH3EDF_SLOTS; d += 4)
     OS_CSR_WRITE(OS_CSR_MEIPRA, ((d | (d + 1) << 4 | (d + 2) << 8 | (d + 3) << 12) +
                                  ABOVE_ADMIT) << 16 | (XH3EDF_IRQ_BASE + d) / 4);
  _OSCSRClear(OS_CSR_MEIFA, ((1u << XH3EDF_SLOTS) - 1) << 16 | XH3EDF_IRQ_BASE / 16);
  _OSCSRSet(OS_CSR_MEIEA, ((1u << XH3EDF_SLOTS) - 1) << 16 | XH3EDF_IRQ_BASE / 16);
  #ifdef ESCAPEMENT_FIRM
     _OSCSRClear(OS_CSR_MEIPRA, 0xF000u << 16 | XH3EDF_IRQ_ADMIT / 4);
     _OSCSRClear(OS_CSR_MEIFA, 1u << 31 | XH3EDF_IRQ_ADMIT / 16);
     _OSCSRSet(OS_CSR_MEIEA, 1u << 31 | XH3EDF_IRQ_ADMIT / 16);
  #endif
  #ifdef ESCAPEMENT_UMODE
     __asm volatile ("csrw mscratch, zero");   // machine mode runs (MACHINE_STACK)
  #endif
  __asm volatile ("csrs mie, %0" :: "r"(1u << 7) : "memory");   // MTIE
} /* end of _OSXh3edfInitialize */


/* _OSXh3edfIdleLoop: The idle loop, on the stack _OSXh3edfIdle set: _OSSleep, which takes
** the port's _OSIdleHook (Escapement_Processor.h). */
void _OSXh3edfIdleLoop(void)
{
  _OSSleep();
} /* end of _OSXh3edfIdleLoop */


#ifdef ESCAPEMENT_UMODE
/* User mode's memory (EscapementHard.h, "USER MODE"). The PMP's regions, the lowest
** that matches deciding: 0, the stack's guard (Escapement_RISCV.c); 1, what user mode
** writes; 2, the SRAM, the code and what user mode may only read; 3, the peripherals
** OSSetUserDevices opens. Region 2 is the whole of 0x2xxxxxxx, over which
** escapement-core's SoC repeats its SRAM: a region 3 as wide as it is given opens none
** of these copies to a write. The RP2350's Hazard3 takes R from bit 2 of a region's
** byte and X from bit 0, the other way round from the specification (its erratum E6),
** which escapement-core's keeps. */
#define PMP_READ_WRITE 0x1Eu   /* NAPOT, W and bit 2 */
#define PMP_READ_CODE  0x1Du   /* NAPOT, bits 2 and 0 */
#define NAPOT(base,size) (((base) | ((size) / 2 - 1)) >> 2)
#define BadRegion(base,size) \
        ((size) < 32 || ((size) & ((size) - 1)) != 0 || ((base) & ((size) - 1)) != 0)

void *_OSXh3edfUserTop;       // the user stack's top; the handler's, as the next two
void *_OSXh3edfUserStack;     // where the next user task launched starts it
void (*_OSXh3edfUserIdle)(UINT32) = NULL;

BOOL OSSetUserMemory(void *base, UINT32 size, UINT32 stack)
{
  if (BadRegion((UINT32)base,size) || stack == 0 || stack > size || (stack & 15) != 0)
     return FALSE;
  _OSXh3edfUserTop = _OSXh3edfUserStack = (UINT8 *)base + stack;
  __asm volatile ("csrw pmpaddr1, %0" :: "r"(NAPOT((UINT32)base,size)) : "memory");
  __asm volatile ("csrw pmpaddr2, %0" :: "r"(NAPOT(0x20000000u,0x10000000u))
                  : "memory");
  __asm volatile ("csrc pmpcfg0, %0" :: "r"(0x00FFFF00u) : "memory");
  __asm volatile ("csrs pmpcfg0, %0" ::
                  "r"(PMP_READ_CODE << 16 | PMP_READ_WRITE << 8) : "memory");
  /* TW: wfi, and the Hazard3's h3.block and h3.unblock, which reach the other core,
  ** fault in user mode. */
  __asm volatile ("csrs mstatus, %0" :: "r"(1u << 21) : "memory");
  return TRUE;
} /* end of OSSetUserMemory */

BOOL OSSetUserDevices(UINT32 base, UINT32 size)
{
  if (BadRegion(base,size))
     return FALSE;
  __asm volatile ("csrc pmpcfg0, %0" :: "r"(0xFF000000u) : "memory");
  __asm volatile ("csrw pmpaddr3, %0" :: "r"(NAPOT(base,size)) : "memory");
  __asm volatile ("csrs pmpcfg0, %0" :: "r"(PMP_READ_WRITE << 24) : "memory");
  return TRUE;
} /* end of OSSetUserDevices */

BOOL OSSetUserIdle(void (*idle)(UINT32 again))
{
  if (_OSXh3edfUserTop == NULL)
     return FALSE;
  _OSXh3edfUserIdle = idle;
  return TRUE;
} /* end of OSSetUserIdle */
#endif /* ESCAPEMENT_UMODE */

#endif /* ESCAPEMENT_VERSION_HARD_XH3EDF */
