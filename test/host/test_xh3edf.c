/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File test_xh3edf.c: Exercises the model of Xh3edf (xh3edf_model.c), the unit of
** escapement-core's Hazard3 that schedules tasks, before any kernel is built on it.
**
**   test_xh3edf                 the unit's rules, one after another, through the CSR
**                               accesses a kernel makes
**   test_xh3edf script FILE...  replays scripts of CSR accesses, each read held to the
**                               value the script expects (xh3edf/README.md)
**   test_xh3edf trace <ticks> [phase]   runs the tasks read on the standard input and
**                               prints who ran when, for tools/differential.py, in the
**                               lines of test_scheduler's mode trace
**
** No kernel is linked here. Where tasks run, a loop of this file stands for the handler
** of the unit's lines, as sw/edf's of escapement-core has it: claim while a slot
** preempts, run the task on top, end it, claim again. Tasks take whole ticks and the
** accesses none, so that what is checked is the unit's order, not a cost.
*/

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "xh3edf_model.h"
#include "watchdog.h"

#define SLOTS HOST_XH3EDF_SLOTS
#define CTRL  XH3EDF_EDFCTRL
#define TIME  XH3EDF_EDFTIME
#define SEL   XH3EDF_EDFSEL
#define ARR   XH3EDF_EDFARR
#define PER   XH3EDF_EDFPER
#define DL    XH3EDF_EDFDL
#define ABS   XH3EDF_EDFABS
#define CFG   XH3EDF_EDFCFG
#define OVR   XH3EDF_EDFOVR
#define NEXT  XH3EDF_EDFNEXT
#define DONE  XH3EDF_EDFDONE
#define REL   XH3EDF_EDFREL
#define LEAD  XH3EDF_EDFLEAD
#define START XH3EDF_EDFSTART
#define NONE  XH3EDF_NEXT_NONE
#define P     XH3EDF_CFG_PERIODIC
#define R     XH3EDF_CFG_READY
#define A     XH3EDF_CFG_ACTIVE
#define W     XH3EDF_CFG_PENDING
#define K     XH3EDF_CFG_SIGNAL

static unsigned Failures = 0;
static unsigned Breaks = 0;     /* of the test under way */

static void Check(const char *what, int ok)
{
  printf("%-58s %s\n", what, ok ? "ok" : "FAILED");
  if (!ok) Failures += 1;
}

/* Begin, End: A test starts from the unit's reset, and passes if every value it wanted
** was read. */
static void Begin(void)
{
  HostXh3edfReset();
  Breaks = 0;
}

static void End(const char *what)
{
  Check(what, Breaks == 0);
}

static void Write(UINT32 csr, UINT32 value)
{
  HostXh3edfWrite(csr, value);
}

