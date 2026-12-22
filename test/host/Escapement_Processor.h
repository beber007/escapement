/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File Escapement_Processor.h: Processor layer of the host test build.
**
** The kernel expects its port to provide the means of raising a context switch, of
** masking interrupts and of going to sleep. Here there is no processor to speak of: the
** test drives the kernel by hand, so raising a context switch records that one was asked
** for and returns. What the test then checks is which task the kernel elected, not that
** it ran.
*/

#ifndef ESCAPEMENT_PROCESSOR_H
#define ESCAPEMENT_PROCESSOR_H

#include "Escapement_Config.h"

/* Non-blocking algorithms mark a pointer with a bit the address space never uses. */
#define MARKEDBIT    0x8000000000000000u
#define UNMARKEDBIT  0x7FFFFFFFFFFFFFFFu

extern unsigned HostContextSwitchesRequested;
extern unsigned HostSoftTimerRequests;
extern unsigned HostFailingSC;       /* store-conditionals to fail, see host_port.c */
extern unsigned HostPassingSC;       /* those let through first */
extern BOOL (*HostLLHook)(void);     /* runs between an LL and its SC, see host_port.c */
/* Called at each memory barrier: where the kernel orders its stores for another core is
** also where an interrupt on this one may fall between them (test_ipc.c). */
extern void (*HostBarrierHook)(void);
extern void (*HostCompilerBarrierHook)(void);   /* at each CompilerBarrier, see host_port.c */
void HostCompilerBarrier(void);
extern int HostMallocBudget;         /* allocations before OSMalloc fails, -1 no limit */
extern int HostMallocFill;           /* byte OSMalloc fills blocks with, -1 for zeros */

#define _OSScheduleTask()               (HostContextSwitchesRequested += 1)
/* A test may set HostSoftTimerHook to take the soft timer interrupt at once, inside the
** task that raised it, as the target does. */
extern void (*HostSoftTimerHook)(void);
/* Interrupts masked (HostMasked) hold it until they are unmasked, as on the target. */
extern volatile unsigned HostMasked;
extern unsigned HostSoftTimerHeld;
extern void (*HostUnmaskHook)(void);  /* takes an interrupt held while masked */
void HostUnmask(void);
#define _OSGenerateSoftTimerInterrupt() do { HostSoftTimerRequests += 1; \
                                             if (!HostSoftTimerHook) ; \
                                             else if (HostMasked) HostSoftTimerHeld = 1; \
                                             else HostSoftTimerHook(); } while (0)
/* A task that asked to be suspended waits there for the soft timer interrupt it raised,
** which the target takes at once and never returns from (OSSuspendSynchronousTask). A
** test sets HostAwaitHook to take it there. */
extern void (*HostAwaitHook)(void);
void HostAwaitSoftTimer(void);
#define _OSAwaitSoftTimer()             HostAwaitSoftTimer()
/* The handler's PENDSTCLR drops every request made so far (HostSoftTimerCleared, see
** host_port.c). */
extern unsigned HostSoftTimerCleared;
extern void (*HostSoftTimerClearHook)(void);
void HostClearSoftTimer(void);
#define _OSClearSoftTimerInterrupt()    HostClearSoftTimer()
#define _OSEnableInterrupts()           HostUnmask()
#define _OSDisableInterrupts()          (HostMasked = 1)
unsigned HostMask(void);             /* masks, returns HostMasked as it was */
#define _OSMaskInterrupts()             HostMask()
#define _OSRestoreInterrupts(masked)    ((masked) ? (void)(HostMasked = 1) : HostUnmask())
extern int HostMallocFill;           /* the byte OSMalloc fills with, or one of: */
#define HOST_FILL_COUNT (-2)         /* each word a count of its own (host_port.c) */
extern unsigned HostSlept;           /* the idle task's sleeps, which the target needs */
#define _OSSleep()                      ((void)(HostSlept += 1))
#ifndef HOST_LITMUS
#define _OSMemoryBarrier()              do { __asm volatile ("" ::: "memory"); \
                                             if (HostBarrierHook) HostBarrierHook(); } while (0)
#else
/* The litmus bench (test/litmus) runs the kernel's code on two threads of a weakly
** ordered Armv8-A host: the barrier is a DMB ISH, but the one on the line SKIP_BARRIER,
** which only the compiler keeps; it adds no access to memory, which between an LDXR and
** its STXR would clear the reservation. */
#ifndef SKIP_BARRIER
   #define SKIP_BARRIER 0
#endif
#define _OSMemoryBarrier()              do { if (__LINE__ != SKIP_BARRIER) \
                                                __asm volatile ("dmb ish" ::: "memory"); \
                                             else \
                                                __asm volatile ("" ::: "memory"); } while (0)
#endif

/* The assembler context switch, and the offsets it assumes, do not exist here. */
#define OSCheckTCBLayout() struct OSCheckTCBLayoutNotApplicable

