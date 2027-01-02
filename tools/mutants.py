#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""Mutation testing of a kernel: small faults made in its source, one at a time, and the
host test and tools/differential.py run on each.

Coverage says which lines run; a mutant says whether a test notices when one of them is
wrong. Each mutant changes one place of the kernel's code, outside comments and the
preprocessor's lines:

  ror   a comparison: < and <=, > and >=, == and !=, each for the other
  aor   + and -, += and -=
  lcr   && and ||
  cst   a literal 0 and 1, each for the other
  sdl   a statement of one line left out: an assignment, or a call whose result is
        not used

It is compiled into a directory of its own and run with the builds of its kernel
(test/host, make run BUILDS=... IPC=... UNIT= XH3=; the kernel on Xh3edf, xh3, with
make run BUILDS= IPC=xh3 UNIT= and its XH3), then with tools/differential.py on the same
builds. A mutant is killed when a test fails or stops, survives when every test
passes, and is invalid when it does not compile; the score is the share killed of the
valid. It is late when a step, or a trace of tools/differential.py, went past its limit
of time, which the machine's load can do alone: the test's watchdog is there for a
kernel that loops (test/host/watchdog.h). Late says nothing of the tests: left out of
the score, it runs again when the run is started again. A survivor is a behaviour no
test checks, or a mutant that changes nothing (an equivalent one): each is to be read.

A mutant read and shown equivalent is declared in test/host/equivalent-mutants.jsonl,
with its reason, and found by what it changes, not by its number. It still runs: one
declared equivalent and killed is reported, the declaration being wrong, and one no
longer in the source too. The score is then given twice, of all the valid mutants and of
those not declared equivalent.

  python3 tools/mutants.py hard                 every mutant of EscapementHard.c
  python3 tools/mutants.py soft --jobs 2        two at a time, each nice'd
  python3 tools/mutants.py hard --list          the mutants only, none run
  python3 tools/mutants.py hard --only 120-180  the mutants of those lines
  python3 tools/mutants.py xh3                  the kernel on Xh3edf
  python3 tools/mutants.py hard --survivors R.jsonl   those that survived a run, or were
                                                late in it, again
  python3 tools/mutants.py pa --sets 300        differential.py on 300 task sets a build,
                                                as the CI runs it, not 100
  python3 tools/mutants.py pa --score R.jsonl   the score of a run made before, none run
  python3 tools/mutants.py --self-test          the verdicts, and which mutants
                                                --survivors runs again

