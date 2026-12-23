#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# Show that tools/check_order.py can fail: build the hard kernel of an example once per
# _OSMemoryBarrier() of the slot buffers, that barrier removed, and expect check_order.py
# to reject every one of those objects, and to accept the kernel as it is; then the same
# for the task-level stores, with mutants of the source listed at the end. ARCH=riscv
# after the example builds its objects for the Hazard3 cores of the RP2350 (#78), and
# the barriers of the kernel on Xh3edf, which shares the hard kernel's buffers (#207).
# On the Pico and the Pico 2, the removals of the barriers of these kernels and some of
# the task-level mutants are planted again in a build of LIVE=4 (#221); none is of the
# pool's own code.
#
#   tools/check_order_mutants.sh Escapement/CORTEX-Mx/RP2350/Examples/pico2 [ARCH=riscv]
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
# Each build's options are set below: one exported for something else would change the
# objects, or have Options.mk refuse the build, a POWER with KERNEL=PA (#96) or a switch
# that is not 1 (#255).
# shellcheck disable=SC2046
unset $(sed -n '/^ALL_OPTIONS/,/[^\\]$/p' "$ROOT/Escapement/CORTEX-Mx/Options.mk" |
        sed 's/ALL_OPTIONS *=//; s/\\//')
EXAMPLE=$(cd "$1" && pwd)
ARCH_FLAG=${2:-}
OUT=build
[ "$ARCH_FLAG" = ARCH=riscv ] && OUT=build-riscv
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

# The command the example's Makefile compiles a kernel with, pointed elsewhere.
compile() {   # compile SOURCE OBJECT
    (cd "$EXAMPLE" && eval "$(printf '%s' "$COMMAND" |
        sed "s|[^ ]*Escapement$KERNEL_FILE\.c|$1|; s|-o [^ ]*|-o $2|") -I$ROOT/Escapement")
}

# barriers KERNEL [FLAGS]: one mutant per _OSMemoryBarrier() of a kernel's slot buffers.
# The hard kernel, and under ARCH=riscv the one on Xh3edf, which shares that code
# (#207), each without the pool of live tasks, then with it where the port takes LIVE=4
# (#221).
missed=0
barriers() {
    KERNEL_FILE=$1
    # shellcheck disable=SC2086
    COMMAND=$(make -s -C "$EXAMPLE" -n -B "$OUT/Escapement$1.o" ${2:-} $ARCH_FLAG |
        grep -m1 "Escapement$1\.c")
    case ${2:-} in *LIVE=4*)
        case $COMMAND in *-DESCAPEMENT_LIVE_TASKS=4*) ;; *)
            echo "$1 ($2): NOT BUILT with its pool"; missed=$((missed + 1)); return 0 ;;
        esac ;;
    esac
    compile "$ROOT/Escapement/Escapement$1.c" "$WORK/kernel.o"
    python3 "$ROOT/tools/check_order.py" "$WORK/kernel.o" >/dev/null ||
        { echo "the kernel $1${2:+ ($2)} as it is fails the check"; exit 1; }
    BARRIERS=$(grep -c '_OSMemoryBarrier();' "$ROOT/Escapement/Escapement$1.c")
    before=$missed
    k=1
    while [ "$k" -le "$BARRIERS" ]; do
        awk -v k="$k" '/_OSMemoryBarrier\(\);/ { if (++n == k) next } { print }' \
            "$ROOT/Escapement/Escapement$1.c" > "$WORK/Escapement$1.c"
        compile "$WORK/Escapement$1.c" "$WORK/mutant.o"
        # Caught for the missing barrier, not for an access the check lost track of.
        if python3 "$ROOT/tools/check_order.py" "$WORK/mutant.o" | grep -q "no DMB"; then
            echo "$1${2:+ ($2)}, barrier $k removed: caught"
        else
            echo "$1${2:+ ($2)}, barrier $k removed: NOT CAUGHT"; missed=$((missed + 1))
        fi
        k=$((k + 1))
    done
    [ "$missed" -eq "$before" ] && echo "$1${2:+ ($2)}: all $BARRIERS removals caught"
    return 0
}
# The ports whose examples take LIVE=4, the pool of tasks created as the kernel runs,
# named rather than found by a make that fails: a Makefile that lost LIVE must not pass
# for a port without it. The pool's code changes the hard kernel's object, so the same
# barriers are removed in a build with it too (#221).
LIVE_FLAG=""
case $EXAMPLE in */RP2040/Examples/pico|*/RP2350/Examples/pico2) LIVE_FLAG=LIVE=4 ;; esac
# Likewise the ports that build the power-aware kernel, on their Arm cores, and those
# with the queue between the cores (#264).
PA_PORT="" QUEUE_PORT=""
case $EXAMPLE in
    */RP2040/Examples/pico|*/RP2350/Examples/pico2|*/STM32U3/Examples/nucleo-u385)
        [ -n "$ARCH_FLAG" ] || PA_PORT=yes ;;
