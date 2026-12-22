/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File EscapementXh3edf.h: What the kernel on Xh3edf (EscapementHardXh3edf.c) and its
** port share. The API is EscapementHard.h's.
**
** Besides what every kernel takes of its port (_OSEnableInterrupts and
** _OSDisableInterrupts, Escapement_Timer.h's _OSInitializeTimer), and what its pool of
** tasks created as it runs (ESCAPEMENT_LIVE_TASKS) and its budgets (ESCAPEMENT_BUDGET)
** take (_OSMaskInterrupts and _OSRestoreInterrupts, Escapement_RISCV.h's on the
** Hazard3), the port gives, in its Escapement_Processor.h:
**   _OSXh3edfRead(csr), _OSXh3edfWrite(csr, value): csrr and csrw of the unit's CSRs,
**     which it names XH3EDF_EDF*, with XH3EDF_SLOTS, the unit's slots, its flags
**     XH3EDF_CFG_PERIODIC, XH3EDF_CFG_ACTIVE, XH3EDF_CTRL_ENABLE and
**     XH3EDF_CTRL_TIES, and XH3EDF_TICK_CYCLES, the core's cycles in a tick;
**   _OSXh3edfCore(): the core that runs, mhartid, which DEBUG_MODE checks;
**   _OSXh3edfWindows(), under ESCAPEMENT_WINDOWS: turns on the windows of registers of
**     the core that runs, 0 if it has none;
** and the three functions declared below.
*/
#ifndef ESCAPEMENT_XH3EDF_H
#define ESCAPEMENT_XH3EDF_H

/* The task of a slot, which the port's handler calls when it claims the slot. */
typedef struct {
  void (*Entry)(void *);
  void *Argument;
} XH3EDF_TASK;
extern XH3EDF_TASK _OSXh3edfTasks[];

/* _OSXh3edfOverrun: The kernel's part of the handler of the core's timer interrupt,
** which EDFOVR raises; called interrupts off. */
void _OSXh3edfOverrun(void);

/* The port's. _OSXh3edfInitialize: the unit's lines, their priorities and enables,
** before the start calls its f, interrupts off: the line of depth d at the core's
** priority d, 0 to 7, the devices' interrupts above them, at 8 to 15, 11 to 15 under
** ESCAPEMENT_WINDOWS. _OSXh3edfEndTask: the end of the task on top, EDFDONE, and the
** next claim; called interrupts off, it never returns. _OSXh3edfIdle: what the core
** does once started while no task runs; it never returns on a target. */
void _OSXh3edfInitialize(void);
void _OSXh3edfEndTask(void) __attribute__((noreturn));
void _OSXh3edfIdle(void);

#endif /* ESCAPEMENT_XH3EDF_H */
