/* Copyright (c) 2026 Bertrand Hurst. All rights reserved.
** Escapement - Lightweight Power-Aware Real-Time OS.
** Distributed under the terms of LICENSE at the root of this repository.
*/
/* File xh3edf_model.c: A model on the host of Xh3edf, the unit of escapement-core's
** Hazard3 that schedules tasks by earliest deadline first, or by deadline-monotonic
** priorities.
**
** Written from the unit itself, hazard3/hdl/hazard3_edf.v of escapement-core at commit
** c187de2, 6cfb149 for the priorities, and the commit that adds EDF_MK, not merged on
** 2027-01-01, for the (m,k)-firm slots, and from its page, docs/xh3edf.md there: the
** same registers, the same rules, one statement here for each of the unit's. It is
** there so that a kernel built for the unit can run on the host, where the unit is not.
**
** What it holds: the slots, periodic or event-driven; the arrivals, the deadlines and
** the overruns of periodic slots, released early by EDFLEAD; the total bandwidth server
** of event-driven slots, a release waiting for its slot's last deadline, one kept for
** the end of the instance (the SIGNAL of a slot) and the next one lost; the selection,
** the lowest slot among equal deadlines, absolute or, under EDFCTRL bit 3, relative;
** the stack of running tasks, the claim and the end; the optional instances of the
** (m,k)-firm slots, waiting until EDFOPT admits or drops them.
**
** The budgets (EDFBUD, EDFUSED, EDFMAX, EDFRUN) count cycles, which the model does not
** see pass: a test says how many the task on top runs (HostXh3edfCharge). The counts,
** their width, the budget loaded at the claim and its overrun are the unit's.
**
** What it leaves out: EDFPHASE, the cycles since the last tick; the register windows
** (MWINDOWS), which belong to the core; the time stopped by a debugger; U-mode. An
** access to one of those registers stops the test, rather than answer what the unit
** would not.
**
** THE ORDER WITHIN A TICK. The unit works by cycles, 150 a tick on escapement-core's
** bench, and this model by ticks. All that the unit does in the cycles of one tick
** happens here at one instant, in this order:
**   1. the time moves on by one;
**   2. every periodic slot whose arrival has come is released, or overruns;
**   3. the event-driven releases that waited for a deadline now passed are made, the
**      lowest slot first, each taking the server in its turn, if there is one;
**   4. then the kernel's accesses, in the order of its calls, each whole before the next.
** The unit does 2 for all slots in the first cycle of the tick and 3 at one slot a
** cycle from that same cycle on, so 4 is what a kernel sees unless it writes within
** those first cycles.
**
** WHAT ONLY THE UNIT SHOWS. In one cycle the unit makes one event-driven release, that
** of EDFREL or EDFDONE first, then the waiting slot of lowest number. An EDFREL written
** in the first cycles of a tick, while two slots wait, comes between them, and takes
** the server before the second: here it always comes after both. The unit's selection
** is registered, one cycle old at a claim; here it is the selection of the instant. A
** periodic slot whose arrival is several periods behind the time catches up one period
** a cycle on the unit, an overrun each; here at once. None of this can be seen in
** ticks: escapement-core's tools/check_edf.py checks it on the unit, to the cycle.
*/

#include <stdio.h>
#include <stdlib.h>
#include "xh3edf_model.h"

#if HOST_XH3EDF_BUDGET_BITS < 0 || HOST_XH3EDF_BUDGET_BITS > 32
   #error "the unit counts cycles in 0 to 32 bits"
#endif
#define COUNT_MOST ((UINT32)((1ull << HOST_XH3EDF_BUDGET_BITS) - 1))

#if HOST_XH3EDF_SLOTS < 1 || HOST_XH3EDF_SLOTS > 16
   #error "the unit has 1 to 16 slots"
#endif

