/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository; the external
** interrupt handler under the pico-sdk's notice below (NOTICE).
*/
/* File Escapement_Xh3edf_a.S: The vector table, the handlers and the end of a task of
** the kernel on Xh3edf (EscapementHardXh3edf.c, #207), in place of Escapement_RISCV_a.S,
** which this target does not link.
**
** The tasks run inside the handler of the external interrupts, one stack for all but
** the user tasks (ESCAPEMENT_UMODE), which share one of their own. escapement-core's
** own kernel runs its tasks so (sw/edf/edf_a.S, from which the handler is taken). The
** unit raises line d, interrupt XH3EDF_IRQ_BASE + d at priority d, while a slot
** preempts the task at depth d: the handler, entered at that level, claims the slot
** (EDFNEXT), which pushes it on the unit's stack, and calls its task interrupts on, at
** the level of line d, so that only line d + 1 and the devices, at 8 to 15, or 11 to 15
** under ESCAPEMENT_WINDOWS, preempt it. Under ESCAPEMENT_FIRM, each of these priorities
** is one higher, and the unit's last line at 0 (ExternalAdmit).
** A task in machine mode never returns: it ends with OSEndTask, or
** OSSuspendSynchronousTask for an event-driven one, which call _OSXh3edfEndTask
** interrupts off. That takes the stack back to the registers the handler pushed once
** its first claim succeeded, ends the task on top (EDFDONE) and claims again. A user
** task ends by returning, which makes call 0 (CallEnd, below). A line below
** XH3EDF_IRQ_BASE is a device's, called through _OSIOHandler (Escapement_RISCV.c) with
** preemption on, as Escapement_RISCV_a.S does.
**
** Unlike Escapement_RISCV_a.S, the handler leaves meicontext.clearts alone: the overruns
** come on the core's timer interrupt (mip.MTIP), which must preempt the tasks, and the
** tasks run inside this handler. The machine software interrupt is not used.
**
** Frame of an interrupt, 80 bytes to keep the stack aligned on 16 (RISC-V psABI), that of
** Escapement_RISCV_a.S:
**   0 ra, 4 t0, 8 t1, 12 t2, 16 a0 ... 44 a7, 48 t3 ... 60 t6, 64 mepc, 68 mstatus,
**   72 meicontext.
** Pushed once the first claim succeeds, 64 bytes: the registers a call keeps, which the
** tasks called after it never give back, since they do not return or, in user mode, may
** be ended midway, and the previous _OSStackBasePointer, which then holds the stack
** pointer the end of a task takes back:
**   0 the previous _OSStackBasePointer, 4 s0 ... 48 s11.
**
** Under ESCAPEMENT_WINDOWS (make WINDOWS=1), each trap has a window of registers of its
** own, all but sp, gp and tp (MWINDOWS, escapement-core's docs/xh3edf.md): those of the
** code interrupted, s0 to s11 among them, stay in the window below, and nothing is
** pushed at the entry. The handler keeps mepc, mstatus and meicontext in s0 to s2. A
** task ends in the middle of its code and leaves these in any state, so once the first
** claim succeeds they are pushed, 16 bytes:
**   0 the previous _OSStackBasePointer, 4 mepc, 8 mstatus, 12 meicontext.
**
** Under ESCAPEMENT_UMODE (make UMODE=1), the frame of the entry holds the user's stack
** pointer too, at 76, or 0 for a trap from machine mode; with the windows, that word is
** in s3, and pushed with the other three, 32 bytes: 16 s3. What a claim pushes also
** keeps where the user stack was before a user task's launch (K_USER).
**
** Under ESCAPEMENT_LEAD (make LEAD=1), the handler waits for the arrival of the
** periodic task it claimed, released that many ticks early (ExternalRun).
**
** The handler is derived from escapement-core's sw/edf/edf_a.S, under the Apache License
** 2.0 there, which its author, Escapement's, puts under Escapement's terms here (NOTICE).
** Its loop over the external interrupts is Escapement_RISCV_a.S's, in turn derived from
** the pico-sdk's.
**
** Platform version: Hazard3 (RV32IMAC) of escapement-core, with Xh3edf.
**
** The external interrupt handler's original source, of raspberrypi/pico-sdk:
** src/rp2_common/pico_crt0/crt0_riscv.S, under its notice (the file's) and the
** pico-sdk's license text (its LICENSE.TXT):
**
** Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
**
** SPDX-License-Identifier: BSD-3-Clause
**
** Redistribution and use in source and binary forms, with or without modification, are
** permitted provided that the following conditions are met:
**
** 1. Redistributions of source code must retain the above copyright notice, this list
**    of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above copyright notice, this list
**    of conditions and the following disclaimer in the documentation and/or other
**    materials provided with the distribution.
**
** 3. Neither the name of the copyright holder nor the names of its contributors may be
**    used to endorse or promote products derived from this software without specific
**    prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
** EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
** OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
** SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
** INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
** TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
** BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
** CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY
** WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
** DAMAGE.
*/

