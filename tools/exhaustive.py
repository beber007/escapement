#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""Every small task set within bounds, run by the kernels on the host and checked as
tools/differential.py checks its random ones (#19).

A random draw rarely makes two instants coincide: a release and a signal at the same
tick, two deadlines equal, the 2^30 wraparound of the kernel clock next to a release.
On 2026-10-10, 300 random sets a build missed two faults that the sets kept in
differential.py (KEPT) caught (docs/method.md): EDF*'s release times left unshifted in
the ready queue at the wraparound, which broke a tie between equal deadlines the wrong
way; and the reference's, which lost an excess of DRA's server where a periodic release
and a signal came at one instant. Since #116 that order no longer counts; the kernel's
fault the second stands for is #116's, the same excess lost at a signal, which the
random sets do catch. Each of the two shows on two tasks, one periodic and one
event-driven, small enough that every such pair within these bounds is run:

- the periodic task of period 2 to PERIOD, deadline 1 to its period, WCET 1 to its
  deadline, each instance taking its WCET, so that only the event-driven task leaves
  slack;
- the event-driven task of workload 2 to WORKLOAD, taking 1, signalled once, at an
  instant from 0 to twice the period less one;
- the pair schedulable by density, so that each deadline must hold;
- run from 0, and across the wraparound at each periodic release after 0 up to the
  signal, at the tick before it and at the tick after, at the first tick, and at the
  signal (test/host takes a phase below 2^30, so not at 0 itself).

The run lasts until the later of the event's deadline and the deadline of the periodic
instance released two periods after the one under way at the signal. Each trace is
checked by differential.check(), the speeds of the power-aware builds against
tools/speed_reference.py included. With --mutants, each fault is put back in a copy of
the kernel, and the sets must catch it: with periods up to 8 they caught neither, up to
9 the first, up to 10 both (2026-12-10), which sets PERIOD.

  python3 tools/exhaustive.py                  the builds BUILDS, every set
  python3 tools/exhaustive.py pa_dra hard_edf  the builds named
  python3 tools/exhaustive.py --all            every EDF build of differential.py
  python3 tools/exhaustive.py --count          the sets, without running them
  python3 tools/exhaustive.py --mutants        each fault caught (pa_dra, pa_drote)
  BUILD=build-O2 python3 tools/exhaustive.py   the binaries of another build of test/host
  JOBS=4 python3 tools/exhaustive.py           runs in parallel (default: the CPUs)
"""

import importlib.util
import multiprocessing
import os
import shutil
import subprocess
import sys
import tempfile

_spec = importlib.util.spec_from_file_location(
    "differential", os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                 "differential.py"))
differential = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(differential)

PERIOD = 10
WORKLOAD = 4
WRAP = 0x40000000
# The builds of the CI: DRA and DR_OTE, whose speeds rest on the simulation the two
# faults upset, and EDF*, which breaks ties by release. --all runs every build of
# differential.py that schedules by EDF or EDF*: the sets have an event-driven task, whose
# deadline the deadline-monotonic builds would read otherwise.
BUILDS = ["pa_edfstar", "pa_dra", "pa_drote"]
ALL = [b for b in differential.BUILDS if b not in differential.DEADLINE_MONOTONIC]

# The two faults, as text replaced in Escapement/EscapementHardPA.c: EDF*'s release
# times left unshifted in the ready queue; the update of DRA's simulation made after
# the server's deadline moves at a signal, as before #116.
MUTANTS = [
    ("EDF*'s release times unshifted in the ready queue at the wraparound",
     """           arrival->NextDeadline -= ShiftTimeLimit;
        #if SCHEDULER_REAL_TIME_MODE == EARLIEST_DEADLINE_FIRST_STAR
           arrival->CurrentArrivalTimeLow -= ShiftTimeLimit;
        #endif
     }""",
     """           arrival->NextDeadline -= ShiftTimeLimit;
     }"""),
    ("DRA's excess lost at a signal, the simulation updated after the deadline (#116)",
     """                 ** counted up to the deadline it had (#116). */
                 DRASimUpdateElapseTime(currentTime);
              #endif""",
     """                 ** counted up to the deadline it had (#116). */
              #endif"""),
]
MUTANT_SITE = """              ReadyQueueInsert((TCB *)etcb);
              #if POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE
                 etcb->CompletionTime = etcb->WCET;"""
MUTANT_MOVED = """              ReadyQueueInsert((TCB *)etcb);
              #if POWER_MANAGEMENT == DRA || POWER_MANAGEMENT == DR_OTE
                 DRASimUpdateElapseTime(currentTime);
                 etcb->CompletionTime = etcb->WCET;"""
MUTANT_BUILDS = ["pa_dra", "pa_drote"]


def wraps(period, signal):
    """The instants, from the start of the run, at which the wraparound falls: at each
    periodic release up to the signal, the tick before it and the tick after, and at the
    signal."""
    at = set()
    for r in range(0, signal + 1, period):
        at.update((r - 1, r, r + 1))
    at.add(signal)
    return sorted(t for t in at if t >= 1)


