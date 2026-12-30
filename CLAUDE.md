# CLAUDE.md

Guidance for Claude Code (claude.ai/code) working in this repository. What the project
is and how it is verified lives in `README.md` and `docs/` (`docs/README.md` lists it);
this file only holds what a session needs to work here and would otherwise have to
rediscover. The README is one page, for a visitor: the detail, the measurements and
the exceptions go to `docs/`.

## Rules that do not change

Set by the user; no session reopens them.

- **A task is finished when it is done, checked by its instrument, documented and
  committed.** Several tasks may go on at once, each on its own branch and worktree (the
  rule of one task at a time was withdrawn by the user on 2026-11-27). No work touches
  the board, the probe or the machine of a run in progress, such as an endurance run,
  the board checks, the mutants on home or the user's work at the bench.
- **A release ships when it is coherent, not on a date.** Every claim it makes is
  checked on the code it ships. Every endurance run and measurement it cites was made on
  that code, or is marked as made on an older version (allowed by the user on
  2026-12-23). An older run does not stand in for the 8 hours of "Before a release",
  item 3, but for the exception for 0.3 written there. There is no deadline to trade
  that against.
- **`main` takes changes through pull requests only** (decided by the user on
  2026-10-11, in force since release 0.1). A rule of GitHub on it: a pull request, the
  CI's `build` passed, a linear history, neither a force push nor a deletion, and no
  push straight to it, the user's included, unless the rule is turned off on purpose.
  Work goes on a branch while an endurance run holds `main` still. The board checks run
  on each pull request from a branch of this repository, never a fork's, and on `main`
  once it is merged (`tools/board_ci.sh`); the rule requires `board/pico`,
  `board/pico2`, `board/u5` and `board/u3` too (issue #21, 2026-10-13).
- **Each release keeps a stable branch, `release/X.Y`, for its fixes** (decided by the
  user on 2026-10-12). Made from the release's tag, under the same rule of GitHub as
  `main`. A fix goes to it through a pull request, then is tagged `vX.Y.Z+1` and carried
  to `main` too. A fix to a kernel goes through "Before a release" in proportion: a
  candidate, the board checks, and the endurance of the kernel it touches; a fix to a
  tool or to the documentation does not. The board CI checks a pull request to a
  release branch as one to `main`. The first pull request
  to `release/0.1` brings the job `build` its workflow lacks (added after `v0.1.0`), the
  one check the rule requires.
- **The open work lives in the issues; a pull request holds one subject** (decided by
  the user on 2026-10-12). Each open task, idea or question is an issue, labelled
  (`kernel`, `bench`, `drivers`, `energy`, `tools`, `ci`, `idea`, `showcase`) and
  ordered on the project board "Escapement" (field Order); `docs/roadmap.md` keeps the
  direction and what is done, each item done written there by the pull request that does
  the work. An update of `docs/roadmap.md` alone opens no pull request: it waits on a
  branch for the next one of real work. Any other change of the documentation may have a
  pull request of its own (corrected by the user on 2026-10-28). A commit outside the
  subject of a pull request goes to a pull request of its own, merged first if the other
  builds on it. A pull request is opened, and merged, only once the user agrees. The
  agreement to merge covers the commit it was given on. After that agreement, a new
  commit needs a new agreement. A history cleaned to the same tree does not, nor a
  rebase without a conflict on a `main` that moved (decided by the user on 2026-11-17).
  Before asking to merge: the reviews of the plugin `review-method`
  (`/review-method:review`), with `REVIEW.md`, until the plugin stops them (changed
  by the user on 2026-11-17, after #88 and a trial of `/code-review` on 98d8051); the
  mutants of the kernel lines changed (`tools/mutants.py --only`), each survivor killed
  by a test or declared equivalent with its reason; for each fault found, a test seen
  to fail on it first, then the fix, then every check again, and why the tests had let
  it pass written down;
  the history cleaned, each commit one change that passes the tests alone, the fixes of
  the reviews folded into the commits they fix, the final tree checked identical. `main`
  and `release/*` merge by rebase only, and a branch merged is deleted.
- **A pull request of documentation alone takes a lighter review** (decided by the user
  on 2026-10-27). It changes only Markdown files (`.md`), wherever they are. One full
  review reads the whole diff: the meaning kept, each fact against the code, the plain
  style. Its findings are fixed. One more review reads those fixes alone. What it finds
  is fixed, and the reviews stop there: the tier "Documentation alone" of `REVIEW.md`.
  The rest still holds: the before and after shown to the user before the change, the
  encoding, lines of 88 columns at most, no number or name lost,
  `tools/host_figures.py --check` when `docs/scheduling.md` changes, the history cleaned
  and the final tree checked identical, the board checks, and the user's agreement to
  open and to merge.

## Review instructions

`/code-review` reads this file, not `REVIEW.md`. The line below brings that file in.

@REVIEW.md

## Commands

```sh
# Pico (RP2040) examples — the main target
cd Escapement/CORTEX-Mx/RP2040/Examples/pico
make                                          # hard kernel, EDF
make SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING  # hard kernel, DM
make KERNEL=SOFT                              # (m,k)-firm kernel
make KERNEL=PA                                # power-aware kernel, DVFS
make KERNEL=PA UNDERVOLT=1                    # below the specified voltage, bench only
make KERNEL=PA SLEEP_SPEED=0                  # idle task sleeps at 12 MHz (default 125)
make FLASH=1                                  # the same, into the flash (build-flash/), which
                                              # OPENOCD=<Raspberry Pi's> tools/pico_flash.sh ELF writes
make SLEEP_GATE=1                             # idle task in SLEEP, clocks gated (bench only)
make TRACE=1                                  # scheduling trace in RAM (tools/read_trace.py)
make LIVE=4                                   # a pool of 4 tasks created and deleted as the
                                              # hard kernel runs, EDF only; LiveTasksPico
make WCET=1                                   # each task's largest execution time, hard and
                                              # soft kernels: tools/wcet.py ELF [--margin 20]
make KERNEL=PA bench                          # BenchDVFSPico, BenchVregPico: board timings
make KERNEL=PA sleep [RUN=1] [UNDERVOLT=1]    # SleepPico: the sleeps or the operating points
                                              # for the PPK2 (docs/rp2040.md); loaded with
                                              # set USE_CORE 0, core 1 sleeping in it
tools/fourslot_cores.sh                       # FourSlotCoresPico: 4-slot buffer across cores
tools/board_ci.sh --force                     # board checks, run by a timer on the bench;
                                              # BOARD_CI_IMAGES=ci takes the CI's images
tools/board_images.sh OUT                     # the images those checks run (the CI builds them)
tools/timer_events.py <elf>                   # TestTimerEventPico (TRACE=1 + cost build) summed up
tools/pico_suspend.py build/SuspendPico.elf   # a suspension, in cycles of SysTick (#102)
tools/dvfs_bench.py <elf>                     # BenchDVFSPico: means of each change of speed
tools/soak.py pico 14d 1m [ELF]               # endurance test: SoakPico, read without stopping
                                              # it, status board/soak (holds its probe's lock);
                                              # started again, it takes its run over
tools/bench_status.sh                         # the bench on one screen, over SSH (board_ci.md)
tools/endurance.sh pico SHA DIR [8h]          # a candidate's runs on one platform (pico, pico2,
                                              # u5, u3), DIR/<platform>-<kernel>.elf in turn,
                                              # statuses endurance/<platform>-<kernel>;
                                              # without a token, refused unless
                                              # BOARD_SOAK_STATUS=none (#200)
tools/soak_emulated.sh OUT 60 1440 hard::1 soft:KERNEL=SOFT:2   # instances under Renode
tools/soak_emulated_status.sh OUT [SHA]       # their sum, status emulation/soak

# Pico 2 (RP2350, Cortex-M33) — KERNEL=PA on the Arm cores only (#23). Its Renode suite
# runs on a platform of our own, on the Mac too (Renode 1.17 portable, robotframework
# 6.1 venv)
make -C Escapement/CORTEX-Mx/RP2350/Examples/pico2
renode-test emulation/renode/escapement_pico2.robot
make -C ...pico2 ARCH=riscv [KERNEL=SOFT]     # the same on its Hazard3 cores, in
                                              # SRAM, into build-riscv/ (docs/riscv.md),
                                              # LIVE=4 taken too; pico2_check, _uart,
                                              # _soak, _latency and soak.py know such an
                                              # image
make -C ...pico2 KERNEL=PA [POWER=] [SLEEP_SPEED=0]   # DVFS at 12, 75 and 150 MHz, the
                                              # core at 1.10 V; the examples the Pico
                                              # builds under it, and BenchDVFSPico2
renode-test --variable KERNEL:PA emulation/renode/escapement_pico2.robot
PROBE=probe3 tools/pico2_check.py DIR --only BenchDVFSPico2   # the driver's times
PROBE=probe3 tools/pico2_latency.py ELF...    # LatencyPico2: alarm to task, in cycles;
                                              # SuspendPico2: a suspension, in cycles
OPENOCD=~/opt/openocd-rpi/bin/openocd PROBE=probe3 tools/pico2_check.py DIR   # on the UNO Q:
                                              # the six examples that count in memory
PROBE=probe3 tools/pico2_uart.py DIR          # the UART echo and senders, on the probe's UART
make -C Escapement/CORTEX-Mx/RP2350/Examples/pico2 FLASH=1   # the same, into the flash
OPENOCD=... PROBE=probe3 tools/pico2_check.py --flash DIR   # written there and booted
PROBE=probe3 tools/pico2_soak.py DIR          # SoakPico2 for 40 min: two 2^30 wraps
OPENOCD=... PROBE=probe3 tools/soak.py pico2 8h 1m [ELF]   # a long run, as for the Pico;
                                              # an ELF in the flash (FLASH=1) is written there
                                              # (both with OPENOCD as above, holding the lock)
ADAPTER_KHZ=1000 OPENOCD=... PROBE=probe3 tools/pico2_sleep_load.sh build/SleepPico2.elf
PROBE=probe3 tools/pico2_sleep_load.sh --wake 285     # SleepPico2: WFI, SLEEP, DORMANT for
                                              # the PPK2 (issue #6), its DORMANT woken
                                              # by bytes on GP1; PPK2_SOURCE_MV=5000
                                              # PPK2_PHASES=WFI,SLEEP,DORMANT tools/ppk2_nucleo.py
make SLEEP_GATE=1 -C ...pico2                  # IdlePico2's idle task in SLEEP, PLL_SYS stopped
                                              # (issue #6); loaded as SleepPico2 is

# STM32U5 (Arduino UNO Q, STM32U585, Cortex-M33) — examples run from SRAM, which
# leaves Arduino's firmware in the flash; its Renode suite runs on a platform of our own
# as for the Pico 2 (docs/stm32u5.md); no KERNEL=PA
make -C Escapement/CORTEX-Mx/STM32U5/Examples/uno-q
renode-test emulation/renode/escapement_u5.robot
tools/unoq_load.sh build/SoakU5.elf           # load and start on the board, over SSH
tools/unoq_load.sh --reset                    # back to Arduino's firmware
tools/soak.py uno-q 0 1m SoakU5.elf           # on the UNO Q: SoakU5, read on LPUART1, until
                                              # stopped (service escapement-soak-u5)
make -C Escapement/CORTEX-Mx/STM32U5/Examples/nucleo-u575 [PHASES=30] [SMPS=1] [MHZ=16]   # SleepU5,
                                              # SoakU5 for a NUCLEO-U575ZI-Q; current: JP5;
                                              # SleepU5Flash.elf runs from its flash
tools/nucleo_flash.sh build-flash/SoakU5.elf  # on the UNO Q: written only if it differs,
                                              # each writing counted (10,000 erasures a page)
tools/unoq_check.sh SoakU5.elf SHA            # on the UNO Q: the board check of a commit
                                              # (status board/u5), then the long run goes on;
                                              # SleepU5.elf, then SleepNoHSEU5.elf, beside
                                              # it run first (unoq_sleep.py)
tools/soak.py nucleo 0 1m SoakU5.elf          # on the UNO Q: SoakU5 of Examples/nucleo-u575
                                              # on a NUCLEO-U575ZI-Q, over its ST-LINK
                                              # (service escapement-soak-nucleo)
make -C .../nucleo-u575 KERNEL=SOFT           # SoakFirmU5 too: SoakU5 with an (m,k)-firm
                                              # task whose optional instances get dropped;
                                              # every port's soft build has its SoakFirm

# STM32U3 (NUCLEO-U385RG-Q, Cortex-M33) — written from RM0487 before the board came, on
# the bench since 2026-10-09; hard, soft and power-aware kernels, the idle task in Stop 2;
# Renode on a platform of our own whose RCC, PWR and FLASH check the manual's rules,
# the wake-up from Stop 2 included (docs/stm32u3.md)
make -C Escapement/CORTEX-Mx/STM32U3/Examples/nucleo-u385 [MHZ=96|48|24|12] [FAST=1]
                                              # PHASES=30 [WAKE=|RUN=]: SleepU3 for the PPK2
make -C .../nucleo-u385 KERNEL=PA [POWER=] [SLEEP_SPEED=0]   # DVFS between 48 and 96 MHz,
                                              # the timers on the MSIK; BenchDVFSU3 times it
renode-test emulation/renode/escapement_u3.robot
renode-test --variable KERNEL:PA emulation/renode/escapement_u3.robot   # on a KERNEL=PA build
BOARD=u3 NUCLEO_SERIAL=... NUCLEO_TTY=... OPENOCD=~/opt/openocd-upstream/bin/openocd \
    tools/unoq_check.sh SoakU3.elf SHA       # on the UNO Q: the board check (board/u3)
tools/soak.py nucleo-u3 0 1m SoakU3.elf       # its long run (service escapement-soak-u3)
tools/pa_u3.py 300 hard=H.elf ote=O.elf ...   # on the UNO Q: SleepU3 FLASH=1 PHASES=30 images
                                              # through the PPK2 in place of JP4, D8 on its D0
renode-test --variable MHZ:48 --variable PLATFORM:escapement_u3_48mhz.repl --include stop2 \
    emulation/renode/escapement_u3.robot      # the Stop 2 tests on a MHZ=48 build (24, 12)

# The scheduler on the host, every kernel and algorithm, under AddressSanitizer; the CI
# also runs it at -O2 under the whole of UndefinedBehaviorSanitizer. The durations here,
# and those of the models and of the litmus bench, were measured on home, an Apple M1,
# on 2026-12-06; those of the mutants are estimated there from a sample. Those stated
# before that did not hold there: differential.py ~40 s, threeslot.py ~1 min, fifo.py
# ~35 s, fifo_mp.py ~100 s and 2.3 GB, the litmus bench ~1 min, and some 2 h for the
# mutants of the power-aware kernel.
make -C test/host run
make -C test/host run OPT=-O2 SANITIZE=address,undefined BUILD=build-O2
make -C test/host refused            # a scheduler or a policy the kernels do not name
                                     # stops their compilation (#92)
python3 tools/coverage.py            # every kernel line covered or excluded with its reason
                                     # (COVERAGE-LINE, COVERAGE-OFF/ON), branches >= the
                                     # floor in test/host/coverage-floor (run by the CI)
python3 tools/differential.py        # random task sets run by each build, every trace
                                     # checked against EDF or DM, events and (m,k)-firm
                                     # sets included, and the power-aware speeds against
                                     # tools/speed_reference.py (run by the CI, ~3 min)
python3 tools/exhaustive.py          # every pair of a periodic and an event-driven task
                                     # within bounds, across the wraparound too (#19):
                                     # pa_edfstar, pa_dra, pa_drote (run by the CI, ~4 min
                                     # on home on 2026-12-10); --all, the 13 EDF builds;
                                     # --mutants, the two faults it is there for caught
tools/fuzz.sh hard_edf 600           # AFL++ on one build for 600 s, a task set made of
                                     # each input, aborted on a deadline missed (#184);
                                     # brew install afl++; by hand, not in the CI
python3 tools/fuzz.py hard_edf       # the inputs AFL++ kept, run again through
                                     # differential.py's checks
python3 tools/host_figures.py        # docs/scheduling.md's figures, from
                                     # the host's traces; --check and --self-test in the CI;
                                     # tools/figure_svg.py, the style of every figure
python3 tools/firm_admission.py      # (m,k)-firm sets under EDF simulated whole, the
                                     # kernel's admission test against the demand test
                                     # prototype: optional instances run, deadlines missed
python3 tools/mutants.py hard --jobs 2   # one fault at a time in a kernel, the host test
                                     # and differential.py on each (--jobs 2: some 1.5
                                     # to 3 h for the hard and the soft kernel, 5 to 8 h
                                     # for the power-aware one, estimated from 66
                                     # mutants timed, three ranges of lines a kernel; a
                                     # killed one takes 4 to 9 s, a survivor runs the
                                     # whole of differential.py)
                                     # (on home, not this Mac; --survivors R.jsonl, --score
                                     # R.jsonl; equivalents: test/host/equivalent-mutants.jsonl)

# Exhaustive models of the lock-free mechanisms (run by the CI)
python3 test/model/fourslot.py
python3 test/model/threeslot.py      # ~1.5 min, up to 1.2 GB; --jobs N in parallel
python3 test/model/fifo.py           # ~1 min
python3 test/model/fifo_mp.py        # the queue between the cores, ~4 min, 2.7 GB
python3 test/model/suspend.py        # the suspension of an event-driven task, < 1 s
python3 test/model/dmslack.py        # the end of a task under DM_SLACK, < 1 s (#136)

# The queue between the cores and the 3- and 4-slot buffers on a processor that reorders:
# an Armv8-A host, the Mac (test/litmus, docs/method.md); each with its barriers, then
# without each, ~30 s; test/host builds the kernel for it with HOST_LITMUS
sh test/litmus/run.sh

# The compiled order of the slot buffers and of the queue between the cores against the
# models, and of the task-level stores the timer interrupt relies on (run by the CI)
tools/check_order.py Escapement/CORTEX-Mx/RP2350/Examples/pico2/build/Escapement*.o
tools/check_order_mutants.sh Escapement/CORTEX-Mx/RP2350/Examples/pico2   # every one caught
tools/check_order_mutants.sh Escapement/CORTEX-Mx/RP2350/Examples/pico2 ARCH=riscv
                                     # the same on the Hazard3 objects (#78)

sh tools/check_encoding.sh           # every tracked file must be valid UTF-8
sh tools/check_release.sh v0.2.0     # a tag's number against Escapement.h's, as
                                     # release.yml checks it first (#202); --self-test
sh tools/check_options.sh            # each example's Makefile refuses an option it does
                                     # not take, a SCHEDULER or a POWER the code does
                                     # not name, a SCHEDULER the POWER would replace,
                                     # a switch such as FLASH other than 1, a LIVE
                                     # other than 4 on the Pico and the Pico 2, an
                                     # option without the one it depends on, a count of
                                     # 0 or past its MOST_ (CORTEX-Mx/Options.mk,
                                     # #86, #92, #96, #255, #91, #257, #272), and
                                     # FLASH=1 in a B= already built keeps no image of
                                     # the SRAM, nor the reverse (#243); none is kept
                                     # from another CROSS_COMPILE, nor from a linker
                                     # script edited since (#249), nor a binary of
                                     # test/host or test/litmus from another CC or
                                     # other options (#256)
sh tools/check_prerequisites.sh      # each image, made alone, builds the objects it
                                     # links, as make -j needs (#98)
python3 tools/check_shared.py        # the kernels' shared FIFO and slot-buffer code, and
                                     # the functions the ports share, still identical
                                     # (#161); --self-test, each rule caught

# Static analysis (run by the CI): cppcheck over each port, GCC's -fanalyzer per Cortex-M
sh tools/cppcheck.sh
sh tools/analyze.sh
sh tools/clang_check.sh              # a third compiler: clang, -Wall, compiled not linked
```

Emulation under Renode: `docs/emulation.md` and `emulation/renode/RP2040.md`. The board:
`docs/rp2040.md` (loading into SRAM over SWD, the trace, `tools/measure_cost.sh`).

## Before a commit

- Host tests, `coverage.py`, `differential.py`, the six models, the encoding check, the
  static analysis (cppcheck, `-fanalyzer`, clang), and every Pico, Pico 2, STM32U5 and STM32U3
  variant still build.
- A change meant to leave a build alone (comments, an option off by default) must leave
  its images byte for byte identical: compare `arm-none-eabi-objcopy -O binary` outputs
  against those of `main`.
- The four kernels (`EscapementHard.c`, `EscapementSoft.c`, `EscapementHardPA.c`,
  `EscapementHardXh3edf.c`) share their FIFO queues and slot-buffer code: a fix to one
  goes to all four. Likewise the RP2040 and RP2350 ports share the logic of their
  timer, timer events, UART, sleep gate and core 1 launch, and their examples: a fix to
  one goes to both. The STM32U5 port shares the timer events, the UART and the examples
  of the RP2350: a fix there goes to it too. The STM32U3 shares most of the STM32U5's
  port: a fix to one goes to the other.
  `tools/check_shared.py` fails when the kernels' shared code differs, or a function of
  its list, the functions these ports share in their timer, its trace and its measure of
  the cost, their timer events, UART and sleep gate, and the STM32U3's copies of the
  STM32U5's; it does not compare the macros they use, the #if around them, the functions
  that differ by a line, such as OSEnqueueUART, nor core 1's launch and the examples. A
  function that comes to be shared joins its list.
- A result stated in the docs is a measured one, with its date; one that did not
  reproduce is said so, not quietly replaced (`docs/method.md`).

## Before a release

Written on 2026-10-07; the user left the three open choices to the assistant, who made
them as below. `docs/roadmap.md`, "Release 0.1", applies this list to the first release.

1. **A freeze**: a tag `vX.Y.Z-rcN`. From it on, fixes only, each a new candidate.
2. **The CI and the board checks pass** on the candidate (`build`, `board/pico`,
   `board/pico2`, `board/u5`, `board/u3`).
3. **8 hours of endurance on the candidate for each kernel on each platform** it runs
   on, each from its own board. A week until the user cut it to 24 h on 2026-10-10, then
   the same day to 8 h for every kernel on every platform, changed or not. One
   exception, written by the user on 2026-12-21: the kernel on escapement-core's Xh3edf
   (`KERNEL=XH3EDF`, #207) is experimental while no ULX3S is on the bench. It is not
   held to the 8 hours; the release's notes call it experimental, and its images are
   left out of the release's files. The exception ends when a ULX3S joins the bench:
   from then on the target takes its 8 hours as any other. The user's ULX3S, driven by
   hand on home since 2026-12-24, is not on the bench for 0.3 (decided by the user on
   2026-12-26). A second exception, for 0.3 alone, decided by the user the same day: an
   endurance image byte for byte the same as one that ran its 8 hours for 0.2 is not run
   again; the notes say which, and when they ran.
4. **Each measurement and endurance run the release cites was made on the code it
   ships**, or is taken out, or marked as made on an older version.
5. **Each claim of `README.md` and of the pages its detail went to checked** on the
   candidate (`docs/method.md`, "What the README claims"), and "Hypotheses that were
   wrong" up to date.
6. **The mutants**: every survivor in code changed since the last release read, then
   killed, declared equivalent with its reason, or explained in `docs/method.md`; the
   scores measured again on the candidate. For 0.1, every survivor.
7. **Coverage**: every line run or excluded with its reason, branches above the floor.
8. **The licence**: `NOTICE` lists every third-party component; each file derived from
   ZottaOS keeps its notice, each new one the project's header.
9. **The known limits written**, and whether the API is stable (not before 1.0).
10. **The version**: a number in `Escapement.h`, introduced at the first release; the
    "Version identifier" lines of 2012 in the headers stay, as ZottaOS's.
11. **The notes, the tag, a GitHub release.** The tag pushed, `release.yml` builds the
    source and the images from it, signs them, and puts them in a draft release
    (SECURITY.md, "Verifying a release"): the notes are written there, then it is
    published.

## Conventions

- Commit messages in English, imperative subject, a body that explains why.
- License headers: a file carrying code from ZottaOS keeps the original MIS/HEIG-VD
  notice, its three sentences and "Authors: MIS-TIC", followed by a line for the changes
  made since; a file written anew carries the project's own short header. Code copied
  from elsewhere keeps its notice and license text, and is listed in `NOTICE`.
- Comments explain why, in the style of the file around them. Sources — datasheets,
  papers, SDKs — are cited where a fact rests on them.

## The bench

Most boards hang on the UNO Q: `tools/board_ci.md`, "The bench", says which probe drives
which board and holds the rules. Run `tools/bench_status.sh` before any work there.
probe1 drives the Pico W, probe3 the Pico 2; since 2026-12-10, probe2 and its plain
Pico, and probe4 with a Pico 2 W, hang on home, which runs them with Raspberry Pi's
OpenOCD in `~/opt/openocd-rpi` for the Pico 2 (`tools/board_ci.md`, "Home, a second
bench"); there, `ssh arduino@192.168.20.220 sh -s < tools/bench_status.sh` shows the UNO
Q. While an endurance run holds a probe, never load anything on it. Work by hand on a
probe takes its lock as `board_ci.sh` does, a directory with a pid in it (`mkdir
lock-probe1`), not `flock`. Rebooting the UNO Q or unbinding its drivers interrupts
every run: ask first.

## Pitfalls met here

- `#if` on a macro not yet defined reads it as 0. `Escapement_CortexMx.h` is read before
  the port defines its operating points: compare such macros in C, not in `#if`.
  Scheduling names come from `Escapement_Modes.h`, included first for the same reason.
- A store-conditional can fail although the value did not change — any interrupt between
  it and its load-linked, on the emulated pair of the Cortex-M0+ as with LDREX/STREX.
  Retry it; never take a single SC for a compare-and-swap.
- Stores a task makes that an interrupt may find half done need a `CompilerBarrier()`
  between each and the next: at -O2 GCC reordered two of them in `OSEndTask` and dropped
  a store it saw overwritten in `ScheduleNextTask`. Add a new sequence to
  `tools/check_order.py` with a mutant in `tools/check_order_mutants.sh`.
- In a model of lock-free code, make the SC a step of its own: merged with the reads
  before it, the model hides the very window the reservation protects. Give each model
  faulty variants it must catch.
- On the RP2040, stopping a core with the debugger pauses the timer, and loading an
  image leaves the previous one's timer interrupts behind. Observe a running board with
  the trace, not by halting it. A cost build (`ESCAPEMENT_MEASURE_SCHEDULING_COST`) does
  the reverse: the timer runs on while the debugger holds the core, and a halt of a few
  ms stops the kernel on a `DEBUG_MODE` overload check. Read it without halting.
- At 12 MHz the core and the 1 µs timer run off the same crystal: a timing loop meets
  the counter at the same phase every time. Dither before each measurement. Two loops
  on the two cores fall into step the same way.
- OpenOCD halts both cores and resumes core 0 only. That held core 1 also paused the
  watchdog a flash firmware may have armed: an image that runs core 1 must be loaded
  with `set USE_CORE 0` and disarm the watchdog, or the chip reboots within a second.
- In SLEEP (`make SLEEP_GATE=1`) the probe reads zeros from the whole bus, without an
  error: hold core 1, not core 0, for each read, as `tools/read_trace.py` does. The
  SLEEP_EN registers outlive a debugger's reset, even the rescue DP's; the port sets
  them back in `OSInitializeSystemClocks`, and an image that does not must be suspected.
- `SYSCFG.PROC0_NMI_MASK` and `PROC1_NMI_MASK` outlive OpenOCD's `reset halt`, though not
  the rescue DP's reset (#49). They send chosen interrupts to a core's NMI.
  escapement-forth's console sets bit 2, the alarm 2, and an image loaded after it looped
  in its NMI handler (#49, #50). The port writes both masks to 0 in
  `OSInitializeSystemClocks`, once SYSCFG is out of reset: in reset, it loses the writes.
  The RP2350 has a pair of masks per core, `EPPB.NMI_MASK0` and `NMI_MASK1`. All four read
  0 after OpenOCD's `reset halt`, and core 1's after the PSM restarts it, as
  `OSLaunchCore1` does (2026-10-29).
- OpenOCD's cmsis-dap driver asks every Raspberry Pi USB device for its strings, and the
  Pico's own USB, once a flash firmware has enumerated it, may not answer: 3.3 s lost
  per connection, which failed the cost check. The tools select the Debug Probe by its
  ids and serial, `tools/probe.sh` (`PROBE=probe2`, probe1 by default): the bench has
  four, two on the UNO Q and two on home; pass `-c "$(tools/probe.sh)"` in a command
  typed by hand.
- A Pico 2 just powered runs its flash, which may keep the debugger from examining core
  0: `rescue_reset` (Raspberry Pi's target/rp2350.cfg) gets it back, as the tool does.
- On the RP2350 a debugger's reset stops core 0 before the bootrom seeds the RCP, and
  core 1's bootrom then never answers the launch: run `tools/rp2350_rcp_seed.S` first.
  That reset also leaves core 1 running the previous image, which wrote into the next
  one's heap (a 3-slot pointer moved by 3, up to 38 % of reads torn): force it off in the
  PSM before loading, as `tools/pico2_check.py` does.
- An image whose idle task sleeps in Stop 2 (`OSInitStop2`) clears DBG_STOP and
  DBG_STANDBY: the debug port is unpowered most of the time, and OpenOCD connecting then
  fails on an SWD parity error, the image left running. Connect with the reset held, as
  `tools/unoq_load.sh` does (`srst_nogate connect_assert_srst`).
- The two OpenOCDs of the UNO Q differ: Debian's (`/usr/bin/openocd`, the NUCLEO's)
  sets DBG_STOP and DBG_STANDBY at each connection, Arduino's (`/opt/openocd`) clears
  them, and a system reset leaves them. `OSInitStop2` clears both: with DBG_STANDBY
  alone set, the NUCLEO never woke from Stop 2 and only a power-off got it back. The
  NUCLEO's NRST reaches the MCU through JP2: check it is fitted, or a "reset halt"
  resets nothing and the image is started wherever the core was.
- The PPK2 on the NUCLEO (`tools/ppk2_nucleo.py`): an ampere meter in place of JP5, VIN
  from JP4's side, VOUT to the MCU. The other way round the MCU runs through a diode and
  the PPK2 reads 0. The debugger never reaches the MCU through it: program the flash with
  JP5 fitted, then unplug CN1 before measuring, or the debug domain stays powered.
- The PPK2 as a source cuts the board's power when the script that drives it ends: load
  the image while `tools/ppk2_nucleo.py` runs, then `--wake` above; for IdlePico2, which
  has no phase pin, in the seconds of `PPK2_WAIT`, before the first sample. Powered so,
  the Pico 2's SWD read nothing at 5 MHz, and does at 1 (`ADAPTER_KHZ=1000`).
- A firmware run before leaves the RP2040's and RP2350's clock dividers as it set them,
  which a debugger's reset keeps: the Pico 2's left clk_ref divided by 2, TIMER0 at half
  speed. `OSInitializeSystemClocks` sets them back to 1.
- `gh pr checks --required` sees none of the checks the rule of GitHub requires: it
  answers "no required checks". Wait on `gh pr checks` whole (2026-11-08).
- Emulation proves scheduling and register sequences, not energy; the board and an
  instrument decide.
