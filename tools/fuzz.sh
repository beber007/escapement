#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# Fuzzes a build of test/host with AFL++ (#184): test_scheduler's mode "fuzz" turns the
# bytes AFL++ hands it into a task set the build's algorithm can schedule, runs it, and
# aborts if the run stopped short, an instance of a periodic task ended past its
# deadline, or a check of the host test failed (test_scheduler.c, FuzzRun). The mode
# calls libFuzzer's entry, LLVMFuzzerTestOneInput, once: AFL++ starts a fresh process
# for each input, since the kernel's state is in globals nothing resets, which a fuzzer
# in the process (libFuzzer) would carry from one input to the next. A hang is the
# kernel stopped in its loop of an overrun with no hook. The build is test/host's,
# compiled by afl-clang-fast into build-afl under the whole of
# UndefinedBehaviorSanitizer, without AddressSanitizer: on home, an Apple M1, one AFL++
# alone ran some 19 inputs a second with it, 52 ms an input of which the run itself took
# 14, and 932 without (2026-12-11). tools/fuzz.py runs the inputs AFL++ kept again on
# test/host's own build, AddressSanitizer included.
#
#   tools/fuzz.sh                    hard_edf, 10 minutes
#   tools/fuzz.sh hard_dm 3600       a build, a time in seconds
#
# The inputs AFL++ kept are in test/host/build-afl/fuzz-<build>/default/queue, those that
# failed in crashes and hangs beside it; tools/fuzz.py replays them all through
# tools/differential.py, which checks each trace whole. A second run of a build resumes
# the first (AFL_AUTORESUME), its inputs kept, and renames the crashes and hangs of the
# first crashes.<date> and hangs.<date>, which this script and tools/fuzz.py count too:
# remove the directory to start afresh.
set -eu
build=${1:-hard_edf}
seconds=${2:-600}
host=$(cd "$(dirname "$0")/../test/host" && pwd)
command -v afl-fuzz >/dev/null || { echo "afl-fuzz not found: install AFL++" >&2; exit 2; }
make -s -C "$host" CC=afl-clang-fast BUILD=build-afl SANITIZE=undefined \
   build-afl/test_scheduler_$build
out=$host/build-afl/fuzz-$build
seeds=$host/build-afl/seeds
mkdir -p "$seeds"
# A few inputs to start from: all zeros (one task, phase 0), all ones (the most tasks,
# near the wraparound), and two in between.
printf '\000\000\000\000\000\000\000\000' > "$seeds/zeros"
printf '\377\377\377\377\377\377\377\377\377\377\377\377\377\377\377\377' > "$seeds/ones"
printf '\001\002\003\004\005\006\007\010\011\012\013\014\015\016\017\020' > "$seeds/steps"
printf '\125\252\125\252\125\252\125\252\125\252\125\252' > "$seeds/alternate"
# UBSan stops on its first error (-fno-sanitize-recover, test/host/Makefile); AFL++ wants
# it to abort, which is how it sees a crash. macOS's crash reporter slows each crash
# down, which AFL++ only warns of here.
export UBSAN_OPTIONS=abort_on_error=1:symbolize=0
export AFL_SKIP_CPUFREQ=1 AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1 AFL_NO_UI=1
export AFL_AUTORESUME=1
afl-fuzz -i "$seeds" -o "$out" -V "$seconds" -t 2000 -m none -- \
   "$host/build-afl/test_scheduler_$build" fuzz
crashes=$(find "$out"/default/crashes* "$out"/default/hangs* -type f ! -name README.txt \
          2>/dev/null | wc -l | tr -d ' ')
echo "$build: $crashes crashes or hangs, in $out/default"
[ "$crashes" = 0 ]
