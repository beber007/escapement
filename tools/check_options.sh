#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# Each example's Makefile refuses an option it does not take
# (Escapement/CORTEX-Mx/Options.mk, #86). It refuses a KERNEL and an ARCH it does not
# build, a SCHEDULER or a POWER the code does not name (#92), a SCHEDULER the power
# policy would replace (#96), a switch other than 1 (#255), an option given without
# the one it depends on, a count of 0 (#257) or past its MOST_ (#272), and on the
# Pico and the Pico 2 a LIVE other than 4 (#91). It still takes the options the CI and
# the tools pass it. A Makefile that dropped an option built another image without a
# word: in #84, a mutant of the DM code built under EDF passed for missed. Last, each
# Makefile that takes FLASH=1 removes the images of the other memory from a B= the two
# builds share (#243), and each Makefile those of the compiler of another
# CROSS_COMPILE, or of a linker script edited since (#249), but none under make -n
# (#267). Another compiler of the same name, updated or found first in the PATH, is
# not seen. The host tests' Makefile and the litmus bench's make a binary again when
# the command that made it changes (#256). Nothing is compiled: make -n runs for the
# options, make runs on the file of the flags, which reading an example's Makefile
# writes, and the rules of the binaries run a stand-in for the compiler. No toolchain is
# needed. On an M1 Mac, 26 s, and 3 min 4 s in the background, under taskpolicy -b
# (2026-12-24).
set -u
cd "$(dirname "$0")/.." || exit 1
M=Escapement/CORTEX-Mx
# Every option a Makefile reads, those of the host tests and of the litmus bench with
# them, so that one exported for something else changes nothing: the cases below that
# need one export it.
unset CC OPT SANITIZE BUILD SKIP ARGS CROSS_COMPILE RISCV_CROSS_COMPILE
# shellcheck disable=SC2046
unset $(sed -n '/^ALL_OPTIONS/,/[^\\]$/p' $M/Options.mk |
        sed 's/ALL_OPTIONS *=//; s/\\//')
P=$M/RP2040/Examples/pico
P2=$M/RP2350/Examples/pico2
U3=$M/STM32U3/Examples/nucleo-u385
U5=$M/STM32U5/Examples/nucleo-u575
Q=$M/STM32U5/Examples/uno-q
DM=SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
failed=0

# check taken|refused DIR [ARGS...]: a refusal counts only with a message that says
# why, Options.mk's or the Makefile's own, not any other failure of make. CHECK_ENV's
# assignments, one a word, are put in make's environment.
CHECK_ENV=
check() {
    want=$1 dir=$2
    shift 2
    # shellcheck disable=SC2086  # one assignment a word, or none
    if err=$(env $CHECK_ENV make -n -C "$dir" "$@" 2>&1 >/dev/null); then
        got=taken
    elif printf '%s' "$err" |
         grep -qE '\*\*\* .*(is not|not ported|does not take)'; then
        got=refused
    else
        got="failed ($(printf '%s' "$err" | tail -1))"
    fi
    if [ "$got" != "$want" ]; then
        echo "${dir#"$M"/} $*: $got, should be $want"
        failed=1
    fi
}

for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    check taken "$d"
    check taken "$d" "$DM"
    check taken "$d" KERNEL=SOFT "$DM"
    check refused "$d" KERNEL=soft
    check refused "$d" KERNEL=HARD
    check refused "$d" "KERNEL=SOFT PA"
done
for d in "$P" "$P2" "$U3"; do
    check taken "$d" KERNEL=PA POWER=DRA
    check taken "$d" KERNEL=PA SLEEP_SPEED=0
done
for d in "$U5" "$Q"; do
    check refused "$d" KERNEL=PA
