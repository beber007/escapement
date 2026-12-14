#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# Build the images the board checks run (tools/board_ci.sh), the Pico's and the UNO Q's
# STM32U5's and the Pico 2's, on both its pairs of cores, into OUT/<check>_<kernel>/, and that of the PPK2's measurement: by the CI, which hands them to the bench as an
# artifact, so that the bench needs no compiler, or by the bench itself.
#
#   tools/board_images.sh OUT
#
# The cost and the timer events are measured with the counters of the example on, which
# it ships off: the configuration is changed for those images, and put back after.
set -eu

OUT=$1
PICO=Escapement/CORTEX-Mx/RP2040/Examples/pico
CONFIG=$PICO/Escapement_Config.h
SAVED=$(mktemp)
cp "$CONFIG" "$SAVED"
trap 'cp "$SAVED" "$CONFIG"; rm -f "$SAVED"' EXIT
mkdir -p "$OUT"

# image CHECK KERNEL IMAGE MAKE-ARGUMENTS COUNTERS
image() {
    cp "$SAVED" "$CONFIG"
    if [ "$5" = counters ]; then
        # No sed -i: GNU and BSD disagree on it.
        sed 's|^//#define ESCAPEMENT_MEASURE_SCHEDULING_COST|#define ESCAPEMENT_MEASURE_SCHEDULING_COST|' \
            "$SAVED" >"$CONFIG"
    fi
    make -s -C "$PICO" clean >/dev/null
    # shellcheck disable=SC2086
    make -s -C "$PICO" $4 "build/$3.elf" >/dev/null
    mkdir -p "$OUT/$1_$2"
    cp "$PICO/build/$3.elf" "$OUT/$1_$2/"
    echo "$1_$2: $3 ($4)"
}

image fourslot hard FourSlotCoresPico "" plain
image fourslot pa   FourSlotCoresPico "KERNEL=PA" plain
image cost     hard TaskLEDPico "" counters
image events   hard TestTimerEventPico "TRACE=1" counters
image events   soft TestTimerEventPico "KERNEL=SOFT TRACE=1" counters
image events   pa   TestTimerEventPico "KERNEL=PA TRACE=1" counters
image dvfs     pa   BenchDVFSPico "KERNEL=PA" plain
make -s -C "$PICO" clean >/dev/null
# The STM32U5 of the UNO Q: its endurance test and the idle task in Stop 2, which
# tools/unoq_check.sh runs.
U5=Escapement/CORTEX-Mx/STM32U5/Examples/uno-q
make -s -C "$U5" clean >/dev/null
make -s -C "$U5" build/SoakU5.elf build/SleepU5.elf build/SleepNoHSEU5.elf >/dev/null
mkdir -p "$OUT/soak_u5"
cp "$U5/build/SoakU5.elf" "$U5/build/SleepU5.elf" "$U5/build/SleepNoHSEU5.elf" \
   "$OUT/soak_u5/"
make -s -C "$U5" clean >/dev/null
echo "soak_u5: SoakU5 SleepU5 SleepNoHSEU5"
# The NUCLEO-U385RG-Q plugged into the UNO Q: the same two, which BOARD=u3
# tools/unoq_check.sh runs.
U3=Escapement/CORTEX-Mx/STM32U3/Examples/nucleo-u385
make -s -C "$U3" clean >/dev/null
make -s -C "$U3" build/SoakU3.elf build/SleepU3.elf >/dev/null
mkdir -p "$OUT/soak_u3"
cp "$U3/build/SoakU3.elf" "$U3/build/SleepU3.elf" "$OUT/soak_u3/"
# The long run's image, from the flash (tools/unoq_check.sh).
make -s -C "$U3" FLASH=1 build-flash/SoakU3.elf >/dev/null
mkdir -p "$OUT/soak_u3/flash"
cp "$U3/build-flash/SoakU3.elf" "$OUT/soak_u3/flash/"
make -s -C "$U3" clean >/dev/null
make -s -C "$U3" FLASH=1 clean >/dev/null
echo "soak_u3: SoakU3 SleepU3, SoakU3 in the flash"
# The same two under the power-aware kernel, checked before them, without a long run.
make -s -C "$U3" KERNEL=PA build/SoakU3.elf build/SleepU3.elf >/dev/null
mkdir -p "$OUT/soak_u3_pa"
cp "$U3/build/SoakU3.elf" "$U3/build/SleepU3.elf" "$OUT/soak_u3_pa/"
make -s -C "$U3" clean >/dev/null
echo "soak_u3_pa: SoakU3 SleepU3 (KERNEL=PA)"
# The Pico 2: the six examples that count in memory, which tools/pico2_check.py runs, and
# the two of the UART, which tools/pico2_uart.py runs.
PICO2=Escapement/CORTEX-Mx/RP2350/Examples/pico2
PICO2_IMAGES="FourSlotCoresPico2 ThreeSlotCoresPico2 FIFOCoresPico2 IPCPico2 SoakPico2 LitmusPico2"
PICO2_IMAGES="$PICO2_IMAGES UARTEchoPico2 UARTSendersPico2"
make -s -C "$PICO2" clean >/dev/null
# shellcheck disable=SC2046  # one target per image
make -s -C "$PICO2" $(for i in $PICO2_IMAGES; do echo "build/$i.elf"; done) >/dev/null
mkdir -p "$OUT/pico2"
for i in $PICO2_IMAGES; do cp "$PICO2/build/$i.elf" "$OUT/pico2/"; done
make -s -C "$PICO2" clean >/dev/null
echo "pico2: $PICO2_IMAGES"
# The same eight on its Hazard3 cores (docs/riscv.md), with the RISC-V toolchain that
# RISCV_CROSS_COMPILE names, riscv64-elf- by default.
make -s -C "$PICO2" ARCH=riscv clean >/dev/null
# shellcheck disable=SC2046  # one target per image
make -s -C "$PICO2" ARCH=riscv $(for i in $PICO2_IMAGES; do echo "build-riscv/$i.elf"; done) \
    >/dev/null