static UINT32 Now;                        /* the time, in ticks */
static BOOL Enable, Ties, UTime, DM;      /* EDFCTRL bits 0 to 3 */
static UINT32 Divider;                    /* EDFCTRL[31:16], kept to be read back */
static UINT32 Lead;                       /* EDFLEAD, 16 bits */
static UINT32 Sel;                        /* EDFSEL, 4 bits */
static BOOL SelOk;                        /* it names a slot the unit has */
BOOL HostXh3edfHasDM = TRUE;
BOOL HostXh3edfHasMK = TRUE;
void (*HostXh3edfReadHook)(UINT32 csr) = NULL;
unsigned HostXh3edfCore = 0;                /* _OSXh3edfCore of the kernel (Escapement_Processor.h) */
static UINT32 Server;                     /* the last deadline the server gave */
static UINT32 Arrival[HOST_XH3EDF_SLOTS];
static UINT32 Period[HOST_XH3EDF_SLOTS];
static UINT32 RelDeadline[HOST_XH3EDF_SLOTS];
static UINT32 AbsDeadline[HOST_XH3EDF_SLOTS];
/* What orders the slots, written at the release: the absolute deadline, or the relative
** one under EDFCTRL bit 3. */
static UINT32 Key[HOST_XH3EDF_SLOTS];
static BOOL Periodic[HOST_XH3EDF_SLOTS];
static BOOL Ready[HOST_XH3EDF_SLOTS];
static BOOL Active[HOST_XH3EDF_SLOTS];
static BOOL Overrun[HOST_XH3EDF_SLOTS];
static BOOL BudgetOverrun[HOST_XH3EDF_SLOTS];   /* EDFOVR[16 + slot] */
static BOOL Pending[HOST_XH3EDF_SLOTS];
/* The slot's deadline has passed: kept, as the unit keeps it, so that a deadline 2^31
** ticks behind the time does not read as one ahead. */
static BOOL Past[HOST_XH3EDF_SLOTS];
static BOOL Signal[HOST_XH3EDF_SLOTS];
/* (m,k)-firm slots: the pattern of each, the optional instances that wait, and the one
** whose trial stands. */
static UINT32 FirmM[HOST_XH3EDF_SLOTS], FirmK[HOST_XH3EDF_SLOTS];
static UINT32 FirmAcc[HOST_XH3EDF_SLOTS];
static BOOL Waiting[HOST_XH3EDF_SLOTS];
static BOOL Trial;
static UINT32 TrialSlot;
static UINT32 Depth;
static UINT32 Stack[HOST_XH3EDF_LEVELS];
/* The budgets: what EDFBUD holds, the cycles of each slot's instance and what is left
** of its budget, the longest instance, and whether the instance has no overrun left to
** set. */
static UINT32 Budget[HOST_XH3EDF_SLOTS];
static UINT32 Used[HOST_XH3EDF_SLOTS];
static UINT32 Left[HOST_XH3EDF_SLOTS];
static UINT32 Longest[HOST_XH3EDF_SLOTS];
static BOOL Spent[HOST_XH3EDF_SLOTS];

/* Before: Whether time a comes before time b, the times 32 bits that wrap: true while
** the two are less than 2^31 ticks apart, as the unit's function of that name. */
static BOOL Before(UINT32 a, UINT32 b)
{
  return ((a - b) & 0x80000000u) != 0;
}

void HostXh3edfReset(void)
{
  UINT32 s;
  Now = 0;
  Enable = Ties = UTime = DM = FALSE;
  Divider = 0;
  Lead = 0;
  Sel = 0;
  SelOk = TRUE;
  Server = 0;
  Trial = FALSE;
  TrialSlot = 0;
  Depth = 0;
  for (s = 0; s < HOST_XH3EDF_SLOTS; s++) {
     Arrival[s] = Period[s] = RelDeadline[s] = AbsDeadline[s] = Key[s] = 0;
     Periodic[s] = Ready[s] = Active[s] = Overrun[s] = BudgetOverrun[s] = FALSE;
     Pending[s] = Signal[s] = FALSE;
     FirmM[s] = FirmK[s] = FirmAcc[s] = 0;
     Waiting[s] = FALSE;
     Budget[s] = Used[s] = Left[s] = Longest[s] = 0;
     Spent[s] = FALSE;
     /* The unit finds its deadlines of 0 passed in its first cycle out of reset, the
     ** time 0 too, before any access can move the time. */
     Past[s] = TRUE;
  }
  for (s = 0; s < HOST_XH3EDF_LEVELS; s++)
     Stack[s] = 0;
}