done
# BUDGET is the kernel on Xh3edf's alone (#238).
check taken "$P2" ARCH=riscv KERNEL=XH3EDF BUDGET=1
check taken "$P2" ARCH=riscv KERNEL=XH3EDF LIVE=4 BUDGET=1
check refused "$P2" ARCH=riscv BUDGET=1
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    check refused "$d" BUDGET=1
done
# So is WINDOWS (#238).
check taken "$P2" ARCH=riscv KERNEL=XH3EDF WINDOWS=1
check taken "$P2" ARCH=riscv KERNEL=XH3EDF LIVE=4 BUDGET=1 WINDOWS=1
check refused "$P2" ARCH=riscv WINDOWS=1
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    check refused "$d" WINDOWS=1
done
# LEAD is the kernel on Xh3edf's too, a count of ticks (#285).
check taken "$P2" ARCH=riscv KERNEL=XH3EDF LEAD=1
# FIRM=1, the (m,k)-firm tasks of the kernel on Xh3edf, with its windows and under DM.
check taken "$P2" ARCH=riscv KERNEL=XH3EDF FIRM=1 WINDOWS=1 SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
check refused "$P2" FIRM=1
for d in "$P" "$U3" "$U5" "$Q"; do
    check refused "$d" FIRM=1
done
check refused "$P2" ARCH=riscv KERNEL=SOFT FIRM=1
for v in BUDGET=1 LEAD=1 LIVE=4 "BUDGET=1 UMODE=1"; do
    check refused "$P2" ARCH=riscv KERNEL=XH3EDF FIRM=1 $v
done
check taken "$P2" ARCH=riscv KERNEL=XH3EDF LEAD=65535
check taken "$P2" ARCH=riscv KERNEL=XH3EDF LIVE=4 BUDGET=1 WINDOWS=1 UMODE=1 LEAD=2
for v in 0 01 65536 1x; do
    check refused "$P2" ARCH=riscv KERNEL=XH3EDF "LEAD=$v"
done
check refused "$P2" ARCH=riscv LEAD=1
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    check refused "$d" LEAD=1
done
# UMODE needs the budgets too: a user task that loops must be cut (#238).
check taken "$P2" ARCH=riscv KERNEL=XH3EDF BUDGET=1 UMODE=1
check taken "$P2" ARCH=riscv KERNEL=XH3EDF LIVE=4 BUDGET=1 WINDOWS=1 UMODE=1
check refused "$P2" ARCH=riscv KERNEL=XH3EDF UMODE=1
check refused "$P2" ARCH=riscv UMODE=1
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    check refused "$d" UMODE=1
done
# SLEEP_SPEED is read by the power-aware kernel alone: another kernel dropped it. A
# point the port does not have is refused by the Makefile.
for d in "$P" "$P2" "$U3"; do
    check refused "$d" SLEEP_SPEED=0
    check refused "$d" KERNEL=SOFT SLEEP_SPEED=0
    check refused "$d" KERNEL=PA SLEEP_SPEED=7
    check refused "$d" KERNEL=PA SLEEP_SPEED=-1
done
# A switch is 1 or not given: the Makefiles' ifdef would take 0 for 1, and build an
# image below the specified voltage for KERNEL=PA UNDERVOLT=0 (#255). RUN is one on the
# Pico and the Pico 2, and a time on the STM32s.
switch() {   # DIR OPTION [ARGS...]
    in=$1 option=$2
    shift 2
    for v in 0 no "1 1"; do
        check refused "$in" "$option=$v" "$@"
    done
    check taken "$in" "$option=1" "$@"
    check taken "$in" "$option=" "$@"
}
for o in FLASH SLEEP_GATE TRACE WCET; do
    switch "$P" "$o"
    switch "$P2" "$o"
done
switch "$P" UNDERVOLT KERNEL=PA
switch "$P" RUN KERNEL=PA sleep
switch "$P2" RUN
switch "$P2" DEEP
switch "$P2" BUDGET ARCH=riscv KERNEL=XH3EDF
switch "$P2" WINDOWS ARCH=riscv KERNEL=XH3EDF
switch "$P2" FIRM ARCH=riscv KERNEL=XH3EDF
switch "$P2" UMODE ARCH=riscv KERNEL=XH3EDF BUDGET=1
for o in FAST FLASH TRACE WCET; do
    switch "$U3" "$o"