esac
case $EXAMPLE in */RP2350/Examples/pico2) QUEUE_PORT=yes ;; esac
barriers Hard
[ -n "$LIVE_FLAG" ] && barriers Hard "$LIVE_FLAG"
[ "$ARCH_FLAG" = ARCH=riscv ] && barriers HardXh3edf KERNEL=XH3EDF
[ "$ARCH_FLAG" = ARCH=riscv ] && [ -n "$LIVE_FLAG" ] &&
    barriers HardXh3edf "KERNEL=XH3EDF $LIVE_FLAG"

# The queue between the cores, on a port that has one: the same, one mutant per barrier.
# shellcheck disable=SC2086
QUEUE_COMMAND=$(make -s -C "$EXAMPLE" -n -B "$OUT/Escapement_CoreQueue.o" $ARCH_FLAG \
    2>/dev/null |
    grep -m1 'Escapement_CoreQueue\.c') || QUEUE_COMMAND=""
if [ -n "$QUEUE_PORT" ] && [ -z "$QUEUE_COMMAND" ]; then
    echo "the queue between the cores: NOT BUILT"; missed=$((missed + 1))
fi
if [ -n "$QUEUE_COMMAND" ]; then
    QUEUE=$(cd "$EXAMPLE" && cd "$(dirname "$(printf '%s' "$QUEUE_COMMAND" |
        sed 's|.* \([^ ]*Escapement_CoreQueue\.c\).*|\1|')")" && pwd)/Escapement_CoreQueue.c
    compile_queue() {   # compile_queue SOURCE OBJECT
        (cd "$EXAMPLE" && eval "$(printf '%s' "$QUEUE_COMMAND" |
            sed "s|[^ ]*Escapement_CoreQueue\.c|$1|; s|-o [^ ]*|-o $2|") -I$(dirname "$QUEUE")")
    }
    compile_queue "$QUEUE" "$WORK/queue.o"
    python3 "$ROOT/tools/check_order.py" "$WORK/queue.o" >/dev/null ||
        { echo "the queue as it is fails the check"; exit 1; }
    QUEUE_BARRIERS=$(grep -c '_OSMemoryBarrier();' "$QUEUE")
    k=1
    while [ "$k" -le "$QUEUE_BARRIERS" ]; do
        awk -v k="$k" '/_OSMemoryBarrier\(\);/ { if (++n == k) next } { print }' \
            "$QUEUE" > "$WORK/Escapement_CoreQueue.c"
        compile_queue "$WORK/Escapement_CoreQueue.c" "$WORK/mutant.o"
        # Caught for the missing barrier itself, not for an access the check lost track
        # of ("was not found") or a failure of the script.
        if python3 "$ROOT/tools/check_order.py" "$WORK/mutant.o" | grep -q "no DMB between"
        then
            echo "queue barrier $k removed: caught"
        else
            echo "queue barrier $k removed: NOT CAUGHT"; missed=$((missed + 1))
        fi
        k=$((k + 1))
    done