/* DeadlinePassed: dl_passed of the unit. */
static BOOL DeadlinePassed(UINT32 s)
{
  return Past[s] || !Before(Now, AbsDeadline[s]);
}

/* Follow: What the unit registers every cycle from the time alone: each slot's deadline
** found passed, and the server's last deadline kept from falling behind the time. */
static void Follow(void)
{
  UINT32 s;
  for (s = 0; s < HOST_XH3EDF_SLOTS; s++)
     Past[s] = DeadlinePassed(s);
  if (Before(Server, Now))
     Server = Now;
}

/* ReleaseEvent: An event-driven release: the deadline is the later of the time and the
** server's last deadline, which Follow has made of Server, plus the slot's relative
** deadline, and becomes the server's. Under EDFCTRL bit 3 it counts from the time. */
static void ReleaseEvent(UINT32 s)
{
  Server = (DM ? Now : Server) + RelDeadline[s];
  AbsDeadline[s] = Server;
  Key[s] = DM ? RelDeadline[s] : AbsDeadline[s];
  Arrival[s] = Now;
  Ready[s] = Active[s] = TRUE;
  Pending[s] = Past[s] = FALSE;
}

/* NextMandatory: An arrival of the slot goes into its pattern; whether it is mandatory,
** as each is with m, k and the accumulator at 0. */
static BOOL NextMandatory(UINT32 s)
{
  FirmAcc[s] += FirmM[s];
  if (FirmAcc[s] < FirmK[s])
     return FALSE;
  FirmAcc[s] = (FirmAcc[s] - FirmK[s]) & 0xFF;
  return TRUE;
}

/* Settle: Steps 2 and 3 of the order within a tick, and what the unit does by itself in
** the cycles after any write: until nothing more is due. */
static void Settle(void)
{
  UINT32 s;
  Follow();
  for (s = 0; s < HOST_XH3EDF_SLOTS; s++) {
     if (!Periodic[s])
        continue;
     /* Released EDFLEAD ticks early, the deadline still counted from the arrival.
     ** The unit takes one arrival a cycle, until a mandatory one or one ahead of the time.
     ** A period of 0 leaves the arrival where it is: once here. */
     while (!Active[s] && !Before(Now + Lead, Arrival[s])) {
        AbsDeadline[s] = Arrival[s] + RelDeadline[s];
        Key[s] = DM ? RelDeadline[s] : AbsDeadline[s];
        Arrival[s] += Period[s];
        Ready[s] = Active[s] = NextMandatory(s);
        Waiting[s] = !Ready[s];     /* in the place of one that waited, no overrun */
        if (TrialSlot == s)
           Trial = FALSE;
        Past[s] = FALSE;
        if (Period[s] == 0)
           break;
     }
     /* An arrival that finds the instance before not ended is skipped, and told. The
     ** unit skips one a cycle until the arrival is ahead of the time; the same number
     ** at once here. A period of 0 leaves the arrival where it is, the bit set again
     ** after each clear, as on the unit. */
     if (Active[s] && !Before(Now, Arrival[s])) {
        Overrun[s] = TRUE;
        if (Period[s] != 0)
           do {
              Arrival[s] += Period[s];
              (void)NextMandatory(s);
           } while (!Before(Now, Arrival[s]));
     }
  }
  for (s = 0; s < HOST_XH3EDF_SLOTS; s++)
     if (Pending[s] && DeadlinePassed(s))
        ReleaseEvent(s);
  Follow();
}

