#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# Static analysis of our C code by cppcheck: the kernels, the Cortex-M layer, each port
# with its examples, and the host test. Each port is checked with its own include paths,
# which give the kernels the target's types and macros. On Arm, with no -D for them,
# cppcheck explores the configurations of the #ifdef it meets (hard, soft or power-aware
# kernel, Cortex-M0+ or M33), but a macro given a value keeps it:
# SCHEDULER_REAL_TIME_MODE the EDF of Escapement_Config.h, POWER_MANAGEMENT the OTE of
# EscapementHardPA.h. A defect planted in a block of DR_OTE alone, or of
# deadline-monotonic scheduling of each kernel, was not found so (2026-12-21). Each port
# therefore takes a pass a kernel under deadline-monotonic scheduling, and each port of
# the power-aware kernel a pass for each of its other algorithms, NONE, DRA, DR_OTE and
# DM_SLACK (#229). With a -D cppcheck reads the one configuration the -D options set,
# and no other (#211): so these passes read no block of the execution times, of the
# trace or of the soak test's SOAK_FIRM, which the passes under EDF and OTE do. The Pico
# 2's Hazard3 cores are read the same way, through the RISC-V layer with the files make
# ARCH=riscv builds (issue #77), a pass a configuration: the hard and the soft kernels,
# each under EDF and under deadline-monotonic scheduling; then LIVE=4's pool and
# LiveTasksPico2, the scheduling cost's build (#231), and the kernel on Xh3edf, make
# ARCH=riscv KERNEL=XH3EDF's (#207), then with its budgets, BUDGET=1's, and BudgetPico2,
# with its windows of registers besides, WINDOWS=1's, and WindowsPico2, with its user
# mode too, UMODE=1's, and UserPico2, with its early release, LEAD=1's, and
# LatencyTickPico2, and with its pool, KERNEL=XH3EDF LIVE=4's, and LiveTasksPico2.
# SoakFirmPico2's SOAK_FIRM is read on Arm alone, a defect planted in it found there
# (2026-12-21). BusyPico2 has a pass of its own. The kernel on Xh3edf is checked with
# the host test too, on its model of the unit.
#
# The level is warning, portability and performance: what may be a defect. At the style
# level cppcheck reports mostly pointers that could be const, and a few false positives
# (fields set by chained assignments taken for uninitialised); it is left out so that
# this check says something when it fails. A finding that is known not to be a defect is
# suppressed where it stands, with a comment saying why (// cppcheck-suppress).
#
#   sh tools/cppcheck.sh
set -eu
cd "$(dirname "$0")/.."