def task_sets():
    """Every set within the bounds: (tasks, phase, duration), the longest periods
    first, where the faults show."""
    for p in range(PERIOD, 1, -1):
        for d in range(1, p + 1):
            for c in range(1, d + 1):
                for w in range(2, WORKLOAD + 1):
                    if c * w + d > d * w:                 # c/d + 1/w > 1
                        continue
                    for s in range(0, 2 * p):
                        tasks = [differential.periodic(c, p, d, c),
                                 differential.event_driven(1, w, [s])]
                        duration = max(s + w, (s // p + 2) * p + d)
                        yield tasks, 0, duration
                        for t in wraps(p, s):
                            yield tasks, WRAP - t, duration


def check_one(job):
    """None if the set holds; else (its index, whether the trace was wrong, the
    message): a wrong trace, or anything else, a time-out, a binary missing or a crash of
    the script, which fails a run but proves no fault caught."""
    index, build, binaries, tasks, phase, duration = job
    if binaries:
        os.environ["BUILD"] = binaries
    try:
        trace = differential.run(build, tasks, phase, duration=duration)
        differential.check(build, tasks, trace, phase=phase, duration=duration)
        return None
    except differential.Failure as e:
        caught, said = True, e
    except Exception as e:
        caught, said = False, e
    return index, caught, "%s, %s, phase %d, %d ticks: %s" % (build, tasks, phase,
                                                              duration, said)


def run_build(build, sets, binaries=None, first=False):
    """The sets that fail on build; with first, only the first one found, the workers
    stopped there."""
    jobs = int(os.environ.get("JOBS", os.cpu_count() or 1))
    work = [(i, build, binaries, t, ph, du) for i, (t, ph, du) in enumerate(sets)]
    bad = []
    with multiprocessing.Pool(jobs) as pool:        # leaving it stops the workers
        for r in pool.imap_unordered(check_one, work, chunksize=16):
            if r:
                bad.append(r)
                if first and r[1]:
                    break
    return sorted(bad)


def mutants(sets):
    """Each fault put back in a copy of the kernel and of test/host: the sets must fail
    on each build of MUTANT_BUILDS, with a wrong trace, and the set that fails it must
    hold on the kernel as it is, the binaries of test/host's BUILD."""
    env = {k: v for k, v in os.environ.items() if k not in ("BUILD", "OPT", "SANITIZE")}
    failed = 0
    for name, old, new in MUTANTS:
        with tempfile.TemporaryDirectory() as tmp:
            for part in ("Escapement", os.path.join("test", "host")):
                shutil.copytree(os.path.join(differential.ROOT, part),
                                os.path.join(tmp, part),
                                ignore=shutil.ignore_patterns("build*"))
            kernel = os.path.join(tmp, "Escapement", "EscapementHardPA.c")
            with open(kernel, encoding="utf-8") as f:
                code = f.read()
            if code.count(old) != 1 or (new.endswith("#endif") and
                                        code.count(MUTANT_SITE) != 1):
                print("mutant not applied, the kernel changed: %s" % name)
                failed += 1
                continue
            code = code.replace(old, new)
            if new.endswith("#endif"):
                code = code.replace(MUTANT_SITE, MUTANT_MOVED)
            with open(kernel, "w", encoding="utf-8") as f:
                f.write(code)
            binaries = os.path.join(tmp, "test", "host", "build")
            for build in MUTANT_BUILDS:
                host = os.path.join(tmp, "test", "host")
                made = subprocess.run(["make", "-s", "-C", host, "BUILD=build",
                                       "build/test_scheduler_" + build],
                                      capture_output=True, text=True, env=env)
                if made.returncode != 0:
                    said = (made.stdout + made.stderr).strip().splitlines() or [""]
                    print("%s: the mutant does not build: %s" % (build, said[-1]))
                    failed += 1
                    continue
                found = run_build(build, sets, binaries, first=True)
                bad = [b for b in found if b[1]]
                if not bad:
                    print("%s, %s: NOT caught%s" % (build, name, "; the runs failed: " +
                                                     found[0][2][:200] if found else ""))
                    failed += 1
                    continue
                index, _, said = bad[0]
                control = check_one((index, build, None) + sets[index])
                if control:
                    how = "fails too" if control[1] else "does not run"
                    print("%s, %s: the set that fails it %s on the kernel as it is "
                          "(test/host built?): %s" % (build, name, how, control[2][:200]))
                    failed += 1
                else:
                    print("%s, %s: caught, %s" % (build, name, said[:200]))
                sys.stdout.flush()
    return failed


def main():
    args = sys.argv[1:]
    if any(a.startswith("-") for a in args) and (len(args) != 1 or args[0] not in
                                                 ("--count", "--all", "--mutants")):
        sys.exit(__doc__)
    unknown = [a for a in args if not a.startswith("-") and a not in ALL]
    if unknown:
        sys.exit("not an EDF build of differential.py: %s" % ", ".join(unknown))
    sets = list(task_sets())
    if args == ["--count"]:
        print("%d task sets a build" % len(sets))
        return
    failed = 0
    if args == ["--mutants"]:
        failed = mutants(sets)
    else:
        for build in ALL if args == ["--all"] else args or BUILDS:
            bad = run_build(build, sets)
            if bad:
                failed += 1
                print("%s: %d of %d task sets fail; the first: %s" %
                      (build, len(bad), len(sets), bad[0][2]))
            else:
                print("%s: %d task sets, every trace holds" % (build, len(sets)))
            sys.stdout.flush()
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