done
for o in FLASH NOHSE SMPS; do
    switch "$U5" "$o"
done
for o in NOHSE TRACE WCET; do
    switch "$Q" "$o"
done
for d in "$U3" "$U5" "$Q"; do
    check taken "$d" PHASES=30 RUN=80000
done
# An option no image of the build reads was dropped without a word (#257), a count of 0
# divided by zero in the image or misplaced the end of a phase, C read one that begins
# with 0 in octal, and RUN_VSEL took any voltage. SleepPico, which alone reads RUN and
# PHASE_PERIODS on the Pico, is not among the images make builds without a target.
for o in UNDERVOLT=1 RUN=1 PHASE_PERIODS=20; do
    check refused "$P" "$o"
    check refused "$P" KERNEL=SOFT "$o"
done
for o in RUN=1 PHASE_PERIODS=20; do
    check refused "$P" KERNEL=PA "$o"
    check refused "$P" KERNEL=PA "$o" bench
    check refused "$P" KERNEL=SOFT "$o" sleep
    check taken "$P" KERNEL=PA "$o" sleep
    check taken "$P" KERNEL=PA "$o" build/SleepPico.elf
    check taken "$P" KERNEL=PA "$o" build/SleepPico.bin
    check taken "$P" "$o" clean
    check refused "$P" "$o" clean all
done
check taken "$P" KERNEL=PA UNDERVOLT=1
check refused "$P" KERNEL=PA RUN=1 PHASE_PERIODS=20 sleep
check refused "$P2" RUN=1 PHASE_PERIODS=20
check refused "$P2" RUN=1 DEEP=1
check taken "$P2" DEEP=1 PHASE_PERIODS=20
check refused "$P2" RUN_VSEL=9
for v in 0 8 12 15 "9 10"; do
    check refused "$P2" RUN=1 "RUN_VSEL=$v"
done
for v in 9 10 11; do
    check taken "$P2" RUN=1 "RUN_VSEL=$v"
done
for d in "$U3" "$U5" "$Q"; do
    check refused "$d" RUN=80000
    check refused "$d" WAKE=2200
    check taken "$d" PHASES=30 WAKE=2200
done
check refused "$U3" KERNEL=PA DVFS_PHASE_S=2
for v in 0 00 010 -1 2s "1 2"; do
    check refused "$P" KERNEL=PA "PHASE_PERIODS=$v" sleep
    check refused "$P2" "PHASE_PERIODS=$v"
    check refused "$U3" "DVFS_PHASE_S=$v"
    for d in "$U3" "$U5" "$Q"; do
        check refused "$d" "PHASES=$v"
        check refused "$d" PHASES=30 "WAKE=$v"
        check refused "$d" PHASES=30 "RUN=$v"
    done
done
# The largest of each (MOST_ in Options.mk, #272).
for d in "$U3" "$U5" "$Q"; do
    check taken "$d" PHASES=2147 WAKE=4999
    check taken "$d" PHASES=30 RUN=90000
    for o in WAKE=5000 RUN=90001 RUN=99999999999999999999; do
        check refused "$d" PHASES=30 "$o"
    done
    check refused "$d" PHASES=2148
done
check taken "$P" KERNEL=PA PHASE_PERIODS=1000000 sleep
check refused "$P" KERNEL=PA PHASE_PERIODS=1000001 sleep
check taken "$P2" PHASE_PERIODS=1000000
check refused "$P2" PHASE_PERIODS=1000001
# With a space after it, riscv built the Arm images (#274).
check refused "$P2" "ARCH=riscv "
check taken "$U3" DVFS_PHASE_S=2
check taken "$U3" DVFS_PHASE_S=100000
check refused "$U3" DVFS_PHASE_S=100001
check taken "$U5" PHASES=10
# A KERNEL that is none of the names, from the environment, built the hard kernel
# (#257).
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    CHECK_ENV=KERNEL=soft check refused "$d"
    CHECK_ENV=KERNEL=SOFT check taken "$d"
    CHECK_ENV=
    # Nor does an option of the environment escape what it needs.
    case $d in
        "$P") CHECK_ENV=UNDERVOLT=1 ;;
        "$P2") CHECK_ENV=RUN_VSEL=9 ;;
        *) CHECK_ENV=RUN=80000 ;;
    esac
    check refused "$d"
    CHECK_ENV=
    # With a space after it, SOFT passed for a name and built the hard kernel.
    check refused "$d" "KERNEL=SOFT "
    export KERNEL="SOFT "
    check refused "$d"
    unset KERNEL
