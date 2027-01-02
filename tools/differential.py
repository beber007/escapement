#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""Random task sets run by the kernels on the host, each trace checked against the
algorithm the build schedules by.

test/host's mode "trace" runs tasks that take time, with the kernel as it ships, and
prints who ran from when, for how long, at what speed, and when each instance ended.
This script draws task sets the algorithm can schedule, periodic tasks and, in half of
them, event-driven tasks signalled at random, runs them, and checks each trace on its
own, from the releases, the deadlines and the work each instance received: it shares no
code with the kernels, and does not copy how they break ties. The releases and deadlines
of event-driven tasks come from the algorithms' specification (instances()): a workload
apart under DM, a total bandwidth server under EDF. Half the sets start just short of
the 2^30 wraparound of the kernel clock and run across it, where the kernel shifts its
times; the trace counts time from the start. At every instant of a trace:

- the task running has an instance released and not done, its oldest;
- no instance waiting has a deadline strictly earlier (EDF, EDF* of the power-aware
  kernel: pa_edfstar, DRA and DR_OTE), or a relative deadline strictly shorter
  (deadline-monotonic scheduling, DM_SLACK): released during the run of another, such an
  instance preempts it there;
- the processor does not idle while an instance waits, nor through a release;
- an instance ends when it has received its work, done at the rate of each speed, and
  then only; each segment is at a speed the build has, 0 alone on the hard and the soft
  kernel's builds;
- it ends by its deadline: the task sets are drawn schedulable, by density for EDF and
  by response-time analysis for deadline-monotonic scheduling, the power-aware kernels
  having to keep that at the speeds they pick;
- under EDF at the fastest speed (hard_edf, soft_edf, their _wcet builds, hard_edf_live
  and the builds of UNIT_ORDER but xh3_dm and xh3_firm_dm), every task periodic and
  none overrunning, within the worst response Spuri's analysis gives its task (tools/response_times.py,
  without the kernel's costs, which the host does not have);
- the timer interrupts only at a release, and once at an instant (lines "I"): the kernel
  has no periodic tick. Not on the builds of UNIT_ORDER, where a unit of the processor
  releases the tasks and its timer interrupt only tells overruns.
- an optional instance of an (m,k)-firm task starts only if it passes the soft kernel's
  admission test (admission_test()), and, every instance taking its WCET, ends by its
  deadline; the second run of each such set gives each instance a time of its own, and
  counts the drops a WCET schedule, or the same test at a later point, would have admitted.