/* Best: The ready slot of the earliest key, the lowest among equals, or -1. */
static int Best(void)
{
  int best = -1;
  UINT32 s;
  for (s = 0; s < HOST_XH3EDF_SLOTS; s++)
     if (Ready[s] && (best < 0 || Before(Key[s], Key[best])))
        best = (int)s;
  return best;
}

/* Preempts: Whether that slot is to be claimed: a key strictly earlier than that of the
** task on top, or equal with EDFCTRL bit 1, or, under bit 3 whatever bit 1, equal from
** a lower slot; any ready slot with no task running. */
static BOOL Preempts(int best)
{
  UINT32 top;
  if (best < 0 || Depth >= HOST_XH3EDF_LEVELS)
     return FALSE;
  if (Depth == 0)
     return TRUE;
  top = Stack[Depth - 1];
  return Before(Key[best], Key[top]) ||
         ((DM ? (UINT32)best < top : Ties) && Key[best] == Key[top]);
}

int HostXh3edfRequest(void)
{
  return Preempts(Best()) ? (int)Depth : -1;
}

BOOL HostXh3edfAdmission(void)
{
  UINT32 s;
  BOOL waiting = FALSE;
  for (s = 0; s < HOST_XH3EDF_SLOTS; s++)
     waiting = waiting || Waiting[s];
  return waiting && Best() < 0 && Depth == 0;
}

BOOL HostXh3edfOverrun(void)
{
  UINT32 s;
  for (s = 0; s < HOST_XH3EDF_SLOTS; s++)
     if (Overrun[s] || BudgetOverrun[s])
        return TRUE;
  return FALSE;
}

/* StartTop: When the task on top came, as the unit has it: a periodic slot's arrival,
** any other's last or next. A slot whose EDFCFG is cleared under its instance is no
** longer periodic, and its arrival is the next one, still to come. */
static UINT32 StartTop(void)
{
  UINT32 top = Stack[Depth - 1];
  return Periodic[top] ? AbsDeadline[top] - RelDeadline[top] : Arrival[top];
}

/* The unit counts nothing for a task that has not come: neither the wait of an early
** release nor, once its slot is cleared, the rest of its instance (#292). */
void HostXh3edfCharge(UINT32 cycles)
{
  UINT32 top;
  if (HOST_XH3EDF_BUDGET_BITS == 0 || Depth == 0)
     return;
  top = Stack[Depth - 1];
  if (Before(Now, StartTop()))
     return;
  Used[top] = cycles > COUNT_MOST - Used[top] ? COUNT_MOST : Used[top] + cycles;
  if (cycles <= Left[top])
     Left[top] -= cycles;
  else {
     Left[top] = 0;
     if (!Spent[top])
        Spent[top] = BudgetOverrun[top] = TRUE;
  }
}

/* NotModelled: Stops the test on a CSR the model does not have. */
static void NotModelled(const char *access, UINT32 csr)
{
  printf("FAILED: %s of CSR 0x%03x, which the model of Xh3edf does not have\n", access,
         (unsigned)csr);
  exit(1);
}

/* IsBudget: Whether a CSR is one of the four a unit built without budgets lacks. */
static BOOL IsBudget(UINT32 csr)
{
  return csr >= XH3EDF_EDFBUD && csr <= XH3EDF_EDFRUN;
}

/* IsFirm: Whether a CSR is one of the three a unit built without EDF_MK lacks. */
static BOOL IsFirm(UINT32 csr)
{
  return csr >= XH3EDF_EDFMK && csr <= XH3EDF_EDFSRV;
}