#define _ASM_

#include "Escapement_Config.h"
#include "Escapement_Modes.h"
#include "Escapement_RISCV.h"

#define FRAME      80
#if defined(ESCAPEMENT_WINDOWS) && defined(ESCAPEMENT_UMODE)
   #define KEPT    32
   #define K_USER  20
#elif defined(ESCAPEMENT_WINDOWS)
   #define KEPT    16
#else
   #define KEPT    64
   #define K_USER  52   /* _OSXh3edfUserStack before a user task's launch */
#endif
#define F_MEPC     64
#define F_MSTATUS  68
#define F_CONTEXT  72
#define F_USER     76   /* the user's sp with its bit 0 set, 0 from machine mode */
/* The frame of the timer interrupt: the registers a call may change, then F_USER's. */
#ifdef ESCAPEMENT_UMODE
   #define OVERRUN 80
#else
   #define OVERRUN 64
#endif
#define MPP        0x1800   /* mstatus: the mode mret goes to, 0 for user */
#define MPIE       0x80     /* mstatus: its interrupts */
#define MEIE       0x800    /* mie: the external interrupts */
#define SIO_BASE   0xd0000000

.macro SAVE_CALLER
    sw ra, 0(sp);  sw t0, 4(sp);  sw t1, 8(sp);  sw t2, 12(sp)
    sw a0, 16(sp); sw a1, 20(sp); sw a2, 24(sp); sw a3, 28(sp)
    sw a4, 32(sp); sw a5, 36(sp); sw a6, 40(sp); sw a7, 44(sp)
    sw t3, 48(sp); sw t4, 52(sp); sw t5, 56(sp); sw t6, 60(sp)
.endm
.macro RESTORE_CALLER
    lw ra, 0(sp);  lw t0, 4(sp);  lw t1, 8(sp);  lw t2, 12(sp)
    lw a0, 16(sp); lw a1, 20(sp); lw a2, 24(sp); lw a3, 28(sp)
    lw a4, 32(sp); lw a5, 36(sp); lw a6, 40(sp); lw a7, 44(sp)
    lw t3, 48(sp); lw t4, 52(sp); lw t5, 56(sp); lw t6, 60(sp)
.endm

/* MACHINE_STACK: At a trap's entry, sp the machine-mode stack's. mscratch holds it
** while user mode runs, and 0 while machine mode does; the user's sp is left there, its
** bit 0 set by USER_SP, or 0. User code may have left 0 in sp, which that bit tells
** from machine mode. The way back clears it: an odd sp, which the psABI excludes, comes
** back even. USER_SP goes out of the way of the traps from machine mode, and near: gas
** makes of a branch to a farther label a branch over a jump, which they would pay. */
.macro MACHINE_STACK handler
#ifdef ESCAPEMENT_UMODE
    csrrw sp, mscratch, sp
    bnez sp, \handler\()FromUser
    csrrw sp, mscratch, zero
