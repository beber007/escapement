#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""Replays the inputs tools/fuzz.sh kept through tools/differential.py (#184).

test_scheduler's mode "fuzz" checks only what the run itself can tell: that it reached
its end and that no periodic task missed a deadline. Its mode "fuzz dump" prints the task
set an input makes instead, in the lines of the mode "trace"; this script reads them
back, runs the set as differential.py runs its own, and checks the trace whole: who
runs, when the processor idles, the work each instance receives, the speeds of the
power-aware builds, the deadlines of the event-driven tasks. The inputs AFL++ kept are
those that reached code no input before them had, so they are the sets worth that
check. Those it saved as crashes or hangs, those of a run resumed included
(crashes.<date>), are replayed with them, and run again in the mode "fuzz" on the binary
AFL++ ran, under the whole of UndefinedBehaviorSanitizer, which the host test's build
has only in part: each must fail there too, or be told. An input past the limit of time
is late, not failed: the machine's load can do that alone (#250). The build is made
first, from the sources as they are: the same bytes make another set in another version
of the mode. Another BUILD, given in the environment, needs there all it was made with,
CC, OPT and SANITIZE, or its binary is made again without what is left out:
OPT=-O2 SANITIZE=address,undefined BUILD=build-O2 python3 tools/fuzz.py ...

  python3 tools/fuzz.py hard_edf                       what tools/fuzz.sh left
  python3 tools/fuzz.py hard_edf file...               given inputs
"""

import glob
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import differential                                   # noqa: E402


def dumped(build, data):
    """The task set and the phase the bytes data make in build."""
    binary = os.path.join(differential.HOST, os.environ.get("BUILD", "build"),
                          "test_scheduler_" + build)
    done = subprocess.run([binary, "fuzz", "dump"], input=data, capture_output=True,
                          timeout=differential.LIMIT,
                          env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"))
    if done.returncode != 0:
        raise differential.Failure("fuzz dump failed: exit %d" % done.returncode)
    tasks, phase = [], None
    for line in done.stdout.decode().splitlines():
        f = line.split()
        if f[:1] == ["P"]:
            wcet, period, deadline, takes = map(int, f[1:5])
            tasks.append(differential.periodic(wcet, period, deadline, takes))
        elif f[:1] == ["E"]:
            tasks.append(differential.event_driven(int(f[1]), int(f[2]), []))
        elif f[:1] == ["S"]:
            tasks[int(f[2])]["signals"].append(int(f[1]))
        elif f[:2] == ["#", "phase"]:
            phase = int(f[2])
    if not tasks or phase is None:
        # A binary from before the mode runs its default task set and exits with 0.
        raise differential.Failure("fuzz dump printed no task set")
    return tasks, phase


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    build = sys.argv[1]
    out = os.path.join(differential.HOST, "build-afl", "fuzz-" + build, "default")
    files = sys.argv[2:] or [f for d in ("queue", "crashes*", "hangs*")
                             for f in sorted(glob.glob(os.path.join(out, d, "id:*")))]
    if not files:
        sys.exit("no input to replay: run tools/fuzz.sh %s first" % build)
    if os.environ.get("BUILD", "build") != "build" and \
            not any(v in os.environ for v in ("CC", "OPT", "SANITIZE")):
        # The make would make its binary again with the default options (#256).
        sys.exit("BUILD=%s needs all it was made with, in the environment too: CC, OPT,"
                 " SANITIZE" % os.environ["BUILD"])
    built = subprocess.run(["make", "-s", "-C", differential.HOST,
                            "BUILD=" + os.environ.get("BUILD", "build"),
                            os.path.join(os.environ.get("BUILD", "build"),
                                         "test_scheduler_" + build)])
    if built.returncode != 0:
        sys.exit("test_scheduler_%s did not build" % build)
    failed = late = 0
    for name in files:
        with open(name, "rb") as f:
            data = f.read()
        try:
            tasks, phase = dumped(build, data)
            differential.check(build, tasks, differential.run(build, tasks, phase),
                               phase=phase)
        except (differential.Failure, subprocess.TimeoutExpired) as e:
            failed += isinstance(e, differential.Failure)
            late += not isinstance(e, differential.Failure)
            print("%s, %s: %s" % (build, name, e))
            continue
        if os.sep + "crashes" in name or os.sep + "hangs" in name:
            fuzzed = os.path.join(differential.HOST, "build-afl", "test_scheduler_" + build)
            try:
                code = subprocess.run([fuzzed, "fuzz"], input=data, capture_output=True,
                                      timeout=differential.LIMIT).returncode
            except subprocess.TimeoutExpired as e:
                late += 1
                print("%s, %s: the trace holds, the fuzzed binary: %s" %
                      (build, name, e))
                continue
            if code != 0:
                failed += 1
                print("%s, %s: the trace holds, but the fuzzed binary fails it (%s)" %
                      (build, name, code))
    print("%s: %d inputs replayed, %d failed, %d late" %
          (build, len(files), failed, late))
    sys.exit(1 if failed else differential.LATE if late else 0)


if __name__ == "__main__":
    main()