done
# From the environment too, where ifdef reads it as well.
CHECK_ENV=FLASH=0
for d in "$P" "$P2" "$U3" "$U5"; do
    check refused "$d"
done
check taken "$Q"
# Nor does a SWITCHES of the environment add RUN to the STM32s' switches.
CHECK_ENV=SWITCHES=RUN
for d in "$U3" "$U5" "$Q"; do
    check taken "$d" PHASES=30 RUN=80000
done
CHECK_ENV=
# A space, which make drops on its command line, ifdef takes from the environment.
export FLASH=' '
check refused "$P"
unset FLASH
# SCHEDULER and POWER take the names of the code only. The compiler would take another
# word for 0, and build a kernel nobody asked for (#92).
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    check taken "$d" SCHEDULER=EARLIEST_DEADLINE_FIRST
    check refused "$d" SCHEDULER=DM
    check refused "$d" SCHEDULER=2
    check refused "$d" SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
    check refused "$d" "SCHEDULER=EARLIEST_DEADLINE_FIRST DEADLINE_MONOTONIC_SCHEDULING"
done
for d in "$P" "$P2" "$U3"; do
    check taken "$d" KERNEL=PA SCHEDULER=EARLIEST_DEADLINE_FIRST
    check taken "$d" KERNEL=PA SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
    check taken "$d" KERNEL=PA SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
    check refused "$d" KERNEL=PA SCHEDULER=DM
    check refused "$d" KERNEL=SOFT SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
    for v in NONE OTE DR_OTE DM_SLACK; do
        check taken "$d" KERNEL=PA POWER=$v
    done
    check refused "$d" KERNEL=PA POWER=DRAA
    check refused "$d" KERNEL=PA POWER=1
    check refused "$d" KERNEL=PA "POWER=DRA OTE"
    check refused "$d" POWER=DRA
    check refused "$d" KERNEL=SOFT POWER=DRA
    # DRA and DR_OTE build EDF*, DM_SLACK deadline-monotonic scheduling, whatever the
    # SCHEDULER: EscapementHardPA.h replaced another one given without a word (#96).
    for v in DRA DR_OTE; do
        check taken "$d" KERNEL=PA POWER=$v SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
        check refused "$d" KERNEL=PA POWER=$v SCHEDULER=EARLIEST_DEADLINE_FIRST
        check refused "$d" KERNEL=PA POWER=$v SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
    done
    check taken "$d" KERNEL=PA POWER=DM_SLACK SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
    check refused "$d" KERNEL=PA POWER=DM_SLACK SCHEDULER=EARLIEST_DEADLINE_FIRST
    check refused "$d" KERNEL=PA POWER=DM_SLACK SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
    for v in NONE OTE; do
        check taken "$d" KERNEL=PA POWER=$v SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
        check taken "$d" KERNEL=PA POWER=$v SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
    done
    check taken "$d" KERNEL=PA POWER=DRA "SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR "
done
# The pair is checked wherever each comes from: the Makefiles pass both to the compiler
# from the environment too (#96).
export POWER=DRA
check refused "$P" KERNEL=PA SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
check taken "$P" KERNEL=PA
unset POWER
export SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
check taken "$U3" KERNEL=PA POWER=DM_SLACK
check refused "$U3" KERNEL=PA POWER=DRA
export KERNEL=PA POWER=DR_OTE
check refused "$U3"
unset SCHEDULER KERNEL POWER
# The hard kernel does not read POWER: the pair is not checked there.
export POWER=DRA SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
check taken "$P"
export POWER='DRA DM_SLACK' SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
check taken "$P" KERNEL=PA
unset POWER SCHEDULER
for d in "$P" "$P2"; do
    check taken "$d" FLASH=1 LIVE=4 WCET=1
    # LIVE=4 builds LiveTasksPico or LiveTasksPico2, whose pool is of four tasks.
    # Another value built the pool into every image and not the example (#91).
    check refused "$d" LIVE=2
    check refused "$d" LIVE=four
    check refused "$d" "LIVE=4 4"
    check taken "$d" "LIVE=4 "
    check taken "$d" LIVE=
    check taken "$d" TRACE=1
    check taken "$d" SLEEP_GATE=1
    for o in MHZ=16 PHASES=30 SMPS=1 FAST=1 NOHSE=1 WAKE=1; do
        check refused "$d" "$o"
    done
done
check taken "$P" KERNEL=PA sleep RUN=1 UNDERVOLT=1
check taken "$P" KERNEL=PA sleep UNDERVOLT=1 PHASE_PERIODS=20
check refused "$P" ARCH=riscv
# Under KERNEL=PA the Pico 2 builds neither IdlePico2 nor SleepPico2, the images of
# these options; nor the Hazard3 cores yet (#23).
for o in SLEEP_GATE=1 DEEP=1 RUN=1 RUN_VSEL=9 PHASE_PERIODS=20; do
    check refused "$P2" KERNEL=PA "$o"
done
check refused "$P2" ARCH=riscv B=build-riscv KERNEL=PA
check taken "$P2" ARCH=riscv B=build-riscv KERNEL=SOFT
# Under ARCH=riscv, the images are built in SRAM, KERNEL, SCHEDULER, LIVE, BUDGET,
# WINDOWS, LEAD and UMODE their only options so far (#77): LIVE since LiveTasksPico2
# passed on the Pico 2's Hazard3 cores (2026-12-17). Only SleepPico2 reads DEEP, RUN,
# RUN_VSEL and PHASE_PERIODS, and ARCH=riscv does not build it (#90).
for o in FLASH=1 TRACE=1 WCET=1 SLEEP_GATE=1 DEEP=1 RUN=1 RUN_VSEL=9 \
         PHASE_PERIODS=20; do
    check refused "$P2" ARCH=riscv B=build-riscv "$o"
done
check taken "$P2" ARCH=riscv B=build-riscv LIVE=4
check refused "$P2" ARCH=riscv B=build-riscv LIVE=2
check taken "$P2" ARCH=riscv B=build-riscv FLASH= TRACE= WCET= LIVE= SLEEP_GATE= DEEP= \
    RUN= RUN_VSEL= PHASE_PERIODS=
# KERNEL=XH3EDF, escapement-core's Hazard3 (#207): under ARCH=riscv only, EDF or DM,
# LIVE=4 only, as the hard kernel; no other Makefile names it.
check taken "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF
check taken "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF SCHEDULER=EARLIEST_DEADLINE_FIRST
check refused "$P2" KERNEL=XH3EDF
check taken "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF "$DM"
check refused "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF \
    SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR
check taken "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF LIVE=4
check refused "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF LIVE=2
check refused "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF LIVE=4 "$DM"
# With LIVE=4, LiveTasksPico2 alone, named or not: the pool takes four of the unit's
# eight slots, and another image would lose tasks without a word.
check taken "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF LIVE=4 build-riscv/LiveTasksPico2.elf
check refused "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF LIVE=4 build-riscv/SoakPico2.elf
check refused "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF LIVE=4 build-riscv/SoakPico2.bin
# LIVE=4 from the environment: KERNEL=XH3EDF would build LiveTasksPico2 alone in place
# of its other images, without a word; it must be given on the command line. The
# hard kernel takes it from there as from the command line (#91).
CHECK_ENV=LIVE=4
check refused "$P2" ARCH=riscv B=build-riscv KERNEL=XH3EDF
check taken "$P2" ARCH=riscv B=build-riscv
check taken "$P2"
CHECK_ENV=
for d in "$P" "$U3" "$U5" "$Q"; do
    check refused "$d" KERNEL=XH3EDF