\handler\()OnStack:
#endif
.endm
.macro USER_SP handler
#ifdef ESCAPEMENT_UMODE
\handler\()FromUser:
    csrsi mscratch, 1
    j    \handler\()OnStack
#endif
.endm
/* STOP_USER: The trap's mret, to UserStop in machine mode, interrupts off, rather than
** to the user code it came in: that leaves the trap's level, and its window. */
.macro STOP_USER
    la   t0, UserStop
    csrw mepc, t0
    li   t0, MPP
    csrs mstatus, t0
    li   t0, MPIE
    csrc mstatus, t0
    mret
.endm

/* What a claim pushes above the previous _OSStackBasePointer, and takes back. */
.macro SAVE_KEPT
#ifdef ESCAPEMENT_WINDOWS
    sw   s0, 4(sp);  sw s1, 8(sp);   sw s2, 12(sp)
  #ifdef ESCAPEMENT_UMODE
    sw   s3, 16(sp)
  #endif
#else
    sw   s0, 4(sp);  sw s1, 8(sp);   sw s2, 12(sp);  sw s3, 16(sp)
    sw   s4, 20(sp); sw s5, 24(sp);  sw s6, 28(sp);  sw s7, 32(sp)
    sw   s8, 36(sp); sw s9, 40(sp);  sw s10, 44(sp); sw s11, 48(sp)
#endif
.endm
.macro RESTORE_KEPT
#ifdef ESCAPEMENT_WINDOWS
    lw   s0, 4(sp);  lw s1, 8(sp);   lw s2, 12(sp)
  #ifdef ESCAPEMENT_UMODE
    lw   s3, 16(sp)
  #endif
#else
    lw   s0, 4(sp);  lw s1, 8(sp);   lw s2, 12(sp);  lw s3, 16(sp)
    lw   s4, 20(sp); lw s5, 24(sp);  lw s6, 28(sp);  lw s7, 32(sp)
    lw   s8, 36(sp); lw s9, 40(sp);  lw s10, 44(sp); lw s11, 48(sp)
#endif
.endm

.global _OSVectorTable
.global _OSXh3edfEndTask
.global _OSXh3edfIdle
.extern _OSStackBasePointer
.extern _OSXh3edfTasks
.extern _OSXh3edfOverrun
.extern _OSXh3edfAdmit
.extern _OSXh3edfIdleLoop
.extern _OSIOHandler
.extern _OSFault
.extern _OSEndRAM

/* The vector table, which mtvec points at in vectored mode (Escapement_RISCV.c): the
** exceptions at its start, then one entry per cause (RP2350 datasheet, 3.8.4). It is
** aligned on 64 bytes, the size of the table rounded up to a power of two. */
.section .text._OSVectorTable, "ax"
.p2align 6
_OSVectorTable:
.option push
.option norvc
    j    ExceptionHandler           /* +0x00: exceptions */
    .word 0, 0
    j    ExceptionHandler           /* +0x0c: machine software interrupt, never enabled */
    .word 0, 0, 0
    j    OverrunHandler             /* +0x1c: machine timer interrupt, Xh3edf's overruns */
    .word 0, 0, 0
.option pop
    /* +0x2c: machine external interrupt, cause 11, the handler inlined. */
ExternalHandler:
    MACHINE_STACK External
#ifdef ESCAPEMENT_WINDOWS
    csrr s0, mepc
    csrr s1, mstatus
    csrr s2, OS_CSR_MEICONTEXT
  #ifdef ESCAPEMENT_UMODE
    csrrw s3, mscratch, zero
    bnez s3, ExternalUser
  #endif
#else
    addi sp, sp, -FRAME
    SAVE_CALLER
    csrr a0, mepc
    csrr a1, mstatus
    csrr a2, OS_CSR_MEICONTEXT
    sw   a0, F_MEPC(sp)
    sw   a1, F_MSTATUS(sp)
    sw   a2, F_CONTEXT(sp)
  #ifdef ESCAPEMENT_UMODE
    csrrw a3, mscratch, zero
    sw   a3, F_USER(sp)
    bnez a3, ExternalUser
  #endif
