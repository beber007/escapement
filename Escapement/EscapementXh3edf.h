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
**     XH3EDF_CFG_PERIODIC, XH3EDF_CFG_ACTIVE, XH3EDF_CTRL_ENABLE, XH3EDF_CTRL_TIES,
**     XH3EDF_CTRL_DM and, under ESCAPEMENT_UMODE, XH3EDF_CTRL_USER, and
**     XH3EDF_TICK_CYCLES, the core's cycles in a tick;
**   _OSXh3edfCore(): the core that runs, mhartid, which DEBUG_MODE checks;
**   _OSXh3edfWindows(), under ESCAPEMENT_WINDOWS: turns on the windows of registers of
**     the core that runs, 0 if it has none;
** the three functions declared below, and under ESCAPEMENT_UMODE _OSXh3edfUserTop.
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
#ifdef ESCAPEMENT_UMODE
   /* user: whether it came in user mode. Returned: whether the user task it came in
   ** ends, its budget spent. */
   UINT32 _OSXh3edfOverrun(UINT32 user);
   /* The user tasks, a bit a slot, whose budget was told spent elsewhere than in them:
   ** the port's handler ends each as it goes back to it. */
   extern volatile UINT32 _OSXh3edfCut;
   /* The idle code of OSSetUserIdle, NULL for none, which the port's _OSXh3edfIdle
   ** starts. */
   extern void (*_OSXh3edfUserIdle)(UINT32);
   /* The user stack's top, NULL before OSSetUserMemory: no user task without it. */
   extern void *_OSXh3edfUserTop;
   /* _OSXh3edfUserFault: Called by the port's handler, interrupts off, at a fault in
   ** user mode, before it ends the task on top or starts the idle code again. */
   void _OSXh3edfUserFault(UINT32 cause, UINT32 address);
#else
   void _OSXh3edfOverrun(void);
#endif

#ifdef ESCAPEMENT_FIRM
   /* _OSXh3edfAdmit: The test of an optional instance, called by the port's handler of
   ** the unit's last line, interrupts on; it returns with them off. */
   void _OSXh3edfAdmit(void);
#endif

/* The port's. _OSXh3edfInitialize: the unit's lines, their priorities and enables,
** before the start calls its f, interrupts off: the line of depth d at the core's
** priority d, 0 to 7, the devices' interrupts above them, at 8 to 15, 11 to 15 under
** ESCAPEMENT_WINDOWS; under ESCAPEMENT_FIRM, the unit's last line at 0, below all
** others, line d at d + 1, and the devices' from 9, or 12. _OSXh3edfEndTask: the end
** of the task on top, EDFDONE, and the next claim; called interrupts off, it never
** returns. _OSXh3edfIdle: what the core does once started while no task runs; it never
** returns on a target. */
void _OSXh3edfInitialize(void);
void _OSXh3edfEndTask(void) __attribute__((noreturn));
void _OSXh3edfIdle(void);

#endif /* ESCAPEMENT_XH3EDF_H */