fi

# The task-level stores (check_order.py): each mutant turns an order around, or takes a
# store out, in the source, where the compiler cannot restore it; each must be caught.
# KERNEL:SCHEDULER:NAME[:LIVE]: the kernel, its scheduling (EDF or DM, or DM_SLACK, the
# policy that brings DM), the mutation applied by mutate() below, then LIVE for the same
# mutation in a build of LIVE=4.
mutate() {   # mutate NAME SOURCE MUTANT
    python3 - "$@" <<'PY'
import re
import sys
name, source, mutant = sys.argv[1:]
text = open(source).read()
ZOMBIE = "  _OSActiveTask->TaskState |= STATE_ZOMBIE;\n"
END = "  CompilerBarrier();\n  _OSNoSaveContext = TRUE; // Don't save the context of this task\n"
FLAG = ("  _OSNoSaveContext = TRUE; // Don't save the context of this task\n"
        "  CompilerBarrier();       // a zombie before it leaves the ready queue\n")
UNLINK = ("  /* Remove the task from the ready queue */\n"
          "  _OSQueueHead->Next[READYQ] = _OSActiveTask->Next[READYQ];\n")
DROP_DM = ("        _OSActiveTask->TaskState |= STATE_ZOMBIE;\n        CompilerBarrier();\n"
           "        _OSQueueHead->Next[READYQ] = _OSActiveTask->Next[READYQ];\n")
STEPS = ("                 _OSQueueTail->Next[READYQ] = _OSActiveTask->Next[READYQ];\n"
         "                 CompilerBarrier();\n"
         "                 _OSActiveTask->Next[READYQ] = _OSQueueTail;\n")
DROP_EDF = ("           _OSQueueTail->Next[READYQ] = _OSActiveTask->Next[READYQ];\n"
            "           CompilerBarrier();\n"
            "           _OSActiveTask->TaskState |= STATE_ZOMBIE;\n")
ENDING = ("     DMSlackEndings = &ending;\n"
          "     ((volatile TCB *)_OSActiveTask)->TaskState |= STATE_ZOMBIE;\n")
VZOMBIE = "     ((volatile TCB *)_OSActiveTask)->TaskState |= STATE_ZOMBIE;\n"
SLACK = ("     DMSlackCalculateSlack(_OSActiveTask);\n"
         "     CompilerBarrier();    // handed over before the handler is told it need not\n"
         "     DMSlackEndings = ending.Previous;\n")
INSTALL = "     DMSlackUpdateSlack();\n"
SLACK_FIRST = (ENDING, "     DMSlackEndings = &ending;\n     DMSlackCalculateSlack(_OSActiveTask);\n"
                       "     ((volatile TCB *)_OSActiveTask)->TaskState |= STATE_ZOMBIE;\n")
SLACK_LATE = ("     DMSlackEndings = ending.Previous;\n"
              "     CompilerBarrier();    // handed over before the handler is told it need not\n"
              "     DMSlackCalculateSlack(_OSActiveTask);\n")
REQUEST = ("  SuspendRequest = (ETCB *)_OSActiveTask;\n"
           "  _OSGenerateSoftTimerInterrupt();\n")
XH3EDF_END = "  _OSDisableInterrupts();\n  _OSXh3edfEndTask();\n"
XH3EDF_SUSPEND = ("  _OSDisableInterrupts();\n  slot = _OSXh3edfRead(XH3EDF_EDFDONE) >> 8 & 15;\n"
                  "  if (EnqueueEventTask(EventTasks[slot].EventQueue,(UINTPTR)&EventTasks[slot]))\n"
                  "     _OSXh3edfWrite(XH3EDF_EDFREL, slot);\n  _OSXh3edfEndTask();\n")
mutations = {
    "raise before the request": (REQUEST, "\n".join(reversed(REQUEST.rstrip("\n").split("\n"))) + "\n"),
    "no request": (REQUEST, "  _OSGenerateSoftTimerInterrupt();\n"),
    "end before the mask": (XH3EDF_END, "  _OSXh3edfEndTask();\n  _OSDisableInterrupts();\n"),
    "suspension end before the mask": (XH3EDF_SUSPEND, XH3EDF_SUSPEND.replace(
        "  _OSDisableInterrupts();\n", "", 1) + "  _OSDisableInterrupts();\n"),
    "zombie after the flag": (END, END + "  CompilerBarrier();\n" + ZOMBIE),
    "flag after the unlink": (UNLINK, UNLINK + "  CompilerBarrier();\n  _OSNoSaveContext = TRUE;\n"),
    "no promotion mark": ("                 _OSActiveTask->TaskState |= STATE_ACTIVATE;\n", ""),
    "promotion steps swapped": (STEPS, "\n".join(reversed(STEPS.rstrip("\n").split("\n"))) + "\n"),
    "unlink before zombie": (DROP_DM, "\n".join(reversed(DROP_DM.rstrip("\n").split("\n"))) + "\n"),
    "zombie before drop": (DROP_EDF, "\n".join(reversed(DROP_EDF.rstrip("\n").split("\n"))) + "\n"),
    "zombie before its name": (ENDING, "\n".join(reversed(ENDING.rstrip("\n").split("\n"))) + "\n"),
    "name off before the slack": (SLACK, SLACK_LATE),
    "slack before the zombie": SLACK_FIRST,
    "name off after the install": (INSTALL, INSTALL + "     DMSlackEndings = ending.Previous;\n"),
    "zombie after the flag, DM_SLACK": (END, END + "  CompilerBarrier();\n" + VZOMBIE),
}
old, new = mutations[name]
if old not in text:
    sys.exit(f"{name}: the code to mutate is not in {source}")
if name == "zombie after the flag":      # the first zombie store is OSEndTask's
    # Indented deeper in the power-aware kernel, under its policies but DM_SLACK (#136).
    first = re.search(r"^ +_OSActiveTask->TaskState \|= STATE_ZOMBIE;\n", text, re.M)
    if first is None:
        sys.exit(f"{name}: the zombie store of OSEndTask is not in {source}")
    text = text[:first.start()] + text[first.end():]
if name == "flag after the unlink":     # OSEndTask's flag, taken out of its place first
    if FLAG not in text:
        sys.exit(f"{name}: the flag's store of OSEndTask is not in {source}")
    text = text.replace(FLAG, "", 1)
if name == "slack before the zombie":     # computed once, before the zombie
    text = text.replace("     DMSlackCalculateSlack(_OSActiveTask);\n     CompilerBarrier();    //", "     CompilerBarrier();    //", 1)
if name == "name off after the install":   # the one in OSEndTask, taken out first
    text = text.replace("     DMSlackEndings = ending.Previous;\n", "", 1)
if name == "zombie after the flag, DM_SLACK":
    text = text.replace(VZOMBIE, "", 1)
open(mutant, "w").write(text.replace(old, new, 1))
PY
}
while IFS=: read -r kernel scheduler name extra; do
    # A fourth field, LIVE: the same mutant in the build with the pool, where the port
    # takes it.
    label=$name
    if [ "$extra" = LIVE ]; then
        [ -n "$LIVE_FLAG" ] || continue
        label="$name, $LIVE_FLAG"
    fi
    case $kernel in Hard) flags="" ;; Soft) flags="KERNEL=SOFT" ;; HardPA) flags="KERNEL=PA" ;;
        HardXh3edf) flags="KERNEL=XH3EDF" ;; esac
    [ "$extra" = LIVE ] && flags="$flags $LIVE_FLAG"
    # DM_SLACK, the one policy that names the ending task, brings its scheduling (#136).
    case $scheduler in
        DM) flags="$flags SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING" ;;
        DM_SLACK) flags="$flags POWER=DM_SLACK" ;;
    esac
    # shellcheck disable=SC2086
    # Only two kernels may be missing: the power-aware one, on the ports PA_PORT leaves
    # out, and the kernel on Xh3edf on the Arm cores, the Pico 2's Makefile building it
    # under ARCH=riscv alone, where it must build. Another skipped would have let a
    # failing make pass for a catch, or its mutants go without a word (#264).
    if ! COMMAND=$(make -s -C "$EXAMPLE" -n -B "$OUT/Escapement$kernel.o" $flags \
            $ARCH_FLAG 2>/dev/null |
            grep -m1 "Escapement$kernel\.c"); then
        case $kernel in
            HardPA) [ -z "$PA_PORT" ] && continue ;;
            HardXh3edf) [ -z "$ARCH_FLAG" ] && continue ;;
        esac
        echo "$kernel $scheduler, $label: NOT BUILT"; missed=$((missed + 1)); continue
    fi
    # A Makefile that drops SCHEDULER builds EDF, where a mutant of the DM code is never
    # compiled and passes for missed (#84).
    case $scheduler:$COMMAND in
        DM:*DEADLINE_MONOTONIC_SCHEDULING*|DM_SLACK:*POWER_MANAGEMENT=DM_SLACK*|EDF:*) ;; *)
        echo "$kernel $scheduler, $label: NOT BUILT under $scheduler"
        missed=$((missed + 1)); continue
    esac
    case $extra:$COMMAND in LIVE:*-DESCAPEMENT_LIVE_TASKS=4*|:*) ;; *)
        echo "$kernel $scheduler, $label: NOT BUILT with its pool"
        missed=$((missed + 1)); continue
    esac
    mutant() {
        (cd "$EXAMPLE" && eval "$(printf '%s' "$COMMAND" |
            sed "s|[^ ]*Escapement$kernel\.c|$1|; s|-o [^ ]*|-o $2|") -I$ROOT/Escapement")
    }
    mutate "$name" "$ROOT/Escapement/Escapement$kernel.c" "$WORK/Escapement$kernel.c"
    mutant "$WORK/Escapement$kernel.c" "$WORK/mutant.o"
    # Caught for a store out of its order, not for a rule the check did not find.
    if python3 "$ROOT/tools/check_order.py" --tasks "$WORK/mutant.o" | grep -q "with no"
    then
        echo "$kernel $scheduler, $label: caught"
    else
        echo "$kernel $scheduler, $label: NOT CAUGHT"; missed=$((missed + 1))
    fi
