#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# A third compiler: clang, over our C code compiled as each target builds it, the three
# kernels under both scheduling algorithms, the Cortex-M layer and each port, for the
# Cortex-M0+ of the RP2040 and the Cortex-M33 of the RP2350, the STM32U585 and the
# STM32U385; and the kernel on Xh3edf, which only escapement-core's Hazard3
# runs, for the Cortex-M33 with the host test's layer; as tools/analyze.sh takes them.
# The CI builds the images with two versions of GCC; clang reads the same C with a front
# end of its own, and refused the "b" constraint of GCC's inline assembly until
# 2026-10-04.
# Compiled only, not linked: clang brings no libgcc. Any warning fails the check.
#
#   sh tools/clang_check.sh                  CLANG=... to use another clang
set -eu
cd "$(dirname "$0")/.."
CLANG=${CLANG:-clang}
K=Escapement
M=$K/CORTEX-Mx
LOG=$(mktemp)
trap 'rm -f "$LOG"' EXIT

options=   # added to each compilation: the measuring builds below
check() {   # check TARGET CPU PORT_DIR EXAMPLE_DIR [KERNELS]
    target=$1 cpu=$2 port=$3 example=$4 kernels=${5:-"HARD SOFT HARD_PA"}
    for kernel in $kernels; do
        version=; [ "$kernel" = HARD ] || version=-DESCAPEMENT_VERSION_$kernel
        for scheduler in ${SCHEDULERS:-EARLIEST_DEADLINE_FIRST DEADLINE_MONOTONIC_SCHEDULING}; do
            echo "== $cpu, $kernel, $scheduler${options:+, $options}"
            for f in "$K/EscapementHard.c" "$K/EscapementSoft.c" "$K/EscapementHardPA.c" \
                     "$K/Escapement_Port.c" "$M"/*.c "$port"/*.c; do
                $CLANG --target="$target" -mcpu="$cpu" -mthumb -ffreestanding -fno-builtin \
                    -Wall -O2 -fno-strict-aliasing $version $options -DSCHEDULER_REAL_TIME_MODE=$scheduler \
                    -I"$example" -I"$port" -I"$M" -I"$K" -c "$f" -o /dev/null 2>>"$LOG"
            done
        done
    done
}
check thumbv6m-none-eabi cortex-m0plus "$M/RP2040" "$M/RP2040/Examples/pico"
check thumbv8m.main-none-eabi cortex-m33 "$M/RP2350" "$M/RP2350/Examples/pico2"
check thumbv8m.main-none-eabi cortex-m33 "$M/STM32U5" "$M/STM32U5/Examples/uno-q" "HARD SOFT"
check thumbv8m.main-none-eabi cortex-m33 "$M/STM32U3" "$M/STM32U3/Examples/nucleo-u385"
# The execution times (make WCET=1), on each processor, under the kernels that have them.
options=-DESCAPEMENT_MEASURE_WCET
check thumbv6m-none-eabi cortex-m0plus "$M/RP2040" "$M/RP2040/Examples/pico" "HARD SOFT"
check thumbv8m.main-none-eabi cortex-m33 "$M/RP2350" "$M/RP2350/Examples/pico2" "HARD SOFT"
# The pool of tasks created as the kernel runs (make LIVE=4): the hard kernel under EDF,
# with the execution times and without.
for options in -DESCAPEMENT_LIVE_TASKS=4 "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_MEASURE_WCET"; do
    SCHEDULERS=EARLIEST_DEADLINE_FIRST check thumbv6m-none-eabi cortex-m0plus "$M/RP2040" "$M/RP2040/Examples/pico" HARD
    SCHEDULERS=EARLIEST_DEADLINE_FIRST check thumbv8m.main-none-eabi cortex-m33 "$M/RP2350" "$M/RP2350/Examples/pico2" HARD
done
# The kernel on Xh3edf (#207), which only escapement-core's Hazard3 runs, make ARCH=riscv
# KERNEL=XH3EDF, where this script builds for the Arm cores: with the host test's layer,
# whose macros reach the model of the unit; with its pool (LIVE=4), with its budgets
# too (BUDGET=1), with user mode besides (UMODE=1), with the early release (LEAD=1),
# with none, and with none or the (m,k)-firm tasks (FIRM=1) under each scheduling.
echo "== cortex-m33, the kernel on Xh3edf, the host test's layer"
for options in "" -DHOST_SCHEDULER=2 -DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_FIRM \
               "-DESCAPEMENT_FIRM -DHOST_SCHEDULER=2" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_BUDGET" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_BUDGET -DESCAPEMENT_UMODE" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_LEAD=1"; do
    $CLANG --target=thumbv8m.main-none-eabi -mcpu=cortex-m33 -mthumb -ffreestanding \
        -fno-builtin -Wall -O2 -fno-strict-aliasing -DHOST_KERNEL_XH3EDF $options \
        -Itest/host -I"$K" -c "$K/EscapementHardXh3edf.c" -o /dev/null 2>>"$LOG"
done
if grep -q -E "warning:|error:" "$LOG"; then
    cat "$LOG"
    exit 1
fi
echo "no warning"