K=Escapement
M=$K/CORTEX-Mx
# No Arm core has Xh3edf: with its kernel and that kernel's options left to guess,
# cppcheck, which stops at 12 configurations a file, left some of the others unread
# (2026-12-24).
arm() {   # arm LABEL OPTIONS PORT_DIR EXAMPLE_DIR SOURCES...
    label=$1 options=$2 port=$3 example=$4
    shift 4
    echo "== $port$label"
    # shellcheck disable=SC2086  # the options, one word each
    cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -U__riscv \
        -UESCAPEMENT_VERSION_HARD_XH3EDF -UESCAPEMENT_BUDGET \
        -UESCAPEMENT_WINDOWS -UESCAPEMENT_UMODE -UESCAPEMENT_LEAD \
        -UESCAPEMENT_FIRM $options \
        --enable=warning,portability,performance --platform=arm32-wchar_t4 \
        -I "$example" -I "$port" -I "$M" -I "$K" "$@"
}
check() {   # check PORT_DIR EXAMPLE_DIR
    port=$1 example=$2
    # Those of the kernel on Xh3edf, whose passes are below, are left out.
    examples=""
    for e in "$example"/*.c; do
        case $e in
            */BudgetPico2*|*/WindowsPico2*|*/UserPico2*|*/LatencyTickPico2*) ;;
            *) examples="$examples $e" ;;
        esac
    done
    # shellcheck disable=SC2086  # one file per example
    arm "" "" "$port" "$example" \
        "$K/EscapementHard.c" "$K/EscapementSoft.c" "$K/EscapementHardPA.c" \
        "$K/Escapement_Port.c" "$M"/*.c "$port"/*.c $examples
}
# Not with --force, under which cppcheck reads the other configurations too but reports
# no #error: a value the kernels do not define, which their headers refuse (#92), would
# leave a pass with no finding and nothing read of what it is for.
dm() {   # dm PORT_DIR EXAMPLE_DIR KERNELS...: under deadline-monotonic scheduling
    port=$1 example=$2
    shift 2
    for kernel in "$@"; do
        # The examples built under EDF alone are left out, and those of the kernel on
        # Xh3edf, which has its own passes.
        examples=""
        for e in "$example"/*.c; do
            case $e in
                */BenchAdmission*|*/LiveTasks*|*/BudgetPico2*|*/WindowsPico2*|\
                */UserPico2*|*/LatencyTickPico2*) ;;
                *) examples="$examples $e" ;;
            esac
        done
        version=-DESCAPEMENT_VERSION_$kernel
        [ "$kernel" = HARD ] && version=   # Escapement_Config.h's default
        # shellcheck disable=SC2086  # one file per example
        arm ", $kernel, deadline-monotonic" \
            "$version -DSCHEDULER_REAL_TIME_MODE=DEADLINE_MONOTONIC_SCHEDULING" \
            "$port" "$example" \
            "$K/EscapementHard.c" "$K/EscapementSoft.c" "$K/EscapementHardPA.c" \
            "$K/Escapement_Port.c" "$M"/*.c "$port"/*.c $examples
    done
}
# The power-aware kernel's algorithms but OTE, EscapementHardPA.h's default: the kernel
# and its port alone, the examples reading none of them.
power() {   # power PORT_DIR EXAMPLE_DIR
    port=$1 example=$2
    for p in NONE DRA DR_OTE DM_SLACK; do
        arm ", POWER=$p" "-DESCAPEMENT_VERSION_HARD_PA -DPOWER_MANAGEMENT=$p" \
            "$port" "$example" "$K/EscapementHardPA.c" "$K/Escapement_Port.c" \
            "$M"/*.c "$port"/*.c
    done
}
check "$M/RP2040" "$M/RP2040/Examples/pico"
dm "$M/RP2040" "$M/RP2040/Examples/pico" HARD SOFT HARD_PA
power "$M/RP2040" "$M/RP2040/Examples/pico"
check "$M/RP2350" "$M/RP2350/Examples/pico2"
dm "$M/RP2350" "$M/RP2350/Examples/pico2" HARD SOFT HARD_PA
power "$M/RP2350" "$M/RP2350/Examples/pico2"
R=$K/RISC-V
P2=$M/RP2350
# -D__riscv fixes the configuration: cppcheck then reads each #if as the -D options set
# it, and no other (#211). One pass a configuration make ARCH=riscv builds, but
# SoakFirmPico2's SOAK_FIRM, read on Arm, BUDGET=1 with LIVE=4, read by the host test's,
# and of WINDOWS=1 and UMODE=1 all but the two together with BUDGET=1, whose pass reads
# each one's own lines: the hard and the soft kernels, each under EDF and under
# deadline-monotonic scheduling.
riscv() {   # riscv LABEL OPTIONS...
    label=$1
    shift
    echo "== $P2, RISC-V$label"
    # shellcheck disable=SC2046  # one file per example
    cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv "$@" \
        --enable=warning,portability,performance --platform=unix32 \
        -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
        "$K/EscapementHard.c" "$K/EscapementSoft.c" "$K/EscapementHardPA.c" \
        "$K/Escapement_Port.c" "$R"/*.c \
        "$P2/Escapement_Interrupts.c" "$P2/Escapement_Timer.c" \
        "$P2/Escapement_Processor.c" "$P2/Escapement_TimerEvent.c" \
        "$P2/Escapement_UART.c" "$P2/Escapement_Core1.c" "$P2/Escapement_CoreQueue.c" \
        $(for e in TaskLED UARTEcho UARTSenders TestTimerEvent TaskWrap IPC Soak \
                   FourSlotCores ThreeSlotCores FIFOCores Litmus Latency Suspend \
                   StackGuard Idle; do
              echo "$P2/Examples/pico2/${e}Pico2.c"; done)
}
riscv ""
riscv ", SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING" \
    -DSCHEDULER_REAL_TIME_MODE=DEADLINE_MONOTONIC_SCHEDULING
riscv ", KERNEL=SOFT" -DESCAPEMENT_VERSION_SOFT
riscv ", KERNEL=SOFT, SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING" \
    -DESCAPEMENT_VERSION_SOFT -DSCHEDULER_REAL_TIME_MODE=DEADLINE_MONOTONIC_SCHEDULING
# BusyPico2, which is IdlePico2.c with IDLE_BUSY.
echo "== $P2, RISC-V, BusyPico2"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv -DIDLE_BUSY \
    --enable=warning,portability,performance --platform=unix32 \
    -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$P2/Examples/pico2/IdlePico2.c"
# make ARCH=riscv LIVE=4's, the pool's, apart.
echo "== $P2, RISC-V, LIVE=4"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
    -DESCAPEMENT_LIVE_TASKS=4 --enable=warning,portability,performance \
    --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$K/EscapementHard.c" "$K/Escapement_Port.c" "$R"/*.c \
    "$P2/Escapement_Interrupts.c" "$P2/Escapement_Timer.c" \
    "$P2/Escapement_Processor.c" "$P2/Escapement_TimerEvent.c" "$P2/Escapement_UART.c" \
    "$P2/Escapement_Core1.c" "$P2/Escapement_CoreQueue.c" \
    "$P2/Examples/pico2/LiveTasksPico2.c"
# The scheduling cost's build, whose cycles the Hazard3 counts in mcycle: a line to
# uncomment in Escapement_Config.h (#231). Of the files of this build, the timer's alone
# reads the option.
echo "== $P2, RISC-V, ESCAPEMENT_MEASURE_SCHEDULING_COST"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
    -DESCAPEMENT_MEASURE_SCHEDULING_COST --enable=warning,portability,performance \
    --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$P2/Escapement_Timer.c"
echo "== $P2, RISC-V, KERNEL=XH3EDF"
# shellcheck disable=SC2046  # one file per example
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
    -DESCAPEMENT_VERSION_HARD_XH3EDF --enable=warning,portability,performance \
    --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$K/EscapementHardXh3edf.c" "$K/Escapement_Port.c" "$R"/*.c \
    "$R/RP2350/Escapement_Xh3edf_Timer.c" "$P2/Escapement_Interrupts.c" \
    "$P2/Escapement_Processor.c" "$P2/Escapement_TimerEvent.c" "$P2/Escapement_UART.c" \
    "$P2/Escapement_Core1.c" "$P2/Escapement_CoreQueue.c" \
    $(for e in TaskLED UARTEcho UARTSenders TestTimerEvent TaskWrap IPC Soak FourSlotCores \
               ThreeSlotCores FIFOCores Litmus Latency Suspend StackGuard; do
          echo "$P2/Examples/pico2/${e}Pico2.c"; done)
# Of these files, the kernel, its header and BudgetPico2 alone read ESCAPEMENT_BUDGET.
echo "== $P2, RISC-V, KERNEL=XH3EDF BUDGET=1"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
    -DESCAPEMENT_VERSION_HARD_XH3EDF -DESCAPEMENT_BUDGET \
    --enable=warning,portability,performance \
    --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$K/EscapementHardXh3edf.c" "$P2/Examples/pico2/BudgetPico2.c"
# Its early release (#285), which the kernel alone reads, and the example that times it.
echo "== $P2, RISC-V, KERNEL=XH3EDF LEAD=1"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
    -DESCAPEMENT_VERSION_HARD_XH3EDF -DESCAPEMENT_LEAD=1 \
    --enable=warning,portability,performance \
    --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$K/EscapementHardXh3edf.c" "$P2/Examples/pico2/LatencyTickPico2.c"
# Its budgets, its windows of registers and its user mode (#238), and the examples built
# for them.
echo "== $P2, RISC-V, KERNEL=XH3EDF BUDGET=1 WINDOWS=1 UMODE=1"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
    -DESCAPEMENT_VERSION_HARD_XH3EDF -DESCAPEMENT_BUDGET -DESCAPEMENT_WINDOWS \
    -DESCAPEMENT_UMODE \
    --enable=warning,portability,performance \
    --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$K/EscapementHardXh3edf.c" "$R"/*.c "$P2/Escapement_Core1.c" \
    "$P2/Examples/pico2/WindowsPico2.c" "$P2/Examples/pico2/UserPico2.c"
# Its (m,k)-firm tasks, the soft kernel's API, and the examples that read it.
for s in EARLIEST_DEADLINE_FIRST DEADLINE_MONOTONIC_SCHEDULING; do
    echo "== $P2, RISC-V, KERNEL=XH3EDF FIRM=1 SCHEDULER=$s"
    # shellcheck disable=SC2046  # one file per example
    cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
        -DESCAPEMENT_VERSION_HARD_XH3EDF -DESCAPEMENT_FIRM -DSCHEDULER_REAL_TIME_MODE=$s \
        --enable=warning,portability,performance \
        --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
        "$K/EscapementHardXh3edf.c" "$R"/*.c \
        $(for e in TaskLED UARTSenders TestTimerEvent TaskWrap IPC Soak FourSlotCores \
                   ThreeSlotCores FIFOCores Latency LatencyTick Suspend StackGuard; do
              echo "$P2/Examples/pico2/${e}Pico2.c"; done)
done
echo "== $P2, RISC-V, KERNEL=XH3EDF LIVE=4"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -D__riscv \
    -DESCAPEMENT_VERSION_HARD_XH3EDF -DESCAPEMENT_LIVE_TASKS=4 \
    --enable=warning,portability,performance \
    --platform=unix32 -I "$P2/Examples/pico2" -I "$P2" -I "$R" -I "$M" -I "$K" \
    "$K/EscapementHardXh3edf.c" "$K/Escapement_Port.c" "$R"/*.c \
    "$R/RP2350/Escapement_Xh3edf_Timer.c" "$P2/Escapement_Interrupts.c" \
    "$P2/Escapement_Processor.c" "$P2/Escapement_TimerEvent.c" "$P2/Escapement_UART.c" \
    "$P2/Escapement_Core1.c" "$P2/Escapement_CoreQueue.c" \
    "$P2/Examples/pico2/LiveTasksPico2.c"
check "$M/STM32U5" "$M/STM32U5/Examples/uno-q"
dm "$M/STM32U5" "$M/STM32U5/Examples/uno-q" HARD SOFT
check "$M/STM32U3" "$M/STM32U3/Examples/nucleo-u385"
dm "$M/STM32U3" "$M/STM32U3/Examples/nucleo-u385" HARD SOFT HARD_PA
power "$M/STM32U3" "$M/STM32U3/Examples/nucleo-u385"
echo "== host test"
cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 \
    --enable=warning,portability,performance \
    -I test/host -I "$K" test/host/*.c "$K/EscapementHard.c" \
    "$M/RP2350/Escapement_CoreQueue.c"
# The kernel on Xh3edf on the model of the unit, with its test (#207), without its pool
# and with it, as test_xh3kernel_live, with its budgets too, as test_xh3kernel_budget,
# and with its user mode or its early release besides, as test_xh3kernel_user and
# test_xh3kernel_lead, under deadline-monotonic scheduling, as test_xh3kernel_dm, and
# under each with its (m,k)-firm tasks, as test_xh3kernel_firm and _firm_dm.
for options in "" -DHOST_SCHEDULER=2 -DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_FIRM \
               "-DESCAPEMENT_FIRM -DHOST_SCHEDULER=2" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_BUDGET" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_BUDGET -DESCAPEMENT_UMODE" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_BUDGET -DESCAPEMENT_LEAD=2"; do
    echo "== host test, the kernel on Xh3edf${options:+ $options}"
    # shellcheck disable=SC2086  # its options, or none
    cppcheck --quiet --error-exitcode=1 --inline-suppr --std=c99 -DHOST_KERNEL_XH3EDF \
        $options --enable=warning,portability,performance -I test/host -I "$K" \
        test/host/test_xh3kernel.c test/host/host_port.c test/host/xh3edf_model.c \
        "$K/EscapementHardXh3edf.c"
done
echo "no finding"
