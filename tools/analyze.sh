#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The static analyser of GCC (-fanalyzer) over our C code, compiled as each target
# builds it: the three kernels under both scheduling algorithms, the Cortex-M layer and
# each port, for the Cortex-M0+ of the RP2040 and the Cortex-M33 of the RP2350, of the
# STM32U585 and of the STM32U385; and the kernel on Xh3edf, which only
# escapement-core's Hazard3 runs, for the Cortex-M33 with the host test's layer. It
# follows paths through each function and between them, looking for a null pointer
# dereferenced, a value read before it is set, a leak or a double free: what cppcheck
# (tools/cppcheck.sh) reasons about without following paths. Any warning fails the
# check.
#
#   sh tools/analyze.sh                  CROSS_COMPILE=... to use another toolchain
set -eu
cd "$(dirname "$0")/.."
CC=${CROSS_COMPILE:-arm-none-eabi-}gcc
K=Escapement
M=$K/CORTEX-Mx
LOG=$(mktemp)
trap 'rm -f "$LOG"' EXIT

options=   # added to each compilation: the measuring builds below
analyze() {   # analyze CPU PORT_DIR EXAMPLE_DIR [KERNELS]
    cpu=$1 port=$2 example=$3 kernels=${4:-"HARD SOFT HARD_PA"}
    for kernel in $kernels; do
        # Escapement_Config.h picks the hard kernel when no other is asked for.
        version=; [ "$kernel" = HARD ] || version=-DESCAPEMENT_VERSION_$kernel
        for scheduler in ${SCHEDULERS:-EARLIEST_DEADLINE_FIRST DEADLINE_MONOTONIC_SCHEDULING}; do
            echo "== $cpu, $kernel, $scheduler${options:+, $options}"
            for f in "$K/EscapementHard.c" "$K/EscapementSoft.c" "$K/EscapementHardPA.c" \
                     "$K/Escapement_Port.c" "$M"/*.c "$port"/*.c; do
                $CC -mcpu="$cpu" -mthumb -mfloat-abi=soft -ffreestanding -O2 -fno-strict-aliasing -fanalyzer \
                    $version $options -DSCHEDULER_REAL_TIME_MODE=$scheduler \
                    -I"$example" -I"$port" -I"$M" -I"$K" -c "$f" -o /dev/null 2>>"$LOG"
            done
        done
    done
}
analyze cortex-m0plus "$M/RP2040" "$M/RP2040/Examples/pico"
analyze cortex-m33+nofp "$M/RP2350" "$M/RP2350/Examples/pico2"
analyze cortex-m33+nofp "$M/STM32U5" "$M/STM32U5/Examples/uno-q" "HARD SOFT"
analyze cortex-m33+nofp "$M/STM32U3" "$M/STM32U3/Examples/nucleo-u385"
# The execution times (make WCET=1), on each processor, under the kernels that have them.
options=-DESCAPEMENT_MEASURE_WCET
analyze cortex-m0plus "$M/RP2040" "$M/RP2040/Examples/pico" "HARD SOFT"
analyze cortex-m33+nofp "$M/RP2350" "$M/RP2350/Examples/pico2" "HARD SOFT"
# The pool of tasks created as the kernel runs (make LIVE=4): the hard kernel under EDF,
# with the execution times and without.
for options in -DESCAPEMENT_LIVE_TASKS=4 "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_MEASURE_WCET"; do
    SCHEDULERS=EARLIEST_DEADLINE_FIRST analyze cortex-m0plus "$M/RP2040" "$M/RP2040/Examples/pico" HARD
    SCHEDULERS=EARLIEST_DEADLINE_FIRST analyze cortex-m33+nofp "$M/RP2350" "$M/RP2350/Examples/pico2" HARD
done
# The kernel on Xh3edf (#207), which only escapement-core's Hazard3 runs, make ARCH=riscv
# KERNEL=XH3EDF, where this script builds for the Arm cores: with the host test's layer,
# whose macros reach the model of the unit; with its pool (LIVE=4), with its budgets
# too (BUDGET=1), with user mode besides (UMODE=1), with the early release (LEAD=1),
# with none, and with none or the (m,k)-firm tasks (FIRM=1) under each scheduling.
echo "== cortex-m33+nofp, the kernel on Xh3edf, the host test's layer"
for options in "" -DHOST_SCHEDULER=2 -DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_FIRM \
               "-DESCAPEMENT_FIRM -DHOST_SCHEDULER=2" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_BUDGET" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_BUDGET -DESCAPEMENT_UMODE" \
               "-DESCAPEMENT_LIVE_TASKS=4 -DESCAPEMENT_LEAD=1"; do
    $CC -mcpu=cortex-m33+nofp -mthumb -mfloat-abi=soft -ffreestanding -O2 \
        -fno-strict-aliasing -fanalyzer -DHOST_KERNEL_XH3EDF $options -Itest/host -I"$K" \
        -c "$K/EscapementHardXh3edf.c" -o /dev/null 2>>"$LOG"
done
if grep -q "warning:" "$LOG"; then
    cat "$LOG"
    exit 1
fi
echo "no finding"