Then a third as many sets that overrun, periodic tasks or, for the builds of FIRM,
(m,k)-firm ones half the time, one instance of one task taking 1.2 to 3 times its period,
the hook of the trace going on (EscapementHard.h, "OVERRUNS"), half of them with the timer
interrupt taken at the kernel's barriers, test/host checking the ready queue whole
meanwhile:
the same checks but for the deadlines, which an overload breaks, and each release that
finds an instance of its task unfinished skipped, the very releases the kernel tells
("O"), computed here apart; under EDF the late instance keeps its deadline.
The speeds the power-aware kernel picks are checked apart, on every task set of its
twelve builds, six at the RP2040's operating points and six at the STM32U3's (#142),
those that overrun included (#119), at the barriers too since #136:
tools/speed_reference.py computes the speed of each dispatch from the policy's
specification, and a speed other than its own fails, a policy that runs faster than it
needs among them, which keeps every deadline.

xh3_model is no kernel: test/host's model of Xh3edf, the scheduling unit of
escapement-core's Hazard3, alone under a loop that stands for its handler
(test/host/test_xh3edf.c). Its sets are checked as hard_edf's, with the unit's order of
the releases made at one instant (instances(), written): in half of those that hold two
event-driven tasks or more, the first signals of the first two are drawn to come at one
instant, kept so unless a signal would then come while its task's previous one waits
(coalesces()), and signals of one instant are written in a drawn order. A kernel built
on that model joins UNIT_ORDER: xh3_edf, the kernel of EscapementHardXh3edf.c
(test/host/test_xh3kernel.c), runs xh3_edf's sets as xh3_model runs its own, from the
phase 0, its unit's time starting there: a set that would have crossed the wraparound
keeps the signals drawn about it, at the same point of its run (edge_signals()), where
the second finds its task running or waiting for its deadline. The kernel signals by its
queue of event-driven tasks and writes the release to the unit, at the signal if the task
waits on its event, at its suspension if it runs; the unit then gives the deadlines in
the order instances() takes for it, so its sets are checked as xh3_model's. xh3_dm is
that kernel under deadline-monotonic scheduling, checked as hard_dm: there is no server,
and the order of the signals of one instant changes nothing. xh3_firm and xh3_firm_dm are
both with (m,k)-firm tasks, whose test counts the mandatory instances exactly.

  python3 tools/differential.py                 every build, 300 task sets each
  python3 tools/differential.py xh3_model       the model of Xh3edf alone
  python3 tools/differential.py xh3_edf         the kernel on that model
  python3 tools/differential.py xh3_dm          the same, deadline-monotonic
  python3 tools/differential.py xh3_firm        the same, (m,k)-firm tasks; xh3_firm_dm
  python3 tools/differential.py hard_edf 2000   one build, more sets
  python3 tools/differential.py --self-test     faulty traces must be caught
  BUILD=build-O2 python3 tools/differential.py  the binaries of another build of test/host
"""

import contextlib
import heapq
import importlib.util
import io
import math
import os
import random
import subprocess
import sys

_spec = importlib.util.spec_from_file_location(
    "response_times", os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                   "response_times.py"))
response_times = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(response_times)
_spec = importlib.util.spec_from_file_location(
    "speed_reference", os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                    "speed_reference.py"))
speed_reference = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(speed_reference)

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
HOST = os.path.join(ROOT, "test", "host")
# The *_wcet builds measure execution times (ESCAPEMENT_MEASURE_WCET), and fail a run in
# which a task reads a largest time other than the test gave it. hard_edf_live has a pool
# of tasks created as it runs (ESCAPEMENT_LIVE_TASKS), which must leave the others' schedule
# as it was.
BUILDS = ["hard_edf", "hard_dm", "soft_edf", "soft_dm", "pa_edf", "pa_dm", "pa_edfstar",
          "pa_dra", "pa_drote", "pa_dmslack", "hard_edf_wcet", "hard_dm_wcet",
          "soft_edf_wcet", "soft_dm_wcet", "hard_edf_live", "pa_edf_u3", "pa_dm_u3",
          "pa_edfstar_u3", "pa_dra_u3", "pa_drote_u3", "pa_dmslack_u3"]
# The builds scheduled by Xh3edf, on test/host's model of it, and the binary of each. Of
# the releases made at one instant the unit serves those waiting for a deadline first,
# as the kernels do, then the signals in the order they are written, where the kernels'
# order is that of the tasks (instances()). Run after BUILDS, and no build of
# tools/exhaustive.py, which takes its own from BUILDS.
UNIT_ORDER = ["xh3_model", "xh3_edf", "xh3_dm", "xh3_firm", "xh3_firm_dm"]
BINARIES = {"xh3_model": "test_xh3edf", "xh3_edf": "test_xh3kernel",
            "xh3_dm": "test_xh3kernel_dm", "xh3_firm": "test_xh3kernel_firm",
            "xh3_firm_dm": "test_xh3kernel_firm_dm"}
# The builds whose kernel starts its unit's time at 0: their sets run from the phase 0,
# those drawn to cross the wraparound with the signals drawn about it (nth_set()).
FROM_ZERO = {"xh3_edf", "xh3_dm", "xh3_firm", "xh3_firm_dm"}
# The builds that take (m,k)-firm tasks.
FIRM = {"soft_edf", "soft_dm", "soft_edf_wcet", "soft_dm_wcet", "xh3_firm", "xh3_firm_dm"}
DEADLINE_MONOTONIC = {"hard_dm", "soft_dm", "pa_dm", "pa_dmslack", "hard_dm_wcet",
                      "soft_dm_wcet", "pa_dm_u3", "pa_dmslack_u3", "xh3_dm", "xh3_firm_dm"}
# The work done per tick at each operating point of a power-aware build is in
# tools/speed_reference.py (rates_of); the other builds run at the fastest only.
DURATION = 6000
MAX_TASKS = 8                                # test/host's TIMED_TASKS: a set of more fails there


class Failure(Exception):
    pass


def periodic(wcet, period, deadline, takes):
    return {"kind": "P", "wcet": wcet, "period": period, "deadline": deadline, "takes": takes}


def firm(wcet, period, takes, m, k):
    """An (m,k)-firm task, its deadline its period: of every k instances, m mandatory."""
    return {"kind": "F", "wcet": wcet, "period": period, "deadline": period, "takes": takes,
            "m": m, "k": k}


def mandatory(j, m, k):
    """Whether instance j of an (m,k)-firm task is mandatory: the pattern that spreads m
    instances evenly over k (test/host, Mandatory), its first instance mandatory."""
    j %= k
    return j == (j * m + k - 1) // k * k // m


def takes(task, r):
    """What the instance of a periodic or (m,k)-firm task released at r takes: "each",
    by instance, where given, else "takes"."""
    each = task.get("each")
    return each[r // task["period"]] if each else task["takes"]


def event_driven(takes, workload, signals):
    return {"kind": "E", "takes": takes, "workload": workload, "signals": signals}


def draw_firm(rng, deadline_monotonic):
    """(m,k)-firm tasks, whose mandatory instances the algorithm schedules, where all their
    instances together would overload the processor: the kernel must drop optional ones,
    and admit only those that fit. Each task takes its WCET, so that an optional instance
    wrongly admitted misses its deadline in the run; main() runs each set again with tasks
    taking less, where worst_case_end() checks each one admitted. The mandatory instances
    of a task come at least floor(k/m) periods apart, which the tests take for their
    period, their deadline staying the period; the declared load of every instance, often
    past 1, forces drops."""
    while True:
        tasks = []
        for _ in range(rng.randint(2, 5)):
            period = rng.randint(20, 600)
            k = rng.randint(1, 5)
            m = rng.randint(1, k)
            wcet = rng.randint(1, max(1, period // 2))
            tasks.append(firm(wcet, period, wcet, m, k))
        spaced = [(t["wcet"], t["period"] * (t["k"] // t["m"]), t["period"]) for t in tasks]
        if deadline_monotonic:
            ok = True
            for i, (c, _, d) in enumerate(spaced):
                higher = [(cj, pj) for j, (cj, pj, dj) in enumerate(spaced) if j != i and dj <= d]
                r = c
                while ok:
                    nxt = c + sum(math.ceil(r / pj) * cj for cj, pj in higher)
                    if nxt > d:
                        ok = False
                    elif nxt == r:
                        break
                    r = nxt
            if ok:
                return tasks
        else:
            # Deadlines shorter than the spacing: utilization does not decide (a (1,4) task
            # of period 537 still has 537 to end in). Spuri's analysis, exact for such
            # sporadic tasks under EDF, decides.
            analysed = [{"wcet": c, "period": p, "deadline": d} for c, p, d in spaced]
            if all(response_times.edf_response_time(i, analysed, (0, 0, 0)) is not None
                   for i in range(len(analysed))):
                return tasks


def draw(rng, deadline_monotonic):
    """A task set the algorithm schedules: periodic tasks, and up to two event-driven ones
    signalled at random, at least twice the sum of their workloads apart, so that each
    instance has ended, by its deadline, before its next signal."""
    while True:
        tasks = []
        for _ in range(rng.randint(1, 6)):
            period = rng.randint(10, 600)
            deadline = rng.randint(max(2, period // 2), period)
            wcet = rng.randint(1, max(1, deadline // 4))
            tasks.append(periodic(wcet, period, deadline, rng.randint(1, wcet)))
        events = rng.choice([0, 0, 1, 2])
        workloads = [rng.randint(20, 400) for _ in range(events)]
        for workload in workloads:
            gap = 2 * sum(workloads)
            signals, t = [], rng.randint(1, 300)
            while t < DURATION:
                signals.append(t)
                t += rng.randint(gap, 2 * gap)
            tasks.append(event_driven(rng.randint(1, max(1, workload // 4)), workload, signals))
        if deadline_monotonic and response_times_hold(tasks):
            return tasks
        load = sum(t["wcet"] / t["deadline"] if t["kind"] == "P" else t["takes"] / t["workload"]
                   for t in tasks)
        if not deadline_monotonic and load <= 1:
            return tasks


def draw_overrun(rng, deadline_monotonic, firm_too=False):
    """A periodic task set the algorithm schedules, or, firm_too and one time in two,
    (m,k)-firm tasks, of which one instance of one task takes 1.2 to 3 times its period:
    it overruns, the hook of the trace goes on, and the releases that find an instance of
    their task unfinished, mandatory or started, are skipped (EscapementHard.h and
    EscapementSoft.h, "OVERRUNS"). No event-driven task: one signalled again while it
    runs, in the overload, is released when it ends, which instances() does not model."""
    if firm_too and rng.random() < 0.5:
        tasks = draw_firm(rng, deadline_monotonic)
    else:
        while True:
            tasks = [t for t in draw(rng, deadline_monotonic) if t["kind"] == "P"]
            if tasks:
                break
    i = rng.randrange(len(tasks))
    t = tasks[i]
    count = DURATION // t["period"] + 1
    late = rng.randrange(max(1, count - 2))
    each = [t["takes"]] * count
    each[late] = rng.randint(t["period"] * 6 // 5, 3 * t["period"])
    tasks[i] = dict(t, each=each)
    return tasks


def edge_signals(rng, tasks, phase, deadline_monotonic, at=None):
    """tasks with one more event-driven task, signalled at the edges random signals miss:
    across the wraparound, a signal just before it and a second within the workload, whose
    release, deferred to the end of the first's, falls past it; or a signal at the very
    tick of the wraparound; or, from phase 0, a signal at time 0 (a reading of the
    surviving mutants, 2026-10-06). The set as it was if the task does not fit. at, for
    a build of FROM_ZERO: the point of the run its wraparound would have come at, where
    its signals are drawn the same, from phase 0."""
    workload = rng.randint(20, 400)
    takes = rng.randint(1, max(1, workload // 4))
    if phase or at is not None:
        if at is None:
            at = 0x40000000 - phase               # the wraparound, in the run's time
        if rng.random() < 0.5:
            first = at - rng.randint(1, workload - 1)
            signals = [first, first + rng.randint(1, workload - 1)]
        else:
            signals = [at]
    else:
        signals = [0]
    t = signals[-1] + 4 * workload
    while t < DURATION:
        signals.append(t)
        t += rng.randint(4 * workload, 8 * workload)
    if signals[0] < 0 or len(tasks) >= MAX_TASKS:   # test/host runs TIMED_TASKS at most
        return tasks
    more = tasks + [event_driven(takes, workload, signals)]
    if coalesces(more, deadline_monotonic):
        return tasks
    if deadline_monotonic:
        return more if response_times_hold(more) else tasks
    load = sum(t["wcet"] / t["deadline"] if t["kind"] == "P" else t["takes"] / t["workload"]
               for t in more)
    return more if load <= 1 else tasks


def coalesces(tasks, dm, written=None):
    """Whether a signal of an event-driven task may come while the previous one still
    waits for its release: the kernel keeps one signal pending per event and drops the
    next (test/host, TestSignals), which depends on when instances end, and instances()
    counts every signal. Such sets are left out rather than checked loosely. written,
    the order of the signals for a build of UNIT_ORDER, as instances() takes it."""
    released = {}
    for i, r, _, _, _ in instances(tasks, dm, written=written):
        if tasks[i]["kind"] == "E":
            released.setdefault(i, []).append(r)
    return any(s < r for i, rs in released.items()
               for s, r in zip(tasks[i]["signals"][1:], rs))


def response_times_hold(tasks):
    """Response-time analysis for fixed priorities by deadline, every task released at
    time 0, an event-driven task as a sporadic one of period and deadline its workload:
    R = C + sum over higher priorities of ceil(R / P) C, at most the deadline. Tasks of
    equal deadline are counted as interfering both ways."""
    flat = [(t["wcet"], t["period"], t["deadline"]) if t["kind"] == "P" else
            (t["takes"], t["workload"], t["workload"]) for t in tasks]
    for i, (c, _, d) in enumerate(flat):
        higher = [(cj, pj) for j, (cj, pj, dj) in enumerate(flat) if j != i and dj <= d]
        r = c
        while True:
            nxt = c + sum(math.ceil(r / pj) * cj for cj, pj in higher)
            if nxt > d:
                return False
            if nxt == r:
                break
            r = nxt
    return True


def instances(tasks, dm, duration=DURATION, written=None):
    """Every instance the run must hold, from the specification of the algorithms rather
    than the kernels: (task, release, deadline, key), the key what decides between waiting
    instances, the absolute deadline under EDF, the relative one under DM. A periodic task
    is released every period from 0 to duration. An event-driven task under DM is released
    at its signal, or a workload after its previous release if that is later, its deadline
    a workload after; under EDF the event-driven tasks share a total bandwidth server
    (Spuri and Buttazzo, 1996): an instance released at r gets the deadline
    D = max(D, r) + workload, D the last deadline given to any of them. written, for a
    build of UNIT_ORDER: the signals as (time, task) in the order run() writes them,
    which is the order the server takes those of one instant in."""
    out = []
    for i, t in enumerate(tasks):
        if t["kind"] in "PF":
            k = 0
            while k * t["period"] <= duration:
                r = k * t["period"]
                optional = t["kind"] == "F" and not mandatory(k, t["m"], t["k"])
                out.append((i, r, r + t["deadline"], t["deadline"] if dm else r + t["deadline"],
                            optional))
                k += 1
    if dm:
        signals = sorted((s, i) for i, t in enumerate(tasks) if t["kind"] == "E"
                         for s in t["signals"])
        last = {}
        for s, i in signals:
            w = tasks[i]["workload"]
            r = max(s, last.get(i, -w) + w)
            last[i] = r
            out.append((i, r, r + w, w, False))
        return sorted(out, key=lambda x: (x[1], x[0]))
    # Under EDF the server gives deadlines in the order of the releases, not of the
    # signals: a signal before its task's last deadline is released at that deadline, after
    # signals of other tasks that came later. Releases at one instant: one deferred to a
    # deadline first (the timer's arrival queue), then signals by task. On Xh3edf
    # (written): those deferred first too, the unit making them as the tick comes, the
    # lowest slot first, a slot being a task here; then signals in the order written.
    place = {}                                    # (task, n-th signal) -> where written
    if written is not None:
        seen = {}
        for at, (s, i) in enumerate(written):
            n = seen.get(i, 0)
            if n >= len(tasks[i]["signals"]) or tasks[i]["signals"][n] != s:
                raise Failure("signal %d of task %d is written at %d, not at its time" %
                              (n, i, s))
            place[(i, n)] = at
            seen[i] = n + 1
        if len(place) != sum(len(t["signals"]) for t in tasks if t["kind"] == "E"):
            raise Failure("not every signal is written")
    server, ahead = 0, []
    for i, t in enumerate(tasks):
        if t["kind"] == "E" and t["signals"]:
            heapq.heappush(ahead, (t["signals"][0], 1, place.get((i, 0), i), i, 0))
    while ahead:
        r, _, _, i, n = heapq.heappop(ahead)
        w = tasks[i]["workload"]
        server = server + w if server > r else r + w
        out.append((i, r, server, server, False))
        if n + 1 < len(tasks[i]["signals"]):
            s = tasks[i]["signals"][n + 1]
            heapq.heappush(ahead, (max(s, server),) +
                           ((0, i) if s < server else (1, place.get((i, n + 1), i))) +
                           (i, n + 1))
    return sorted(out, key=lambda x: (x[1], x[0]))


# Seconds gone by a run may take, on a loaded machine too (#250). A kernel that loops is
# ended by the test's own watchdog, after 20 s of its user time (test/host/test_*.c):
# before this limit, unless that time is less than a fifteenth of the time gone by,
# under a heavy load, or in a loop that prints, whose calls of the system it leaves out.
LIMIT = 300
# The exit status when a run went past LIMIT and no check failed: it says nothing of the
# kernel.
LATE = 3


def run(build, tasks, phase=0, overruns=False, barriers=False, duration=DURATION,
        written=None):
    """The trace of tasks run by build. written: the signals as (time, task) in the
    order to write them, by time; those of one instant by task if not given."""
    binary = os.path.join(HOST, os.environ.get("BUILD", "build"),
                          BINARIES.get(build, "test_scheduler_" + build))
    lines = (["H"] if overruns else []) + (["B"] if barriers else [])
    for t in tasks:
        if t["kind"] == "P":
            lines.append("P %d %d %d %d" % (t["wcet"], t["period"], t["deadline"], t["takes"]))
        elif t["kind"] == "F":
            lines.append("F %d %d %d %d %d %d" % (t["wcet"], t["period"], t["deadline"],
                                                  t["takes"], t["m"], t["k"]))
        else:
            lines.append("E %d %d" % (t["takes"], t["workload"]))
    if written is None:
        written = sorted((s, i) for i, t in enumerate(tasks) if t["kind"] == "E"
                         for s in t["signals"])
    for s, i in written:
        lines.append("S %d %d" % (s, i))
    for i, t in enumerate(tasks):
        for k, c in enumerate(t.get("each", [])):
            lines.append("D %d %d %d" % (i, k, c))
    # What OSMalloc hands out is never freed, by design: test/host/Makefile turns the leak
    # check of AddressSanitizer off, which Linux runs and macOS does not.
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
    # A faulty kernel, a mutant among them, may print memory as it is: decoded with
    # replacement, its output fails the checks rather than the script (2026-10-06).
    done = subprocess.run([binary, "trace", str(duration), str(phase)], input="\n".join(lines) + "\n",
                          capture_output=True, text=True, errors="replace",
                          timeout=LIMIT, env=env)
    if done.returncode != 0:
        said = [l for l in (done.stdout + done.stderr).splitlines()
                if l.strip() and not l[:2] in ("S ", "E ")]
        raise Failure("the run failed: %s" % (said[-1] if said else "exit %d" % done.returncode))
    return done.stdout


def worst_case_end(tasks, jobs, todo, i, target, t, dm):
    """When the optional instance target of task i, starting at t, would end were every
    instance to take its WCET, and the first instance that would then miss its deadline,
    None if none would: the instances pending at t, mandatory or optional and started,
    their WCET less the work they received; every mandatory instance released after, until
    the processor would first be free once the instance has ended, from where the
    schedule is the one without it; and the instance itself, which loses every tie. Its end
    alone is not enough: under EDF it runs ahead of the instances released before its
    deadline whose own deadline is later, and they may miss theirs (2026-10-07). Optional
    instances not yet started never delay it: the kernel considers one only when no other
    instance waits (EDF), or behind the instances promoted to their base priority (DM).
    Event-driven tasks are left out, as their worst case is the kernel's reservation, not
    a schedule."""
    ready = []                          # [release, key, ticks left, target, task, deadline]
    for j, pending in jobs.items():
        for job in pending:
            if job is target:
                continue
            if not job[4] or job[5]:
                received = job[7] - job[3]
                left = -(-(tasks[j]["wcet"] * 256 - received) // 256)
                if left > 0:
                    ready.append([job[0], job[2], left, False, j, job[1]])
    later = [[r, key, tasks[j]["wcet"], False, j, d]
             for j, r, d, key, optional in todo if not optional]
    ready.append([t, target[2], tasks[i]["wcet"], True, i, target[1]])
    now, end, missed = t, None, None
    while True:
        while later and later[0][0] <= now:
            ready.append(later.pop(0))
        if not ready:
            if end is not None or not later:
                return end, missed
            now = later[0][0]
            continue
        run = min(ready, key=lambda x: (x[1], x[3]))
        step = run[2] if not later else min(run[2], later[0][0] - now)
        run[2] -= step
        now += step
        if run[2] == 0:
            ready.remove(run)
            if run[3]:
                end = now
            if now > run[5] and missed is None:
                missed = (run[4], run[0], now, run[5])


def admission_test(tasks, i, target, t, rounded=True):
    """The test the soft kernel makes of an optional instance of task i, about to start at
    t, written from what IsTaskSchedulable's header promises, not from its code: the
    instance starts only if its WCET still fits before its deadline D, and if t, its WCET
    and every mandatory instance released from t on and before D, each counted up to D,
    come before D. Nothing else is ready when an optional instance is considered, and an
    instance of higher priority released after D cannot delay it. Under EDF the mandatory
    instances whose deadline is past D do not delay it either: the test counts them all,
    as the kernel does, and so overestimates. Rounded, as the kernel counts them, a rule
    taken from its code where the header is silent: of the n whole periods from a task's
    next mandatory release, ceil(n m / k) mandatory, which an even pattern may hold fewer
    of, the period left as the pattern has it."""
    d = target[1]
    if d - tasks[i]["wcet"] <= t:
        return False
    work = tasks[i]["wcet"]
    for task in tasks:
        p, c = task["period"], task["wcet"]
        first = -(-t // p)
        while first * p < d and not mandatory(first, task["m"], task["k"]):
            first += 1
        if first * p >= d:
            continue
        whole = (d - first * p) // p
        if rounded:
            work += -(-whole * task["m"] // task["k"]) * c
        else:
            work += sum(c for k in range(first, first + whole)
                        if mandatory(k, task["m"], task["k"]))
        if mandatory(first + whole, task["m"], task["k"]):
            work += min(c, d - (first + whole) * p)
    return t + work < d


def demand_test(tasks, i, target, t):
    """A prototype under EDF, not the kernel's: whether the optional instance of task i,
    started at t with nothing else pending, keeps every deadline, every instance taking
    its WCET. The instances released from t on are feasible without it; with it, by the
    processor demand criterion, every deadline d from its own D on must have t, its WCET
    and the mandatory instances released from t and due by d before it, until the
    processor would first be free. Returns (admitted, instances examined), the
    instances released in that busy stretch, what a kernel would walk."""
    d0, c0 = target[1], tasks[i]["wcet"]
    def mandatory_from(until):
        """The mandatory instances released from t and before until: (deadline, wcet)."""
        out = []
        for task in tasks:
            p = task["period"]
            for k in range(-(-t // p), -(-until // p)):
                if mandatory(k, task["m"], task["k"]):
                    out.append((k * p + task["deadline"], task["wcet"]))
        return out
    busy = t + c0                                 # the first instant the processor is free
    while True:
        later = t + c0 + sum(c for _, c in mandatory_from(busy))
        if later == busy:
            break
        if later > t + 100 * DURATION:
            return False, len(mandatory_from(busy))
        busy = later
    jobs = mandatory_from(busy)
    points = sorted({d0} | {d for d, _ in jobs if d > d0})
    for d in points:
        if t + c0 + sum(c for dj, c in jobs if dj <= d) > d:
            return False, len(jobs)
    return True, len(jobs)


def check(build, tasks, trace, speeds=True, phase=0, decisions=None, overruns=False,
          duration=DURATION, written=None):
    """Raises Failure at the first point the trace breaks the algorithm, or, speeds
    True, a speed the power-aware policy of build would not pick. Whatever speeds, a
    segment must be at a speed build has, 0 alone if build is not power-aware. A run
    started at phase of the counter, not 0, crosses its 2^30 wraparound, where the timer
    interrupts too, the kernel shifting its times. With overruns, a set that overruns,
    its hook going on: a release of a periodic task that finds an instance of it
    unfinished is skipped, and must be the very one the trace tells ("O"); the late
    instance keeps its deadline, and the rest holds but the deadlines, which an overload
    breaks, the bounds of the response times, and what of the optional instances rests
    on the WCETs, which the late one has passed. The speeds hold, the reference told the
    releases skipped. duration is the run's, in ticks, as given to run(), and written
    the order of the signals given to it, for a build of UNIT_ORDER, whose timer
    interrupts are not checked."""
    dm = build in DEADLINE_MONOTONIC
    power_aware = build.startswith("pa_")
    if (written is not None) != (build in UNIT_ORDER):
        raise Failure("the order the signals are written in is given for the builds of "
                      "UNIT_ORDER, and for them only")
    todo = instances(tasks, dm, duration, written)   # not yet released, in release order
    # pending: [release, deadline, key, work, optional, started, admissible, takes, first];
    # an optional instance of an (m,k)-firm task may be dropped, and is not waited for until
    # it starts; admissible, the times of the ends where nothing else was due, at which it
    # may have been decided; first, the first point the kernel considered optional
    # instances at while it waited, and whether it was the only one undecided there
    jobs = {i: [] for i in range(len(tasks))}
    longest = [0] * len(tasks)                    # the longest response seen, per task
    skipped, told = [], []                        # overruns: (release, task) skipped, told

    def release_until(t):
        while todo and todo[0][1] <= t:
            i, r, d, k, optional = todo.pop(0)
            if overruns and tasks[i]["kind"] in "PF" and due(i) is not None:
                skipped.append((r, i))
                continue
            # An optional instance not started when its task arrives again is dropped.
            for job in jobs[i]:
                if job[4] and not job[5]:
                    dropped(i, job)
            jobs[i] = [j for j in jobs[i] if not (j[4] and not j[5])]
            work = takes(tasks[i], r) * 256
            jobs[i].append([r, d, k, work, optional, False, [], work, None])

    def due(i):
        """The instance of task i that must run: mandatory, or optional and started."""
        for j in jobs[i]:
            if not j[4] or j[5]:
                return j
        return None

    def key(i):
        return due(i)[2]

    def waiting():
        return [i for i in jobs if due(i) is not None]

    now = 0
    pending_end = None                            # (time, task) the last segment must end
    release_times = {x[1] for x in todo}
    if phase:
        release_times.add(0x40000000 - phase)
    last_interrupt = None
    # The decisions on optional instances are checked against the WCETs, which a set that
    # overruns breaks: left out there.
    firm_only = all(x["kind"] == "F" for x in tasks) and not overruns
    # The unit holds each pattern, and its kernel counts the mandatory instances exactly.
    rounded = build not in UNIT_ORDER

    def decide(t, admitted=None):
        """The optional instances the kernel decided on by t, nothing else due: admitted
        the one that starts, if any, dropped those ahead of it, all of them if the
        processor idles; those tied with it may come later. One admissible at an end before
        (job[6]) may have been admitted there, a release at that instant preempting it,
        and what was dropped then is not known: none is taken for dropped. Every one
        admitted must pass the admission test at t or at one of those ends (a drop is
        checked in dropped(), where its instant is sure); decisions counts the drops that
        could have run, every instance taking its WCET and keeping its deadline (fits)."""
        if not firm_only:
            return
        if admitted is not None and len(admitted) > 9:
            raise Failure("t=%d: an optional instance released at %d starts, dropped "
                          "before" % (t, admitted[0]))
        undecided = [(job[2], j, job) for j, pending in jobs.items() for job in pending
                     if job[4] and not job[5] and len(job) == 9 and job[0] <= t]
        for k, j, job in sorted(undecided, key=lambda x: x[0]):
            if admitted is not None and (k >= admitted[2] or admitted[6]):
                break
            job.append("dropped")
            if decisions is not None:
                decisions["dropped"] += 1
                at = (job[6] + [t])[0]
                end, missed = worst_case_end(tasks, jobs, todo, j, job, at, dm)
                fits = end <= job[1] and missed is None
                if fits:
                    decisions["fits"] += 1
                if not dm:
                    admits, examined = demand_test(tasks, j, job, at)
                    decisions["demand"] += admits
                    decisions["demand_unsafe"] += admits and not fits
                    decisions["demand_short"] += fits and not admits
                    decisions["examined"] = max(decisions["examined"], examined)
                    decisions["examined_sum"] += examined
        if admitted is not None:
            j = next(j for j, pending in jobs.items() if admitted in pending)
            if not any(admission_test(tasks, j, admitted, at, rounded) for at in admitted[6] + [t]):
                raise Failure("t=%d: an optional instance of task %d starts that the "
                              "admission test refuses, at %s" % (t, j, admitted[6] + [t]))
            admitted.append("admitted")
            if decisions is not None:
                decisions["admitted"] += 1
                if not dm:
                    admits, examined = demand_test(tasks, j, admitted, t)
                    decisions["demand_refuses"] += not admits
                    decisions["examined"] = max(decisions["examined"], examined)
                    decisions["examined_sum"] += examined

    def consider(t, at_end):
        """t is a point the kernel considers optional instances at, nothing being due: an
        end (released before t) or a dispatch (released by t). An instance waiting there
        for the first time is decided there if it is the only one undecided: the kernel
        takes them in order, and stops at the first it admits. One decided before, alone,
        may have been admitted, a release preempting it: if it starts after t, it was due
        there, and t no point of decision (dropped())."""
        if not firm_only:
            return
        unstarted = [job for pending in jobs.values() for job in pending
                     if job[4] and not job[5] and (job[0] < t if at_end else job[0] <= t)]
        decided = [job for job in unstarted if job[8] and job[8][1]]
        waiting_optional = [job for job in unstarted if not (job[8] and job[8][1])]
        for job in waiting_optional:
            if job[8] is None:
                job[8] = (t, len(waiting_optional) == 1, decided)

    def dropped(i, job):
        """An optional instance that never ran, its deadline gone: dropped, and where it
        was the only one undecided at its first point, dropped there, which the admission
        test must agree with."""
        if not firm_only or job[8] is None or not job[8][1]:
            return
        if any(other[5] and other[5] - 1 >= job[8][0] for other in job[8][2]):
            return
        if admission_test(tasks, i, job, job[8][0], rounded):
            raise Failure("t=%d: an optional instance of task %d released at %d is dropped "
                          "that the admission test admits" % (job[8][0], i, job[0]))
        if decisions is not None:
            decisions["sure"] += 1

    def retest(t):
        """At t, a point where the kernel schedules with nothing due, the instances
        dropped before that the admission test would admit now: the kernel tests an
        optional instance once, and what it drops stays dropped, though an instance
        ending early since may leave it the time (decisions, later)."""
        if decisions is None or not firm_only:
            return
        for j, pending in jobs.items():
            for job in pending:
                if len(job) > 9 and job[9] == "dropped" and \
                        admission_test(tasks, j, job, t, rounded):
                    job[9] = "later"
                    decisions["later"] += 1

    for line in trace.splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "I":
            if build in UNIT_ORDER:
                continue
            t = int(fields[1])
            if t not in release_times:
                raise Failure("t=%d: the timer interrupts where nothing is released" % t)
            if t == last_interrupt:
                raise Failure("t=%d: the timer interrupts twice at one instant" % t)
            last_interrupt = t
            continue
        if fields[0] == "E":
            t, i = int(fields[1]), int(fields[2])
            if pending_end != (t, i):
                raise Failure("t=%d: task %d ends, expected %s" % (t, i, pending_end))
            pending_end = None
            # The end is served before a release at the same instant: with no other
            # instance due, the kernel may admit an optional one there, which that release
            # then preempts before it has run (admitted below).
            release_until(t - 1)
            if not [j for j in waiting() if due(j)[0] < t]:
                for pending in jobs.values():
                    for job in pending:
                        if job[4] and not job[5] and job[0] < t:
                            job[6].append(t)
                consider(t, True)
                retest(t)
            continue
        if fields[0] == "O":
            told.append((int(fields[1]), int(fields[2])))
            continue
        if fields[0] == "T":
            if now != int(fields[1]):
                raise Failure("the trace stops at %d, not %s" % (now, fields[1]))
            continue
        if fields[0] != "S":
            continue
        t, step, i, speed = (int(f) for f in fields[1:])
        if power_aware and speed not in speed_reference.rates_of(build):
            raise Failure("t=%d: a segment at speed %d, which %s does not have" %
                          (t, speed, build))
        if not power_aware and speed != 0:
            raise Failure("t=%d: a segment at speed %d, where %s runs at speed 0 only" %
                          (t, speed, build))
        if pending_end is not None:
            raise Failure("t=%d: task %d did not end at %d" % (t, pending_end[1], pending_end[0]))
        if t != now or step <= 0:
            raise Failure("t=%d: a segment of %d ticks where %d was expected" % (t, step, now))
        release_until(t)
        later = [x for x in todo if t < x[1] < t + step and not x[4] and
                 not (overruns and due(x[0]) is not None)]
        if i < 0:
            if waiting():
                raise Failure("t=%d: idle while task %s waits" % (t, waiting()))
            consider(t, False)
            decide(t)
            retest(t)
            if later:
                raise Failure("t=%d: idle through the release of task %d at %d" %
                              (t, later[0][0], later[0][1]))
            now = t + step
            continue
        if not jobs[i]:
            raise Failure("t=%d: task %d runs with no instance released" % (t, i))
        job = due(i) or jobs[i][0]
        if job[4] and not job[5]:
            # An optional instance starts only when no other instance must run. An instance
            # released at this very instant does not count: a task ending at it is served
            # before the timer's release, and may hand over to the optional one first.
            before = [j for j in waiting() if due(j)[0] < t]
            if before and not job[6]:
                raise Failure("t=%d: an optional instance of task %d starts while %s must "
                              "run" % (t, i, before))
            if all(x["kind"] in "PF" for x in tasks) and not overruns:
                end, missed = worst_case_end(tasks, jobs, todo, i, job, t, dm)
                if end > job[1]:
                    raise Failure("t=%d: an optional instance of task %d starts that, every "
                                  "task taking its WCET, ends at %d, past its deadline %d" %
                                  (t, i, end, job[1]))
                if missed is not None:
                    raise Failure("t=%d: an optional instance of task %d starts after which, "
                                  "every task taking its WCET, task %d released at %d ends "
                                  "at %d, past its deadline %d" % ((t, i) + missed))
            consider(t, False)
            decide(t, job)
            job[5] = t + 1
        best = min(key(j) for j in waiting())
        if key(i) > best:
            raise Failure("t=%d: task %d runs (%s %d) while %s waits with %d" %
                          (t, i, "deadline" if dm else "absolute deadline", key(i),
                           [j for j in waiting() if key(j) == best], best))
        for j, r, _, k, _ in later:
            if k < key(i):
                raise Failure("t=%d: task %d released at %d, before task %d, does not "
                              "preempt it" % (t, j, r, i))
        rate = speed_reference.rates_of(build)[speed] if power_aware else 256
        to_end = -(-job[3] // rate)
        if step > to_end:
            raise Failure("t=%d: task %d runs %d ticks past its work" % (t, i, step - to_end))
        job[3] -= step * rate
        now = t + step
        if job[3] <= 0:
            if now > job[1] and not overruns:
                raise Failure("task %d: the instance released at %d ends at %d, past its "
                              "deadline %d" % (i, job[0], now, job[1]))
            jobs[i].remove(job)
            longest[i] = max(longest[i], now - job[0])
            pending_end = (now, i)
    if pending_end is not None:
        raise Failure("task %d did not end at %d" % (pending_end[1], pending_end[0]))
    release_until(now - 1)
    for i in jobs:
        for job in jobs[i]:
            if job[4] and not job[5] and job[1] <= now:
                dropped(i, job)
            if job[1] <= now and (not job[4] or job[5]) and not overruns:
                raise Failure("task %d: the instance released at %d never ended by its "
                              "deadline %d" % (i, job[0], job[1]))
    if overruns:
        # Releases at the end of the run, after the trace stops, may be skipped: compared
        # up to the last instant told or computed within it.
        # At one instant the kernel takes the releases in the order of its arrival queue,
        # not of the tasks: the order within an instant is not checked.
        computed = sorted(x for x in skipped if x[0] < now)
        if sorted(x for x in told if x[0] < now) != computed:
            raise Failure("the overruns told, %s, are not the releases that find an "
                          "instance unfinished, %s" % (told, computed))
    if speeds and power_aware and all(t["kind"] in "PE" for t in tasks):
        try:
            speed_reference.check_speeds(build, tasks, trace,
                                         instances(tasks, dm, duration),
                                         0x40000000 - phase if phase else None,
                                         set(skipped))
        except speed_reference.Failure as e:
            raise Failure(str(e))
    if build in ["hard_edf", "soft_edf", "hard_edf_wcet", "soft_edf_wcet",
                 "hard_edf_live"] + UNIT_ORDER and not dm and \
            all(t["kind"] == "P" for t in tasks) and not overruns:
        analysed = [{"period": t["period"], "deadline": t["deadline"], "wcet": t["wcet"]}
                    for t in tasks]
        for i in range(len(tasks)):
            bound = response_times.edf_response_time(i, analysed, (0, 0, 0))
            if bound is None or longest[i] > bound:
                raise Failure("task %d responded in %d, past its bound by analysis, %s" %
                              (i, longest[i], bound))


def statuses():
    """The exit status of main, a run failing a check or going past LIMIT, among the
    sets and among those that overrun; the runs and the checks are stand-ins (#250)."""
    global run, check
    kept, argv = (run, check), sys.argv
    late, wrong = subprocess.TimeoutExpired("a run", LIMIT), Failure("a check")
    try:
        sys.argv = [argv[0], "hard_edf", "3"]
        check = lambda *_, **__: None
        for name, plain, overrun, expected in (
                ("every trace holding", None, None, 0),
                ("a trace late", late, None, LATE),
                ("a trace that fails", wrong, None, 1),
                ("an overrunning set late", None, late, LATE),
                ("an overrunning set that fails", None, wrong, 1)):
            def run(*_, overruns=False, **__):
                said = overrun if overruns else plain
                if said:
                    raise said
                return ""
            try:
                with contextlib.redirect_stdout(io.StringIO()):
                    main()
                got = None
            except SystemExit as e:
                got = e.code
            if got != expected:
                sys.exit("self-test: %s: exit %s, not %s" % (name, got, expected))
    finally:
        (run, check), sys.argv = kept, argv


def self_test():
    """Traces made wrong by hand must fail, each for its reason; and the exit status."""
    statuses()
    tasks = [periodic(20, 100, 100, 15), periodic(30, 150, 120, 30)]
    good = "S 0 15 0 2\nE 15 0\nS 15 30 1 2\nE 45 1\nS 45 55 -1 0\nI 100\nS 100 15 0 2\n" \
           "E 115 0\nS 115 35 -1 0\nI 150\nS 150 30 1 2\nE 180 1\nS 180 20 -1 0\nT 200\n"
    check("pa_edf", tasks, good, speeds=False)
    wrong = {
        "the wrong task first": good.replace("S 0 15 0 2\nE 15 0\nS 15 30 1 2\nE 45 1",
                                             "S 0 30 1 2\nE 30 1\nS 30 15 0 2\nE 45 0"),
        "idle while waiting": good.replace("S 45 55 -1 0\nI 100\nS 100 15 0 2",
                                           "S 45 60 -1 0\nI 100\nS 105 10 0 2"),
        "an end too early": good.replace("S 0 15 0 2\nE 15 0\nS 15 30 1 2",
                                         "S 0 10 0 2\nE 10 0\nS 10 35 1 2"),
        "too slow for the deadline": "S 0 15 0 2\nE 15 0\nS 15 109 1 0\nE 124 1\n",
        "no end printed": good.replace("E 45 1\n", ""),
        "a tick": good.replace("S 45 55 -1 0\n", "S 45 5 -1 0\nI 50\nS 50 50 -1 0\n"),
        "two interrupts at one instant": good.replace("I 100\n", "I 100\nI 100\n"),
    }
    for name, trace in wrong.items():
        try:
            check("pa_edf", tasks, trace, speeds=False)
        except Failure:
            continue
        sys.exit("self-test: a trace with %s passed" % name)
    # An event-driven task of workload 300 signalled at 50, then at 95, beside the first
    # periodic task: released at its signal, and preempted at 100 by the periodic instance
    # due at 200, its own deadline the server's, 395.
    events = [periodic(20, 100, 100, 15), event_driven(10, 300, [50])]
    good = "S 0 15 0 2\nE 15 0\nS 15 35 -1 0\nS 50 10 1 2\nE 60 1\nS 60 40 -1 0\n" \
           "S 100 15 0 2\nE 115 0\nS 115 85 -1 0\nT 200\n"
    check("pa_edf", events, good, speeds=False)
    late = events[:1] + [event_driven(10, 300, [95])]
    wrong_events = {
        "an event released late": (events, good.replace(
            "S 15 35 -1 0\nS 50 10 1 2\nE 60 1\nS 60 40 -1 0",
            "S 15 40 -1 0\nS 55 10 1 2\nE 65 1\nS 65 35 -1 0")),
        "an event not preempted by an earlier deadline": (late,
            "S 0 15 0 2\nE 15 0\nS 15 80 -1 0\nS 95 10 1 2\nE 105 1\nS 105 15 0 2\n"
            "E 120 0\nS 120 80 -1 0\nT 200\n"),
    }
    for name, (tasks, trace) in wrong_events.items():
        try:
            check("pa_edf", tasks, trace, speeds=False)
        except Failure:
            continue
        sys.exit("self-test: a trace with %s passed" % name)
    # The speeds, on a trace of the kernel under OTE: the second task, alone from 15, has
    # 30 ticks of WCET to do in the 85 before the first one's release at 100, which 102/256
    # of the fastest speed does; the first, alone at 200, 20 in the 100 before 300.
    tasks = [periodic(20, 100, 100, 15), periodic(30, 150, 120, 30)]
    good = "S 0 15 0 2\nE 15 0\nS 15 76 1 1\nE 91 1\nS 91 9 -1 0\nI 100\nS 100 15 0 2\n" \
           "E 115 0\nS 115 35 -1 0\nI 150\nS 150 30 1 2\nE 180 1\nS 180 20 -1 0\nI 200\n" \
           "S 200 38 0 1\nE 238 0\nS 238 62 -1 0\nT 300\n"
    check("pa_edf", tasks, good)
    wrong_speeds = {
        "faster than OTE needs": good.replace("S 15 76 1 1", "S 15 76 1 2"),
        "slower than OTE allows": good.replace("S 15 76 1 1", "S 15 76 1 0"),
        "faster alone at 200": good.replace("S 200 38 0 1", "S 200 38 0 2"),
        "a change of speed without a dispatch": good.replace(
            "S 200 38 0 1\n", "S 200 20 0 1\nS 220 18 0 2\n"),
    }
    for name, trace in wrong_speeds.items():
        try:
            speed_reference.check_speeds("pa_edf", tasks, trace, instances(tasks, False))
        except speed_reference.Failure:
            continue
        sys.exit("self-test: a trace with %s passed" % name)
    # With an event-driven task signalled at 50, its deadline 350: the periodic task alone
    # at 300 may stretch to 350 only, its 20 ticks in 50 needing the fastest speed; and
    # the event-driven instance runs at the fastest.
    events = [periodic(20, 100, 100, 15), event_driven(10, 300, [50])]
    good = "S 0 15 0 2\nE 15 0\nS 15 35 -1 0\nS 50 10 1 2\nE 60 1\nS 60 40 -1 0\n" \
           "I 100\nS 100 38 0 1\nE 138 0\nS 138 62 -1 0\nI 200\nS 200 38 0 1\nE 238 0\n" \
           "S 238 62 -1 0\nI 300\nS 300 15 0 2\nE 315 0\nS 315 85 -1 0\nT 400\n"
    check("pa_edf", events, good)
    wrong_event_speeds = {
        "a stretch past an event-driven release": good.replace("S 300 15 0 2", "S 300 15 0 1"),
        "an event-driven instance slowed down": good.replace("S 50 10 1 2", "S 50 10 1 1"),
    }
    for name, trace in wrong_event_speeds.items():
        try:
            speed_reference.check_speeds("pa_edf", events, trace, instances(events, False))
        except speed_reference.Failure:
            continue
        sys.exit("self-test: a trace with %s passed" % name)
    wrong_speeds.update(wrong_event_speeds)
    # The same task set at the STM32U3's two operating points, 128/256 and 256/256: the
    # kernel's traces (#142). Under OTE, the second task, alone from 15, does its 30 ticks
    # of WCET at the slow one, where the RP2040 needs its middle one, 102/256; the first,
    # alone at 100 and at 200, at the slow one too. pa_dm_u3, pa_edfstar_u3, pa_drote_u3
    # and pa_dmslack_u3 print the same trace; DRA keeps the fastest throughout. Each case
    # must fail for its own reason.
    tasks = [periodic(20, 100, 100, 15), periodic(30, 150, 120, 30)]
    u3 = "S 0 15 0 1\nE 15 0\nS 15 60 1 0\nE 75 1\nS 75 25 -1 0\nI 100\nS 100 30 0 0\n" \
         "E 130 0\nS 130 20 -1 0\nI 150\nS 150 30 1 1\nE 180 1\nS 180 20 -1 0\nI 200\n" \
         "S 200 30 0 0\nE 230 0\nS 230 70 -1 0\nT 300\n"
    dra = "S 0 15 0 1\nE 15 0\nS 15 30 1 1\nE 45 1\nS 45 55 -1 0\nI 100\nS 100 15 0 1\n" \
          "E 115 0\nS 115 35 -1 0\nI 150\nS 150 30 1 1\nE 180 1\nS 180 20 -1 0\nI 200\n" \
          "S 200 15 0 1\nE 215 0\nS 215 85 -1 0\nT 300\n"
    for build in ("pa_edf_u3", "pa_dm_u3", "pa_edfstar_u3", "pa_drote_u3", "pa_dmslack_u3"):
        check(build, tasks, u3)
    check("pa_dra_u3", tasks, dra)
    wrong_u3 = {
        # read at 24/256 and 102/256, the first task's work is not done at 15
        "the STM32U3's speeds on the RP2040": ("pa_edf", u3, "t=15: task 0 ends"),
        "a speed the STM32U3 does not have": (
            "pa_edf_u3", u3.replace("S 150 30 1 1", "S 150 30 1 2"),
            "t=150: a segment at speed 2, which pa_edf_u3 does not have"),
        "an idle speed the STM32U3 does not have": (
            "pa_edf_u3", u3.replace("S 230 70 -1 0", "S 230 70 -1 2"),
            "t=230: a segment at speed 2, which pa_edf_u3 does not have"),
        "faster than OTE needs on the STM32U3": (
            "pa_edf_u3", dra, "t=15: task 1 dispatched at speed 1, the reference OTE gives 0"),
        "slower than OTE allows on the STM32U3": ("pa_edf_u3", u3.replace(
            "S 0 15 0 1\nE 15 0\nS 15 60 1 0\nE 75 1\nS 75 25",
            "S 0 30 0 0\nE 30 0\nS 30 60 1 0\nE 90 1\nS 90 10"),
            "t=0: task 0 dispatched at speed 0, the reference OTE gives 1"),
        "slower than DRA allows on the STM32U3": (
            "pa_dra_u3", u3, "t=15: task 1 dispatched at speed 0, the reference DRA gives 1"),
    }
    for name, (build, trace, reason) in wrong_u3.items():
        try:
            check(build, tasks, trace)
        except Failure as e:
            if reason in str(e):
                continue
            sys.exit("self-test: a trace with %s failed for another reason: %s" % (name, e))
        sys.exit("self-test: a trace with %s passed" % name)
    # A preemption whose timer line is lost, at the speed decided before it: the change
    # of task is a dispatch all the same (a review, 2026-10-06).
    tasks = [periodic(10, 30, 30, 10), periodic(30, 100, 100, 5), periodic(10, 200, 200, 10)]
    lost = "S 0 10 0 2\nE 10 0\nS 10 5 1 2\nE 15 1\nS 15 15 2 1\nS 30 26 0 1\nE 56 0\n"
    try:
        speed_reference.check_speeds("pa_dra", tasks, lost, instances(tasks, False))
    except speed_reference.Failure:
        wrong_speeds["a preemption without its timer line"] = lost
    else:
        sys.exit("self-test: a trace with a preemption without its timer line passed")
    # WCETs that overload the processor, as test/host simbehind has them: at 180 the
    # simulation still holds task 0's instance of 120, 26 of its 42 left, due at 162. The
    # kernel takes it out as the next one enters (DRASimQueueInsert), and runs that one
    # at the fastest speed; left in, the reference counted its 26 as time ahead, and gave
    # the middle speed (#119). The kernel's trace, which the reference must keep.
    tasks = [periodic(42, 60, 42, 1), periodic(7, 50, 42, 2), periodic(59, 120, 63, 17)]
    behind = "S 0 2 1 2\nE 2 1\nS 2 1 0 2\nE 3 0\nS 3 17 2 2\nE 20 2\nS 20 30 -1 0\n" \
             "I 50\nS 50 6 1 1\nE 56 1\nS 56 4 -1 0\nI 60\nS 60 1 0 2\nE 61 0\n" \
             "S 61 39 -1 0\nI 100\nS 100 6 1 1\nE 106 1\nS 106 14 -1 0\nI 120\n" \
             "S 120 1 0 2\nE 121 0\nS 121 17 2 2\nE 138 2\nS 138 12 -1 0\nI 150\n" \
             "S 150 22 1 0\nE 172 1\nS 172 8 -1 0\nI 180\nS 180 1 0 2\nE 181 0\n" \
             "S 181 19 -1 0\nI 200\nT 200\n"
    try:
        speed_reference.check_speeds("pa_dra", tasks, behind,
                                     instances(tasks, False, 200))
    except speed_reference.Failure as e:
        sys.exit("self-test: the kernel's trace of an instance left in the simulation "
                 "failed: %s" % e)
    # The soft kernel's test of optional instances: an (m,k)-firm task's instance released
    # at 100, and a task of period 60 taking 1 tick of its WCET, 20 or 50. At 100 the
    # instance passes the test with the first (35 + 20 + 20 before 200), and fails it with
    # the second (35 + 50 + 20): each kernel's trace is the other's fault.
    each = {"each": [1, 35, 35, 35]}
    light = [dict(firm(35, 100, 35, 1, 2), **each), dict(firm(20, 60, 1, 1, 1), each=[1] * 6)]
    heavy = [light[0], dict(firm(50, 60, 1, 1, 1), each=[1] * 6)]
    head = "S 0 1 1 0\nE 1 1\nS 1 1 0 0\nE 2 0\nS 2 58 -1 0\nI 60\nS 60 1 1 0\nE 61 1\n" \
           "S 61 39 -1 0\nI 100\n"
    tail = "I 180\nS 180 1 1 0\nE 181 1\nS 181 19 -1 0\nI 200\nS 200 35 0 0\nE 235 0\n" \
           "S 235 5 -1 0\nI 240\nS 240 1 1 0\nE 241 1\nS 241 59 -1 0\nI 300\nT 300\n"
    admitted = head + "S 100 20 0 0\nI 120\nS 120 1 1 0\nE 121 1\nS 121 15 0 0\nE 136 0\n" \
                      "S 136 44 -1 0\n" + tail
    dropped = head + "S 100 20 -1 0\nI 120\nS 120 1 1 0\nE 121 1\nS 121 59 -1 0\n" + tail
    check("soft_edf", light, admitted)
    check("soft_edf", heavy, dropped)
    wrong_firm = {"an instance admitted that the test refuses": (heavy, admitted),
                  "an instance dropped that the test admits": (light, dropped)}
    for name, (tasks, trace) in wrong_firm.items():
        try:
            check("soft_edf", tasks, trace)
        except Failure:
            continue
        sys.exit("self-test: a trace with %s passed" % name)
    # An optional instance admitted at 100, due at 200, ahead of a mandatory instance
    # released at 110 and due at 230, of WCET 100: it ends in time itself, the other at 235.
    tasks = [firm(35, 100, 35, 1, 2), periodic(100, 110, 120, 1)]
    target = [100, 200, 200, 35 * 256, True, False, [], 35 * 256, None]
    end, missed = worst_case_end(tasks, {0: [], 1: []},
                                 [x for x in instances(tasks, False) if x[1] > 100], 0,
                                 target, 100, False)
    if (end, missed) != (135, (1, 110, 235, 230)):
        sys.exit("self-test: an instance delayed past its deadline was not seen: %s, %s" %
                 (end, missed))
    # A task of 20 every 100 whose first instance takes 150: the release at 100 finds it
    # unfinished and is skipped, which the hook tells; the instance ends at 150, and the
    # one released at 200 runs as usual.
    late = [dict(periodic(20, 100, 100, 15), each=[150] + [15] * (DURATION // 100 + 1))]
    good = "S 0 100 0 0\nO 100 0\nI 100\nS 100 50 0 0\nE 150 0\nS 150 50 -1 0\nI 200\n" \
           "S 200 15 0 0\nE 215 0\nS 215 85 -1 0\nT 300\n"
    check("hard_edf", late, good, overruns=True)
    wrong_overruns = {
        "an overrun not told": good.replace("O 100 0\n", ""),
        "an overrun told where none is": good.replace("I 200\n", "O 200 0\nI 200\n"),
        "the release skipped run all the same":
            good.replace("S 150 50 -1 0\n", "S 150 15 0 0\nE 165 0\nS 165 35 -1 0\n"),
    }
    for name, trace in wrong_overruns.items():
        try:
            check("hard_edf", late, trace, overruns=True)
        except Failure:
            continue
        sys.exit("self-test: a trace with %s passed" % name)
    # The hard and the soft kernel's builds run at one speed: the host test prints a
    # task's as 0 (test/host/test_scheduler.c, Speed()), and writes 0 in each line of the
    # idle task, on every build. Any other speed is a fault of the host test: the check
    # takes the rate as 256 on these builds, and refuses it.
    wrong_one_speed = {
        "a task's speed on a build of one speed": (
            "hard_edf", late, True, good.replace("S 200 15 0 0", "S 200 15 0 2"),
            "t=200: a segment at speed 2, where hard_edf runs at speed 0 only"),
        "the idle task's speed on a build of one speed": (
            "soft_edf", heavy, False, dropped.replace("S 2 58 -1 0", "S 2 58 -1 1"),
            "t=2: a segment at speed 1, where soft_edf runs at speed 0 only"),
    }
    for name, (build, tasks, overruns, trace, reason) in wrong_one_speed.items():
        try:
            check(build, tasks, trace, overruns=overruns)
        except Failure as e:
            if reason in str(e):
                continue
            sys.exit("self-test: a trace with %s failed for another reason: %s" % (name, e))
        sys.exit("self-test: a trace with %s passed" % name)
    # The order of the releases made at one instant. Two event-driven tasks signalled
    # at 10, task 0 of workload 100 and task 1 of workload 20: the kernels' server takes
    # them by task, 110 then 130, and task 0 runs first; Xh3edf's in the order written,
    # here task 1 first, 30 then 130, and task 1 runs first. Each trace is the other
    # order's fault. Then task 1 signalled again at 12, before its deadline of 30, and
    # task 0 at 30 only: the release deferred to 30 comes before the signal written
    # there, 50 then 150.
    both = [event_driven(5, 100, [10]), event_driven(5, 20, [10])]
    reverse = [(10, 1), (10, 0)]
    by_task = "S 0 10 -1 0\nS 10 5 0 0\nE 15 0\nS 15 5 1 0\nE 20 1\nS 20 80 -1 0\nT 100\n"
    as_written = by_task.replace("S 10 5 0 0\nE 15 0\nS 15 5 1 0\nE 20 1",
                                 "S 10 5 1 0\nE 15 1\nS 15 5 0 0\nE 20 0")
    check("hard_edf", both, by_task)
    check("xh3_model", both, as_written, written=reverse)
    check("xh3_model", both, by_task, written=sorted(reverse))
    wrong_order = {
        "the unit's order on a kernel": ("hard_edf", as_written, None),
        "the kernels' order on the unit": ("xh3_model", by_task, reverse),
    }
    for name, (build, trace, written) in wrong_order.items():
        try:
            check(build, both, trace, written=written)
        except Failure as e:
            if "while [" in str(e):
                continue
            sys.exit("self-test: a trace with %s failed for another reason: %s" % (name, e))
        sys.exit("self-test: a trace with %s passed" % name)
    deferred = [event_driven(5, 100, [30]), event_driven(5, 20, [10, 12])]
    order = [(10, 1), (12, 1), (30, 0)]
    got = [(i, r, d) for i, r, d, _, _ in instances(deferred, False, written=order)]
    if got != [(1, 10, 30), (0, 30, 150), (1, 30, 50)]:
        sys.exit("self-test: a release deferred to the instant of a signal written there "
                 "does not come first: %s" % got)
    for name, order in {"a signal written at another time": [(10, 1), (13, 1), (30, 0)],
                        "a signal not written": [(10, 1), (30, 0)]}.items():
        try:
            instances(deferred, False, written=order)
        except Failure:
            continue
        sys.exit("self-test: %s passed" % name)
    try:
        check("hard_edf", both, by_task, written=sorted(reverse))
    except Failure:
        pass
    else:
        sys.exit("self-test: an order of the signals given for a kernel's build passed")
    # Whether a signal comes while the one before waits depends on the order written:
    # task 1 written first at 0 takes the server to 300, task 0's instance of 0 to 320,
    # and its signal at 100 waits for it, then that at 200 comes.
    late = [event_driven(5, 20, [0, 100, 200]), event_driven(5, 300, [0])]
    if coalesces(late, False) or \
            not coalesces(late, False, [(0, 1), (0, 0), (100, 0), (200, 0)]):
        sys.exit("self-test: coalesces() does not follow the order written")
    # A build that starts at 0 gets no phase, and keeps the pair of signals drawn about
    # the wraparound, the second within the workload of the first: the only sets where a
    # signal finds its task running or waiting for its deadline.
    rng = random.Random("xh3_edf-1")
    drawn = [nth_set("xh3_edf", 1, n, rng) for n in range(100)]
    if any(phase for _, phase in drawn):
        sys.exit("self-test: a set of a build of FROM_ZERO has a phase")
    if not any(b - a < t["workload"] for tasks, _ in drawn for t in tasks if t["kind"] == "E"
               for a, b in zip(t["signals"], t["signals"][1:])):
        sys.exit("self-test: no set of a build of FROM_ZERO has a signal within the "
                 "workload of the one before")
    print("self-test: %d faulty traces caught" %
          (len(wrong) + len(wrong_events) + len(wrong_speeds) + len(wrong_firm) +
           len(wrong_overruns) + len(wrong_u3) + len(wrong_one_speed) + len(wrong_order) +
           1))


# Sets beyond the 300 a run draws that once caught a fault no run of 300 did, checked by
# every run of their build: (build, seed, number). A mutant of the power-aware kernel
# that left EDF*'s arrival times unshifted in the ready queue at the wraparound broke a
# tie the wrong way in the first of them (tools/mutants.py at 2,000 sets); the second
# failed the kernel, and the fault was the reference's, which served a periodic release
# and a signal of the same instant in one pass of the handler (at 20,000), 2026-10-10.
KEPT = [("pa_dra", 1, 1200), ("pa_dra", 1, 19989)]
# The same for the sets that overrun. With #108's fix undone, each gave a task the
# fastest speed where the reference gives the middle one: under DRA after an instance of
# 195 ticks for a WCET of 26, and one of 528 for 54; under DR_OTE at the barriers. The
# 100 a run draws missed it (#119, 2026-12-03). Under DM_SLACK at the barriers, a release
# taken in OSEndTask found the ending task still ready and was skipped as an overrun; the
# four sets are the only ones of 1,000 where the order showed it (#136, 2026-12-03).
KEPT_OVERRUN = [("pa_dra", 1, 206), ("pa_dra", 1, 283), ("pa_drote", 1, 612),
                ("pa_dmslack", 1, 747), ("pa_dmslack", 1, 814), ("pa_dmslack", 1, 906),
                ("pa_dmslack", 1, 963)]


def nth_set(build, seed, n, rng=None):
    """Set n of build and seed, and the phase it starts at: rng, drawn n sets on already,
    or drawn on here."""
    if rng is None:
        rng = random.Random("%s-%d" % (build, seed))
        for _ in range(n):
            nth_set(build, seed, _, rng)
    if build in FIRM and rng.random() < 0.5:
        tasks = draw_firm(rng, build in DEADLINE_MONOTONIC)
    else:
        tasks = draw(rng, build in DEADLINE_MONOTONIC)
    # Half the sets cross the 2^30 wraparound of the kernel clock, at a point drawn
    # apart, so that the sets themselves stay those of the same seed.
    wrap = random.Random("%s-%d-%d-wrap" % (build, seed, n))
    phase = 0x40000000 - wrap.randint(1, DURATION) if wrap.random() < 0.5 else 0
    at = None
    if build in FROM_ZERO and phase:
        at, phase = 0x40000000 - phase, 0
    if all(t["kind"] in "PE" for t in tasks) and wrap.random() < 0.5:
        tasks = edge_signals(wrap, tasks, phase, build in DEADLINE_MONOTONIC, at)
    return tasks, phase


def unit_signals(build, seed, n, tasks):
    """For set n of a build of UNIT_ORDER: the set, and its signals as (time, task) in
    the order to write them. One time in two, the first signals of the first two
    event-driven tasks are brought to one instant, where the unit's order shows; signals
    of one instant are written in a drawn order. A signal that would then come while the
    one before waits (coalesces(), in the order written) undoes the move, and failing
    that the drawn order, for that of the tasks, which the set was drawn under. None for
    any other build."""
    if build not in UNIT_ORDER:
        return tasks, None
    dm = build in DEADLINE_MONOTONIC
    rng = random.Random("%s-%d-%d-order" % (build, seed, n))

    def drawn(tasks):
        written = [(s, rng.random(), i) for i, t in enumerate(tasks) if t["kind"] == "E"
                   for s in t["signals"]]
        return [(s, i) for s, _, i in sorted(written)]

    events = [i for i, t in enumerate(tasks) if t["kind"] == "E" and t["signals"]]
    if len(events) >= 2 and rng.random() < 0.5:
        a, b = (tasks[i] for i in events[:2])
        at = min(a["signals"][0], b["signals"][0])
        moved = list(tasks)
        for i in events[:2]:
            moved[i] = dict(tasks[i], signals=[at] + tasks[i]["signals"][1:])
        written = drawn(moved)
        if not coalesces(moved, dm, written) and \
                (not dm or response_times_hold(moved)):
            return moved, written
    written = drawn(tasks)
    if coalesces(tasks, dm, written):
        written = sorted((s, i) for i, t in enumerate(tasks) if t["kind"] == "E"
                         for s in t["signals"])
    return tasks, written


def nth_overrun(build, seed, n, rng=None):
    """Overrunning set n of build and seed, the phase it starts at, and whether the timer
    interrupt is taken at the kernel's barriers too: rng, drawn n sets on already, or
    drawn on here."""
    if rng is None:
        rng = random.Random("%s-%d-overrun" % (build, seed))
        for _ in range(n):
            draw_overrun(rng, build in DEADLINE_MONOTONIC, firm_too=build in FIRM)
    tasks = draw_overrun(rng, build in DEADLINE_MONOTONIC, firm_too=build in FIRM)
    wrap = random.Random("%s-%d-%d-overrun-wrap" % (build, seed, n))
    phase = 0x40000000 - wrap.randint(1, DURATION) if wrap.random() < 0.5 else 0
    # Half of them with the timer interrupt taken at the kernel's barriers too, where
    # test/host checks that the ready queue stays whole: a task lost from it looks, in an
    # overload, like one whose releases are skipped.
    barriers = wrap.random() < 0.5
    return tasks, phase, barriers


def main():
    args = sys.argv[1:]
    if args == ["--self-test"]:
        self_test()
        return
    builds = [args[0]] if args else BUILDS + UNIT_ORDER
    count = int(args[1]) if len(args) > 1 else 300
    seed = int(args[2]) if len(args) > 2 else 1
    failed = late = 0
    for build in builds:
        # A build at the STM32U3's operating points runs the sets of its twin at the
        # RP2040's, the kept ones among them (#142).
        drawn = speed_reference.base_of(build)
        rng = random.Random("%s-%d" % (drawn, seed))
        decisions = {"admitted": 0, "dropped": 0, "sure": 0, "fits": 0, "later": 0,
                     "demand": 0, "demand_unsafe": 0, "demand_short": 0, "demand_refuses": 0,
                     "examined": 0, "examined_sum": 0}
        kept = [(k_seed, k_n) for k_build, k_seed, k_n in KEPT
                if k_build == drawn and (k_seed != seed or k_n >= count)]
        together = 0                              # sets with two signals at one instant
        for n in range(count + len(kept)):
            set_seed, set_n = (seed, n) if n < count else kept[n - count]
            tasks, phase = nth_set(drawn, set_seed, set_n, rng if n < count else None)
            tasks, written = unit_signals(build, set_seed, set_n, tasks)
            together += written is not None and \
                len(written) != len({s for s, _ in written})
            try:
                check(build, tasks, run(build, tasks, phase, written=written), phase=phase,
                      decisions=decisions, written=written)
                if any(t["kind"] == "F" for t in tasks):
                    # Each instance takes from 1 tick to its WCET, drawn apart: an end
                    # earlier than the one before moves the instant optional ones are
                    # decided at, which a time per task kept the same.
                    light = random.Random("%s-%d-%d" % (drawn, set_seed, set_n))
                    tasks = [dict(t, each=[light.randint(1, t["wcet"])
                                           for _ in range(DURATION // t["period"] + 1)])
                             for t in tasks]
                    check(build, tasks, run(build, tasks, phase, written=written),
                          phase=phase, decisions=decisions, written=written)
            except (Failure, subprocess.TimeoutExpired) as e:
                failed += isinstance(e, Failure)
                late += not isinstance(e, Failure)
                print("%s, set %d of seed %d %s, phase %d: %s" %
                      (build, set_n, set_seed, tasks, phase, e))
                break
        else:
            overrunning, skips, speeds_checked = count // 3, 0, 0
            orng = random.Random("%s-%d-overrun" % (drawn, seed))
            kept_overrun = [(k_seed, k_n) for k_build, k_seed, k_n in KEPT_OVERRUN
                            if k_build == drawn and (k_seed != seed or k_n >= overrunning)]
            for n in range(overrunning + len(kept_overrun)):
                set_seed, set_n = (seed, n) if n < overrunning else \
                    kept_overrun[n - overrunning]
                tasks, phase, barriers = nth_overrun(drawn, set_seed, set_n,
                                                     orng if n < overrunning else None)
                if build in FROM_ZERO:
                    phase = 0
                # The unit has no barrier of a kernel to take an interrupt at; these
                # sets hold no signal, so the order written is empty.
                barriers = barriers and build not in UNIT_ORDER
                written = [] if build in UNIT_ORDER else None
                try:
                    trace = run(build, tasks, phase, overruns=True, barriers=barriers,
                                written=written)
                    skips += sum(1 for line in trace.splitlines() if line.startswith("O "))
                    speeds = build.startswith("pa_")
                    check(build, tasks, trace, speeds=speeds, phase=phase, overruns=True,
                          written=written)
                    speeds_checked += speeds
                except (Failure, subprocess.TimeoutExpired) as e:
                    failed += isinstance(e, Failure)
                    late += not isinstance(e, Failure)
                    print("%s, overrunning set %d of seed %d %s, phase %d%s: %s" %
                          (build, set_n, set_seed, tasks, phase,
                           ", at the barriers" if barriers else "", e))
                    break
            else:
                print("%s: %d task sets, every trace holds" % (build, count) +
                      (", and %d kept" % len(kept) if kept else "") +
                      "; %d sets that overrun" % overrunning +
                      (", and %d kept" % len(kept_overrun) if kept_overrun else "") +
                      ", %d releases skipped" % skips +
                      (", %d sets with signals at one instant" % together
                       if build in UNIT_ORDER else "") +
                      (", the speeds checked in %d" % speeds_checked
                       if build.startswith("pa_") else ""))
            if not failed and not late and decisions["admitted"] + decisions["dropped"]:
                print("  optional instances: %(admitted)d admitted, %(dropped)d dropped (%(sure)d "
                      "checked), of which %(fits)d could have run, every instance taking its WCET "
                      "and keeping its deadline, "
                      "and %(later)d the admission test would admit later" % decisions)
                if build not in DEADLINE_MONOTONIC:
                    print("  demand test (prototype): admits %(demand)d of the drops, %(demand_unsafe)d "
                          "of them unsafe, %(demand_short)d safe ones not; refuses %(demand_refuses)d "
                          "admitted; at most %(examined)d instances walked, %(examined_sum)d in all" % decisions)
    sys.exit(1 if failed else LATE if late else 0)


if __name__ == "__main__":
    main()