Results go to test/host/build-mutants/<kernel>.jsonl as they come, a line for each
mutant run. A run started again skips those already there, but the late ones: such a
mutant then has two lines, and the last counts.
"""

import argparse
import concurrent.futures
import json
import os
import re
import shutil
import signal
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import differential                                   # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
HOST = os.path.join(ROOT, "test", "host")
WORK = os.path.join(HOST, "build-mutants")
EQUIVALENTS = os.path.join(HOST, "equivalent-mutants.jsonl")
KERNELS = {
    "hard": ("EscapementHard.c", "HARD", ["hard_edf", "hard_dm", "hard_edf_wcet",
                                          "hard_dm_wcet", "hard_edf_live",
                                          "hard_edf_live_wcet"]),
    "soft": ("EscapementSoft.c", "SOFT", ["soft_edf", "soft_dm", "soft_edf_wcet",
                                          "soft_dm_wcet"]),
    "pa": ("EscapementHardPA.c", "PA", ["pa_edf", "pa_dm", "pa_edfstar", "pa_dra",
                                        "pa_drote", "pa_dmslack", "pa_edf_u3",
                                        "pa_dm_u3", "pa_edfstar_u3", "pa_dra_u3",
                                        "pa_drote_u3", "pa_dmslack_u3"]),
    "xh3": ("EscapementHardXh3edf.c", "XH3EDF",
            ["xh3_edf", "xh3_dm", "xh3_firm", "xh3_firm_dm"]),
}
# The kernel on Xh3edf has no test_scheduler: its host tests are test_xh3kernel, in the
# builds XH3 of test/host/Makefile, its pool of live tasks among them, test_ipc_xh3, and
# its builds of differential.py, xh3_edf, xh3_dm and, (m,k)-firm, xh3_firm and
# xh3_firm_dm.
XH3 = ["xh3kernel", "xh3kernel_few", "xh3kernel_more", "xh3kernel_live",
       "xh3kernel_budget", "xh3kernel_user", "xh3kernel_lead", "xh3kernel_dm",
       "xh3kernel_firm", "xh3kernel_firm_dm", "xh3kernel_firm_margin"]
LIMIT = 600            # seconds gone by each step of a mutant may take, its build one
AGAIN = ("survived", "late")   # the verdicts --survivors runs again

OPERATORS = [
    ("ror", r"(?<![<>=!-])<=(?!=)", "<"),
    ("ror", r"(?<![<>=!-])<(?![<=])", "<="),
    ("ror", r"(?<![<>=!-])>=(?!=)", ">"),
    ("ror", r"(?<![<>=!-])>(?![>=])", ">="),
    ("ror", r"==", "!="),
    ("ror", r"!=", "=="),
    ("aor", r"(?<=\s)\+(?=\s)", "-"),
    ("aor", r"(?<=\s)-(?=\s)", "+"),
    ("aor", r"\+=", "-="),
    ("aor", r"-=", "+="),
    ("lcr", r"&&", "||"),
    ("lcr", r"\|\|", "&&"),
    ("cst", r"(?<![\w.])0(?![\w.])", "1"),
    ("cst", r"(?<![\w.])1(?![\w.])", "0"),
]
# A statement of one line that may be left out: an assignment or a bare call inside a
# function, indented, not a declaration, a return, a jump or a part of a larger statement.
STATEMENT = re.compile(r"^\s+(?!return\b|break\b|continue\b|goto\b|else\b|if\b|while\b|"
                       r"for\b|do\b|case\b|default\b|typedef\b|static\b|const\b|"
                       r"volatile\b|struct\b|union\b|enum\b|unsigned\b|signed\b|"
                       r"(?:[A-Z][A-Z0-9_]*|INT\d+|UINT\d+|UINTPTR|BOOL|TCB|ETCB|"
                       r"void|char|int|long|short)\s+\**\w|\w+\s*\(\s*\*)"
                       r"[\w\[\]().>*&-]+\s*(?:[-+*/%&|^]?=|\()[^;{}]*;\s*$")


def code_spans(lines):
    """For each line, the part that is code: comments and string literals blanked out,
    preprocessor lines empty."""
    out, in_comment = [], False
    for line in lines:
        code, i = [], 0
        if not in_comment and line.lstrip().startswith("#"):
            out.append("")
            continue
        while i < len(line):
            if in_comment:
                end = line.find("*/", i)
                if end < 0:
                    code.append(" " * (len(line) - i))
                    i = len(line)
                else:
                    code.append(" " * (end + 2 - i))
                    i, in_comment = end + 2, False
            elif line.startswith("/*", i):
                in_comment = True
            elif line.startswith("//", i):
                code.append(" " * (len(line) - i))
                i = len(line)
            elif line[i] in "\"'":
                q, j = line[i], i + 1
                while j < len(line) and line[j] != q:
                    j += 2 if line[j] == "\\" else 1
                code.append(" " * (j + 1 - i))
                i = j + 1
            else:
                code.append(line[i])
                i += 1
        out.append("".join(code))
    return out


def compiled_lines(kernel):
    """The lines of the kernel's source that some build of test/host compiles, read from
    the preprocessor's line markers with the flags of each build (test/host/Makefile).
    A mutant elsewhere, in code for a target or a variant the host does not build, can
    change nothing the host test runs."""
    source, _, builds = KERNELS[kernel]
    with open(os.path.join(HOST, "Makefile"), encoding="utf-8") as f:
        flags = dict(re.findall(r"^FLAGS_(\w+)\s*=\s*(.*)$", f.read(), re.M))
    # A build's flags may name another's, as the *_wcet builds do: make expands them.
    for name, value in flags.items():
        flags[name] = re.sub(r"\$\(FLAGS_(\w+)\)", lambda m: flags[m.group(1)], value)
    path = os.path.join(ROOT, "Escapement", source)
    lines = set()
    # The kernel on Xh3edf's pool, budgets and user mode are compiled in
    # test_xh3kernel_user, what replaces the last two in test_xh3kernel_live, and the
    # early release in test_xh3kernel_lead.
    more = ["xh3kernel_live", "xh3kernel_budget", "xh3kernel_user",
            "xh3kernel_lead"] if kernel == "xh3" else []
    for build in builds + more:
        out = subprocess.run(["cc", "-E", "-I" + HOST, "-I" + os.path.join(ROOT, "Escapement"),
                              "-DCompilerBarrier()=HostCompilerBarrier()"] +
                             flags[build].split() + [path],
                             capture_output=True, text=True, errors="replace", check=True).stdout
        current, number = None, 0
        for line in out.split("\n"):
            marker = re.match(r'^# (\d+) "([^"]*)"', line)
            if marker:
                number, current = int(marker.group(1)), marker.group(2)
                continue
            if current and os.path.basename(current) == source and line.strip():
                lines.add(number)
            number += 1
    # The body of a macro is expanded where it is used, and the markers give that line:
    # its own lines are taken as compiled.
    with open(path, encoding="utf-8") as f:
        text = f.read().split("\n")
    continued = False
    for number, line in enumerate(text, 1):
        if continued:
            lines.add(number)
        continued = (continued or line.lstrip().startswith("#define")) and line.endswith("\\")
    return lines


def keyed(triples):
    """Each mutant's key, what it changes, from (op, original, mutated) in the order of
    the source: the operator, the line before and after, and its rank among those alike."""
    seen = {}
    for op, original, mutated in triples:
        key = (op, original.strip(), mutated.strip())
        seen[key] = seen.get(key, 0) + 1
        yield key + (seen[key],)


def equivalents(kernel):
    """The mutants of kernel declared equivalent: key -> reason."""
    declared = {}
    if os.path.exists(EQUIVALENTS):
        with open(EQUIVALENTS, encoding="utf-8") as f:
            for line in f:
                if line.strip():
                    e = json.loads(line)
                    if e["kernel"] == kernel:
                        declared[(e["op"], e["original"].strip(), e["mutated"].strip(),
                                  e.get("rank", 1))] = e["reason"]
    return declared


def mutants(path):
    """Every mutant of the source: (id, line, operator, original, mutated line)."""
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    found = []
    for number, code in enumerate(code_spans(lines), 1):
        if not code.strip():
            continue
        line = lines[number - 1]
        for name, pattern, replacement in OPERATORS:
            for m in re.finditer(pattern, code):
                mutated = line[:m.start()] + replacement + line[m.end():]
                found.append((name, number, line, mutated))
        if STATEMENT.match(code):
            indent = line[:len(line) - len(line.lstrip())]
            found.append(("sdl", number, line, indent + ";  /* mutant: statement left out */"))
    return [(k, *m) for k, m in enumerate(found)]


def run(args, **kwargs):
    """subprocess.run in a process group of its own, the whole group killed on the timeout:
    killing make alone left the test it ran spinning, orphaned, long after the campaign."""
    timeout = kwargs.pop("timeout")
    with subprocess.Popen(args, start_new_session=True, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, **kwargs) as proc:
        try:
            out, err = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            proc.communicate()
            raise
    return subprocess.CompletedProcess(args, proc.returncode, out, err)


def run_mutant(kernel, mutant, sets=100):
    """Builds and tests one mutant; returns its record."""
    ident, op, number, original, mutated = mutant
    source, variable, builds = KERNELS[kernel]
    work = os.path.join(WORK, "%s-%d" % (kernel, ident))
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    with open(os.path.join(ROOT, "Escapement", source), encoding="utf-8") as f:
        lines = f.read().split("\n")
    lines[number - 1] = mutated
    with open(os.path.join(work, source), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    record = {"id": ident, "op": op, "line": number, "original": original.strip(),
              "mutated": mutated.strip()}
    build = os.path.relpath(os.path.join(work, "build"), HOST)
    make = ["nice", "-n", "10", "make", "-s", "-C", HOST, "BUILD=" + build,
            "%s=%s" % (variable, os.path.join(work, source))]
    if kernel == "xh3":
        targets = ["%s/test_%s" % (build, b) for b in XH3] + ["%s/test_ipc_xh3" % build]
        tests = ["BUILDS=", "IPC=xh3", "XH3=" + " ".join(XH3)]
    else:
        targets = ["%s/test_scheduler_%s" % (build, b) for b in builds] + \
                  ["%s/test_ipc_%s" % (build, kernel)]
        tests = ["BUILDS=" + " ".join(builds), "IPC=" + kernel, "XH3="]
    try:
        if run(make + targets, timeout=LIMIT).returncode:
            record["verdict"] = "invalid"
            return record
        # A mutant may print memory as it is, the host's 0xA5 among it: decoded with
        # replacement, rather than stop the run on the first byte that is not UTF-8.
        # UNIT empty: the models of hardware test/host runs alone link no kernel.
        test = run(make + ["run", "UNIT="] + tests, text=True, errors="replace",
                   timeout=LIMIT)
        if test.returncode:
            failed = [l for l in test.stdout.splitlines() if "FAILED" in l]
            record["verdict"], record["by"] = "killed", (failed or ["host test"])[0].strip()
            return record
        env = dict(os.environ, BUILD=build)
        for b in builds:
            diff = run(["nice", "-n", "10", sys.executable,
                        os.path.join(ROOT, "tools", "differential.py"), b, str(sets)],
                       text=True, errors="replace", timeout=LIMIT, env=env)
            if diff.returncode == differential.LATE:
                record["verdict"], record["by"] = "late", "differential"
                return record
            if diff.returncode:
                record["verdict"] = "killed"
                record["by"] = "differential: " + diff.stdout.strip().splitlines()[-1][:160]
                return record
        record["verdict"] = "survived"
    except subprocess.TimeoutExpired:
        record["verdict"], record["by"] = "late", "a step past %d s" % LIMIT
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return record


def read_records(lines):
    """The records of a results file, by number, the last of each mutant: one that was
    late, then run again, has two."""
    records = {r["id"]: r for r in (json.loads(l) for l in lines if l.strip())}
    return sorted(records.values(), key=lambda r: r["id"])


def to_run_again(before, todo):
    """The mutants of todo that survived the run of the records before, or were late."""
    # A mutant is found again by what it changes, not by its number: a source changed
    # since numbers its mutants anew, and the numbers of the run before then named other
    # mutants (2026-10-06). Mutants that change the same line alike are told apart by
    # their rank among them.
    #
    # A record whose number still names the same mutant of this source is that mutant:
    # a file of part of the mutants, as -again.jsonl is, ranks mutants alike among its
    # part alone, and took the first of two alike for the second (2026-10-10).
    current = {m[0]: m for m in todo}
    same = {r["id"] for r in before if r["id"] in current and
            (current[r["id"]][1], current[r["id"]][3].strip(),
             current[r["id"]][4].strip()) == (r["op"], r["original"].strip(),
                                              r["mutated"].strip())}
    again = {k for k, r in zip(keyed((r["op"], r["original"], r["mutated"])
                                     for r in before), before)
             if r["verdict"] in AGAIN and r["id"] not in same}
    survived = {r["id"] for r in before if r["verdict"] in AGAIN and r["id"] in same}
    return [m for k, m in zip(keyed((m[1], m[3], m[4]) for m in todo), todo)
            if m[0] in survived or (m[0] not in same and k in again)]


def verdicts():
    """What run_mutant says of a step past its limit and of the statuses of the test and
    of differential.py, none of them run: the cases it gets wrong (#250)."""
    global run
    late = subprocess.TimeoutExpired("a step", LIMIT)
    cases = (("the build late", late, 0, 0, "late"),
             ("the build failed", 2, 0, 0, "invalid"),
             ("the host test late", 0, late, 0, "late"),
             ("the host test failed", 0, 2, 0, "killed"),
             ("differential.py late", 0, 0, late, "late"),
             ("a trace late", 0, 0, differential.LATE, "late"),
             ("a trace failed", 0, 0, 1, "killed"),
             ("every step passed", 0, 0, 0, "survived"))
    wrong, kept = [], run
    try:
        for name, build, test, diff, expected in cases:
            def run(args, **_):
                said = diff if sys.executable in args else \
                    test if "run" in args else build
                if isinstance(said, Exception):
                    raise said
                return subprocess.CompletedProcess(args, said, "a line\n", "")
            got = run_mutant("hard", (-1, "cst", 1, "", ""))["verdict"]
            if got != expected:
                wrong.append("%s: %s, not %s" % (name, got, expected))
    finally:
        run = kept
    return len(cases), wrong


def self_test():
    """The verdict on a mutant; and those --survivors runs again, from files made
    here."""
    def mutant(ident, original="a = 1;"):
        return (ident, "cst", 10 * ident, original, original.replace("1", "0"))

    def line(m, verdict):
        return json.dumps({"id": m[0], "op": m[1], "line": m[2], "original": m[3],
                           "mutated": m[4], "verdict": verdict})

    one, two, three = mutant(1), mutant(2), mutant(3, "b = 1;")
    moved = [mutant(5), mutant(6), mutant(7, "b = 1;")]    # numbered anew
    cases = (
        ("the survivors and the late, no other",
         [line(one, "survived"), line(two, "killed"), line(three, "late")],
         [one, two, three], [1, 3]),
        ("late, then killed", [line(one, "late"), line(one, "killed")], [one], []),
        ("late, then survived", [line(one, "late"), line(one, "survived")], [one], [1]),
        ("numbered anew", [line(one, "killed"), line(two, "survived")], moved, [6]),
        ("numbered anew, the first of two alike late, then killed",
         [line(one, "late"), line(two, "survived"), line(one, "killed")], moved, [6]),
    )
    failed = 0
    for name, lines, todo, expected in cases:
        got = [m[0] for m in to_run_again(read_records(lines), todo)]
        if got != expected:
            failed += 1
            print("self-test: %s: runs %s again, not %s" % (name, got, expected))
    tried, wrong = verdicts()
    for said in wrong:
        print("self-test: " + said)
    failed += len(wrong)
    print("self-test: %d cases, %d failed" % (len(cases) + tried, failed))
    sys.exit(1 if failed else 0)


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("kernel", choices=sorted(KERNELS))
    parser.add_argument("--jobs", type=int, default=1)
    parser.add_argument("--sets", type=int, default=100,
                        help="task sets per build for tools/differential.py (the CI runs 300)")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--only", help="FIRST-LAST: the lines whose mutants to run")
    parser.add_argument("--survivors", help="RESULTS.jsonl: run again those that survived "
                        "there or were late, into RESULTS-again.jsonl")
    parser.add_argument("--score", help="RESULTS.jsonl: its score, of the current source's "
                        "mutants, none run")
    args = parser.parse_args()
    source = os.path.join(ROOT, "Escapement", KERNELS[args.kernel][0])
    todo = mutants(source)
    # Each mutant's key by its number, ranked among the whole source's: a part of them,
    # ranked alone, gave a mutant alike to one left out the rank of the other (98, the
    # second interrupts' mask left out, read as the first under --survivors, 2026-10-10).
    rank_keys = dict(zip((m[0] for m in todo), keyed((m[1], m[3], m[4]) for m in todo)))
    compiled = compiled_lines(args.kernel)
    skipped = [m for m in todo if m[2] not in compiled]
    todo = [m for m in todo if m[2] in compiled]
    if args.only:
        first, last = (int(v) for v in args.only.split("-"))
        todo = [m for m in todo if first <= m[2] <= last]
    if args.list:
        for ident, op, number, original, mutated in todo:
            print("%4d %s %5d  %s" % (ident, op, number, mutated.strip()))
        print("%d mutants, and %d on lines no build of the host compiles" %
              (len(todo), len(skipped)))
        return
    os.makedirs(WORK, exist_ok=True)
    results = os.path.join(WORK, args.kernel + ".jsonl")
    if args.survivors:
        with open(args.survivors) as f:
            todo = to_run_again(read_records(f), todo)
        results = args.survivors.replace(".jsonl", "-again.jsonl")
    if args.score:
        results = args.score
        todo = []
    done = set()
    if os.path.exists(results):
        with open(results) as f:
            done = {r["id"] for r in read_records(f) if r["verdict"] != "late"}
    todo = [m for m in todo if m[0] not in done]
    print("%d mutants to run, %d already done, %d on lines the host does not compile" %
          (len(todo), len(done), len(skipped)), flush=True)
    with open(results, "a") as out, \
         concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for record in pool.map(lambda m: run_mutant(args.kernel, m, args.sets), todo):
            out.write(json.dumps(record) + "\n")
            out.flush()
            print("%4d %-8s %s %d: %s" % (record["id"], record["verdict"], record["op"],
                                          record["line"], record["mutated"][:70]), flush=True)
    with open(results) as f:
        records = read_records(f)
    # A run scored after the source changed holds the lines of its own source, which the
    # current one's numbers no longer name: its records were all compiled when it ran.
    records = [r for r in records if args.score or r["line"] in compiled]
    late = [r for r in records if r["verdict"] == "late"]
    invalid = [r for r in records if r["verdict"] == "invalid"]
    valid = [r for r in records if r["verdict"] in ("killed", "survived")]
    killed = [r for r in valid if r["verdict"] == "killed"]
    print("%d mutants: %d killed, %d survived, %d invalid; score %.1f %%" %
          (len(records), len(killed), len(valid) - len(killed), len(invalid),
           100.0 * len(killed) / len(valid) if valid else 0))
    if late:
        print("%d of them late, out of the score, a step or a trace past its limit: "
              "the command that ran them, given again, runs them again" % len(late))
    declared = equivalents(args.kernel)
    # A run scored after the source changed numbers its mutants as its own source did:
    # ranked among its records, which were then the whole source's.
    if args.score:
        found = {k: r for k, r in zip(keyed((r["op"], r["original"], r["mutated"])
                                            for r in records), records)}
    else:
        found = {rank_keys[r["id"]]: r for r in records}
    equivalent = 0
    for key, reason in declared.items():
        r = found.get(key)
        if r is None:
            if not (args.only or args.survivors):   # a part of the mutants run, not all
                print("declared equivalent, no such mutant now: %s %s => %s" % key[:3])
        elif r["verdict"] == "killed":
            print("declared equivalent, but killed: %d line %d, %s" % (r["id"], r["line"],
                                                                      r["mutated"][:60]))
        elif r["verdict"] == "survived":
            equivalent += 1
    if declared:
        rest = len(valid) - equivalent
        print("%d survivors declared equivalent (%s): score %.1f %% of the %d others" %
              (equivalent, os.path.relpath(EQUIVALENTS, ROOT),
               100.0 * len(killed) / rest if rest else 0, rest))


if __name__ == "__main__":
    main()
