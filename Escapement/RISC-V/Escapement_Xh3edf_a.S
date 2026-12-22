/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository; the external
** interrupt handler under the pico-sdk's notice below (NOTICE).
*/
/* File Escapement_Xh3edf_a.S: The vector table, the handlers and the end of a task of
** the kernel on Xh3edf (EscapementHardXh3edf.c, #207), in place of Escapement_RISCV_a.S,
** which this target does not link.
**
** The tasks run inside the handler of the external interrupts, one stack for all, as on
** escapement-core's own kernel (sw/edf/edf_a.S, from which the handler is taken). The
** unit raises line d, interrupt XH3EDF_IRQ_BASE + d at priority d, while a slot
** preempts the task at depth d: the handler, entered at that level, claims the slot
** (EDFNEXT), which pushes it on the unit's stack, and calls its task interrupts on, at
** the level of line d, so that only line d + 1 and the devices, at 8 to 15, or 11 to
** 15 under ESCAPEMENT_WINDOWS, preempt it.
** A task never returns: it ends with OSEndTask, or OSSuspendSynchronousTask for an
** event-driven one, which call _OSXh3edfEndTask interrupts off. That takes the stack
** back to the registers the handler pushed once its first claim succeeded, ends the task
** on top (EDFDONE) and claims again. A line below XH3EDF_IRQ_BASE is a device's, called
** through _OSIOHandler (Escapement_RISCV.c) with preemption on, as Escapement_RISCV_a.S
** does.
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
** tasks called after it never give back, since they do not return, and the previous
** _OSStackBasePointer, which then holds the stack pointer the end of a task takes back:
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
#ifdef ESCAPEMENT_WINDOWS
   #define KEPT    16
#else
   #define KEPT    64
#endif
#define F_MEPC     64
#define F_MSTATUS  68
#define F_CONTEXT  72
#define OVERRUN    64   /* the frame of the timer interrupt: the registers a call may change */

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

/* What a claim pushes above the previous _OSStackBasePointer, and takes back. */
.macro SAVE_KEPT
#ifdef ESCAPEMENT_WINDOWS
    sw   s0, 4(sp);  sw s1, 8(sp);   sw s2, 12(sp)
#else
    sw   s0, 4(sp);  sw s1, 8(sp);   sw s2, 12(sp);  sw s3, 16(sp)
    sw   s4, 20(sp); sw s5, 24(sp);  sw s6, 28(sp);  sw s7, 32(sp)
    sw   s8, 36(sp); sw s9, 40(sp);  sw s10, 44(sp); sw s11, 48(sp)
#endif
.endm
.macro RESTORE_KEPT
#ifdef ESCAPEMENT_WINDOWS
    lw   s0, 4(sp);  lw s1, 8(sp);   lw s2, 12(sp)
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
#ifdef ESCAPEMENT_WINDOWS
    csrr s0, mepc
    csrr s1, mstatus
    csrr s2, OS_CSR_MEICONTEXT
#else
    addi sp, sp, -FRAME
    SAVE_CALLER
    csrr a0, mepc
    csrr a1, mstatus
    csrr a2, OS_CSR_MEICONTEXT
    sw   a0, F_MEPC(sp)
    sw   a1, F_MSTATUS(sp)
    sw   a2, F_CONTEXT(sp)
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
ExternalClaim:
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
    la   ra, _OSTaskReturned
    csrsi mstatus, 8
    jr   t1

/* _OSXh3edfEndTask: Called by OSEndTask or OSSuspendSynchronousTask interrupts off, from
** the task on top: the stack taken back to where the handler pushed the registers kept,
** the task ended, and the next claimed. With none left, the registers kept and the base
** go back, and the handler looks for another line. */
.section .text._OSXh3edfEndTask, "ax"
_OSXh3edfEndTask:
    la   a2, _OSStackBasePointer
    lw   sp, 0(a2)
    csrw XH3EDF_EDFDONE, zero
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
#else
    lw   a0, F_MEPC(sp)
    lw   a1, F_MSTATUS(sp)
    lw   a2, F_CONTEXT(sp)
    csrw mepc, a0
    csrw mstatus, a1
    csrw OS_CSR_MEICONTEXT, a2
    RESTORE_CALLER
    addi sp, sp, FRAME
#endif
    mret

/* OverrunHandler: The core's timer interrupt, which a bit of EDFOVR raises, interrupts off
** throughout: _OSXh3edfOverrun clears the bits, counts, and calls the hook, or stops.
** mepc and mstatus are not saved: a hook that unmasked the interrupts and went on would
** let a nested trap overwrite them (docs/api.md, "On escapement-core's Hazard3"). */
OverrunHandler:
#ifdef ESCAPEMENT_WINDOWS
    call _OSXh3edfOverrun            /* in this trap's window */
#else
    addi sp, sp, -OVERRUN
    SAVE_CALLER
    call _OSXh3edfOverrun
    RESTORE_CALLER
    addi sp, sp, OVERRUN
#endif
    mret

/* ExceptionHandler: An exception, a fault of the application or of the kernel, as in
** Escapement_RISCV_a.S: its cause, address and value to _OSFault (Escapement_RISCV.c) for
** the debugger, and the core stops there, interrupts masked. No stack is used: sp may be
** what faulted. */
ExceptionHandler:
    la   t0, _OSFault
    csrr t1, mcause
    sw   t1, 0(t0)
    csrr t1, mepc
    sw   t1, 4(t0)
    csrr t1, mtval
    sw   t1, 8(t0)
1:  j    1b

/* _OSTaskReturned: Where a task that returns goes, its ra set so by the handler: a task
** ends with OSEndTask or OSSuspendSynchronousTask, and returning is an application's
** fault, made an exception. */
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
    call _OSXh3edfIdleLoop
2:  j    2b
