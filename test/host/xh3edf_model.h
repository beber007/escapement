/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File xh3edf_model.h: A model on the host of Xh3edf, the scheduling unit of
** escapement-core's Hazard3 (xh3edf_model.c).
**
** A kernel built for that unit reaches it through two macros, a read and a write of one
** of its CSRs. On the target they are csrr and csrw; on the host they call
** HostXh3edfRead and HostXh3edfWrite, and the test moves the time with HostXh3edfTick.
**
** The numbers below were read in escapement-core at commit c187de2
** (hazard3/hdl/hazard3_csr_addr.vh, hazard3_edf.v), and are that repository's to change.
*/
#ifndef _XH3EDF_MODEL_H_
#define _XH3EDF_MODEL_H_

#include "Escapement_Types.h"

/* The slots of the unit, EDF_SLOTS in hazard3_edf.v: 8 on escapement-core's bench and
** on its SoC, 16 at most. */
#ifndef HOST_XH3EDF_SLOTS
   #define HOST_XH3EDF_SLOTS 8
#endif
/* The depth of the stack of running tasks, EDF_LEVELS. */
#define HOST_XH3EDF_LEVELS 16

#define XH3EDF_EDFCTRL  0xbc0   /* the bits below; a tick's cycles - 1 in 31:16 */
#define XH3EDF_EDFTIME  0xbc1   /* the time, in ticks */
#define XH3EDF_EDFSEL   0xbc2   /* the slot the next five address */
#define XH3EDF_EDFARR   0xbc3   /* its next arrival */
#define XH3EDF_EDFPER   0xbc4   /* its period */
#define XH3EDF_EDFDL    0xbc5   /* its relative deadline */
#define XH3EDF_EDFABS   0xbc6   /* its absolute deadline, read only */
#define XH3EDF_EDFCFG   0xbc7   /* its flags, bit 0 written, the others read only */
#define XH3EDF_EDFOVR   0xbc8   /* overruns, a bit a slot (31:16, budgets), 1 clears */
#define XH3EDF_EDFNEXT  0xbc9   /* read: claim the slot that preempts */
#define XH3EDF_EDFDONE  0xbca   /* write: end the task on top; read: the depth */
#define XH3EDF_EDFREL   0xbcb   /* write: release an event-driven slot; read: the time */
#define XH3EDF_EDFLEAD  0xbcd   /* ticks by which periodic releases come early */
#define XH3EDF_EDFSTART 0xbcf   /* periodic top: EDFABS - EDFDL, else EDFARR */

#define XH3EDF_EDFBUD   0xbd4   /* the slot's budget, in cycles, 0 for none */
#define XH3EDF_EDFUSED  0xbd5   /* its cycles in its instance under way, or its last */
#define XH3EDF_EDFMAX   0xbd6   /* the most cycles of its instances that ended */
#define XH3EDF_EDFRUN   0xbd7   /* the cycles so far of the task on top */

/* (m,k)-firm slots, which a unit built with EDF_MK 1 has. */
#define XH3EDF_EDFMK    0xbd8   /* the slot's m in 7:0, k in 15:8, accumulator in 23:16 */
#define XH3EDF_EDFOPT   0xbd9   /* written: an order, a slot in 3:0; read: those waiting */
#define XH3EDF_EDFSRV   0xbda   /* read: the server's last deadline */
#define XH3EDF_OPT_TRY     0x10u
#define XH3EDF_OPT_ADMIT   0x20u
#define XH3EDF_OPT_DROP    0x30u
#define XH3EDF_OPT_WAITING 0xFFFFu

/* The width of the counts of cycles, EDF_BUDGET_BITS: 0 for a unit without budgets,
** where an access to the four registers above stops the test. */
#ifndef HOST_XH3EDF_BUDGET_BITS
   #define HOST_XH3EDF_BUDGET_BITS 24
#endif

/* EDFCFG as read. */
#define XH3EDF_CFG_PERIODIC 0x01
#define XH3EDF_CFG_READY    0x02
#define XH3EDF_CFG_ACTIVE   0x04   /* released and not ended: ready or on the stack */
#define XH3EDF_CFG_PENDING  0x08   /* a release waiting for the slot's last deadline */
#define XH3EDF_CFG_SIGNAL   0x10   /* a release kept for the end of the instance */
/* EDFCTRL. */
#define XH3EDF_CTRL_ENABLE  0x01
#define XH3EDF_CTRL_TIES    0x02   /* by EDF, a deadline as the running task's preempts */
#define XH3EDF_CTRL_USER    0x04   /* user mode may read the time */
#define XH3EDF_CTRL_DM      0x08   /* deadline-monotonic priorities, no server */
/* EDFNEXT when no slot preempts. */
#define XH3EDF_NEXT_NONE    0x80000000u

/* Whether the unit is built with EDF_DM 1, as it is unless a test clears this: without,
** bit 3 of EDFCTRL reads 0 and does nothing. */
extern BOOL HostXh3edfHasDM;
/* Whether it is built with EDF_MK 1, as it is unless a test clears this: without, an
** access to EDFMK, EDFOPT or EDFSRV, an illegal instruction there, stops the test. */
extern BOOL HostXh3edfHasMK;
/* A test may set it to have time pass, or an interrupt come, just before a read. */
extern void (*HostXh3edfReadHook)(UINT32 csr);
/* The unit as its reset leaves it. */
void HostXh3edfReset(void);
/* csrr and csrw of one of the CSRs above. The read of EDFNEXT claims, as on the core.
** A CSR the model does not have stops the test: EDFPHASE and MWINDOWS are left out. */
UINT32 HostXh3edfRead(UINT32 csr);
void HostXh3edfWrite(UINT32 csr, UINT32 value);
/* One tick of the time passes, if EDFCTRL enables it. */
void HostXh3edfTick(void);
/* The line the unit raises: d with d tasks on its stack, the external interrupt
** EDF_IRQ_BASE + d on the core, or -1 when no slot preempts. */
int HostXh3edfRequest(void);
/* Whether the unit raises its last line: an optional instance waits for the kernel's
** test, no slot is ready and no task runs. */
BOOL HostXh3edfAdmission(void);
/* Whether the unit raises the core's timer interrupt (mip.MTIP): a bit of EDFOVR set. */
BOOL HostXh3edfOverrun(void);
/* The task on top of the stack runs that many cycles, which the unit counts for it: the
** first past its budget sets EDFOVR[16 + slot], once an instance. None counts before
** the task's arrival. The model does not know the traps, whose cycles the unit does not
** count: a test calls this for the cycles of the task's own code alone. */
void HostXh3edfCharge(UINT32 cycles);

#endif /* _XH3EDF_MODEL_H_ */