done <<'MUTANTS'
Hard:EDF:zombie after the flag
Hard:EDF:flag after the unlink
Soft:EDF:flag after the unlink
Soft:EDF:no promotion mark
Soft:EDF:promotion steps swapped
Soft:DM:unlink before zombie
Soft:EDF:zombie before drop
HardPA:EDF:zombie after the flag
HardPA:EDF:flag after the unlink
HardPA:DM_SLACK:zombie before its name
HardPA:DM_SLACK:name off before the slack
HardPA:DM_SLACK:name off after the install
HardPA:DM_SLACK:slack before the zombie
HardPA:DM_SLACK:zombie after the flag, DM_SLACK
Hard:EDF:raise before the request
Soft:EDF:raise before the request
HardPA:EDF:raise before the request
Hard:DM:raise before the request
Hard:EDF:no request
HardXh3edf:EDF:end before the mask
HardXh3edf:EDF:suspension end before the mask
Hard:EDF:zombie after the flag:LIVE
Hard:EDF:flag after the unlink:LIVE
Hard:EDF:raise before the request:LIVE
Hard:EDF:no request:LIVE
HardXh3edf:EDF:end before the mask:LIVE
HardXh3edf:EDF:suspension end before the mask:LIVE
MUTANTS
exit "$missed"
