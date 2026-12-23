#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The OpenOCD command that clears what an image finds in the SRAM of the run before, for
# the tools that load one of a Pico or a Pico 2, to give before load_image, or between
# the writing of the flash and the reset:
#
#   tools/clear_bss.sh ELF
#
# Neither writes the .bss, which the image clears as it starts. One that never started
# left there the results of a run before, and its tool read them (#261, as #208). An
# image in the flash copies its .data into the SRAM as it starts too: it is cleared with
# the .bss, SuspendPico's Results being there. read_trace.py, pico2_check.py and soak.py
# clear the .bss in Python for the images they load into the SRAM themselves.
set -eu

bounds=$(arm-none-eabi-nm "$1" |
         awk '$3 == "_bss" { b = $1 } $3 == "_ebss" { e = $1 } $3 == "_data" { d = $1 }
              $3 == "_sidata" { flash = $1 ~ /^1/ } END { print flash ? d : b, e }')
start=${bounds% *} end=${bounds#* }
[ -n "$start" ] && [ -n "$end" ] || { echo "$1: no .bss found" >&2; exit 1; }
echo "mww 0x$start 0 $(((0x$end - 0x$start) / 4))"