UINT32 HostXh3edfRead(UINT32 csr)
{
  UINT32 s, value = 0;
  if (HostXh3edfReadHook != NULL)
     HostXh3edfReadHook(csr);
  if ((HOST_XH3EDF_BUDGET_BITS == 0 && IsBudget(csr)) || (!HostXh3edfHasMK && IsFirm(csr)))
     NotModelled("a read", csr);
  switch (csr) {
     case XH3EDF_EDFCTRL:
        return Divider << 16 | (UINT32)DM << 3 | (UINT32)UTime << 2 |
               (UINT32)Ties << 1 | (UINT32)Enable;
     case XH3EDF_EDFTIME:
     case XH3EDF_EDFREL:       /* csrrw gives the time a release counts from */
        return Now;
     case XH3EDF_EDFSEL:
        return Sel;
     case XH3EDF_EDFARR:
        return SelOk ? Arrival[Sel] : 0;
     case XH3EDF_EDFPER:
        return SelOk ? Period[Sel] : 0;
     case XH3EDF_EDFDL:
        return SelOk ? RelDeadline[Sel] : 0;
     case XH3EDF_EDFABS:
        return SelOk ? AbsDeadline[Sel] : 0;
     case XH3EDF_EDFCFG:
        if (!SelOk)
           return 0;
        return (Periodic[Sel] ? XH3EDF_CFG_PERIODIC : 0) |
               (Ready[Sel] ? XH3EDF_CFG_READY : 0) |
               (Active[Sel] ? XH3EDF_CFG_ACTIVE : 0) |
               (Pending[Sel] ? XH3EDF_CFG_PENDING : 0) |
               (Signal[Sel] ? XH3EDF_CFG_SIGNAL : 0);
     case XH3EDF_EDFOVR:
        for (s = 0; s < HOST_XH3EDF_SLOTS; s++)
           value |= (UINT32)Overrun[s] << s | (UINT32)BudgetOverrun[s] << (16 + s);
        return value;
     case XH3EDF_EDFNEXT: {
        int best = Best();
        if (!Preempts(best))
           return XH3EDF_NEXT_NONE;
        Ready[best] = FALSE;
        Stack[Depth++] = (UINT32)best;
        Used[best] = 0;
        Left[best] = Budget[best];
        Spent[best] = Budget[best] == 0;
        return (UINT32)best;
     }
     case XH3EDF_EDFDONE:      /* the depth, and the slot on top in 11:8 */
        return Depth == 0 ? 0 : Stack[Depth - 1] << 8 | Depth;
     case XH3EDF_EDFLEAD:
        return Lead;
     case XH3EDF_EDFSTART:
        if (Depth == 0)
           return 0;
        return StartTop();
     case XH3EDF_EDFBUD:
        return SelOk ? Budget[Sel] : 0;
     case XH3EDF_EDFUSED:
        return SelOk ? Used[Sel] : 0;
     case XH3EDF_EDFMAX:
        return SelOk ? Longest[Sel] : 0;
     case XH3EDF_EDFRUN:
        return Depth == 0 ? 0 : Used[Stack[Depth - 1]];
     case XH3EDF_EDFMK:
        return SelOk ? FirmAcc[Sel] << 16 | FirmK[Sel] << 8 | FirmM[Sel] : 0;
     case XH3EDF_EDFOPT:       /* the slots waiting, and bit 31 for the trial */
        for (s = 0; s < HOST_XH3EDF_SLOTS; s++)
           value |= (UINT32)Waiting[s] << s;
        return value | (UINT32)Trial << 31;
     case XH3EDF_EDFSRV:
        return Server;
     default:
        NotModelled("a read", csr);
        return 0;
  }
}

