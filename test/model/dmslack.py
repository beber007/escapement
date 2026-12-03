#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""Exhaustive check of the end of a task under DM_SLACK, on one core (#136).

OSEndTask (EscapementHardPA.c) names the task in DMSlackEndings, an entry on its own
stack that points to the one named before; marks the task a zombie, its context not to
be saved; computes the slack it leaves in an LL/SC loop on DMSlackInterrupt, whose SC
hands the slack over; takes the entry off, back to the one before; then installs the
slack (DMSlackUpdateSlack). Once a zombie, a task the timer interrupt preempts never
runs again: FinalizeContextSwitchPreparation takes it out of the ready queue at the
handler's entry. The handler then computes the slack in its place unless the SC had
handed it over, takes its entry off, and installs what was handed over.

Two tasks share the core with the timer's handler, by priority: a low one, which ends,
below a high one, which a pass of the handler may release, below the handler. The high
one runs its end whole unless an interrupt comes, and an interrupt may come at any step
of either, up to the run's limit. Each step is one access to the shared state: the
naming takes two, the read of DMSlackEndings into the entry's Previous, then the store
that publishes the entry. Its Task is on the task's stack, out of anyone's reach until
then, and is written first. The handler's entry runs whole, and
clears the reservation of an LL: an SC after it fails, and the task loops.

Every run must keep these:
- each task that ends, or is taken out once a zombie, has its slack installed once;
- no slack is installed while its task is not a zombie: still ready, the task counts
  in the speed the handler picks, which OTE took for two tasks (#136);
- every state not at its end has a next step.

Faulty variants must be caught, to show the check can fail:
- "first": the slack computed and handed over before the zombie, as before #136;
- "late": the zombie marked before the task is named;
- "early": the entry taken off before the SC;
- "after": the entry taken off after the task installs the slack itself;
- "relay": the handler leaves the slack of a task it took out uncomputed;
- "cleared": a single name, cleared to none at the end of each task, which lost the
  slack of a task preempted between its name and its zombie by one that ended.

    python3 test/model/dmslack.py
"""
import sys

MAX_INTERRUPTS = 3
TASKS = ("low", "high")


def program(variant):
    if variant == "first":
        return ["ll", "sc", "zombie", "install"]
    if variant == "late":
        return ["zombie", "read", "name", "ll", "sc", "unname", "install"]
    if variant == "early":
        return ["read", "name", "zombie", "unname", "ll", "sc", "install"]
    if variant == "after":
        return ["read", "name", "zombie", "ll", "sc", "install", "unname"]
    return ["read", "name", "zombie", "ll", "sc", "unname", "install"]


class Fault(Exception):
    pass


def initial():
    return dict(pc=(0, None), zombie=(False, False), ll=(False, False),
                prev=((), ()), chain=(), flag=False, tmp=None, installed=(0, 0),
                running=(0,), taken=(False, False), released=False, interrupts=0)


def put(t, i, v):
    t = list(t)
    t[i] = v
    return tuple(t)


def install(s, task):
    if not s["zombie"][task]:
        raise Fault(f"the slack of the {TASKS[task]} task installed while it is still "
                    "ready")
    s["installed"] = put(s["installed"], task, s["installed"][task] + 1)


def task_step(s, prog, variant):
    s = dict(s)
    task = s["running"][-1]
    op = prog[s["pc"][task]]
    s["pc"] = put(s["pc"], task, s["pc"][task] + 1)
    if op == "read":
        s["prev"] = put(s["prev"], task, s["chain"])
    elif op == "name":
        s["chain"] = (task,) if variant == "cleared" else s["prev"][task] + (task,)
    elif op == "zombie":
        s["zombie"] = put(s["zombie"], task, True)
    elif op == "ll":
        s["ll"] = put(s["ll"], task, True)
    elif op == "sc":
        if s["ll"][task]:
            s["flag"], s["tmp"] = True, task
        else:
            s["pc"] = put(s["pc"], task, prog.index("ll"))
        s["ll"] = put(s["ll"], task, False)
    elif op == "unname":
        s["chain"] = () if variant == "cleared" else s["prev"][task]
    elif op == "install":
        if s["flag"]:
            install(s, s["tmp"])
            s["flag"], s["tmp"] = False, None
    if s["pc"][task] == len(prog):
        s["running"] = s["running"][:-1]
        s["pc"] = put(s["pc"], task, None)
    return s


def handler(s, variant, release):
    """The timer interrupt, run whole, releasing the high task or not."""
    s = dict(s)
    s["interrupts"] += 1
    s["ll"] = (False, False)
    if s["running"] and s["zombie"][s["running"][-1]]:
        task = s["running"][-1]                  # FinalizeContextSwitchPreparation
        s["running"] = s["running"][:-1]
        s["pc"] = put(s["pc"], task, None)
        s["taken"] = put(s["taken"], task, True)
    if variant != "first" and s["chain"] and s["zombie"][s["chain"][-1]]:
        task = s["chain"][-1]
        if not s["flag"] and variant != "relay":
            s["flag"], s["tmp"] = True, task
        s["chain"] = () if variant == "cleared" else s["prev"][task]
    if s["flag"]:
        install(s, s["tmp"])
        s["flag"], s["tmp"] = False, None
    if release:
        s["released"] = True
        s["running"] = s["running"] + (1,)
        s["pc"] = put(s["pc"], 1, 0)
    return s


def key(s):
    return tuple(sorted(s.items()))


def check_end(s):
    for task in (0, 1):
        if task == 1 and not s["released"]:
            continue
        if s["installed"][task] != 1:
            raise Fault(f"the slack of the {TASKS[task]} task installed "
                        f"{s['installed'][task]} times"
                        + (", the task taken out" if s["taken"][task] else ""))


def explore(variant):
    prog = program(variant)
    seen, stack, ends = set(), [initial()], 0
    while stack:
        s = stack.pop()
        k = key(s)
        if k in seen:
            continue
        seen.add(k)
        succ = []
        if s["interrupts"] < MAX_INTERRUPTS:
            succ.append(handler(s, variant, False))
            if not s["released"]:
                succ.append(handler(s, variant, True))
        if s["running"]:
            succ.append(task_step(s, prog, variant))
        else:
            ends += 1
            check_end(s)
            continue
        if not succ:
            raise Fault("a state with no next step, not at its end")
        stack.extend(succ)
    return len(seen), ends


def main():
    failed = False
    states, ends = explore("chain")
    print(f"the end under DM_SLACK: {states} states, {ends} ends, all kept")
    for variant, what in (("first", "the slack handed over before the zombie"),
                          ("late", "the zombie marked before the name"),
                          ("early", "the entry taken off before the SC"),
                          ("after", "the entry taken off after the install"),
                          ("relay", "the handler leaving the slack uncomputed"),
                          ("cleared", "a single name, cleared at each end")):
        try:
            explore(variant)
            print(f"FAILED: not caught: {what}")
            failed = True
        except Fault as fault:
            print(f"caught: {what}: {fault}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    try:
        main()
    except Fault as fault:
        print(f"FAILED: {fault}")
        sys.exit(1)
