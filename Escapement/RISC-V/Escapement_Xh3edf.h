/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File Escapement_Xh3edf.h: What the RISC-V layer gives the kernel on Xh3edf
** (EscapementHardXh3edf.c, EscapementXh3edf.h), the unit of escapement-core's Hazard3
** that schedules by earliest deadline first (#207). Escapement_RISCV.h includes it under
** ESCAPEMENT_VERSION_HARD_XH3EDF.
**
** The CSRs' numbers are those of hazard3/hdl/hazard3_csr_addr.vh of escapement-core at
** commit c187de2, the unit's hazard3_edf.v at the same commit; neither has changed up to
** d846050, its branch integration on 2026-12-20. The unit and its lines are the core's
** under sim/rp2350/config_rp2350.vh with ESCAPEMENT_EDF: EDF_SLOTS 8, EDF_IRQ_BASE 64,
** 80 interrupts in all.
**
** Platform version: Hazard3 (RV32IMAC) of escapement-core, with Xh3edf.
*/

#ifndef _ESCAPEMENT_XH3EDF_PORT_H_
#define _ESCAPEMENT_XH3EDF_PORT_H_

#define XH3EDF_EDFCTRL 0xbc0   /* the bits XH3EDF_CTRL_, cycles a tick less one */
#define XH3EDF_EDFTIME 0xbc1   /* the time, in ticks */
#define XH3EDF_EDFSEL  0xbc2   /* the slot of EDFARR to EDFCFG, EDFBUD to EDFMAX */
#define XH3EDF_EDFARR  0xbc3
#define XH3EDF_EDFPER  0xbc4
#define XH3EDF_EDFDL   0xbc5
#define XH3EDF_EDFABS  0xbc6
#define XH3EDF_EDFCFG  0xbc7
#define XH3EDF_EDFOVR  0xbc8   /* overruns, a bit a slot (31:16, budgets), 1 clears */
#define XH3EDF_EDFNEXT 0xbc9   /* read: claims the slot that preempts, bit 31 if none */
#define XH3EDF_EDFDONE 0xbca   /* written: ends the task on top; read: the depth */
#define XH3EDF_EDFREL  0xbcb   /* written: releases an event-driven slot, its number */

#define XH3EDF_EDFLEAD 0xbcd   /* ticks by which a periodic release comes early */
#define XH3EDF_EDFSTART 0xbcf  /* read: the arrival or the release of the task on top */

#define XH3EDF_MWINDOWS 0xbcc  /* the windows of registers, a trap each (bit 0) */
#define XH3EDF_MWINDOWS_KEEP 2        /* the next mret is no trap's exit */
#define XH3EDF_MWINDOWS_OVERFLOW 4u   /* set when traps nested past the last window */

/* The budgets, which a unit built with EDF_BUDGET_BITS 0 does not have: an access is
** then an illegal instruction. The kernel makes one under ESCAPEMENT_BUDGET alone. */
#define XH3EDF_EDFBUD  0xbd4   /* the slot's budget in cycles, 0 for none */
#define XH3EDF_EDFUSED 0xbd5   /* its cycles in its instance under way, or its last */
#define XH3EDF_EDFMAX  0xbd6   /* the most cycles of its instances that ended */
#define XH3EDF_EDFRUN  0xbd7   /* the cycles so far of the task on top */

/* (m,k)-firm slots, which a unit built with EDF_MK 0 does not have: an access is then an
** illegal instruction. The kernel makes one under ESCAPEMENT_FIRM alone. */
#define XH3EDF_EDFMK   0xbd8   /* the slot's m in 7:0, k in 15:8, accumulator in 23:16 */
#define XH3EDF_EDFOPT  0xbd9   /* written: an order, a slot in 3:0; read: those waiting */
#define XH3EDF_EDFSRV  0xbda   /* read: the server's last deadline */
#define XH3EDF_OPT_TRY     0x10u      /* opens the test of the slot's instance */
#define XH3EDF_OPT_ADMIT   0x20u      /* releases it, if no slot is ready */
#define XH3EDF_OPT_DROP    0x30u
#define XH3EDF_OPT_ENTER   0x40       /* the test's handler entered, then left: between */
#define XH3EDF_OPT_LEAVE   0x80       /* the two, a task that preempts it is charged */
#define XH3EDF_OPT_WAITING 0xFFFFu    /* read: a bit a slot */

#define XH3EDF_CTRL_ENABLE  1u
#define XH3EDF_CTRL_TIES    2u
#define XH3EDF_CTRL_USER    4u   /* user mode may read the time */
#define XH3EDF_CTRL_DM      8u   /* deadline-monotonic priorities; 0 without EDF_DM */
#define XH3EDF_CFG_PERIODIC 1u
#define XH3EDF_CFG_ACTIVE   4u   /* read: released and not ended */

/* The unit's slots, and its lines: line d, interrupt XH3EDF_IRQ_BASE + d, raised while a
** slot preempts the task at depth d (hazard3_edf.v). */
#define XH3EDF_SLOTS    8
#define XH3EDF_IRQ_BASE 64
/* The last line: an optional instance waits for its test, and nothing runs. */
#define XH3EDF_IRQ_ADMIT (XH3EDF_IRQ_BASE + 15)

/* The core's cycles in a tick: 150, a microsecond at the RP2350's 150 MHz, TIMER0's tick
** there; on escapement-core's simulated SoC, at 18.75 MHz, 8 us, as its own images take
** it. */
#ifndef XH3EDF_TICK_CYCLES
   #define XH3EDF_TICK_CYCLES 150
#endif

#ifndef _ASM_
   /* The number of a CSR is part of the instruction: each is a macro, never a value. */
   #define _OSXh3edfRead(csr) __extension__ ({ UINT32 v_; \
              __asm volatile ("csrr %0, " OS_CSR_XSTR(csr) : "=r"(v_) :: "memory"); v_; })
   #define _OSXh3edfWrite(csr,value) \
      __asm volatile ("csrw " OS_CSR_XSTR(csr) ", %0" :: "r"((UINT32)(value)) : "memory")
   /* Turns the windows of the core that runs on, outside any trap and interrupts off; 0
   ** on a core that has one alone, where the bit reads back 0. The core does not
   ** say how many it has: the levels of Escapement_RISCV.h take 16, and one built with
   ** 4 or 8 passes here and loses registers once the traps nest past them. */
   #define _OSXh3edfWindows() __extension__ ({ _OSXh3edfWrite(XH3EDF_MWINDOWS, 1); \
              _OSXh3edfRead(XH3EDF_MWINDOWS) & 1; })
   /* The core that runs: the unit's registers are each core's. */
   #define _OSXh3edfCore() __extension__ ({ UINT32 h_; \
              __asm volatile ("csrr %0, mhartid" : "=r"(h_)); h_; })
#endif

#endif /* _ESCAPEMENT_XH3EDF_PORT_H_ */