#endif
ExternalNext:
    csrrsi a0, OS_CSR_MEINEXT, 1     /* the line, meicontext's level set to its own */
    bltz a0, ExternalDone
    srli a0, a0, 2                   /* meinext holds the number shifted by 2 */
    li   t0, XH3EDF_IRQ_BASE
    bgeu a0, t0, ExternalClaim
    csrsi mstatus, 8                 /* a device's: preemption by a higher level */
    call _OSIOHandler
    csrci mstatus, 8
    j    ExternalNext
    USER_SP External
#ifdef ESCAPEMENT_FIRM
/* An optional instance waits: the kernel tests it, interrupts on, every other line being
** above this one. One admitted takes a trap of its own, after the mret. */
ExternalAdmit:
    li   t0, XH3EDF_OPT_ENTER
    csrw XH3EDF_EDFOPT, t0           /* a task that preempts the test is charged */
    csrsi mstatus, 8
    call _OSXh3edfAdmit              /* returns with the interrupts off */
    li   t0, XH3EDF_OPT_LEAVE
    csrw XH3EDF_EDFOPT, t0
    j    ExternalDone
#endif
ExternalClaim:
#ifdef ESCAPEMENT_FIRM
    li   t0, XH3EDF_IRQ_ADMIT
    beq  a0, t0, ExternalAdmit
#endif
    csrr a1, XH3EDF_EDFNEXT
    bltz a1, ExternalNext            /* the slot was claimed below: the line has fallen */
    /* The registers kept and the base of the stack, pushed once a claim succeeds. */
    la   a2, _OSStackBasePointer
    lw   a3, 0(a2)
    addi sp, sp, -KEPT
    sw   a3, 0(sp)
    SAVE_KEPT
    sw   sp, 0(a2)                   /* _OSStackBasePointer <- sp */
ExternalRun:
    /* Slot a1's task: 8 bytes a slot of _OSXh3edfTasks, its code then its argument. */
    la   t0, _OSXh3edfTasks
    slli a1, a1, 3
    add  t0, t0, a1
    lw   t1, 0(t0)
    lw   a0, 4(t0)
#ifdef ESCAPEMENT_LEAD
    /* A periodic task is released ESCAPEMENT_LEAD ticks early: its entry is over, and
    ** it waits here for its arrival, interrupts on, so that a task of an earlier
    ** deadline preempts the wait. EDFSTART is read before that: a task that preempts
    ** may delete this one, whose EDFSTART is then its next arrival. One deleted before
    ** its claim gives that arrival already: no wait is longer than the lead. */
    csrr t2, XH3EDF_EDFSTART
    li   t3, ESCAPEMENT_LEAD
    la   ra, _OSTaskReturned
    csrsi mstatus, 8
1:  csrr t0, XH3EDF_EDFTIME
    sub  t0, t2, t0
    addi t0, t0, -1                  /* 0 to the lead less one while it is to come */
    bltu t0, t3, 1b
  #ifdef ESCAPEMENT_UMODE
    andi t2, t1, 1
    beqz t2, 1f
    csrci mstatus, 8
    j    UserLaunch
1:
  #endif
    jr   t1
#else
#ifdef ESCAPEMENT_UMODE
    andi t2, t1, 1                   /* OS_USER_TASK's mark */
    bnez t2, UserLaunch
#endif
    la   ra, _OSTaskReturned
    csrsi mstatus, 8
    jr   t1
#endif /* ESCAPEMENT_LEAD */

/* _OSXh3edfEndTask: Called by OSEndTask or OSSuspendSynchronousTask interrupts off, from
** the task on top: the stack taken back to where the handler pushed the registers kept,
** the task ended, and the next claimed. With none left, the registers kept and the base
** go back, and the handler looks for another line. */
.section .text._OSXh3edfEndTask, "ax"
_OSXh3edfEndTask:
    la   a2, _OSStackBasePointer
    lw   sp, 0(a2)
    csrw XH3EDF_EDFDONE, zero