done
check refused "$P2" ARCH=arm
check refused "$P2" UNDERVOLT=1
check refused "$P2" POWER=DRA
check taken "$U3" MHZ=48 PHASES=30 FAST=1 build/SleepU3Flash.elf
check taken "$U3" KERNEL=PA FLASH=1 PHASES=30 TRACE=1
check taken "$U5" PHASES=30 SMPS=1 MHZ=16 FLASH=1
check taken "$Q" PHASES=30 TRACE=1 WCET=1 NOHSE=1
check refused "$U5" TRACE=1
check refused "$U5" WCET=1
check refused "$Q" FLASH=1
# Given empty, an option is not set. ifdef takes it for absent, and so does Options.mk.
check taken "$U5" TRACE=
check taken "$Q" FLASH=
for d in "$U3" "$U5" "$Q"; do
    for o in LIVE=4 SLEEP_GATE=1 UNDERVOLT=1 ARCH=riscv RUN_VSEL=1 DEEP=1; do
        check refused "$d" "$o"
    done
done
# Set in the environment for something else, ARCH is not taken for an option.
export ARCH=x86_64
check taken "$U3"
unset ARCH
# Nor is POWER. Under KERNEL=PA, EscapementHardPA.h refuses a name it does not define
# when it is compiled, which make -n does not do (test/host, make refused).
export POWER=performance
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    check taken "$d"
done
check taken "$P" KERNEL=SOFT
unset POWER
# LIVE is checked wherever it comes from: set there, it goes into every image (#91).
export LIVE=2
check refused "$P"
check refused "$P2"
export LIVE=4
check taken "$P"
check taken "$P2"
export LIVE=' '
check taken "$P"
unset LIVE

# FLASH=1 and its absence in one B=, each after the other: the image the build before
# left must go, linked for the other memory. $B/flags is the target, which make writes
# as it reads the Makefile, so nothing is compiled. The same build again keeps the
# image.
B=$(mktemp -d) || exit 1
trap 'rm -rf "$B"' EXIT
# built DIR FLASH: reads the Makefile as a build does, FLASH empty for the SRAM.
built() {
    make -s -C "$1" "B=$B" "$B/flags" "FLASH=$2" >/dev/null || failed=1
}
for d in "$P" "$P2" "$U3" "$U5"; do
    for flash in 1 ''; do
        if [ -n "$flash" ]; then before=''; else before=1; fi
        built "$d" "$before"
        : > "$B/image.elf"
        built "$d" "$before"
        if [ ! -e "$B/image.elf" ]; then
            echo "${d#"$M"/} FLASH=$before twice: the image removed, should be kept"
            failed=1
        fi
        : > "$B/image.elf"
        built "$d" "$flash"
        if [ -e "$B/image.elf" ]; then
            echo "${d#"$M"/} FLASH=$flash after FLASH=$before: the image kept"
            failed=1
        fi
    done
done