void HostXh3edfWrite(UINT32 csr, UINT32 value)
{
  UINT32 s;
  if ((HOST_XH3EDF_BUDGET_BITS == 0 && IsBudget(csr)) || (!HostXh3edfHasMK && IsFirm(csr)))
     NotModelled("a write", csr);
  switch (csr) {
     case XH3EDF_EDFCTRL:
        Enable = (value & XH3EDF_CTRL_ENABLE) != 0;
        Ties = (value & XH3EDF_CTRL_TIES) != 0;
        UTime = (value & XH3EDF_CTRL_USER) != 0;
        DM = HostXh3edfHasDM && (value & XH3EDF_CTRL_DM) != 0;
        Divider = value >> 16;
        break;
     case XH3EDF_EDFTIME:      /* the server starts again from the time written */
        Now = Server = value;
        break;
     case XH3EDF_EDFSEL:       /* a number past the slots addresses none */
        Sel = value & 15;
        SelOk = value < HOST_XH3EDF_SLOTS;
        break;
     case XH3EDF_EDFARR:
        if (SelOk)
           Arrival[Sel] = value;
        break;
     case XH3EDF_EDFPER:
        if (SelOk)
           Period[Sel] = value;
        break;
     case XH3EDF_EDFDL:
        if (SelOk)
           RelDeadline[Sel] = value;
        break;
     case XH3EDF_EDFCFG:       /* an instance released stays so when the bit is cleared */
        if (SelOk) {
           Periodic[Sel] = (value & XH3EDF_CFG_PERIODIC) != 0;
           Waiting[Sel] = FALSE;
           if (TrialSlot == Sel)
              Trial = FALSE;
        }
        break;
     case XH3EDF_EDFMK:
        if (SelOk) {
           FirmM[Sel] = value & 0xFF;
           FirmK[Sel] = value >> 8 & 0xFF;
           FirmAcc[Sel] = value >> 16 & 0xFF;
        }
        break;
     case XH3EDF_EDFOPT: {     /* bits 6 and 7 are of the trap levels, not modelled */
        UINT32 order = value & 0x30;
        BOOL tried;
        s = value & 15;
        if (order == 0 || s >= HOST_XH3EDF_SLOTS)
           break;
        tried = Trial && TrialSlot == s && Waiting[s];
        Trial = order == XH3EDF_OPT_TRY && Waiting[s];
        if (order == XH3EDF_OPT_TRY)
           TrialSlot = s;
        if (order == XH3EDF_OPT_ADMIT && tried && Best() < 0) {
           Waiting[s] = FALSE;
           Ready[s] = Active[s] = TRUE;
        }
        if (order == XH3EDF_OPT_DROP && tried)
           Waiting[s] = FALSE;
        break;
     }
     case XH3EDF_EDFOVR:
        for (s = 0; s < HOST_XH3EDF_SLOTS; s++) {
           if (value >> s & 1)
              Overrun[s] = FALSE;
           if (value >> (16 + s) & 1)
              BudgetOverrun[s] = FALSE;
        }
        break;
     case XH3EDF_EDFDONE:
        if (Depth == 0)
           break;
        s = Stack[--Depth];
        Active[s] = FALSE;
        if (Used[s] > Longest[s])
           Longest[s] = Used[s];
        /* The release kept is made now, or waits for the deadline of the instance that
        ** ends. */
        if (!Periodic[s] && Signal[s]) {
           Signal[s] = FALSE;
           if (DeadlinePassed(s))
              ReleaseEvent(s);
           else
              Pending[s] = TRUE;
        }
        break;
     case XH3EDF_EDFREL:
        s = value;
        if (s >= HOST_XH3EDF_SLOTS || Periodic[s])
           break;
        if (Active[s] || Pending[s])
           Signal[s] = TRUE;   /* kept, once: a second one finds it set, and is lost */
        else if (DeadlinePassed(s))
           ReleaseEvent(s);
        else
           Pending[s] = TRUE;
        break;
     case XH3EDF_EDFLEAD:
        Lead = value & 0xFFFF;
        break;
     case XH3EDF_EDFBUD:       /* loaded at the slot's next claim */
        if (SelOk)
           Budget[Sel] = value & COUNT_MOST;
        break;
     case XH3EDF_EDFMAX:
        if (SelOk)
           Longest[Sel] = value & COUNT_MOST;
        break;
     case XH3EDF_EDFUSED:
     case XH3EDF_EDFRUN:
     case XH3EDF_EDFABS:       /* read only: the unit drops the write */
     case XH3EDF_EDFNEXT:
     case XH3EDF_EDFSTART:
     case XH3EDF_EDFSRV:
        break;
     default:
        NotModelled("a write", csr);
  }
  Settle();
}

void HostXh3edfTick(void)
{
  if (Enable)
     Now += 1;
  Settle();
}
