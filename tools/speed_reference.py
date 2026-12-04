#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""The speed each power-management policy of the power-aware kernel picks, computed apart
from it. tools/differential.py replays each trace of a power-aware build through
check_speeds(), which fails a dispatch whose speed is not this reference's: a kernel that
runs faster than its policy allows keeps every deadline, and only this sees it.

Written from the ZottaOS User Manual (May 2012), chapter 6, pp. 92-101, after Shin and
Choi (OTE) and Aydin, Melhem, Mossé and Mejía-Alvarez (DRA), every amount of work in
ticks at the fastest speed, the remaining work of an instance its WCET less the work it
received:

- OTE: an instance alone in the ready queue may stretch its remaining work to the next
  event, the earlier of the next release and its own deadline; any other runs at the
  fastest speed (pp. 93-94, figure 6.6).
- DRA: a ready queue simulated under EDF*, every instance taking its WCET at the fastest
  speed, drained by the passage of time from its head; an instance dispatched may take,
  beyond its own simulated remaining time, the simulated time left to the instances ahead
  of it, which have ended early (pp. 95-97).
- DR_OTE: the slower of DRA and OTE (p. 98).
- DM_SLACK: the work an instance leaves undone when it ends is slack, which only tasks of
  lower priority may take; always combined with OTE (pp. 99-101).

The slowdown found is rounded up to the slowest operating point at least as fast. The
remaining work is kept in whole ticks, as the manual's update of it (figure 6.7) gives in
integers: at each timer interrupt and at each switch, the work done since the last
update, rounded down.

Run against the kernel on 2026-10-05, the reference disagreed where the manual leaves a
choice open or the kernel departed from it, each time towards the faster speed, none
towards a missed deadline. Two departures were the kernel's to correct, and were the same
day: it set the speed only when the task to run changed, not at every timer interrupt as
the manual's figures 5.10 and 6.7 have it, so that a release that did not preempt the
running task reclaimed nothing; and DM_SLACK left the slack out of an instance alone in
the ready queue, OTE deciding by itself, where it now takes the slower of the two as
DR_OTE does. The others are taken over here as the kernel has them:

- EDF* breaks ties of deadline the other way from the paper (EscapementHardPA.h): the
  instance released last first, then the larger TCB address;
- DM_SLACK keeps one slack, the last one left, which runs out with all the time elapsed,
  where the manual keeps one per task.

Event-driven tasks are referenced under OTE: their instances run at the fastest speed,
the manual giving them no dynamic one, and the next event OTE stretches to is also the
earliest an event-driven task may be released again (p. 93), its previous deadline under
EDF, a workload after its previous release under DM, as tools/differential.py's
instances() derive them. Under DM_SLACK too, where an event-driven instance that ends
leaves its slack like any other, at the priority of its workload, as the kernel has it
(OSSuspendSynchronousTask); on the host its WCET is the work it takes, at the fastest
speed, so that slack is always 0 and only its replacing the slack before is checked.

