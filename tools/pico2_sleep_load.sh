#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# SleepPico2, IdlePico2 or BusyPico2 loaded on the Pico 2 of the bench and left running,
# for the PPK2 (Examples/pico2/SleepPico2.c, IdlePico2.c), on the UNO Q:
#
#   OPENOCD=~/opt/openocd-rpi/bin/openocd PROBE=probe3 tools/pico2_sleep_load.sh ELF
#   OPENOCD=... PROBE=probe3 tools/pico2_sleep_load.sh --read ELF   # its Results
#   PROBE=probe3 tools/pico2_sleep_load.sh --wake SECONDS   # wakes its DORMANT meanwhile
#
# --wake sends a byte 0x00 every 100 ms on the probe's UART, whose TX drives GP1: its
# falling edge is what wakes SleepPico2 from DORMANT, the always-on timer's alarm not
# doing it there (SleepPico2.c). Without it the image stays in DORMANT, its first, for
# good, until the Pico 2 is powered off. The lines SleepPico2 sends at each change of
# phase are printed meanwhile.
#
# Powered by the PPK2 the SWD reads nothing at 5 MHz, and does at 1: ADAPTER_KHZ=1000.
#
# Loaded as tools/pico2_check.py loads an image, but for the .bss, which it does not
# clear: --read is for once the phases have run, and would show the values of a run
# before if the image never started. The RCP is seeded first, core 1 held off in the
# PSM, which also leaves the chip free to enter SLEEP and DORMANT, both cores then
# asleep. The debug port's power-up requests are then cleared (DP CTRL/STAT,
# CDBGPWRUPREQ and CSYSPWRUPREQ): left set, as OpenOCD leaves them, the debug domain
# stays powered and clocked, which the PPK2 would count in each phase, as the NUCLEO's
# ST-LINK did (docs/stm32u5.md). Reading the Results sets them again until the read
# ends: never during the measure.
#
# An image of the Hazard3 cores (make ARCH=riscv, #77) is known by its ELF header and
# booted by the bootrom, with tools/pico2_check.py's commands, which clear its .bss. The
# bootrom has half a second to switch the cores before the debug port is powered down.
# Its Results are read through the Hazard3's core 0, without stopping it.
# That load begins with a rescue_reset, which once left SoakPico2 running some 120 times
# too slow on home's Pico 2 (docs/method.md): --read twice before the measure, some
# seconds apart, tells whether IdlePico2's instances come every 100 ms. It powers the
# debug port down again. With the PPK2 as the source, the load and both reads go in the
# PPK2_WAIT of tools/ppk2_nucleo.py, the board losing its power as that script ends. An
# Arm image loaded after one of the Hazard3 cores fails, the Cortex-M33 not answering:
# power the board off first.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
READ=no
if [ "$1" = --read ]; then
    READ=yes
    shift
fi
ELF=$1
OCD=${OPENOCD:-openocd}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

CORE=0
run() {
    "$OCD" -f interface/cmsis-dap.cfg -c "$(sh "$HERE/probe.sh")" \
        -c "adapter speed ${ADAPTER_KHZ:-5000}" \
        -c "set USE_CORE $CORE" -f target/rp2350.cfg -c init "$@" -c exit 2>&1
}

if [ "$1" = --wake ]; then
    serial=$(sh "$HERE/probe.sh" | sed 's/.*serial \([0-9A-F]*\).*/\1/')
    for tty in /dev/serial/by-id/*Debug_Probe*"$serial"-if01; do :; done
    stty -F "$tty" 115200 raw -echo
    timeout "$2" cat "$tty" | grep -a --line-buffered SLEEP2 &
    end=$(($(date +%s) + $2))
    while [ "$(date +%s)" -lt $end ]; do
        printf '\000' > "$tty"
        sleep 0.1
    done
    wait
    exit 0
fi
# e_machine in the ELF header, 243 for RISC-V.
RISCV=no
[ "$(od -An -tu1 -j18 -N1 "$ELF" | tr -d ' ')" = 243 ] && RISCV=yes
if [ $READ = yes ]; then
    [ $RISCV = yes ] && CORE=rv0
    addr=$(arm-none-eabi-nm "$ELF" | awk '$3 == "Results" { print $1 }')
    if ! out=$(run -c "mdw 0x$addr 6" -c "rp2350.dap dpreg 4 0"); then
        echo "$out" >&2
        echo "the debug port may still be powered, which the PPK2 would count" >&2
        exit 1
    fi
    echo "$out" | grep -E "^0x"
    exit 0
fi
if [ $RISCV = yes ]; then
    # Into a file first: a refusal then stops here, before the board is touched.
    PYTHONPATH="$HERE" python3 -B -c 'import sys, pico2_check as p
p.refuse_xh3edf(sys.argv[1])
print("\n".join(p.riscv_load(sys.argv[1])))' "$ELF" > "$TMP/load"
    # A -c each: of a script given by -f, OpenOCD prints none of the commands' output.
    set --
    while read -r command; do set -- "$@" -c "$command"; done < "$TMP/load"
    # After an image of the Hazard3 cores the Cortex-M33 does not answer, and OpenOCD
    # may say so and fail: the load below tells.
    run -c rescue_reset > /dev/null || true
    if ! out=$(run "$@" -c "poll off" -c "sleep 500" \
                   -c "rp2350.dap dpreg 4 0") ||
       ! echo "$out" | grep -q "bytes written"; then
        echo "$out" >&2
        exit 1
    fi
    echo "${ELF##*/} loaded, its boot on the Hazard3 cores asked for, the debug port" \
         "powered down: check with --read, before the measure, that it runs at speed"
    exit 0
fi
arm-none-eabi-as -o "$TMP/seed.o" "$HERE/rp2350_rcp_seed.S"
arm-none-eabi-objcopy -O binary "$TMP/seed.o" "$TMP/seed.bin"
if ! out=$(run -c "reset halt" -c "mww 0x4001A004 0x1000000" \
               -c "load_image $TMP/seed.bin 0x20000000 bin" -c "resume 0x20000000" \
               -c "wait_halt 500" -c "load_image $ELF" -c "resume 0x20000000" \
               -c "rp2350.dap dpreg 4 0") ||
   [ "$(echo "$out" | grep -c "bytes written")" -lt 2 ]; then
    echo "$out" >&2
    echo "if an image of the Hazard3 cores ran before, power the board off first" >&2
    exit 1
fi
echo "${ELF##*/} loaded and running, the debug port powered down"