mkdir -p "$OUT/pico2_riscv"
for i in $PICO2_IMAGES; do cp "$PICO2/build-riscv/$i.elf" "$OUT/pico2_riscv/"; done
make -s -C "$PICO2" ARCH=riscv clean >/dev/null
echo "pico2_riscv: $PICO2_IMAGES (ARCH=riscv)"
# Under the power-aware kernel, on its Arm cores (#23): three of those examples, and
# BenchDVFSPico2, which times each change of speed.
PICO2_PA_IMAGES="FourSlotCoresPico2 IPCPico2 SoakPico2 BenchDVFSPico2"
make -s -C "$PICO2" KERNEL=PA clean >/dev/null
# shellcheck disable=SC2046  # one target per image
make -s -C "$PICO2" KERNEL=PA $(for i in $PICO2_PA_IMAGES; do echo "build/$i.elf"; done) \
    >/dev/null
mkdir -p "$OUT/pico2_pa"
for i in $PICO2_PA_IMAGES; do cp "$PICO2/build/$i.elf" "$OUT/pico2_pa/"; done
make -s -C "$PICO2" clean >/dev/null
echo "pico2_pa: $PICO2_PA_IMAGES (KERNEL=PA)"
# Not a check: SleepU5 alternating 30 s in Stop 2 and 30 s in Sleep, for the PPK2
# (docs/stm32u5.md), built at each commit so that it is known to build, and at hand.
make -s -C "$U5" PHASES=30 build/SleepU5.elf >/dev/null
mkdir -p "$OUT/ppk2_u5"
cp "$U5/build/SleepU5.elf" "$OUT/ppk2_u5/SleepU5-phases30.elf"
make -s -C "$U5" clean >/dev/null
echo "ppk2_u5: SleepU5 PHASES=30"
# The same for the NUCLEO-U575ZI-Q, whose jumper gives the MCU's current alone.
NUCLEO=Escapement/CORTEX-Mx/STM32U5/Examples/nucleo-u575
make -s -C "$NUCLEO" clean >/dev/null
make -s -C "$NUCLEO" PHASES=30 build/SleepU5.elf build/SleepU5Flash.elf >/dev/null
cp "$NUCLEO/build/SleepU5.elf" "$OUT/ppk2_u5/SleepU5-nucleo-phases30.elf"
cp "$NUCLEO/build/SleepU5Flash.elf" "$OUT/ppk2_u5/SleepU5Flash-nucleo-phases30.elf"
make -s -C "$NUCLEO" clean >/dev/null
make -s -C "$NUCLEO" PHASES=30 SMPS=1 build/SleepU5.elf build/SleepU5Flash.elf >/dev/null
cp "$NUCLEO/build/SleepU5.elf" "$OUT/ppk2_u5/SleepU5-nucleo-smps-phases30.elf"
cp "$NUCLEO/build/SleepU5Flash.elf" "$OUT/ppk2_u5/SleepU5Flash-nucleo-smps-phases30.elf"
make -s -C "$NUCLEO" clean >/dev/null
echo "ppk2_u5: SleepU5 PHASES=30, NUCLEO-U575ZI-Q, LDO and SMPS, in SRAM and in the flash"
# The same for the NUCLEO-U385RG-Q, whose JP4 gives the MCU's current alone, with
# MSIPLL0FAST and without (docs/stm32u3.md).
make -s -C "$U3" clean >/dev/null
make -s -C "$U3" PHASES=30 build/SleepU3Flash.elf >/dev/null
mkdir -p "$OUT/ppk2_u3"
cp "$U3/build/SleepU3Flash.elf" "$OUT/ppk2_u3/SleepU3Flash-phases30.elf"
make -s -C "$U3" clean >/dev/null
make -s -C "$U3" PHASES=30 FAST=1 build/SleepU3Flash.elf >/dev/null
cp "$U3/build/SleepU3Flash.elf" "$OUT/ppk2_u3/SleepU3Flash-fast-phases30.elf"
make -s -C "$U3" clean >/dev/null
echo "ppk2_u3: SleepU3Flash PHASES=30, with and without FAST=1"
# Not a check either: the endurance test for a long run on that board (board_ci.md).
make -s -C "$NUCLEO" build/SoakU5.elf >/dev/null
mkdir -p "$OUT/soak_nucleo"
cp "$NUCLEO/build/SoakU5.elf" "$OUT/soak_nucleo/"
make -s -C "$NUCLEO" clean >/dev/null
echo "soak_nucleo: SoakU5, NUCLEO-U575ZI-Q"
"${CROSS_COMPILE:-arm-none-eabi-}gcc" --version | head -1 >"$OUT/compiler"
"${RISCV_CROSS_COMPILE:-riscv64-elf-}gcc" --version | head -1 >>"$OUT/compiler"