EndedNext:                           /* sp and a2 as above */
    csrr a1, XH3EDF_EDFNEXT
    bgez a1, ExternalRun
    lw   a3, 0(sp)
    RESTORE_KEPT
    addi sp, sp, KEPT
    sw   a3, 0(a2)                   /* _OSStackBasePointer <- the previous one */
    j    ExternalNext
ExternalDone:
#ifdef ESCAPEMENT_WINDOWS
    csrw mepc, s0
    csrw mstatus, s1
    csrw OS_CSR_MEICONTEXT, s2
  #ifdef ESCAPEMENT_UMODE
    bnez s3, ExternalDoneUser
  #endif
#else
    lw   a0, F_MEPC(sp)
    lw   a1, F_MSTATUS(sp)
    lw   a2, F_CONTEXT(sp)
    csrw mepc, a0
    csrw mstatus, a1
    csrw OS_CSR_MEICONTEXT, a2
  #ifdef ESCAPEMENT_UMODE
    lw   a3, F_USER(sp)
    bnez a3, ExternalDoneUser
  #endif
    RESTORE_CALLER
    addi sp, sp, FRAME
#endif
    mret

#ifdef ESCAPEMENT_UMODE
/* ExternalUser: The trap came in user mode: a user task launched above starts where the
** user stack is. */
ExternalUser:
#ifdef ESCAPEMENT_WINDOWS
    mv   a3, s3
#endif
    la   t0, _OSXh3edfUserStack
    sw   a3, 0(t0)
    j    ExternalNext
/* ExternalDoneUser: Back to user mode, unless the task on top, the one interrupted, has
** spent its budget as this trap came (_OSXh3edfCut): it ends instead. */
ExternalDoneUser:
    la   t0, _OSXh3edfCut
    lw   t1, 0(t0)
    bnez t1, 2f
1:
#ifdef ESCAPEMENT_WINDOWS
    csrw mscratch, sp
    andi sp, s3, -2
#else
    addi a0, sp, FRAME
    csrw mscratch, a0
    RESTORE_CALLER
    lw   sp, F_USER(sp)
    andi sp, sp, -2
#endif
    mret
2:  csrr t2, XH3EDF_EDFDONE          /* the depth in 4:0, the slot on top in 11:8 */
    andi a4, t2, 31
    beqz a4, 1b
    srli t2, t2, 8
    andi t2, t2, 15
    li   a4, 1
    sll  a4, a4, t2
    and  a5, t1, a4
    beqz a5, 1b
    xor  t1, t1, a4
    sw   t1, 0(t0)
#ifndef ESCAPEMENT_WINDOWS
    addi sp, sp, FRAME
#endif
    STOP_USER

/* UserLaunch: The user task in t1, its mark set, its argument in a0, interrupts off. It
** starts on the user stack where the code below left it, which its end puts back, and
** returns to _OSXh3edfUserReturn. KEEP: the mret is no trap's exit, and the task runs
** at the level and in the window of the handler, as a machine-mode one does. */
UserLaunch:
    la   t2, _OSXh3edfUserStack
    lw   t0, 0(t2)
    sw   t0, K_USER(sp)
    csrw mscratch, sp
    andi sp, t0, -16
    andi t1, t1, -2
UserEnter:
    csrw mepc, t1
    li   t0, MPP
    csrc mstatus, t0
    li   t0, MPIE
    csrs mstatus, t0
    la   ra, _OSXh3edfUserReturn
    csrsi XH3EDF_MWINDOWS, XH3EDF_MWINDOWS_KEEP
    mret

/* UserStop: Where the traps that end user code go, in machine mode, on its stack, at
** the level of that code, interrupts off: the task on top ends, or, at depth 0, the
** idle code starts again. A task that masked the external interrupts leaves them on.
** The unit charges the task up to the write of EDFDONE, interrupts off: a budget spent
** meanwhile would be told in another task, and end the next instance of this one. Its
** bit of EDFOVR is cleared, uncounted: the instance ends anyway. */
UserStop:
    csrr t0, XH3EDF_EDFDONE
    andi t0, t0, 31
    li   a0, 1
    beqz t0, UserIdle