#ifndef HOST_LITMUS
/* Load-linked / store-conditional pairs. The kernel builds its queues with them; on the
** host, nothing preempts, so a reservation is lost only when a test sets HostFailingSC. */
UINT8  OSUINT8_LL(UINT8 *addr);
BOOL   OSUINT8_SC(UINT8 *addr, UINT8 value);
UINT16 OSUINT16_LL(UINT16 *addr);
BOOL   OSUINT16_SC(UINT16 *addr, UINT16 value);
INT16  OSINT16_LL(INT16 *addr);
BOOL   OSINT16_SC(INT16 *addr, INT16 value);
UINT32 OSUINT32_LL(UINT32 *addr);
BOOL   OSUINT32_SC(UINT32 *addr, UINT32 value);
INT32  OSINT32_LL(INT32 *addr);
BOOL   OSINT32_SC(INT32 *addr, INT32 value);
UINTPTR OSUINTPTR_LL(UINTPTR *addr);
BOOL   OSUINTPTR_SC(UINTPTR *addr, UINTPTR value);
#else
/* For the litmus bench, the exclusive load and store of AArch64, inline so that nothing
** stands between them but what the kernel's code puts there. */
#define HOST_EXCLUSIVE(name, type, w, b) \
   static inline type name##_LL(type *addr) \
   { type value; \
     __asm volatile ("ldxr" b " %" w "0, [%1]" : "=r" (value) : "r" (addr) : "memory"); \
     return value; } \
   static inline BOOL name##_SC(type *addr, type value) \
   { UINT32 failed; \
     __asm volatile ("stxr" b " %w0, %" w "2, [%1]" : "=&r" (failed) : "r" (addr), \
                     "r" (value) : "memory"); \
     return failed == 0; }
HOST_EXCLUSIVE(OSUINT8, UINT8, "w", "b")
HOST_EXCLUSIVE(OSUINT16, UINT16, "w", "h")
HOST_EXCLUSIVE(OSINT16, INT16, "w", "h")
HOST_EXCLUSIVE(OSUINT32, UINT32, "w", "")
HOST_EXCLUSIVE(OSINT32, INT32, "w", "")
HOST_EXCLUSIVE(OSUINTPTR, UINTPTR, "x", "")
#endif

/* Operating points of the power-aware kernel, those of the RP2040, or of the STM32U3
** with HOST_U3_SPEEDS: the kernel picks one from the work left and the time until the
** next arrival, and the host only records it, tasks taking no time here whatever the
** speed. HOST_MIN_SPEED is the minimal speed the minspeed run sets, one point above the
** slowest. */
#if defined(ESCAPEMENT_VERSION_HARD_PA) && defined(HOST_U3_SPEEDS)
   #define OS_48MHZ_SPEED  0
   #define OS_96MHZ_SPEED  1
   #define OS_MAX_SPEED    OS_96MHZ_SPEED
   #define HOST_MIN_SPEED  OS_96MHZ_SPEED
#elif defined(ESCAPEMENT_VERSION_HARD_PA)
   #define OS_12MHZ_SPEED  0
   #define OS_50MHZ_SPEED  1
   #define OS_125MHZ_SPEED 2
   #define OS_MAX_SPEED    OS_125MHZ_SPEED
   #define HOST_MIN_SPEED  OS_50MHZ_SPEED
#endif
#ifdef ESCAPEMENT_VERSION_HARD_PA
   UINT8 OSGetProcessorSpeed(void);
   void OSSetProcessorSpeed(UINT8 speed);
#endif

/* The kernel on Xh3edf reaches the model of the unit in place of its CSRs, its slots as
** many as the model's unless HOST_KERNEL_SLOTS says otherwise (test_xh3kernel.c, the
** mode slots); a tick is one cycle, as escapement-core's scripts take it. */
#ifdef ESCAPEMENT_VERSION_HARD_XH3EDF
   #include "xh3edf_model.h"
   #define _OSXh3edfRead(csr)         HostXh3edfRead(csr)
   #define _OSXh3edfWrite(csr, value) HostXh3edfWrite(csr, value)
   extern unsigned HostXh3edfCore;          /* the core that runs, 0 unless a test says */
   #define _OSXh3edfCore()            HostXh3edfCore
   #ifdef HOST_KERNEL_SLOTS
      #define XH3EDF_SLOTS HOST_KERNEL_SLOTS
   #else
      #define XH3EDF_SLOTS HOST_XH3EDF_SLOTS
   #endif
   #ifndef XH3EDF_TICK_CYCLES               /* 150 in test_xh3kernel_budget */
      #define XH3EDF_TICK_CYCLES 1
   #endif
#endif
void _OSIOHandler(void);
void *OSMalloc(UINT16 size);

#endif /* ESCAPEMENT_PROCESSOR_H */