static void WantValue(int line, const char *what, UINT32 got, UINT32 want)
{
  if (got != want) {
     printf("  line %d: %s is 0x%x, not 0x%x\n", line, what, (unsigned)got, (unsigned)want);
     Breaks += 1;
  }
}
#define Want(csr, value) WantValue(__LINE__, #csr, HostXh3edfRead(csr), value)
/* A register of one slot; EDFSEL is left on it. */
#define WantOf(slot, csr, value) \
  (Write(SEL, slot), \
   WantValue(__LINE__, #csr " of slot " #slot, HostXh3edfRead(csr), value))
/* The scheduler's line, -1 for none, and the timer interrupt of the overruns. */
#define WantLines(line, overrun) \
  (WantValue(__LINE__, "the line raised", (UINT32)HostXh3edfRequest(), (UINT32)(line)), \
   WantValue(__LINE__, "MTIP", HostXh3edfOverrun(), overrun))

static void Ticks(UINT32 n)
{
  while (n-- != 0)
     HostXh3edfTick();
}

/* SetPeriodic, SetEvent: A slot as a kernel fills it: armed at its first arrival, or
** event-driven, its relative deadline the workload. */
static void SetPeriodic(UINT32 slot, UINT32 period, UINT32 deadline, UINT32 arrival)
{
  Write(SEL, slot);
  Write(PER, period);
  Write(DL, deadline);
  Write(ARR, arrival);
  Write(CFG, 1);
}

static void SetEvent(UINT32 slot, UINT32 workload)
{
  Write(SEL, slot);
  Write(PER, 0);
  Write(DL, workload);
}

/* TestReset: The unit out of reset, and the check of its slots a kernel makes before it
** creates a task (escapement-core's docs/step9.md at v0.1.0, "Limits"): the last slot
** keeps what is written, the one past it reads 0, though EDFSEL itself reads back its
** four bits whatever they address. */
static void TestReset(void)
{
  Begin();
  Want(CTRL, 0);
  Want(TIME, 0);
  Want(SEL, 0);
  Want(OVR, 0);
  Want(DONE, 0);
  Want(START, 0);
  Want(LEAD, 0);
  Want(NEXT, NONE);
  WantLines(-1, FALSE);
  Ticks(5);                           /* not enabled: the time stands still */
  Want(TIME, 0);
  Want(REL, 0);
  Write(SEL, SLOTS - 1);
  Write(DL, 77);
  Want(DL, 77);
  Write(DL, 0);
  Write(SEL, SLOTS);
  Want(SEL, SLOTS & 15);
  Write(DL, 77);
  Write(ARR, 1);
  Write(PER, 1);
  Write(CFG, 1);
  Want(DL, 0);
  Want(ARR, 0);
  Want(PER, 0);
  Want(ABS, 0);
  Want(CFG, 0);
  Write(SEL, 0);
  Write(DL, 77);                      /* slot 0 holds what a read must not give */
  Write(SEL, 0xFFFFFFF0u);            /* its four bits name slot 0, the whole no slot */
  Want(SEL, 0);
  Want(DL, 0);
  Want(CFG, 0);
  WantOf(0, DL, 77);
  Write(DL, 0);
  WantOf(0, CFG, 0);
  Write(CTRL, 0xFFFFFFFFu);           /* bits 15:4 are not kept */
  Want(CTRL, 0xFFFF000Fu);
  HostXh3edfHasDM = FALSE;            /* nor bit 3 on a unit built without EDF_DM */
  Write(CTRL, 0xFFFFFFFFu);
  Want(CTRL, 0xFFFF0007u);
  HostXh3edfHasDM = TRUE;
  Write(LEAD, 0x12345);
  Want(LEAD, 0x2345);
  End("the unit out of reset, and its count of slots");
}

/* TestPeriodic: Two periodic slots arriving together: the earlier deadline first, the
** other only once it ended; each released again a period on. A slot armed at an arrival
** already come is released at once, the time enabled or not. */
static void TestPeriodic(void)
{
  Begin();
  SetPeriodic(0, 10, 10, 5);
  SetPeriodic(1, 20, 8, 5);
  WantOf(0, CFG, P);
  Write(CTRL, 3);
  Ticks(4);
  WantLines(-1, FALSE);
  Ticks(1);
  Want(TIME, 5);
  WantOf(0, CFG, P | R | A);
  Want(ABS, 15);
  Want(ARR, 15);
  WantOf(1, CFG, P | R | A);
  Want(ABS, 13);
  Want(ARR, 25);
  WantLines(0, FALSE);
  Want(NEXT, 1);
  WantOf(1, CFG, P | A);
  Want(DONE, 1 << 8 | 1);
  Want(START, 5);
  WantLines(-1, FALSE);               /* slot 0's deadline is the later */
  Want(NEXT, NONE);
  Ticks(2);
  Write(DONE, 0);
  WantOf(1, CFG, P);
  Want(DONE, 0);
  WantLines(0, FALSE);
  Want(NEXT, 0);
  Want(START, 5);
  Write(DONE, 0);
  Want(NEXT, NONE);
  Ticks(8);                           /* 15: slot 0 alone */
  WantOf(0, CFG, P | R | A);
  Want(ABS, 25);
  WantOf(1, CFG, P);
  Want(NEXT, 0);
  Ticks(10);                          /* 25: slot 1, due at 33, after 0's 25 */
  Want(TIME, 25);
  WantOf(0, CFG, P | A);
  Want(OVR, 1);                       /* slot 0, not ended at its arrival */
  WantLines(-1, TRUE);
  Want(NEXT, NONE);
  Write(DONE, 0);
  Want(NEXT, 1);
  Want(DONE, 1 << 8 | 1);
  HostXh3edfReset();
  SetPeriodic(2, 10, 10, 0);          /* not enabled, the arrival come: released */
  Want(CFG, P | R | A);
  Want(ABS, 10);
  Want(ARR, 10);
  WantLines(0, FALSE);
  End("periodic slots: arrivals, deadlines, the earliest first");
}

/* TestTies: Among ready slots of one deadline the lowest is selected. With EDFCTRL bit
** 1 a slot of the running task's deadline preempts it, as Escapement's ready queue has
** it; without, it waits for its end. */
static void TestTies(void)
{
  Begin();
  SetPeriodic(3, 100, 40, 0);
  SetPeriodic(1, 100, 40, 0);
  SetPeriodic(6, 100, 40, 0);
  Write(CTRL, 3);
  Want(NEXT, 1);
  WantLines(1, FALSE);
  Want(NEXT, 3);
  Want(NEXT, 6);
  Want(DONE, 6 << 8 | 3);
  Want(NEXT, NONE);
  HostXh3edfReset();
  SetPeriodic(3, 100, 40, 0);
  SetPeriodic(1, 100, 40, 0);
  SetPeriodic(4, 100, 39, 0);
  Write(CTRL, 1);
  Want(NEXT, 4);
  WantLines(-1, FALSE);
  Want(NEXT, NONE);
  Write(DONE, 0);
  Want(NEXT, 1);
  Want(NEXT, NONE);                   /* slot 3 ties with slot 1, and waits */
  Write(DONE, 0);
  Want(NEXT, 3);
  End("equal deadlines: the lowest slot, and EDFCTRL bit 1");
}

/* TestOverrun: An arrival that finds its slot active sets the slot's bit of EDFOVR and
** is skipped: the instance keeps its deadline, the next release is a period later. The
** bit raises the timer interrupt until 1 is written to it. */
static void TestOverrun(void)
{
  Begin();
  SetPeriodic(0, 10, 10, 0);
  SetPeriodic(1, 10, 10, 3);
  Write(CTRL, 3);
  Want(NEXT, 0);
  Ticks(9);
  WantLines(-1, FALSE);               /* slot 1 ready since 3, due at 13, after 10 */
  Ticks(1);
  Want(OVR, 1);
  WantLines(-1, TRUE);
  WantOf(0, CFG, P | A);
  Want(ABS, 10);
  Want(ARR, 20);
  Write(OVR, 0);                      /* clears nothing */
  Write(OVR, 2);                      /* nor another slot's bit */
  Want(OVR, 1);
  Write(OVR, 1);
  Want(OVR, 0);
  WantLines(-1, FALSE);
  Ticks(3);                           /* 13: slot 1 overruns too, never claimed */
  Want(OVR, 2);
  Ticks(2);
  Write(DONE, 0);                     /* 15: slot 0 ends, and waits for 20 */
  WantOf(0, CFG, P);
  Want(NEXT, 1);
  Ticks(5);
  WantOf(0, CFG, P | R | A);
  Want(ABS, 30);
  Want(ARR, 30);
  Want(OVR, 2);
  Write(OVR, 0xFFFFFFFFu);
  Want(OVR, 0);
  /* The time written far ahead: the arrivals passed are all skipped, one overrun told. */
  Write(TIME, 100);
  Want(OVR, 3);
  WantOf(0, ARR, 110);
  Want(ABS, 30);
  WantOf(1, ARR, 103);
  End("overruns: the bit, the release skipped, the deadline kept");
}

/* TestOptional: The time written past several arrivals of an (m,k)-firm slot whose
** instance has ended: each optional one takes the place of the last, and the mandatory one
** is released, as the unit does, one arrival a cycle. */
static void TestOptional(void)
{
  Begin();
  Write(SEL, 0);
  HostXh3edfWrite(XH3EDF_EDFMK, 2u << 16 | 3 << 8 | 1);   /* 1 of 3, the first mandatory */
  SetPeriodic(0, 5, 5, 0);
  Write(CTRL, 1);
  Want(NEXT, 0);
  Write(DONE, 0);
  Write(TIME, 16);                    /* 5 and 10, optional, then 15, mandatory */
  WantLines(0, FALSE);
  WantValue(__LINE__, "EDFOPT", HostXh3edfRead(XH3EDF_EDFOPT), 0);
  WantOf(0, CFG, P | R | A);
  Want(ABS, 20);
  Want(ARR, 20);
  End("several arrivals passed at once, optional ones among them");
}

/* TestServer: Event-driven slots share one server: a release gets the later of the time
** and the server's last deadline, plus the slot's relative deadline. One that comes
** before the slot's last deadline waits for it; one that finds the slot active or
** waiting is kept for the end of its instance, and the next is lost. */
static void TestServer(void)
{
  Begin();
  SetEvent(2, 50);
  SetEvent(3, 30);
  SetPeriodic(0, 1000, 1000, 500);
  Write(CTRL, 3);
  Ticks(10);
  Write(REL, 2);
  WantOf(2, CFG, R | A);
  Want(ABS, 60);
  Want(ARR, 10);
  Write(REL, 3);
  WantOf(3, CFG, R | A);
  Want(ABS, 90);
  WantLines(0, FALSE);
  Want(NEXT, 2);
  Want(START, 10);
  Write(DONE, 0);
  Want(NEXT, 3);
  Write(DONE, 0);
  WantOf(2, CFG, 0);
  Write(REL, 2);                      /* before 60, its last deadline: waits */
  Want(CFG, W);
  WantLines(-1, FALSE);
  Write(REL, 2);                      /* kept */
  Want(CFG, W | K);
  Write(REL, 2);                      /* lost */
  Want(CFG, W | K);
  Ticks(49);
  Want(CFG, W | K);
  Ticks(1);                           /* 60: released behind slot 3's 90 */
  Want(CFG, R | A | K);
  Want(ABS, 140);
  Want(ARR, 60);
  Want(NEXT, 2);
  Write(REL, 2);                      /* lost too: one is kept already */
  Write(DONE, 0);                     /* the kept one, which waits for 140 */
  Want(CFG, W);
  Want(DONE, 0);
  Ticks(79);
  Want(CFG, W);
  Ticks(1);
  Want(TIME, 140);
  Want(CFG, R | A);
  Want(ABS, 190);
  Want(NEXT, 2);
  Ticks(60);                          /* 200: past its deadline, still running */
  Write(REL, 2);
  Want(CFG, A | K);
  Write(DONE, 0);                     /* the kept one at once, from the time */
  Want(CFG, R | A);
  Want(ABS, 250);
  Want(ARR, 200);
  Write(REL, 0);                      /* a periodic slot, and no slot: ignored */
  Write(REL, SLOTS);
  Write(REL, 0xFFFFFFF2u);
  WantOf(0, CFG, P);
  WantOf(2, CFG, R | A);
  WantOf(3, CFG, 0);
  Write(REL, 3);
  Want(ABS, 280);
  End("event-driven slots: the server, a release waiting, kept, lost");
}

/* TestOrder: The order within a tick. Waiting releases whose deadlines have come take
** the server before what the kernel writes in that tick, the lowest slot first, and
** the kernel's releases follow in the order written. */
static void TestOrder(void)
{
  Begin();
  SetEvent(1, 20);
  SetEvent(2, 30);
  SetEvent(5, 40);
  SetEvent(6, 10);
  Write(CTRL, 1);
  Write(REL, 2);                      /* the order written, not of the slots */
  Write(REL, 1);
  WantOf(2, ABS, 30);
  WantOf(1, ABS, 50);
  Want(NEXT, 2);
  Write(DONE, 0);
  Want(NEXT, 1);
  Write(DONE, 0);
  Write(REL, 2);
  Write(REL, 1);
  WantOf(1, CFG, W);
  WantOf(2, CFG, W);
  /* Both deadlines come at once, the time written past them: slot 1 first. */
  Write(TIME, 60);
  WantOf(1, CFG, R | A);
  Want(ABS, 80);
  WantOf(2, CFG, R | A);
  Want(ABS, 110);
  Want(NEXT, 1);
  Write(DONE, 0);
  Want(NEXT, 2);
  Write(DONE, 0);
  Write(REL, 1);                      /* waits for 80 */
  Ticks(19);
  WantOf(1, CFG, W);
  Ticks(1);
  Write(REL, 6);                      /* written in the tick of 80: after slot 1 */
  Write(REL, 5);
  WantOf(1, ABS, 130);
  WantOf(6, ABS, 140);
  WantOf(5, ABS, 180);
  End("the order within a tick: waiting slots, then the writes");
}

/* TestDelete: EDFCFG cleared, as a kernel deletes a task: no release after it, no
** overrun, and the instance already released still to be claimed and ended. */
static void TestDelete(void)
{
  Begin();
  SetPeriodic(0, 10, 10, 0);
  Write(CTRL, 3);
  Write(CFG, 0);
  Want(CFG, R | A);
  Ticks(35);
  Want(CFG, R | A);
  Want(ARR, 10);
  Want(OVR, 0);
  Want(NEXT, 0);
  Want(CFG, A);
  Write(DONE, 0);
  Want(CFG, 0);
  Ticks(10);
  Want(CFG, 0);
  Want(NEXT, NONE);
  End("EDFCFG cleared: the instance released stays, no other comes");
}

/* TestLead: With EDFLEAD at k a periodic slot is released k ticks before its arrival,
** its deadline counted from the arrival, which EDFSTART gives the handler to wait for.
** An early release that finds the slot active waits, and overruns only at the arrival. */
static void TestLead(void)
{
  Begin();
  SetPeriodic(0, 100, 50, 20);
  Write(LEAD, 5);
  Write(CTRL, 3);
  Ticks(14);
  Want(CFG, P);
  Ticks(1);
  Want(CFG, P | R | A);
  Want(ABS, 70);
  Want(ARR, 120);
  Want(NEXT, 0);
  Want(START, 20);
  Want(TIME, 15);
  Ticks(15);
  Write(DONE, 0);
  Ticks(84);                          /* 114 */
  Want(CFG, P);
  Ticks(1);
  Want(CFG, P | R | A);
  Want(ABS, 170);
  Want(NEXT, 0);
  Want(START, 120);
  Ticks(104);                         /* 219: still running, an arrival at 220 */
  Want(OVR, 0);
  Want(ARR, 220);
  Ticks(1);
  Want(OVR, 1);
  Want(ARR, 320);
  Want(ABS, 170);
  End("EDFLEAD: released early, the deadline from the arrival");
}

/* TestWrap: The time across its 32 bits: an arrival, a deadline and the server's last
** deadline on the far side compare as they would without the wrap. */
static void TestWrap(void)
{
  Begin();
  Write(TIME, 0xFFFFFFF0u);
  SetPeriodic(0, 32, 32, 0xFFFFFFF8u);
  SetEvent(1, 64);
  SetEvent(2, 16);
  Write(CTRL, 3);
  WantOf(0, CFG, P);
  Ticks(8);
  Want(CFG, P | R | A);
  Want(ABS, 0x18);
  Want(ARR, 0x18);
  Want(NEXT, 0);
  Write(REL, 1);
  WantOf(1, CFG, R | A);
  Want(ABS, 0x38);
  WantLines(-1, FALSE);
  Ticks(16);
  Want(TIME, 8);
  Write(DONE, 0);
  Want(NEXT, 1);
  Write(REL, 1);                      /* kept */
  Ticks(16);                          /* 0x18: slot 0 again, due at 0x38 as slot 1 */
  WantOf(0, ABS, 0x38);
  WantLines(1, FALSE);
  Want(NEXT, 0);
  Want(DONE, 0 << 8 | 2);
  Write(DONE, 0);
  Write(DONE, 0);
  WantOf(1, CFG, W);
  Ticks(0x1F);
  Want(CFG, W);
  Ticks(1);
  Want(CFG, R | A);
  Want(ABS, 0x78);
  /* A slot idle since the reset, its deadline 0 now 2^31 ticks and more behind: passed
  ** all the same, where a plain comparison would read it as ahead. */
  Write(TIME, 0x80000010u);
  Write(REL, 2);
  WantOf(2, CFG, R | A);
  Want(ABS, 0x80000020u);
  End("the time across its 32 bits");
}

/* TestIgnored: What the unit drops: an end with no task running, writes to its
** read-only registers. */
static void TestIgnored(void)
{
  Begin();
  SetPeriodic(0, 10, 10, 0);
  Write(DONE, 0);
  Want(DONE, 0);
  Want(CFG, P | R | A);
  Write(ABS, 99);
  Write(NEXT, 0);
  Write(START, 7);
  Want(ABS, 10);
  Want(CFG, P | R | A);
  Want(NEXT, 0);
  Want(START, 0);
  End("an end with no task running, writes to read-only registers");
}

/* The tasks of a run: mode trace's, and TestSchedule's. */
#define MAX_SIGNALS 1024
#define MAX_EACH 1024
typedef struct {
  BOOL Event;
  UINT32 Period, Deadline;         /* an event-driven task's workload in Deadline */
  INT32 Takes;                     /* ticks an instance takes */
  BOOL Each;                       /* or EachTakes, by the number of its release */
  INT32 Left;                      /* of the instance under way */
  UINT32 Ends;
} RunTask;
static RunTask Tasks[SLOTS];
static UINT32 NbTasks = 0;
static INT32 EachTakes[SLOTS][MAX_EACH];
static INT32 SignalAt[MAX_SIGNALS];
static UINT32 SignalTo[MAX_SIGNALS];
static UINT32 NbSignals = 0;
static BOOL OverrunsGoOn = FALSE;
static UINT32 LateEnds = 0, OverrunsTold = 0, Preemptions = 0;

/* Segment: A line of the trace: the task, -1 for none, that ran from start to end. */
static void Segment(FILE *out, int task, INT32 start, INT32 end)
{
  if (out != NULL && end > start)
     fprintf(out, "S %d %d %d 0\n", (int)start, (int)(end - start), task);
}

/* Claims: The handler's loop: claim while a slot preempts. An instance takes what its
** task takes, or what the line "D" gave the release of that number. */
static void Claims(UINT32 origin)
{
  while (HostXh3edfRequest() >= 0) {
     UINT32 slot = HostXh3edfRead(NEXT);
     RunTask *task = &Tasks[slot];
     if ((HostXh3edfRead(DONE) & 31) > 1)
        Preemptions += 1;
     task->Left = task->Takes;
     if (task->Each) {
        UINT32 n = (HostXh3edfRead(START) - origin) / task->Period;
        if (n < MAX_EACH && EachTakes[slot][n] != 0)
           task->Left = EachTakes[slot][n];
     }
  }
}

/* Run: The tasks for duration ticks. With a phase, the unit's time starts short of the
** wrap of its 32 bits, which it passes at the point of the run where a kernel's clock
** started at phase passes 2^30. In each tick, in the model's order:
** the unit's own releases; the overruns told and cleared, as the handler of the timer
** interrupt does; the signals of that tick in the order of their lines; the claims;
** then the task on top runs to the next tick, where it ends first if its time is up. */
static void Run(FILE *out, INT32 duration, INT32 phase)
{
  UINT32 origin = phase ? (UINT32)phase - 0x40000000u : 0, slot, next = 0;
  INT32 t, since = 0;
  int running = -1;
  Write(TIME, origin);
  for (slot = 0; slot < NbTasks; slot++) {
     Write(SEL, slot);
     Write(PER, Tasks[slot].Event ? 0 : Tasks[slot].Period);
     Write(DL, Tasks[slot].Deadline);
  }
  for (slot = 0; slot < NbTasks; slot++)
     if (!Tasks[slot].Event) {
        Write(SEL, slot);
        Write(ARR, origin);
        Write(CFG, 1);
     }
  Write(CTRL, XH3EDF_CTRL_ENABLE | XH3EDF_CTRL_TIES);
  for (t = 0; t < duration; t++) {
     UINT32 bits, done;
     int top;
     if (t != 0)
        HostXh3edfTick();
     bits = HostXh3edfRead(OVR);
     if (bits != 0) {
        if (!OverrunsGoOn) {
           printf("FAILED: t=%d: an overrun, EDFOVR 0x%x\n", (int)t, (unsigned)bits);
           exit(1);
        }
        Write(OVR, bits);
        /* The segment under way stops here, as a kernel's does at its timer interrupt:
        ** differential.py takes a release for skipped where a line shows its task
        ** unfinished at that instant. */
        Segment(out, running, since, t);
        since = t;
        for (slot = 0; slot < NbTasks; slot++)
           if (bits >> slot & 1) {
              OverrunsTold += 1;
              if (out != NULL)
                 fprintf(out, "O %d %u\n", (int)t, (unsigned)slot);
           }
     }
     for (; next < NbSignals && SignalAt[next] <= t; next++)
        Write(REL, SignalTo[next]);
     Claims(origin);
     done = HostXh3edfRead(DONE);
     top = (done & 31) ? (int)(done >> 8 & 15) : -1;
     if (top != running) {
        Segment(out, running, since, t);
        running = top;
        since = t;
     }
     if (top >= 0 && --Tasks[top].Left <= 0) {
        Segment(out, top, since, t + 1);
        if (out != NULL)
           fprintf(out, "E %d %d\n", (int)(t + 1), top);
        Write(SEL, (UINT32)top);
        /* Past its deadline: the next tick, where the end is, is after it. */
        if ((INT32)(HostXh3edfRead(TIME) + 1 - HostXh3edfRead(ABS)) > 0)
           LateEnds += 1;
        Tasks[top].Ends += 1;
        Write(DONE, 0);
        Claims(origin);
        since = t + 1;
        running = -2;                 /* the next segment is another instance's */
     }
  }
  Segment(out, running, since, duration);
  if (out != NULL)
     fprintf(out, "T %d\n", (int)duration);
}

/* TestTrace: The mode trace: the lines of test_scheduler's (TestTrace there), less "F",
** the (m,k)-firm tasks, and "B", the kernel's barriers, which the unit does not have.
** Tasks take the slots in the order of their lines. */
static void TestTrace(FILE *in, FILE *out, INT32 duration, INT32 phase)
{
  char kind[2];
  long a, b, c, d;
  while (fscanf(in, "%1s", kind) == 1) {
     if ((kind[0] == 'P' || kind[0] == 'E') && NbTasks == SLOTS) {
        printf("FAILED: more than %d tasks\n", SLOTS);
        exit(1);
     }
     if (kind[0] == 'P' && fscanf(in, "%ld %ld %ld %ld", &a, &b, &c, &d) == 4 && b > 0) {
        RunTask *task = &Tasks[NbTasks++];
        task->Period = (UINT32)b;
        task->Deadline = (UINT32)c;
        task->Takes = (INT32)d;
     }
     else if (kind[0] == 'E' && fscanf(in, "%ld %ld", &a, &b) == 2) {
        RunTask *task = &Tasks[NbTasks++];
        task->Event = TRUE;
        task->Deadline = (UINT32)b;
        task->Takes = (INT32)a;
     }
     else if (kind[0] == 'S' && fscanf(in, "%ld %ld", &a, &b) == 2 &&
              NbSignals < MAX_SIGNALS && b >= 0 && b < (long)NbTasks &&
              (NbSignals == 0 || a >= SignalAt[NbSignals - 1])) {
        SignalAt[NbSignals] = (INT32)a;
        SignalTo[NbSignals++] = (UINT32)b;
     }
     else if (kind[0] == 'D' && fscanf(in, "%ld %ld %ld", &a, &b, &c) == 3 && a >= 0 &&
              a < (long)NbTasks && !Tasks[a].Event && b >= 0 && b < MAX_EACH && c > 0) {
        EachTakes[a][b] = (INT32)c;
        Tasks[a].Each = TRUE;
     }
     else if (kind[0] == 'H')
        OverrunsGoOn = TRUE;
     else {
        printf("FAILED: a line not understood, at \"%s\"\n", kind);
        exit(1);
     }
  }
  HostXh3edfReset();
  Run(out, duration, phase);
}

/* TestSchedule: Four periodic tasks and two event-driven ones, a density of 0.95
** between them, run across the wrap of the time: every instance ends by its deadline,
** each periodic task as often as its period calls for, each signal served once. */
static void TestSchedule(void)
{
  static const struct { BOOL Event; UINT32 Period, Deadline; INT32 Takes; } set[] = {
     {FALSE, 20, 20, 5}, {TRUE, 0, 40, 4}, {FALSE, 50, 30, 8}, {FALSE, 100, 100, 15},
     {TRUE, 0, 100, 6}, {FALSE, 250, 200, 25},
  };
  UINT32 i, signals[2] = {0, 0};
  INT32 t;
  Begin();
  NbTasks = sizeof set / sizeof set[0];
  for (i = 0; i < NbTasks; i++) {
     Tasks[i].Event = set[i].Event;
     Tasks[i].Period = set[i].Period;
     Tasks[i].Deadline = set[i].Deadline;
     Tasks[i].Takes = set[i].Takes;
  }
  /* Slot 1 every 97 ticks and slot 4 every 211: at 0 and at 20467 both in one tick,
  ** slot 4's line first. None in the last 300 ticks, so that each is served by the end. */
  for (t = 0; t < 29700 && NbSignals + 2 <= MAX_SIGNALS; t++) {
     if (t % 211 == 0) {
        SignalAt[NbSignals] = t;
        SignalTo[NbSignals++] = 4;
        signals[1] += 1;
     }
     if (t % 97 == 0) {
        SignalAt[NbSignals] = t;
        SignalTo[NbSignals++] = 1;
        signals[0] += 1;
     }
  }
  Run(NULL, 30000, 0x40000000 - 12345);
  if (LateEnds != 0 || OverrunsTold != 0)
     Breaks += 1;
  if (Tasks[0].Ends != 1500 || Tasks[2].Ends != 600 || Tasks[3].Ends != 300 ||
      Tasks[5].Ends != 120 || Tasks[1].Ends != signals[0] || Tasks[4].Ends != signals[1])
     Breaks += 1;
  if (Preemptions == 0)
     Breaks += 1;
  if (Breaks != 0)
     printf("  %u late ends, %u overruns, %u preemptions; ends %u %u %u %u %u %u\n",
            LateEnds, OverrunsTold, Preemptions, Tasks[0].Ends, Tasks[1].Ends,
            Tasks[2].Ends, Tasks[3].Ends, Tasks[4].Ends, Tasks[5].Ends);
  End("six tasks across the wrap: every deadline, every instance");
}

/* The registers a script names. */
static const struct { const char *Name; UINT32 Csr; } Registers[] = {
  {"EDFCTRL", CTRL}, {"EDFTIME", TIME}, {"EDFSEL", SEL}, {"EDFARR", ARR},
  {"EDFPER", PER}, {"EDFDL", DL}, {"EDFABS", ABS}, {"EDFCFG", CFG}, {"EDFOVR", OVR},
  {"EDFNEXT", NEXT}, {"EDFDONE", DONE}, {"EDFREL", REL}, {"EDFLEAD", LEAD},
  {"EDFSTART", START},
};

/* Number: A number of a script, decimal or hexadecimal, 32 bits, or -1 where minus is
** allowed. Returns whether text is one. */
static BOOL Number(const char *text, BOOL minus, long long *value)
{
  char *end;
  BOOL hex;
  if (minus && strcmp(text, "-1") == 0) {
     *value = -1;
     return TRUE;
  }
  if (text[0] < '0' || text[0] > '9')
     return FALSE;
  hex = text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
  *value = strtoll(text, &end, hex ? 16 : 10);   /* no octal: 010 is ten */
  return *end == '\0' && *value >= 0 && *value <= 0xFFFFFFFFll;
}

/* Script: Replays one script (xh3edf/README.md) on the unit out of reset. Returns the
** number of values that were not the script's; a line it cannot read stops the test, so
** that none is passed over. */
static unsigned Script(const char *path)
{
  FILE *in = fopen(path, "r");
  char text[256];
  unsigned line = 0, wrong = 0, steps = 0;
  if (in == NULL) {
     printf("FAILED: %s cannot be read\n", path);
     exit(1);
  }
  HostXh3edfReset();
  while (fgets(text, sizeof text, in) != NULL) {
     char op[8], first[32], second[32], rest[2];
     long long a = 0, b = 0;
     UINT32 csr = 0, i;
     int fields;
     BOOL ok = FALSE;
     line += 1;
     text[strcspn(text, "#")] = '\0';
     fields = sscanf(text, "%7s %31s %31s %1s", op, first, second, rest);
     if (fields <= 0)
        continue;
     if (strlen(op) == 1 && (op[0] == 'w' || op[0] == 'r') && fields == 3) {
        for (i = 0; i < sizeof Registers / sizeof Registers[0]; i++)
           if (strcmp(first, Registers[i].Name) == 0) {
              csr = Registers[i].Csr;
              ok = Number(second, FALSE, &b);
           }
     }
     else if (strcmp(op, "t") == 0 && fields == 2)
        ok = Number(first, FALSE, &a);
     else if (strcmp(op, "i") == 0 && fields == 3)
        ok = Number(first, TRUE, &a) && a < HOST_XH3EDF_LEVELS &&
             Number(second, FALSE, &b) && b <= 1;
     if (!ok) {
        printf("FAILED: %s:%u: a line not understood\n", path, line);
        exit(1);
     }
     steps += 1;
     if (op[0] == 'w')
        HostXh3edfWrite(csr, (UINT32)b);
     else if (op[0] == 'r') {
        UINT32 got = HostXh3edfRead(csr);
        if (got != (UINT32)b) {
           printf("  %s:%u: %s is 0x%x, not 0x%x\n", path, line, first, (unsigned)got,
                  (unsigned)b);
           wrong += 1;
        }
     }
     else if (op[0] == 't')
        Ticks((UINT32)a);
     else if (HostXh3edfRequest() != (int)a || HostXh3edfOverrun() != (BOOL)b) {
        printf("  %s:%u: the lines are %d %d, not %d %d\n", path, line,
               HostXh3edfRequest(), (int)HostXh3edfOverrun(), (int)a, (int)b);
        wrong += 1;
     }
  }
  fclose(in);
  if (steps == 0) {
     printf("FAILED: %s holds no step\n", path);
     exit(1);
  }
  return wrong;
}

/* A model that loops, on a period of 0 say, would hold the run for ever. */
static void Timeout(int signal)
{
  static const char message[] = "\nFAILED: the model did not return in 20 s "
                                "of user time\n";
  (void)signal;
  (void)!write(STDOUT_FILENO, message, sizeof message - 1);
  _exit(1);
}

int main(int argc, char *argv[])
{
  setvbuf(stdout, NULL, _IOLBF, 0);
  Watchdog(Timeout, 20);
  if (argc > 2 && strcmp(argv[1], "script") == 0) {
     int n;
     for (n = 2; n < argc; n++) {
        char label[96];
        const char *name = strrchr(argv[n], '/');
        snprintf(label, sizeof label, "script %s", name != NULL ? name + 1 : argv[n]);
        Check(label, Script(argv[n]) == 0);
     }
  }
  else if (argc > 2 && strcmp(argv[1], "trace") == 0) {
     TestTrace(stdin, stdout, (INT32)strtol(argv[2], NULL, 10),
               argc > 3 ? (INT32)strtol(argv[3], NULL, 10) : 0);
     return 0;
  }
  else if (argc > 1) {
     printf("FAILED: \"%s\" is no mode of this test, or lacks its argument\n", argv[1]);
     return 1;
  }
  else {
     TestReset();
     TestPeriodic();
     TestTies();
     TestOverrun();
     TestOptional();
     TestServer();
     TestOrder();
     TestDelete();
     TestLead();
     TestWrap();
     TestIgnored();
     TestSchedule();
  }
  printf("\n%s\n", Failures ? "FAILURES" : "all checks passed");
  return Failures ? 1 : 0;
}