UserEnd:
    la   a2, _OSStackBasePointer
    lw   sp, 0(a2)
    lw   t0, K_USER(sp)
    la   t1, _OSXh3edfUserStack
    sw   t0, 0(t1)
    li   t0, MEIE
    csrs mie, t0
    csrr t1, XH3EDF_EDFDONE
    srli t1, t1, 8
    andi t1, t1, 15                  /* the slot on top */
    li   t0, 0x10000
    sll  t0, t0, t1
    csrw XH3EDF_EDFDONE, zero
    csrw XH3EDF_EDFOVR, t0
    j    EndedNext
/* UserIdle: The idle code of OSSetUserIdle, from the top of the user stack; a0 is its
** argument, 0 at the start and 1 after a fault. */
UserIdle:
    csrw mscratch, sp
    li   t0, MEIE
    csrs mie, t0
    la   t0, _OSXh3edfUserTop
    lw   sp, 0(t0)
    la   t0, _OSXh3edfUserIdle
    lw   t1, 0(t0)
    j    UserEnter
#endif /* ESCAPEMENT_UMODE */

/* OverrunHandler: The core's timer interrupt, which a bit of EDFOVR raises, interrupts off
** throughout: _OSXh3edfOverrun clears the bits, counts, and calls the hook, or stops.
** mepc and mstatus are not saved: a hook that unmasked the interrupts and went on would
** let a nested trap overwrite them (docs/api.md, "On escapement-core's Hazard3"). */
OverrunHandler:
    MACHINE_STACK Overrun
#if defined(ESCAPEMENT_UMODE)
    /* It answers whether the user task it came in ends, its budget spent. */
  #ifdef ESCAPEMENT_WINDOWS
    csrrw s0, mscratch, zero
    mv   a0, s0
    call _OSXh3edfOverrun
    bnez a0, 2f
    beqz s0, 1f
    csrw mscratch, sp
    andi sp, s0, -2
1:  mret
2:
  #else
    addi sp, sp, -OVERRUN
    SAVE_CALLER
    csrrw a0, mscratch, zero
    sw   a0, 64(sp)
    call _OSXh3edfOverrun
    bnez a0, 2f
    lw   a0, 64(sp)
    bnez a0, 1f
    RESTORE_CALLER
    addi sp, sp, OVERRUN
    mret
1:  addi a0, sp, OVERRUN
    csrw mscratch, a0
    RESTORE_CALLER
    lw   sp, 64(sp)
    andi sp, sp, -2
    mret
2:  addi sp, sp, OVERRUN
  #endif
    STOP_USER
#elif defined(ESCAPEMENT_WINDOWS)
    call _OSXh3edfOverrun            /* in this trap's window */
#else
    addi sp, sp, -OVERRUN
    SAVE_CALLER
    call _OSXh3edfOverrun
    RESTORE_CALLER
    addi sp, sp, OVERRUN
#endif
    mret
    USER_SP Overrun

/* ExceptionHandler: An exception, a fault of the application or of the kernel, as in
** Escapement_RISCV_a.S: its cause, address and value to _OSFault (Escapement_RISCV.c)
** for the debugger, and the core stops there, interrupts masked. No stack is used: sp
** may be what faulted. In user mode, a fault ends the user code alone, and an ecall is
** a call of the kernel (EscapementHard.h, "USER MODE"). */
ExceptionHandler:
#ifdef ESCAPEMENT_UMODE
    /* t0 and t1 are free: the core stops, the user code ends, or it made a call. */
    csrr t0, mstatus
    li   t1, MPP
    and  t0, t0, t1
    beqz t0, UserException