# So must an image of another CROSS_COMPILE, and one linked before a script of its
# port was edited (#249): on a copy of each Makefile and of its port's scripts, to edit
# them, and since the UNO Q's takes no B=. The compilers named are not there: none is
# run.
with() {   # with OPTIONS...: reads the copy's Makefile as a build does
    make -s -C "$copy" build/flags "$@" >/dev/null || failed=1
}
kept() {   # kept WHAT: the image must be there still
    if [ ! -e "$copy/build/image.elf" ]; then
        echo "${d#"$M"/} $1: the image removed, should be kept"
        failed=1
    fi
    : > "$copy/build/image.elf"
}
gone() {   # gone WHAT: the image must have gone
    if [ -e "$copy/build/image.elf" ]; then
        echo "${d#"$M"/} $1: the image kept"
        failed=1
    fi
    : > "$copy/build/image.elf"
}
quoted="CROSS_COMPILE='/other (one)/arm-none-eabi-'"
for d in "$P" "$P2" "$U3" "$U5" "$Q"; do
    copy=$B/port/${d#"$M"/}
    mkdir -p "$copy/build"
    cp "$M/Options.mk" "$B/port"
    cp "$d/Makefile" "$copy"
    cp "$d"/../../*.ld "$copy/../.."
    with
    : > "$copy/build/image.elf"
    with
    kept "twice"
    for script in "$copy"/../../*.ld; do
        echo "/* edited */" >> "$script"
        with
        gone "after an edit of ${script##*/}"
    done
    with CROSS_COMPILE=/other/arm-none-eabi-
    gone "with another CROSS_COMPILE"
    with "$quoted"
    gone "with a CROSS_COMPILE in quotes"
    with "$quoted"
    kept "twice with a CROSS_COMPILE in quotes"
    with "$quoted" KERNEL=SOFT
    gone "with KERNEL=SOFT and a CROSS_COMPILE in quotes"
    with
    : > "$copy/build/image.elf"
    with LDFLAGS=-nostdlib
    gone "with other LDFLAGS"
    # Kept in the flags, they must reach each link too (#257).
    links=$(make -C "$d" -n -B LDFLAGS=-nostdlib 2>/dev/null | grep -e ' -T') || true
    if [ -z "$links" ] ||
       printf '%s\n' "$links" | grep -qve '^[^ ]*gcc -nostdlib -o '; then
        echo "${d#"$M"/}: a link without the LDFLAGS given"
        failed=1
    fi
    # The rules make does not run without a target too: one link a .elf, all alike.
    if [ "$(grep -c '\.elf *:' "$d/Makefile")" != \
         "$(grep -c '^	$(CC) $(LDFLAGS) -o .* -T' "$d/Makefile")" ]; then
        echo "${d#"$M"/}: the rule of an .elf that does not link with \$(LDFLAGS)"
        failed=1
    fi
    # make -n only prints, whatever the other options (#267); a value is not an option.
    for o in -n "-n --no-print-directory" "--no-print-directory -n" "-n -k" "-j2 -n" \
             "-n --no-print-directory --warn-undefined-variables" \
             "-n -S --no-print-directory"; do
        with
        : > "$copy/build/image.elf"
        # Without the warnings of --warn-undefined-variables, which say nothing here.
        # shellcheck disable=SC2086  # one option a word
        with $o CROSS_COMPILE=/other/arm-none-eabi- 2>"$B/warnings"
        grep -v ': warning: undefined variable' "$B/warnings" >&2 || true
        kept "under make $o with another CROSS_COMPILE"
    done
    with --no-print-directory "CROSS_COMPILE='/other -n --no-print-directory -n/gcc-'"
    gone "under --no-print-directory with a CROSS_COMPILE that holds -n"
    with -k "$quoted"
    gone "under -k with a CROSS_COMPILE in quotes"
    with
    : > "$copy/build/image.elf"
    with -n --no-print-directory space=x CROSS_COMPILE=/other/arm-none-eabi-
    kept "under make -n --no-print-directory with space=x"
    # Not make -n either: a directory's name, a variable of the same name, the value of
    # -O, which GNU make takes from 4.0 on.
    with
    : > "$copy/build/image.elf"
    with -I "/x/my new dir" CROSS_COMPILE=/other/arm-none-eabi-
    gone "under -I with a directory in quotes"
    with
    : > "$copy/build/image.elf"
    with DRY_RUN=1 CROSS_COMPILE=/other/arm-none-eabi-
    gone "with DRY_RUN=1"
    if make -Oline --version >/dev/null 2>&1; then
        with
        : > "$copy/build/image.elf"
        with -Oline CROSS_COMPILE=/other/arm-none-eabi-
        gone "under -Oline"
    fi
done
# The Pico 2's Hazard3 cores, their compiler and their scripts.
d=$P2 copy=$B/port/${P2#"$M"/} scripts=RISC-V/RP2350
mkdir -p "$B/$scripts"
cp Escapement/$scripts/*.ld "$B/$scripts"
with ARCH=riscv B=build
: > "$copy/build/image.elf"
with ARCH=riscv B=build
kept "ARCH=riscv twice"
for script in "$B/$scripts"/*.ld; do
    echo "/* edited */" >> "$script"
    with ARCH=riscv B=build
    gone "ARCH=riscv after an edit of ${script##*/}"
done
with ARCH=riscv B=build RISCV_CROSS_COMPILE=/other/riscv64-elf-
gone "with another RISCV_CROSS_COMPILE"
# The binaries of the host tests and of the litmus bench, one of each rule, made by a
# stand-in for the compiler: made again for any change of the command, and only then
# (#256).
cat > "$B/cc one" <<'EOF'
#!/bin/sh
echo made >> "$MADE"
while [ $# -gt 1 ]; do
    if [ "$1" = -o ]; then echo binary > "$2"; fi
    shift
done
EOF
chmod +x "$B/cc one"
cp "$B/cc one" "$B/cc two"
{ cat "$B/cc one"; echo 'exit 1'; } > "$B/cc cut"   # stops once the binary is written
chmod +x "$B/cc cut"
export MADE="$B/made"
# makes COUNT WHAT OPTIONS...: the times the compiler runs for the binary $bin
makes() {
    want=$1 what=$2
    shift 2
    echo start > "$MADE"
    make -s -C "$d" "BUILD=$B/$d" "$B/$d/$bin" "CC='$B/cc one'" "$@" >/dev/null ||
        failed=1
    got=$(grep -c made "$MADE")
    if [ "$got" != "$want" ]; then
        echo "$d $bin $what: made $got times, should be $want"
        failed=1
    fi
}
echo 'int x;' > "$B/other.c"
for case in host/test_scheduler_hard_edf:HARD host/test_ipc_hard:HARD \
            host/test_ipc_soft:SOFT host/test_ipc_pa:PA host/test_ipc_xh3:XH3EDF \
            host/test_xh3edf: host/test_xh3kernel_few:XH3EDF litmus/litmus-0: \
            litmus/slots-0:HARD; do
    d=test/${case%%/*} bin=${case#*/}
    kernel=${bin#*:} bin=${bin%:*}
    makes 1 "first"
    makes 0 "twice"
    makes 1 "with another CC" "CC='$B/cc two'"
    makes 0 "twice with another CC" "CC='$B/cc two'"
    makes 0 "under make -n" -n
    makes 1 "with the first CC again"
    makes 1 "with two spaces in an option" "CC='$B/cc one' '-DX=a  b'"
    makes 1 "with one space there" "CC='$B/cc one' '-DX=a b'"
    makes 1 "with the first CC once more"
    make -s -C "$d" "BUILD=$B/$d" "$B/$d/$bin" "CC='$B/cc cut'" >/dev/null 2>&1
    makes 1 "with the first CC after a build cut short"
    flags=CFLAGS
    [ "$bin" = slots-0 ] && flags=SLOTS_CFLAGS
    for option in $flags=-O3 ${kernel:+"$kernel=$B/other.c"}; do
        makes 1 "with $option" "$option"
        makes 0 "twice with $option" "$option"
    done
done
# The options of one binary, OPT and SANITIZE; the binaries beside it are left alone.
d=test/host bin=test_ipc_soft
makes 1 "with the first options again"
bin=test_scheduler_soft_dm
makes 1 "first"
makes 1 "with options of its own" FLAGS_soft_dm=-DX
makes 1 "with OPT" OPT=-O3
makes 1 "with SANITIZE" SANITIZE=undefined
bin=test_ipc_soft
makes 0 "beside a binary of other options"

[ "$failed" = 0 ] && echo "every Makefile takes its options and refuses the others," \
    "and none keeps an image of another memory, of another CROSS_COMPILE or of a" \
    "linker script edited since; nor do test/host and test/litmus a binary of" \
    "another compiler or of other options; and make -n removes none"
exit "$failed"