The manual leaves the place of event-driven tasks in DRA's simulation unsaid; they are
referenced there as the kernel has them, read in its code on 2026-10-06. An instance
enters the simulation at its release, its WCET to run by the server's deadline. The time
the server has nothing pending, past its last deadline, is excess: its share of the
processor of that time, taken first at each update of the simulation as time that drains
no instance (DRASimUpdateElapseTime). It is counted afresh at each update and rounded
down there, so that the instants of the updates matter: at each end, and in the timer's
handler before each release enters the simulation and at the end of its pass (#108). An
event-driven release sets the server's deadline after that update, which counts the
excess up to the deadline the server had (#116). The share is the one of the
event-driven task created last, as OSCreateSynchronousTask keeps it. Under DR_OTE,
an event-driven task that may be released at once leaves OTE no time and DRA decides
alone, where the kernel returned the fastest speed, DRA left out: the kernel's to
correct, and it was the same day.
"""

from fractions import Fraction

# Work done per tick at each operating point, in 256ths of the fastest (test/host): those
# of the RP2040, and of the STM32U3 for the builds whose name ends in _u3 (#142).
RATES = {0: 24, 1: 102, 2: 256}
RATES_U3 = {0: 128, 1: 256}
POLICIES = {"pa_edf": "OTE", "pa_dm": "OTE", "pa_edfstar": "OTE", "pa_dra": "DRA",
            "pa_drote": "DR_OTE", "pa_dmslack": "DM_SLACK"}


def base_of(build):
    """The build of the RP2040's operating points that a build of the STM32U3's mirrors."""
    return build[:-3] if build.endswith("_u3") else build


def rates_of(build):
    """The operating points of a build, as test/host/host_port.c gives them."""
    return RATES_U3 if build.endswith("_u3") else RATES


class Failure(Exception):
    pass


def level_for(slowdown, rates=RATES):
    """The slowest operating point whose rate is at least slowdown, a fraction of the
    fastest speed."""
    for level in sorted(rates):
        if Fraction(rates[level], 256) >= slowdown:
            return level
    return max(rates)


def check_speeds(build, tasks, trace, releases, wrap=None, skipped=frozenset()):
    """Replays a trace of build and raises Failure at the first dispatch whose speed is
    not the reference's. releases: the instances of tasks, (task, release, deadline, key,
    optional), as tools/differential.py derives them from the algorithms. wrap: the instant
    of the run at which the counter passes 2^30, if it does. skipped: the releases, as
    (release, task), that found an instance of their task unfinished in a set that
    overruns (EscapementHard.h, "OVERRUNS"). The kernel only moves such a task's next
    release on: the instance under way keeps its deadline and the work it has left, and
    the release adds no work and no simulated instance (#119)."""
    policy = POLICIES[base_of(build)]
    dm = base_of(build) in ("pa_dm", "pa_dmslack")
    rates = rates_of(build)
    fastest = max(rates)
    todo = sorted(releases, key=lambda x: (x[1], x[0]))
    ready = {}                                 # task -> [release, deadline, remaining]
    released = [-x.get("period", 0) for x in tasks]   # each task's last release
    earliest = [0] * len(tasks)                # each event-driven task's next release, at
                                               # the earliest; 0 until its first
    # The signals, each with its task and its rank among the task's. A signal that finds
    # its task suspended, every instance before ended, is served by the timer's handler
    # and the kernel decides there, whether it releases the task at once or puts it in
    # the arrival queue; one that finds it running, ready or already queued reschedules
    # nothing (OSScheduleSuspendedTask).
    signals = {}
    for j, x in enumerate(tasks):
        if x["kind"] == "E":
            for k, t in enumerate(x["signals"]):
                signals.setdefault(t, []).append((j, k))
    ended = [0] * len(tasks)                   # each task's instances ended
    sim = []                                   # DRA: [deadline, release, task, left]
    sim_now = 0                                # the time DRA's simulation is drained to
    # DRA's excess of the total bandwidth server: the share of the processor it reserves,
    # counted while it has no instance pending, past its last deadline. The kernel keeps
    # the share of the event-driven task created last (OSCreateSynchronousTask), which
    # test/host gives as its WCET over its workload, in 256ths rounded up.
    events = [x for x in tasks if x["kind"] == "E"]
    share = -(-256 * events[-1]["takes"] // events[-1]["workload"]) if events else 0
    server = 0                                 # the server's last deadline
    counted = 0                                # the time the excess was last counted to
    # Each event-driven instance with its signal, to tell one the timer's handler serves
    # at its signal from one that waited in the arrival queue for its previous deadline.
    signal_of, rank = {}, [0] * len(tasks)
    for i, r, d, _, _ in sorted(releases, key=lambda x: (x[1], x[0])):
        if tasks[i]["kind"] == "E":
            signal_of[(i, r)] = tasks[i]["signals"][rank[i]]
            rank[i] += 1
    slack = [Fraction(0), None]                # DM_SLACK: the slack, the task that left it
    updated = 0                                # the time of the last update of the work
    stretch = [-1, 0, fastest]                 # the task running since that update, the
                                               # ticks it ran since, its speed
    running = -1                               # the task of the last segment
    decided = None                             # the speed of the last dispatch
    dispatch = True                            # the next segment follows a dispatch

    def priority(i):
        """Deadline-monotonic priority, a larger value lower: the deadline, an
        event-driven task's its workload, then the order of creation, as GetTaskPriority
        numbers the tasks."""
        return (tasks[i]["deadline"] if tasks[i]["kind"] == "P" else tasks[i]["workload"], i)

    def update(t):
        """DRA's simulation brought to t, as DRASimUpdateElapseTime does: the excess of
        the server counted since the last update and taken first, as time that drains
        no instance, then the simulated instances drained at full speed for the rest. The
        excess is counted afresh at each update, rounded down as ScaleBy256ths does, and
        lost when the server has an instance pending at t."""
        nonlocal sim_now, counted
        excess = 0
        if events:
            if t > server:
                x = t - max(counted, server)
                excess = (x >> 8) * share + (((x & 0xFF) * share) >> 8)
            counted = t
        elapsed = Fraction(t - sim_now - excess)
        if elapsed < 0:
            raise Failure("t=%d: an excess of %d past the %d ticks since the last update"
                          % (t, excess, t - sim_now))
        sim_now = t
        while sim and elapsed > 0:
            used = min(elapsed, sim[0][3])
            sim[0][3] -= used
            elapsed -= used
            if sim[0][3] == 0:
                sim.pop(0)

    def release_until(t):
        while todo and todo[0][1] <= t:
            r = todo[0][1]
            batch = []
            while todo and todo[0][1] == r:
                batch.append(todo.pop(0))
            if policy in ("DRA", "DR_OTE"):
                # The timer's handler serves the releases of its interrupt in one pass,
                # then each signal of the same instant raises an interrupt of its own and
                # a pass of its own, as on the host (test/host, RunTimedUntil). Each
                # release brings the simulation up to date before it sets the server's
                # deadline (#116), so one pass would now give the same; the passes are
                # kept as the host makes them, for the trace to follow. Before #116,
                # a signal served in the timer's pass lost the excess since the last
                # update, and the reference ran a task faster than the kernel (set
                # 19989 of pa_dra, 2026-10-10).
                signalled = sorted((x for x in batch if tasks[x[0]]["kind"] == "E" and
                                    signal_of[(x[0], x[1])] == r), key=lambda x: x[0])
                timer = [x for x in batch if x not in signalled]
                if timer:
                    handler(r, timer)
                for x in signalled:
                    handler(r, [x])
                continue
            for i, r, d, _, _ in batch:
                if (r, i) in skipped:
                    released[i] = r
                    continue
                ready[i] = [r, d, Fraction(tasks[i]["takes" if tasks[i]["kind"] == "E"
                                                  else "wcet"])]
                if tasks[i]["kind"] == "E":
                    earliest[i] = r + tasks[i]["workload"] if dm else d
                else:
                    released[i] = r

    def handler(r, batch):
        """The releases at r as the timer's handler makes them under DRA: those of the
        arrival queue first, periodic instances and event-driven ones that waited for
        their previous deadline, then those it serves at their signal. The simulation is
        brought up to date before each instance enters it (#108). The kernel's update
        at the end of the pass then changes nothing, its loop taking one turn here. An
        event-driven release sets the server's deadline after that update, which counts
        the excess up to the deadline the server had (#116)."""
        nonlocal server
        signalled = [x for x in batch if tasks[x[0]]["kind"] == "E" and
                     signal_of[(x[0], x[1])] == r]
        for i, r, d, _, _ in [x for x in batch if x not in signalled] + signalled:
            if (r, i) in skipped:
                released[i] = r
                continue
            update(r)
            if tasks[i]["kind"] == "E":
                server = d
                ready[i] = [r, d, Fraction(tasks[i]["takes"])]
                earliest[i] = d
            else:
                ready[i] = [r, d, Fraction(tasks[i]["wcet"])]
                released[i] = r
            # DRASimQueueInsert takes the task's previous instance out of the simulation
            # if it is still there: the queue links the TCBs, one place a task. Only a set
            # whose WCETs overload the processor leaves it there (test/host simbehind).
            sim[:] = [x for x in sim if x[2] != i]
            sim.append([d, r, i, Fraction(tasks[i]["takes" if tasks[i]["kind"] == "E"
                                                     else "wcet"])])
            sim.sort(key=lambda x: (x[0], -x[1], -x[2]))

    def ote(t, i):
        """The slowdown OTE gives instance i, or None: not alone, or its work does not
        fit before the next event. The next release is taken from the periods, as the
        kernel knows those past the end of the run; one due at t but not yet made, as
        when an end decides before the timer's release, is the next event."""
        if len(ready) != 1:
            return None
        events = [earliest[j] for j, x in enumerate(tasks) if x["kind"] == "E"]
        if events and min(events) <= t:
            return None
        window = min([released[j] + x["period"] for j, x in enumerate(tasks)
                      if x["kind"] == "P"] + events + [ready[i][1]]) - t
        if ready[i][2] > window:
            return None
        return ready[i][2] / window

    def reference(t, i):
        if tasks[i]["kind"] == "E":
            return fastest
        remaining = ready[i][2]
        if remaining <= 0:
            # Past its WCET, an instance has no work left on record: the kernel runs it at
            # the fastest speed, which ends it soonest.
            return fastest
        slowdowns = []
        if policy in ("OTE", "DR_OTE", "DM_SLACK"):
            s = ote(t, i)
            if s is not None:
                slowdowns.append(s)
        if policy in ("DRA", "DR_OTE"):
            if sim_now < t:
                update(t)
            ahead = Fraction(0)
            for _, r, j, left in sim:
                if j == i and r == ready[i][0]:
                    slowdowns.append(remaining / (ahead + left))
                    break
                ahead += left
            else:
                # Gone from the simulation, its WCET simulated in full while it runs on,
                # slowed down on the time of others: no time left to give, and the fastest
                # speed (GetDRASlackTime). A timer interrupt that releases nothing, at the
                # wraparound, dispatches such a task again.
                slowdowns.append(Fraction(1))
        if policy == "DM_SLACK" and slack[1] is not None and \
                slack[0] > 0 and priority(i) > priority(slack[1]):
            slowdowns.append(remaining / (slack[0] + remaining))
        return level_for(min(slowdowns), rates) if slowdowns else fastest

    def flush():
        """Brings the remaining work of the task that ran up to date."""
        i, ticks, speed = stretch
        if i in ready:
            ready[i][2] -= ticks * rates[speed] // 256
        stretch[1] = 0

    def interrupt(t):
        """The timer's handler: the work of the task it finds running brought up to date
        (figure 6.7), and DM_SLACK's slack run out with the time since the last update."""
        nonlocal updated
        if policy == "DM_SLACK":
            slack[0] = max(Fraction(0), slack[0] - (t - updated))
        updated = t
        flush()

    for line in trace.splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "I":
            t = int(fields[1])
            interrupt(t)
            if t == wrap and events:
                # The handler shifts the server's deadline and the time the excess was
                # counted to back by 2^30, to 0 where they would go below it: the excess
                # counted since the last update before the wraparound is lost.
                server = max(server, t)
                counted = max(counted, t)
            if policy in ("DRA", "DR_OTE") and not (todo and todo[0][1] == t) and ready:
                # An interrupt that releases nothing, at the wraparound of the counter: the
                # handler still brings the simulation up to date, a task being ready.
                update(t)
            dispatch = True
            continue
        if fields[0] == "E":
            t, i = int(fields[1]), int(fields[2])
            flush()
            if policy in ("DRA", "DR_OTE"):
                # OSEndTask, and for a task suspended on its event the timer's handler
                # (#102), bring the simulation up to date before the next instance is
                # inserted in it.
                release_until(t - 1)
                update(t)
            if policy == "DM_SLACK":
                slack[:] = [max(Fraction(0), ready[i][2]), i]
            del ready[i]
            ended[i] += 1
            stretch[:] = [-1, 0, fastest]
            updated = t
            dispatch = True
            continue
        if fields[0] != "S":
            continue
        t, step, i, speed = (int(f) for f in fields[1:])
        release_until(t)
        if any(ended[j] >= k for j, k in signals.get(t, [])):
            # Served by the timer's handler, through its software interrupt (test/host
            # prints no line for it).
            interrupt(t)
            dispatch = True
        # A change of task is a dispatch whatever line marked it, or none did: a trace
        # that lost its timer line still has its speed checked there.
        if i != running:
            dispatch = True
        if i != stretch[0] or speed != stretch[2]:
            flush()
            stretch[:] = [i, 0, speed]
        if i >= 0:
            if dispatch:
                expected = reference(t, i)
                if speed != expected:
                    state = {"OTE": "", "DRA": "; simulated queue %s" % sim,
                             "DR_OTE": "; simulated queue %s" % sim,
                             "DM_SLACK": "; slack %s" % slack}[policy]
                    raise Failure("t=%d: task %d dispatched at speed %d, the reference "
                                  "%s gives %d; ready %s%s" %
                                  (t, i, speed, policy, expected, ready, state))
                decided = speed
            elif speed != decided:
                raise Failure("t=%d: task %d changes speed from %d to %d without a "
                              "dispatch" % (t, i, decided, speed))
            dispatch = False
        running = i
        stretch[1] += step