#endif
    la   t0, _OSFault
    csrr t1, mcause
    sw   t1, 0(t0)
    csrr t1, mepc
    sw   t1, 4(t0)
    csrr t1, mtval
    sw   t1, 8(t0)
1:  j    1b

#ifdef ESCAPEMENT_UMODE
/* UserException: An ecall came without a level nor a window of its own: it runs in its
** caller's, changes a0, t0 and t1 alone, and uses no stack. */
UserException:
    csrr t0, mcause
    addi t0, t0, -8
    bnez t0, UserFault
    beqz a0, CallEnd
    li   t0, MEIE
    addi t1, a0, -1
    beqz t1, CallMask
    addi t1, a0, -2
    beqz t1, CallUnmask
    addi t1, a0, -3
    beqz t1, CallPins
CallBad:
    li   a0, -1                      /* no such call, or no such register */
    j    CallDone
CallMask:                            /* 1: whether they were on */
    csrrc a0, mie, t0
    and  a0, a0, t0
    snez a0, a0
    j    CallDone
CallUnmask:                          /* 2 */
    csrs mie, t0
    li   a0, 0
    j    CallDone
CallPins:                            /* 3: SIO's register at a1, written a2 */
    li   t0, SIO_BASE
    bnez a1, 1f
    lw   a0, 4(t0)                   /* GPIO_IN, of the pins 0 to 31 */
    j    CallDone
1:  andi t1, a1, 7
    bnez t1, CallBad
    addi t1, a1, -0x18               /* GPIO_OUT's SET, CLR and XOR: 0x18, 0x20, 0x28 */
    sltiu t1, t1, 0x11
    bnez t1, 2f
    addi t1, a1, -0x38               /* GPIO_OE's SET and CLR: 0x38, 0x40 */
    sltiu t1, t1, 0x09
    beqz t1, CallBad
2:  add  t0, t0, a1
    sw   a2, 0(t0)
    li   a0, 0
CallDone:
    csrr t0, mepc
    addi t0, t0, 4
    csrw mepc, t0
    csrsi XH3EDF_MWINDOWS, XH3EDF_MWINDOWS_KEEP
    mret
CallEnd:                             /* 0: a task's end; a fault of the idle code */
    csrrw sp, mscratch, zero
    csrr t0, XH3EDF_EDFDONE
    andi t0, t0, 31
    bnez t0, UserEnd
    li   a0, 8
    csrr a1, mepc
    call _OSXh3edfUserFault
    li   a0, 1
    j    UserIdle
UserFault:
    csrrw sp, mscratch, zero
    csrr a0, mcause
    csrr a1, mepc
    call _OSXh3edfUserFault
    STOP_USER

/* _OSXh3edfUserReturn: Where a user task returns, in user mode: call 0. */
_OSXh3edfUserReturn:
    li   a0, 0
    ecall
#endif /* ESCAPEMENT_UMODE */

/* _OSTaskReturned: Where a machine-mode task that returns goes, its ra set so by the
** handler: it ends with OSEndTask or OSSuspendSynchronousTask, and returning is an
** application's fault, made an exception. */
_OSTaskReturned:
    unimp

/* _OSXh3edfIdle: Called by OSStartMultitasking, interrupts on, never to return: the stack
** of main dropped, down to the blocks OSMalloc keeps above it, then the idle loop. */
.section .text._OSXh3edfIdle, "ax"
_OSXh3edfIdle:
    la   t0, _OSStackBasePointer
    lw   t1, 0(t0)
    bnez t1, 1f
    la   t1, _OSEndRAM               /* OSMalloc never called: the stack from the top */
1:  andi sp, t1, -16                 /* OSMalloc leaves it on 4 bytes; the psABI wants 16 */
#ifdef ESCAPEMENT_UMODE
    la   t0, _OSXh3edfUserIdle
    lw   t0, 0(t0)
    beqz t0, 1f
    csrci mstatus, 8
    li   a0, 0
    j    UserIdle
1:
#endif
    call _OSXh3edfIdleLoop
2:  j    2b
