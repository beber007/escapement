# Verifying AI-assisted development

This project is written with an AI assistant. So the repository must show that what the
assistant produced is correct. This page lists the levels of checks. Then it records the
hypotheses that proved wrong and the defects found, each with its date.

The rule is: **the AI proposes, the instrument decides.** Nothing here counts as
established because someone states it with confidence, whether the assistant or anyone
else. It is established once something outside the claim confirms it.

## Six independent levels

| Level | Means | Catches |
|---|---|---|
| Compilation | GitHub Actions, on each push to `main` and each pull request: GCC 16.2, GCC 14.2 (since 2026-09-26) and clang | code that does not build; code that one compiler accepts and another does not |
| The scheduler alone | the kernel built for the host, with time as a variable, in CI | a kernel that does not run the algorithm it claims; the wrap of its clock at 2^30, which the board reaches only after eighteen minutes; the parts of the kernel that no example uses: event-driven tasks, the FIFO queue, the slot buffers |
| Every interleaving | small models of the slot buffers, of the FIFO queue, of the suspension of a task and of its end under DM_SLACK, explored in full in CI (`test/model`) | what a test that runs one path at a time cannot reach, such as an interrupt at the one instruction where it matters |
| Replayable execution | Renode, replayed by `renode-test` in CI | a kernel that builds but does not schedule |
| Internal state on hardware | OpenOCD and SWD | an emulator that models the hardware wrongly |
| Independent instrument | frequency counter of a Bus Pirate v4 | all of the above at once: it trusts no software from this repository |

Each level costs more than the one before, and assumes less. The sixth exists because
the fifth still goes through a debugger, and that turned out to matter: see the
`TIMER_DBGPAUSE` investigation in `rp2040.md`. The CI also runs these checks:

- static analysis: cppcheck on each port, GCC's `-fanalyzer` and clang
  (`tools/clang_check.sh`). Since 2026-10-13, CodeQL also reads what clang compiles
  there (`codeql.yml`);
- since 2026-12-10, the repository's supply chain, not the code: OpenSSF Scorecard
  (`scorecard.yml`), on `main` and each week, which fails no commit;
- the compiled order of the memory accesses that the lock-free code depends on (see
  below);
- coverage, since 2026-10-04 (`tools/coverage.py`). A commit fails if the host test
  leaves a line of a kernel unrun, unless the line is excluded with its reason;
- a differential test, since 2026-10-04 (`tools/differential.py`). The kernels run
  random task sets on the host. Each trace is checked against the algorithm its build
  claims:
  - at every instant, the task that runs is a valid choice under EDF or under
    deadline-monotonic scheduling;
  - the processor never idles while work waits;
  - every instance ends once its work is done, and by its deadline;
  - under EDF, each response stays within the bound of Spuri's response time analysis
    (`tools/response_times.py`);
- since 2026-12-10, every small task set within bounds, checked the same way
  (`tools/exhaustive.py`, "Every small task set" below).
- since 2026-12-11, task sets steered by a fuzzer towards the code the others have not
  run (`tools/fuzz.sh`, "Task sets a fuzzer draws" below). By hand, not in
  the CI.

Kernels made wrong on purpose fail the differential test within the first few task sets
of each build. They are: an order reversed (EDF's or DM's), arrivals sorted the wrong
way, a speed one step too low, and always the slowest speed.

## What this changes in the repository

The CI does not only build the kernel. It runs it too, under Renode and on the host.
That is how the `-O2` defect and the scheduling defect below were found. A measurement
is written with its date and its deviation, such as the +28 ppm of the frequency counter
(`rp2040.md`). When a result did not reproduce, the docs say so. A commit message gives
its reasoning, wrong turns included.

## Mutants: how strong the tests are

Coverage says that a line runs. It does not say that a test would notice if the line
were wrong. `tools/mutants.py` puts one small fault at a time into a kernel's source: a
comparison turned round, `+` for `-`, `&&` for `||`, 0 for 1, or a one-line statement
left out. Then it runs the host test and `tools/differential.py` on the builds of that
kernel. A mutant is killed when a test fails. It survives when no test fails. A mutant
whose run goes past the tool's limit of time is late, since #250: the machine's load can
do that alone. It is left out of the score, and runs again when the same command is
given again.

`tools/mutants.py` leaves some lines out: those that no host build compiles, such as the code of a
variant the host does not build. A mutant there changes nothing that the host runs.

The last full run was on 04654b8e, before release 0.3, on 2026-12-26. It used 300 task
sets per build. Of the mutants that compile, those past the limit of time left out:

| Kernel | Mutants killed | Of those not marked as equivalent |
|---|---:|---:|
| Hard | 90.6 % (576 of 636) | 97.6 % of 590 |
| Soft | 86.2 % (683 of 792) | 97.3 % of 702 |
| Power-aware | 85.8 % (709 of 826) | 97.1 % of 730 |
| On Xh3edf | 92.7 % (485 of 523) | 98.0 % of 495 |

Two mutants of the soft kernel and two of the power-aware kernel went past the limit
(2026-12-26, at the end of this page).

The run before, on e94b33b, the candidate for release 0.2, on 2026-12-11, gave 90.3,
86.0 and 85.7 % of the mutants of the first three, and 97.6, 97.3 and 97.1 % of those
not marked as equivalent (2026-12-11 and 12). The one on c0ff963, the candidate for
release 0.1, on 2026-10-11, gave 87.6, 84.0 and 83.0 %, and 97.0, 96.7 and 96.2 %.

Every survivor of the runs before 0.3 was read. The run for 0.3 leaves as many unmarked
as 0.2's on the three kernels, whose code is the same, and on Xh3edf those told on
2026-12-19. Each one read had one of four outcomes:

- killed by a test;
- marked as equivalent, with its reason, in `test/host/equivalent-mutants.jsonl`;
- caught on the ARM builds by `tools/check_order.py`, or since 2026-12-05 on the
  Hazard3 builds;
- written down as a behaviour that no test reads.

Since then, the mutants of the kernel lines a pull request changes are run before it is
merged (`tools/mutants.py --only`), as `CLAUDE.md` asks. The section "The mutant
campaigns, by date", at the end of this page, tells how the scores got there.

## What the README claims, and what checks it

The mutants taught a lesson: a claim that no test reads is not checked. On 2026-10-04,
this lesson was applied to the README. Each claim it makes about behaviour was set
against what reads it: a test, a model, the board or an instrument.

| Claim | What reads it | Found |
|---|---|---|
| Scheduling by EDF or DM | the host test's view of the task control block; `tools/differential.py`, which checks each trace against the algorithm of its build | holds |
| No periodic tick: the timer interrupts at a release only | nothing on the host. On the U5, in three hours, the idle task entered Stop 2 454,487 times; a tick would have cut those sleeps short | to add: the trace's timer interrupts set against the releases. Done on 2026-10-05: `tools/differential.py` reads every interrupt of the comparator. A host port made to interrupt every 500 ticks fails its first task set |
| The power-aware kernel slows down only as far as every deadline holds | `tools/differential.py` under its twelve builds (`pa_edfstar` since #118, six at the STM32U3's operating points since #142), with kernels made to run too slow; the host test's speeds | holds |
| It slows down as far as DRA, OTE and DM_SLACK compute | nothing until 2026-10-05: a kernel faster than its policy still kept every deadline. Since then, `tools/speed_reference.py`, written from the ZottaOS manual, checks each speed in the traces of `tools/differential.py`. Since 2026-10-06 it also checks the speeds of DRA and DR_OTE with event-driven tasks, since #119 (2026-12-03) those of the sets that overrun, and since #136 (2026-12-03) those of DM_SLACK at the barriers of the host too | **not quite**: a release that did not preempt reclaimed nothing, and DM_SLACK left out its slack for a task alone. Both were corrected the same day (80cc6dc). DR_OTE left DRA out when an event-driven task could be released at once; corrected on 2026-10-06. Under DM_SLACK, a release taken inside `OSEndTask`, before the task is marked a zombie, found two tasks ready, and OTE gave the fastest speed: 116 of 1,000 sets that overrun, all at the barriers (2026-12-03). Corrected by #136 the same day: none of 1,000 since |
| Overload drops chosen (m,k)-firm instances, not deadlines at random | the host test's `firm` runs, `firmoverload*` | holds |
| The queues take no lock | `docs/architecture.md` | **false from 2026-09-25 until #102**: `OSSuspendSynchronousTask` masked interrupts around the enqueue of a task on its event. Since #102 the timer's handler suspends the task, unmasked |
| The queue between the cores went from fifteen barriers to six | the model `fifo_mp.py` | **stale**: seven since 2026-09-29 |
| The models found four bugs | `docs/method.md`, "Hypotheses that were wrong" | **stale**: six, two of them in the queue between the cores |
| Two boards checked at each commit | `tools/board_ci.md` | **stale**: three, the Pico 2 since 2026-09-28 |
| 87 to 90 % of each kernel's lines run | `tools/coverage.py` | **stale**: every line runs or is excluded with its reason; 90.5 % of the branches |
| How much current Stop 2 saves is not measured | `docs/stm32u5.md` | **stale**: measured on 2026-10-03 with a PPK2 |
| Whether DVFS saves energy is not settled | issues #23 and #5 | **stale**: settled against DVFS on the U5; some 10 % at best on the RP2350. Open on the RP2040, then settled on 2026-10-10: up to some 5 % in WFI, nothing in SLEEP |
| The program shown is a whole program for the Pico | since 2026-10-04, the Pico's Makefile builds it from the page, and the Renode suite checks that its LED blinks at 1 Hz | **false**: it never routed GPIO 25 to the SIO and never made it an output. On the chip, the LED would not have lit. The page now shows the whole program |
| Responses stay under the bound of the analysis | `tools/response_times.py` on the traces in `docs/data` | holds, and under EDF too since 2026-10-04 |
| How it schedules: EDF keeps (50, 25) and (80, 35), DM leaves the second unfinished at 80; the (m,k)-firm set at 110 % keeps every deadline, optional instances dropped | since 2026-10-18, `tools/host_figures.py --check` in the CI. It runs the kernel on the host, checks each statement on the trace, and compares the figures with what the runs draw | holds |
| The figures: 4,716 bytes, 3.2 µs, +28 ppm, 108,000 activations | each one dated, with its source | measurements of a day, not claims about every build |

Six claims had gone stale as the work moved on. Two were false. Two were read by
nothing. The README was corrected the same day. Since then, its program is built and run
from the page. The check of the tick was added on 2026-10-05.

The claims were checked again on 2026-10-10, before the first release (roadmap, task
8). Every claim about behaviour holds on that code:

- the speeds match the policies at 20,000 task sets under DRA and DR_OTE, once the
  reference served each signal in a pass of its own (task 7);
- the bench measured the scheduling round on 2e30970: 3.5 µs, and 12 µs at worst.

Some items were stale:

- the STM32U3's row said "Renode only", but the board had been on the bench since
  2026-10-09;
- the NUCLEO-U575ZI-Q's row did not say that it runs the soft kernel's endurance test,
  and from its flash;
- the README counted three ports, where there are four;
- it gave 91.15 % of the branches, where there are 91.78 %;
- the table lacked the STM32U3's page.

All were corrected the same day (6a4f138). That commit also made `api.md` say that the
API is not yet stable. Where the README mentions the optional instance, 7416533
documented its single test and its count, the same day.

The claims were checked again on 2026-12-08, at a174639 (#156). The rows above stay as
the record of 2026-10-04. The README had gained claims since 2026-10-10, and its figures
had moved. Each is set below against what reads it. A check before 0.2, on 2026-12-11 at
efb770e, added to two rows and gave one more, on the random sets.

| Claim | What reads it | Found |
|---|---|---|
| The figures: 5,248 bytes, 4.0 µs, +28 ppm, 108,000 activations | each one dated, with its source | **stale**: 5,248 bytes was of 2026-10-26. The CI's log of a174639 gives 5,108 (`docs/build.md`). The +28 ppm and the 108,000 activations had no date; they have one now |
| The round counted in cycles: 509 on average, bounded at 300 to 529 on the CI's images (#76, #154) | `cost()` of `tools/board_ci.sh`, on `board/pico` at each new head | holds: 509.1 on 2026-12-07, and on the checks of 2026-12-08 |
| The round: 3.5 µs on the bench's timer, 12 µs at worst | `cost()`: 5 µs at most on average, 50 µs at most since #154 | holds. The 12 µs is a measurement; the bench bounds the most at 50 |
| Four boards checked at each new head of `main` and of each pull request | `tools/board_ci.sh` | **not quite**: a change to text alone keeps the checks of its base, and a probe held by an endurance test checks nothing. The README now says both |
| Overrun stops the kernel unless the application goes on | the host test's `overrunstop` run | holds |
| Every example built by two versions of GCC, the kernels and ports by clang too | the CI's jobs | **not quite**: the RISC-V images are built by one GCC, 14.2, and the NUCLEO-U575ZI-Q's example by one, in the job of the board's images. The README now says so |
| Every line run or excluded with its reason, 92.50 % of the branches | `tools/coverage.py`, against `test/host/coverage-floor` | **stale**: 93.02 % on a174639. The floor is raised to it. Then 93.03 % on 2026-12-11 at efb770e, 1,509 of 1,622 branches, on home and in the CI alike; the floor raised again. Then 93.14 % on 2026-12-18, 1,548 of 1,662, the kernel on Xh3edf counted (#207), on the Mac; the floor raised to it. Then 93.15 % on 2026-12-19, 1,550 of 1,664, the start disarming the slots, on the Mac; raised again. Then 93.48 % the same day, 1,763 of 1,886, its event-driven tasks, queues and buffers, `test_ipc` run on it, on the Mac; raised again. Then 93.51 % on 2026-12-20, 1,801 of 1,926, its pool of tasks created as it runs, on the Mac; raised again. Then 93.55 % on 2026-12-25, 1,858 of 1,986, in the CI; raised again |
| Random task sets, and every small pair of the power-aware kernel's, checked against the algorithms; by hand, sets a fuzzer steers | `tools/differential.py` and `tools/exhaustive.py` in the CI, the latter on `pa_edfstar`, `pa_dra` and `pa_drote`; `tools/fuzz.sh` and `tools/fuzz.py` by hand ("Task sets a fuzzer draws") | holds. The README did not name `exhaustive.py`, in the CI since 2026-12-10, nor the fuzzer. Its first run found the reference, not the kernel, wrong at a load of exactly 1 (#186) |
| The STM32U5's idle task in Stop 2 keeps time to the microsecond, and no wake-up is late | three hours on 2026-09-27 (`docs/stm32u5.md`). At each new head, `board/u5` runs `SleepU5` for a minute within 2 µs (`tools/unoq_sleep.py`) | holds for the three hours. The bench checks 2 µs, not 1. The README now dates the three hours |
| On an STM32U3, every start within 3 µs of its period | `board/u3`: `SleepU3` under the hard and the power-aware kernels, a minute each, within 2 µs | holds |
| The same kernel on the RP2350's Arm and RISC-V cores; a round within 3 %; 103 cycles more from the alarm to the task | the CI builds both; `board/pico2` runs both. The 3 % and the 103 cycles are a measurement of 2026-11-06 (`docs/riscv.md`) | holds: 294.9 against 286.2 cycles, 3.0 %. Measured before #154 |
| The 4-slot buffer between the Pico's cores: no read torn, the plain array torn | `fourslot()` of `tools/board_ci.sh`, under the hard and the power-aware kernels | holds |
| The figure at the top: the 20 ms task at 50 MHz, the probe at 12 MHz, everything else at 125 MHz | nothing: `tools/dvfs_figure.py` draws the trace of 2026-09-23, and no check reads the speeds in it | **false**: in that trace the 10 ms task runs at 50 MHz at 11 and 31 ms, and the 20 ms task at 125 MHz at 21 ms. `docs/rp2040.md` said the other tasks run at 50 MHz, also false. Both now say what the trace shows |
| 5.8 million speed changes in a minute did not cost the STM32U3's kernel clock a microsecond | `BenchDVFSU3` on 2026-10-11 (`docs/stm32u3.md`); its short version under Renode | **not quite**: the bench ran without the kernel, and measured its timer, TIM2. The README now says so |
| A few kilobytes of RAM | `docs/build.md`, and the heap of `Escapement_Config.h` | holds: on the Pico at a174639, 2,056 bytes of `data` and `bss`, the 2,048 bytes of the heap, and the stack |
| The endurance badge of the Pico | `tools/soak.py`, the status `board/soak` on the tag `soak-pico` | shows a failure: one restart in 14 days of `v0.1.0`. The hub of the bench was unplugged on 2026-10-31 (#4). `tools/board_ci.md` said the run was stopped on 2026-10-10; it now gives the run, from 2026-10-18 to 2026-11-01, and its restart |

One claim was false: the speeds of the figure. Three were not quite: the four boards at
each commit, the two versions of GCC, and the timer of the STM32U3, measured without the
kernel. Two figures were stale. Several measurements had no date. All were corrected the
same day. The bench checks the STM32U5's sleep within 2 µs, where the README reports the
microsecond of the three hours.

Some claims are read by nothing but a dated measurement: the size of the code, the +28
ppm and the readings of the frequency counter, the three hours of the STM32U5, the
RISC-V cores' 3 % and 103 cycles, the currents and the savings of DVFS, the response
times against their bound, and the speeds of the figure. The queues taking no lock rest
on the code alone.

On 2026-12-12, before release 0.2, the claims were checked on its candidate, e94b33b
(`v0.2.0-rc1`). Its README is that of efb770e with PR #190's changes, and its kernels
and its tests' code are efb770e's, the coverage floor raised to 93.03. Each claim read
by a test or a tool holds there: the CI's run 48823379182 passed on it, with the host
test, `tools/differential.py`, `tools/exhaustive.py`, `tools/coverage.py`,
`tools/host_figures.py --check`, the models and the Renode suites, and so did the four
board checks, whose bounds the README cites. The claims read by a dated measurement
alone are as above: the README now says those measurements were made on an older version
of the code. The sizes of the code, in that CI run, are those `docs/build.md` gives.

On 2026-12-26, before release 0.3, the README's claims were checked on 04654b8e, the
head of `main` it is prepared from. The CI passed on it, and so did the four board
checks. `tools/host_figures.py --check` and `tools/coverage.py` passed on home, on the
release's branch, the latter with the CI's count of branches. The README gained one
claim:

| Claim | What reads it | Found |
|---|---|---|
| From the arrival to the task, 68 cycles for the kernel on Xh3edf, 460 for the one that schedules in software | a measurement of 2026-12-25 on a ULX3S (`docs/riscv.md`); no check reads it again, the board not being on the bench | holds, on that day |

On 2026-12-28 the README became one page. Since then, the claims checked above are in
the README or in `results.md`, `scheduling.md`, `concurrency.md`, `verification.md` and
`getting-started.md`. The program stays in the README, built from it.
`tools/host_figures.py` reads `scheduling.md`.

## Hypotheses that were wrong

The wrong hypotheses are kept here, each with what tested it. The assistant can be
wrong with confidence. So the record must show how each conclusion was reached.

| Stated | What refuted it | What was actually true |
|---|---|---|
| The Renode timer model is conformant. Then, once suspected, that it was the culprit, with no evidence either way | A reproducer of two register writes, outside any kernel | Two real defects in the model: the `UG` callback ignored the value written, and `CC1G`–`CC4G` were not implemented |
| `TIMER_DBGPAUSE` is not why the kernel starts late | The binary under test was stale: no `Makefile` tracked the header dependencies | It was the cause. The build system was fixed as a result |
| The narrow pulses of the 20 and 60 ms tasks defeat the frequency counter | Eight readings in a row, stable to one part in a hundred thousand | The instrument was fine. The earlier failure came from the firmware |
| The kernel's cost per activation is what trips the overload guard | Measurement: 7.0 µs per round, 0.7 % of the processor | The core was still running on the crystal. The guard was right |
| The Hazard3 build of home's Pico 2 failed because it followed the Arm one: core 0 would not halt for the debugger (#179, 2026-12-10) | Both flashes of home's boards erased on 2026-12-11. The Pico 2 then ran IPCPico2 on its Hazard3, and SoakPico2 on its Arm cores, then on its Hazard3, without an error; the Pico ran SoakPico 3 min without a restart | The faults went away once the flashes were erased, over short runs. A firmware left there was then thought the likely cause; the erase did not cure the Pico 2's later failures (below), and the cause of these is not known. `tools/board_ci.md`, "Home, a second bench" |
| Erasing its flash cured home's Pico 2 (#179, 2026-12-11) | The endurance of `v0.2.0-rc1` on 2026-12-12: no reading from the first minute. Then the flash erased again, SoakPico2 in SRAM and in flash, on its Arm and its Hazard3 cores, with probe4's Debugprobe firmware 1.0.1 and 2.0.0: the same. A power cut gave it back for 3 minutes in SRAM, then 3 in flash; the next load failed | Not known. Read after a load of the Arm image, core 0 is in lockup within seconds, a frame stacked from the idle task's `wfi`, with HFSR, CFSR and SFSR at 0; the Hazard3 image was only run under `tools/soak.py`, its registers not read. The chip is an RP2350 A2. The Pico on probe2 meanwhile ran the same candidate's hard kernel 8 hours without a fault. Home's Pico 2 runs no endurance (#179) |
| A `rescue_reset` before each load of the Pico 2's Arm image is harmless, and spares the check for a Hazard3 image before it (2026-12-10) | `tools/soak.py`, on home's Pico 2: SoakPico2 counted 1 s in 2 min. The same run without it went at full speed | It slowed the image some 120 times, why is not known. `tools/soak.py` makes it only when the load fails without it (#181) |
| Rewriting history to drop deleted blobs would shrink `.git` from 12 MB to 7 MB | The repository, measured after the attempt | No gain at all that day, and the operation was reverted. Measured again later on a copy, the same idea took 12 MB down to 7. So the first measurement was of something else. What it was has not been found |
| Including the dependency files at the top of a `Makefile` is harmless | `make` stopped building anything but one object file | The first rule that `make` reads becomes the default goal, and a `.d` file provides one |
| Building at `-O2` was a matter of adding the flag: it built, both emulation suites passed, and the board measured 3.2 µs per round instead of 7.0 | The CI, on its own toolchain | The kernel HardFaults there. Local success only proved that one compiler version was forgiving |
| Now that the hard kernel honours the algorithm an application selects, the soft and the power-aware kernels do too | The soft kernel run on the host: the deadline of every mandatory instance read 0 | Both headers set deadline-monotonic themselves, as `EscapementHard.h` had. The soft kernel had never run under EDF since the code was taken up again. The power-aware example was configured for EDF, but ran deadline-monotonic |
| Building the soft kernel under EDF only needs the header fixed | The `_Static_assert` on the task control block, which failed | The port tested the algorithm before any kernel header had defined its names. To the preprocessor, an undefined name is 0: `EDF == DEADLINE_MONOTONIC_SCHEDULING` read `0 == 0`. The context switch would then have read the task's entry point four bytes off. The names now live in `Escapement_Modes.h`, which is included first |
| The power-aware kernel stalls on the board. Once looked at closely, so does the hard one | A trace written by the firmware itself, and read without stopping a core | The hard kernel stalled only while the debugger stopped core 0 to read where it was. Time ran on, the probe missed its deadline, and the overload guard fired. The power-aware kernel did stall on its own, from a timer interrupt that the previous image had left pending. This was a defect of the port. Neither Renode nor a start from power-up could show it |
| The host test of the soft kernel is deterministic: time is a variable, and nothing else varies | The same code, green on `main`, failed the next CI run with a signed overflow | The kernel read the period of the idle task, which has none. It read it from whatever the heap held past the task's block. AddressSanitizer now reports it on every run |
| The four Pico builds passed their suite, so the Cortex-M0 context switch was sound | The power-aware kernel on the Pico read and wrote past the end of the RAM from its timer handler. This showed as a warning in the Renode log, not as a failed test | The context switch reduced the state of every starting task to its running bit with an `ANDS`. The Cortex-M3 variant tests into another register instead. The idle task lost `TASKTYPE_BLOCKING`. The power-aware kernel then took it for a periodic task with work left, and went 44 bytes into a 20-byte block. The hard and soft kernels consult that flag on the idle task only to sort arrivals ahead of it. They then read a field the idle task does not have, which happened to do no harm in the examples. The defect would also have hurt an event-driven task, and no Pico example has one. The suite now fails on any access past the RAM |
| The Cortex-M0 context switch saves what a task needs: R4-R7, as the ZottaOS port for it said. R8-R11 are out of reach of Thumb-1 code | `IPCPico` under Renode. It failed under the soft kernel and deadline-monotonic scheduling once both fixes that the endurance test called for were in. It passed as soon as anything observed it. A watchpoint set only past 35.98 ms caught the Filler writing a slot's number into a node of the FIFO queue (2026-09-25) | R8-R11 are preserved across calls, as R4-R7 are, and GCC uses them in Thumb-1 code. A task that preempts another and ends is wiped from the stack, with whatever it left in them. The Filler resumed inside `OSWriteBuffer` with the preempting task's R8 as the index of its latest slot. Its next slot pointed nine slots past the three. The fixes had only led GCC to keep a value in R8 across a point where a task can be preempted. The handler now saves R8-R11 through R4-R7. `IPCPico` checks them around a delay, while the tasks that preempt it leave them changed. It fails on the old handler under the hard, the soft and the power-aware kernels |
| `SoakPico2` stopped under Renode on the kernel's overload check, only with core 1 running. The assistant stated that Renode's exclusives were the cause, and changed the test to emulate the RP2350's monitor, as the tests between the cores already do | The soft kernel under deadline-monotonic scheduling still stopped in 4 runs of 4, with the monitor emulated. Then watchpoints on the state of the task that missed its deadline, on `_OSNoSaveContext` and on `_OSActiveTask` (2026-09-25) | `OSEndTask` marks the task a zombie, then says that its context is not to be saved. Nothing kept GCC from storing the flag first. It did so for the Cortex-M33 of the Pico 2 and the M4 of the F4, under the hard and the soft kernels. For the M0+ it happened to keep the order. An interrupt in between found a running task that was not a zombie. It left the task in the ready queue, and wiped its stack in the switch it made. The kernel still saw the task as running. Later the task was resumed with the context of the task it had preempted, here the idle task, and it stopped the kernel at its next arrival. Core 1 only moved the interrupts onto that instruction. A compiler barrier now separates the two stores in all three kernels. The monitor is out of the test, and the test passes without it: 6 runs of 6 alone under the hard kernel, and the suite twice under each of the four builds of the Pico 2 |
| The 3-slot buffer is Chen and Burns' mechanism, with an LL/SC pair where they use compare-and-swap. So it is as sound as theirs | An exhaustive model of the reader and the writer (`test/model/threeslot.py`), with the LL/SC pair emulated as on the Cortex-M0+ | A compare-and-swap fails only when the value changed. A store-conditional also fails when an interrupt merely came between it and its load-linked. The reader then left `Reading` at 3 and read slot 3 of three. The reader now tries again. The host test makes store-conditionals fail on purpose to check it |
| The 3-slot buffer, with its reader retrying, is as sound between two cores as on one | The model extended to two cores, each with its own reservation, which a store of the other core to `Reading` clears (2026-09-24) | The writer tried its store-conditional once. On one core that was harmless: the interrupt that makes it fail also clears the reader's reservation. Between two cores, the reader's reservation survives. Its store-conditional then hands it a `Latest` read before the writer published. The writer picks the slot that is neither `Reading` nor the new `Latest`, and so writes the slot being read. The writer now tries again, in all three kernels. The model also fails with monitors local to each core. This is why the RP2350 needs `ACTLR.EXTEXCLALL` |
| The slot buffers need nothing more between two cores than on one: the 4-slot buffer carried 320,000 reads between the cores of the Pico with none torn, and the models of both held on two cores | The same models, with each core free to perform its loads and stores out of program order, as Armv6-M and Armv8-M allow for Normal memory (2026-09-25) | Nothing in the kernels ordered a slot's bytes before its announcement, nor the reader's announcement before its copy. Each buffer needs four barriers. The model catches the removal of any one: a read then mixes two records. The kernels now have them: a `DMB` on the RP2040 and the RP2350. The board showed no torn read without them. That proves only that its cores did not reorder those accesses in that test. The architecture does not promise it |
| The FIFO queue of Evéquoz's Figure 3 can be used between the two cores of the RP2350 as it stands: it is lock-free, and built on LL/SC, which the chip has | An exhaustive model of two cores running it (`test/model/fifo_mp.py`), with the RP2350's monitor and SCs that may fail for no reason (2026-09-25) | Figure 3 assumes the LL/SC of the paper's Figure 2. There, an SC fails only when another thread's SC succeeded on the same word. So an enqueuer whose one SC on Tail fails may assume that Tail moved on. The paper warns that real LL/SC give less, and offers another algorithm for them (its Section 5 and Figure 5). On the RP2350, an SC also fails when the other core wrote anywhere in the granule, or for no visible reason. Tail then stays behind an enqueue that returned. A dequeue that follows answers that the queue is empty while it holds the item. The same goes for Head. The model shows Figure 3 holding under the paper's LL/SC and failing under the chip's. `Escapement_CoreQueue.c` keeps Figure 3, and tries that SC again while the LL still finds the old index |
| A DMB between any two accesses of the queue between the cores to different words, fifteen in all, is more than it needs. A model of weakly ordered cores would say which to keep | `explore_weak` in `test/model/fifo_mp.py`, each core performing its accesses in any order Armv8-M allows. It ran at first with three of them pending at most. Then, on a machine of 30 GB, it ran with as many as the longest run of accesses between two barriers (2026-09-26) | Five are needed, and each is caught when left out. Without the one after D5, a dequeue answers that the queue is empty while it holds an item. Without any one of the other four, a dequeuer reads an item's contents before its enqueuer wrote them. The narrow window could say nothing about the ten others. It held without the barrier at the entry of Enqueue, although the architecture lets the publishing SC overtake the store there unless another DMB stops it. The window as wide as the runs between barriers, which no access crosses, showed nine of them superfluous, one at a time. It showed the five, with the one before a dequeue returns, to be enough. Each scenario took 25 minutes and 16 GB at most. Without that last barrier, one case outgrew 26 GB. The queue keeps six, within the model's bounds: two places, two operations per core, two rounds of each loop. On 2026-09-29, with each state kept as a 16-byte fingerprint, the five held without the sixth too, at a longest window of 9 |
| The queue between the cores may count on an SC's write being seen before the writes after it: the model had always assumed so | The model letting a store pass an SC ahead of it (2026-09-29, prompted by an audit of the port). In it, each core's reservation follows program order, and only a write to its Location ends it. This follows the architecture as read (DDI0553B.y, B7.2.3: a control dependency starts from a read; atomic-ordered-before orders an SC after its own LL alone) | Wrong. With the six barriers, Tail was seen advanced before the item it counts was in its place. A dequeuer found the place empty and helped Head past it, and the item was lost, in all three scenarios. The RP2350's monitor covers the granule, yet it still let one run through. A DMB after E15 and one after D15 close it, and each is needed. The eight hold at their full windows, 5, 6 and 4. Without the one before a dequeue returns, the seven left hold too, at 5, 6 and 7. So the queue keeps seven, each needed. The chip likely never shows it, since its SC waits for the bus's answer. Neither the board nor Renode could have shown it. The architecture allows it, and that is what the model is for. The 3-slot buffer's model made the same assumption, and holds without it: after its SC, each core reads Reading again, which waits for the SC, and its next stores take their slot from that read |
| The RP2350's exclusive monitor, emulated under Renode by hooks on the LL/SC functions, is emulated right: each hook runs whole | `FIFOCoresPico2`, with each core a producer and a consumer of the same queues, at a slice of 1 us (2026-09-26) | 1,004 records were taken of 1,000 written, and the sums of their counters were off. The queue's model holds with two of each. With the emulated monitor under a lock, every record came through once. The hooks of the two cores can run at once, and two SCs on one granule had both found their reservation |
| The FIFO queue of the kernels is wait-free on one core: whoever preempts an announced operation completes it | An exhaustive model of the queue (`test/model/fifo.py`), each run checked for linearizability | A dequeue that signals an event and finds the queue empty leaves the signal. Then it gets preempted before marking itself done. The first helper to see the signal left without marking it done either. A waiting task then took the signal. A second helper, preempted since before, found the slot empty and put a signal back. One event woke two tasks. The dequeue now marks itself done when it finds its signal |
| A full FIFO queue that refuses a node would corrupt its tail, since it has no capacity test like the one in Evéquoz's paper. Stated by the assistant from reading the code | The host test, strengthened to check the queue after the refusal | The enqueue only ever writes into an empty slot. The reading had missed that guard. The queue refuses cleanly |
| DRA, DR_OTE and DM_SLACK compile, and only running them is left. The roadmap said so, from reading the build | Building the power-aware kernel with each of them, on the target and on the host (2026-09-24) | None compiled. DRA and DR_OTE called an interrupt intrinsic of the MSP430. They also gave the task control block a third link, where the context switch reads its fields. DM_SLACK read a clock variable that no longer exists. Once they built, the host test found four defects. First, the speed computation multiplied a time by a ratio, and overflowed past 21 s; OTE shares it. Second, DRA shifted a time that nothing updates without event-driven tasks, and overflowed at the third wraparound. Third, DRA looked for the running task in its simulation queue, and read through a null link when the task had outlived its WCET there. Fourth, DM_SLACK gave the time a task left unused to tasks of higher priority, which never counted it in their response time. A hand-built task set shows the first task missing its deadline. The time now goes to tasks of lower priority, as the kernel's own comment said |
| `SleepU5`, loaded on the NUCLEO-U575ZI-Q with no error from OpenOCD, was running and failing on its own | Halting the core after the load: it was in its HardFault handler before the image started (2026-10-02) | JP2 was off. It carries the ST-LINK's reset to the MCU. So the "reset halt" reset nothing, the image was started inside the handler, and the loader reported success |
| `SleepU5` hung in Stop 2 on the NUCLEO because of the board: its revision X silicon, or its supply, VDD at 1.8 V on the LDO. Stated by the assistant after the first trials | The same hang on the SMPS and at 3.3 V. Then a second agent, started afresh, compared the two boards' loaders down to their OpenOCD scripts (2026-10-02) | The loader. Debian's OpenOCD sets DBG_STOP and DBG_STANDBY at each connection. The UNO Q's own OpenOCD clears them. The port cleared DBG_STOP alone, so the chip entered Stop 2 with DBG_STANDBY set, which holds off the reset. With both cleared, it ran |
| The NUCLEO-U575ZI-Q has no HSE, so its endurance runs since 2026-09-30 checked PLL1 on the MSIS of range 2. The assistant took this from its reading of the board's user manual (UM2861, 6.7) | Its RCC, read over SWD while its run was redeployed. A wake-up of some 60 ticks of LPTIM1, near the 64 that the port waits for an HSE, prompted the read (2026-10-02) | HSE ready, and PLL1 on it, M = 4: its crystal X3 is fitted. The manual leaves the HSE to the variant. The runs checked the HSE path. The MSIS of range 2 has run under Renode only |
| On PLL1 from the MSIS, at 160.017 MHz, the TIM2 of `SleepNoHSEU5` would run 106.7 ppm ahead of LPTIM1. Computed by the assistant, and made the bound of the board check | The check itself, red on its first run (2026-10-02): -4.1 ppm | TIM2 is set from LPTIM1 at every wake-up from Stop 2, and the image spends most of its time there. PLL1's rate shows only while the image is awake. The computation was right about the clock, and wrong about what TIM2 counts. The path itself ran without a fault |
| The PPK2 read nothing on the NUCLEO, or the debugger could not reach the MCU through it. The assistant and an agent gave three causes in turn: a voltage drop in its shunt, then VOUT on the board's rail, then a fault of its range switching that its firmware once had (2026-10-03) | The firmware, found up to date. The rail, found at 3.31 V with the PPK2 at 3.5 V. Then photos of the wiring | VIN and VOUT were the wrong way round on JP5. The MCU ran through the body diode of the PPK2's switch, and the PPK2 read 0. Turned round, as an ampere meter, it measured. The debugger still does not reach the MCU through it, and this is left unexplained: the image is put in the flash with JP5 fitted |
| The host test covered 97 % of the kernels' lines, as clang's coverage merged over the nine builds said (2026-10-04) | Each test binary read on its own, then a test written for each branch never taken | The merged view had left out lines compiled in one build only. Two of them, in DM_SLACK, had never run. In all, 68 lines had never run. A test written for one of them found a defect inherited from ZottaOS. The soft kernel set an event-driven task's next release again each time it elected it. Under deadline-monotonic scheduling, an instance ended 419 ticks after its signal. Its deadline was 300, and its response by analysis 210 |
| CBMC could prove the kernels' FIFO queue as compiled, with `goto-instrument --isr` placing an interrupt before each shared access, nested as on one core (2026-10-04) | A first run succeeded in half a second, while an assertion that the interrupt never preempted the operation held too. Then the same run with the interrupt in place | The interrupt routine had been dropped as unused before it was instrumented, so nothing ran inside the operation. With it in place, one operation and one interrupt did not conclude in 20 minutes and 3.6 GB. The proof stays with `test/model/fifo.py`, a model written anew, and the compiled order with `tools/check_order.py` |
| The kernel schedules by earliest deadline first: the first line of the README, and what sets the project apart | The scheduler run on the host, where a mirror of the task control block read a pointer where a deadline belonged | Every example shipped scheduled deadline-monotonic. `EscapementHard.h` set the algorithm itself, with no `#ifndef`, and no configuration file overrode it |
| On an overflow, the RP2040's MPU region over the 1 KB below the stack would lock up the core, since the HardFault's own stacking faults in the region. Written by the assistant on 2026-10-04, and in the code's comment | `StackGuardPico` on the Pico (2026-10-05): DHCSR's S_LOCKUP at 0, the core in its HardFault handler | HFNMIENA at 0 turns the MPU off at the HardFault's priority. The HardFault's stacking lands in the region, the handler runs, and the globals stay untouched |
| `Sentinel` was written over under Renode in the deadline-monotonic build, and Renode was the cause: its stacking of the fault walked down past the region. Stated by the assistant, since the EDF build kept `Sentinel` intact and Renode takes a MemManage that ARMv6-M does not have | The disassembly of `Recurse` | GCC had put three levels of it in one frame of 1,552 bytes, which stepped over the 1 KB region. The test now keeps it out of line. A frame of 1 KB or more is a limit of the guard, written in its comment |
| Under EDF, the soft kernel's test of an optional instance need count only the mandatory instances due by its deadline, since the others wait for it. Most of the instances it drops would then run. Proposed by the assistant on 2026-10-07, and accepted | The kernel changed so, under `tools/differential.py`. A task set whose instances all take their WCET hung on the overload guard: a mandatory instance ended at 2,412, its deadline 2,384 | The instances that wait for it must still keep their own deadlines. Counting every instance released before its deadline protected them. `worst_case_end` simulated only up to the optional instance's end, and so counted as safe some drops that made other instances miss. It now runs until the processor would first be free. It fails the kernel so changed at 1,703, before the hang. The change was not kept |
| The test of an optional instance by processor demand is exact, and keeps every deadline when every instance takes its WCET. Stated by the assistant on 2026-10-07, and ported into the kernel with the user's agreement | `BenchAdmissionPico` on the Pico, the same night. The kernel's overload guard stopped the board after 42 tests, then after 634 with interrupts unmasked. The count that this test replaced ran 20,000 tests | Exact only for a kernel that costs nothing. The test itself took up to 420 µs at 125 MHz, from the instant it assumed the instance would start, and nothing counted that time. The host, the simulation and the reference all had the kernel's code take no time |
| The host test runs a task as the target does. Taken for granted since the host test was written, and by the assistant again on 2026-10-12 for the overruns | A set of (m,k)-firm tasks that overran, drawn by `differential.py` in the review of the overrun handling (2026-10-12). The soft kernel saw an optional instance that had run for 300 ticks still in state INIT, and dropped it while it ran | The target's context switch sets STATE_RUNNING on a task it starts (`Escapement_CortexMx_a.S`). The host called the task's code and never set it. So every test of STATE_RUNNING in the soft kernel took another path on the host than on the target. test/host's Dispatch() now sets it. No earlier result changed: the difference matters only to an instance preempted or late. The same review found two more ways a fault got through: no set that overran held (m,k)-firm tasks, and a task lost from the ready queue looked, in an overload, like one whose releases are skipped (CheckQueues) |
| Three mutants of the power-aware kernel's timer handler are equivalent: each brings DRA's simulation up to date more often, at the same instant (2026-10-10) | The reviews of #102, then the host tests `simorder`, `simorderevent` and the modes of `suspend` that turn the handler's loop (2026-11-29, #108) | The instant is the same within one turn of the handler's loop only. The handler made one update at most in a pass, so a second turn chose the speed on a simulation behind by that turn. And when the head of the ready queue did not change, the handler brought the simulation up to date after the insertion. A task past its WCET runs on, and the time since the last update belonged to a zombie behind it. The new instance sorted ahead of the zombie and was charged that time: it entered with 20 of its 60 ticks. The handler now brings the simulation up to date before each insertion. The three mutants went with the flag |
| A signalled task that waits for its previous deadline, or its period under DM, through the arrival queue, is released in the same pass at the same instant, with the same deadline or work: three mutants marked as equivalent (2026-10-06 and 10) | A reading of the declarations that rest on a tie (2026-12-06) | The handler releases it in a second turn of its loop, which reads the time again. The host's clock stands still there; the target's does not. Under EDF the deadline counts from the second read, and in the power-aware kernel under DM the work is rounded twice. The three declarations were removed. `TestSuspend` and `TestSuspendAlone` now check the deadline under EDF, which kills the two of the hard and the soft kernel |
| Power-aware 78, `>=` in place of `>` in `GetTaskPriority`, is equivalent: two equal deadlines ordered the other way, still in one total order (declared by 2026-10-10, read again on 2026-12-06) | The mutants of `v0.2.0-rc1`, 2026-12-11: `tools/differential.py pa_dmslack_u3`, the overrunning set 85 of seed 1 | Under DM_SLACK, the task the tie puts first may take a slack that the reference, ordering the tie by creation, does not give it. The declaration was taken out. Its twins power-aware 81 and soft 95 and 98 rest on the same argument; the hard kernel's take no slack and admit nothing (#194). On 2026-12-20 the host's mode `ties` killed 78, its twins and the hard kernel's, and the five declarations left were taken out |

One more mistake was of another kind. An early rebranding pass deleted a comment
terminator in 32 files. The first attempt to repair them corrupted 57 healthy ones. It
was undone with `git checkout`, then redone from an exact list. Every step was
committed, so this cost little.

## What `-O2` exposed

Adding `-O2` to the Makefiles built cleanly. Both Renode suites passed locally, three
times over. The board reported the cost per activation falling from 7.0 to 3.2 µs. Then
the CI failed the first assertion of the stm32f4 suite. Widening the tester's window
changed nothing, so the window was not the cause.

The ELF that the CI had built failed at once under the *local* emulator too. So the
binary was at fault, not the runner. Its outputs showed the kernel raising one output at
19 µs, then stopping dead. The program counter sat in `HardFaultException`. `CFSR` read
`0x00040000`, which is `INVPC`: an invalid exception return. The context switch builds
its own exception frame by hand. The architecture tolerates this only as long as the
compiler leaves the code around it alone.

The defect was a missing barrier. Setting PendSV pending does not take the exception at
once. The write has to reach the NVIC, and the processor has to see the pending state
before it runs what follows. `OSEndTask` relies on never returning. A task starts with
`0xFFFFFFF9` in `LR`, an `EXC_RETURN` value, so a return from thread mode faults. At
`-O0`, the epilogue was long enough for the exception to arrive first. Optimised, `bx lr`
sits one instruction after the store. A `dsb` and an `isb` close the window. The CI
agrees, and the build is at `-O2`.

A local build that passes says something about one version of one compiler. Here, the
CI's toolchain, not the one on the developer's machine, was the only thing between this
defect and a repository that claimed to be measured and verified. The first diagnosis
was wrong, too. The registers were written through non-volatile pointers, so it
concluded that the compiler had dropped the store. The disassembly of the CI binary
showed the store there all along. The `volatile` was added anyway, since the code had no
right to count on that store being kept. But it was not the bug.

## The repository was not scheduling the way it said

The README put earliest-deadline-first scheduling first. EDF is what sets this kernel
apart from a fixed-priority one. Yet `EscapementHard.h` selected deadline-monotonic
scheduling itself, in a plain `#define` with no `#ifndef` around it. No example
overrode it, and none could have.

The examples scheduled correctly, and the emulation tests passed. On a frequency
counter, the periods were right to one part in a hundred thousand. All of that is just
as true under deadline-monotonic scheduling. The problem showed once the scheduler ran
on the host. A build there read the deadline field of the elected task, and got a
pointer back. Under deadline-monotonic scheduling, the kernel inserts a priority byte
and drops the two deadline fields. That moves every field after them.

The algorithm is now chosen in `Escapement_Config.h`. The header only supplies the
fallback, and every example selects EDF. All three emulation suites still pass. The
host test also checks that no deadline is missed. That check could not be written while
the field it reads did not exist.

## Audits, and what they leave unproved

### The line-by-line audit

The new code, the RP2040 port and the Cortex-M layer, has been audited line by line.
The audit found four defects:

- a race between `OSEnqueueUART` and its interrupt;
- a transmission of zero bytes that emptied 64 KB onto the port;
- missing header dependencies;
- stale comments.

The kernel inherited from ZottaOS went through the same audit on 2026-09-25. Each
finding was reproduced by a host test that failed before its fix (`test/host/README.md`):

- a slot buffer lost a slot to a reader that preempted its writer, and read fields that
  `OSMalloc` had not cleared;
- an event-driven task that ended at its deadline was inserted twice in the ready queue;
- an event-driven task that waited past a wrap was sorted before periodic tasks due
  earlier;
- at the wrap, some deadlines were not shifted: in the soft kernel's optional instances,
  in the power-aware kernel under deadline-monotonic scheduling, and in DRA's simulation
  queue;
- a DM_SLACK slack was given twice;
- a task past its WCET was slowed to the slowest speed;
- the soft kernel's test of optional instances overflowed;
- the kernel accepted creations it cannot count with, and now refuses them.

In the compiled code of the Cortex-M0+, three of the five emulated load-linked read the
value before they set the reservation. So an interrupt in between went unseen. A
compiler barrier now keeps the order.

The RP2350 and STM32U5 ports went through the same audit on 2026-09-29. Two agents read
one port each. Every finding was then checked by hand against the code. Two defects were
each reproduced under Renode by a test that fails on the code from before:

- On the STM32U5, the idle task in Stop 2 slept past the 2^30 wrap when the next
  arrival was an event-driven task's, beyond the wrap. The kernel's clock lost the
  overshoot, up to 2 s on the board, and nothing was counted late (`Stop2EventWrapU5`,
  `stm32u5.md`).
- `OSEnqueueUART` started the transmission at task level with only the UART's interrupt
  masked. A task that preempted another inside it emptied the same buffer from where the
  other stood. On the Pico 2, 179 lines of some 18,600 came out broken in 0.3 s. On the
  Pico, 60 of some 400 did, and its senders then all but stopped (`UARTSendersPico2`,
  `UARTSendersPico`). The RP2040 had the defect too, from the port that the RP2350's was
  taken from. The first audit had closed the race of the call with its own interrupt,
  not with another caller. On the Pico 2 itself, on 2026-09-30, 18,106 lines in 20 s
  came out whole (`tools/pico2_uart.py`).

The smaller findings were fixed the same day without a test of their own. Each was read
against the code, and the whole suites were run again after:

- The U585's vector table trapped as reserved five interrupts that it has (SAES, AES,
  PKA, OTFDEC1 and OTFDEC2). The table had been taken from the U575's.
- The flash prefetch was on. That is the condition of erratum 2.2.26, and the prefetch
  served nothing to images in SRAM.
- `OSInitUART` returned TRUE with its queue unallocated. `OSInitTimerEvent` returned
  nothing, and wrote past an empty block when asked for no node.
- The Pico ports took blocks out of reset by a read-modify-write of `RESETS`. That
  could put back in reset what core 1 had just taken out.
- `OSGetStop2Counts` unmasked the interrupts whatever the caller's state.

The comment on the booster's clock was wrong too. The booster takes PLL1's source before
the divider M: 16 MHz from the HSE, not 4.

One finding was left for later. Without the HSE, PLL1 took the MSIS at 3.998 MHz, under
the 4 MHz floor of its input. Since 2026-09-30 it takes the MSIS of range 2, at 16.0017
MHz. An independent review of that change found two faults the same day; both were
fixed. The NUCLEO-U575ZI-Q was thought to have no HSE, but it has one (see the
hypotheses above). The path first ran on a chip on 2026-10-02, as `SleepNoHSEU5` on
the UNO Q (`stm32u5.md`, "Without the HSE").

### The review before release 0.1

This was release 0.1's task 12, on 2026-10-11. Five agents on Claude Fable 5.1 read the
code at fef9d5e. Each was given one part, and none saw the others' conclusions. Each
finding was then read against the code or the data before it counted.

**The documentation against the code and the measurements.** Nineteen findings, all
confirmed. None was a defect of the code. They were claims that later work had made
false, above all where the documentation lagged the STM32U3's arrival:

- The STM32U3's page still said that the board had not come, and that nothing on it was
  measured.
- The RP2040's page said that its current was not measured.
- The README counted three boards checked at each commit. There are four since
  2026-10-10.
- `architecture.md` had no STM32U3 among its targets.
- `build.md` gave the power-aware kernel to the Pico alone, and wrote only
  `SleepU5Flash` into a flash.
- Two places said that the Pico's second week of endurance was still running. It was
  stopped on 2026-10-10.
- The suites' counts of tests were those of 2026-10-05.

Two figures had no record behind them. The relock of PLL_SYS was 53 µs in
`power-aware.md`, where the run recorded in `rp2040.md` gives 55 at most. The lines
of the RP2040 port were miscounted by two. Each is corrected where it stood, to the
figure measured. One item is left as it is, because it is dated: the sizes in the README
and in `build.md`, from bf447b8. They have grown since. The `TaskLEDPico` of fef9d5e
takes 4,896 / 8 / 2,264 bytes with GCC 16.2, with the MPU's guard in its `bss`. Release
item 4 measures them again on the candidate.

**The RP2040 and RP2350 ports.** Six findings. Five were confirmed against the code and
fixed. None was reproduced on a board:

- `OSInitSleepGate` armed alarm 3 with the timer still in reset, after a power-on or a
  watchdog reset. `_OSInitializeTimer` takes the timer out of reset, but it runs only
  with `OSStartMultitasking`. The images on the bench never met this, since each was
  loaded after one that had taken the timer out of reset. The gate now takes the timer
  out of reset itself, on both ports. On the RP2350 that fix, of 2026-10-11 (4d9b4da),
  wrote and waited at the RP2040's base of RESETS, where the RP2350 has no RESETS: it
  did not release TIMER0, until 2026-12-10 (#165). What that write did on the board, and
  what the board read there, were not checked: no board ran it. IdlePico2 built with
  `SLEEP_GATE=1` was last measured on 2026-10-04, before the fix, and the board checks
  do not run it.
- When a previous image had left alarm 2 armed, the idle task's sleep took it for armed,
  with its time then 0. So no sleep was long enough to stop PLL_SYS, until the alarm fired. Now
  alarm 2 counts only when an event manager is on it, on both ports.
- The RP2040's clock set-up wrote 0 to the whole of CLK_SYS_CTRL. This turned the
  auxiliary mux to the PLL, still in reset, at the moment the glitchless mux left it.
  The RP2350's set-up had been fixed on 2026-09-30, and the RP2040's had not, though
  shared ports must share such a fix.
- Three comments said what the code no longer does. `make SLEEP_GATE=1
  SLEEP_SPEED=0` built an idle task that ignores its sleep speed. The Makefile now
  refuses the pair.

Left open: the RP2040's idle task moves the auxiliary mux off PLL_SYS before it stops
it. Without that, the chip faulted when it woke from SLEEP. The RP2350's idle task
leaves the mux, and works. Both are measured on their boards. Why the RP2040 faulted is
not understood.

**The STM32U3 and STM32U5 ports.** Every register, address and bit that the STM32U3 port
writes was read against RM0487 rev. 3, and so were the power-aware driver's sequences.
None was wrong. Seven smaller findings were confirmed against the code:

- `make`, then `make KERNEL=PA` in the same directory, linked the hard kernel's objects
  into images named for the other kernel. The dependencies of `-MMD` do not see the
  flags. This was reproduced on the U3, and every port's Makefile had it. Each Makefile
  now keeps the flags of its last build, and removes the objects when they change. They
  are removed rather than dated: macOS's make 3.81 dates to the second, and an object
  of the same second passed for new.
- The U3's set-up left the LSE off if it found LSEON cleared and LSERDY not yet fallen,
  a state that lasts six cycles of the LSE. It now starts the LSE again, and writes its
  drive only once both read 0.
- `OSMSILocked` reported the PLL mode enabled, not locked. An LSE lost for good
  after a lock also went uncounted at every wake-up. Both now report what happened.
- `OSSetStop2Wake` took a margin as long as the shortest sleep, which wrapped the
  sleep's length: the chip woke 1.83 s late. The margin is now held under
  `OS_STOP2_MIN_US`, on both ports.
- A comment of the U3's said that the MSIK was unused. The Makefile did not say that
  an idle task with Stop 2 ignores `SLEEP_SPEED`.

Left open: the U5's idle task enters Stop 2 with USART1 enabled. RM0487 asks the U3 not
to do this, and RM0456 asks the same of the U5. Yet the U5 has run so for days. A fix
would be checked on its board.

**The three kernels.** Their shared FIFO and slot-buffer code is still identical in all
three. Five findings, three of them fixed:

- Under the power-aware kernel, LastRemainingWorkUpdate was shifted at every wrap, and
  brought forward only while a task ran. So were the simulation's time and its zombies
  under DRA and DR_OTE. After two or three wraps with nothing to run, they overflowed
  INT32. Under DRA, the simulation, stuck in the past, could grant a task slack it did
  not have. `TestLongIdle` runs a task with a period of three turns, across seven wraps.
  Before the fix, it stopped on the overflow at `EscapementHardPA.c:693`. Now the timer
  handler brings these times to the present when it hands the processor to the idle task, as
  DM_SLACK already did for LastRemainingWorkUpdate. The simulation consumes its work
  interval by interval. So advancing it more often changes nothing it computes, and
  `differential.py` checks this against the reference of the policies.
- `OSMalloc` rounded its size up within the 16 bits of its parameter. So 65,533 to
  65,535 bytes came to 0, and the block handed out was the one before. It now rounds in
  32 bits.
- Under DM, the soft kernel's test of an optional instance bounded the periodic tasks'
  sum at 2^30, but not the event-driven tasks' terms. Two of those could overflow it.
  The event-driven terms are now bounded as the periodic sum is
  (`TestFirmHeavyEvents`, which takes the sum past that bound).

Two are left open, both inherited from ZottaOS. Under EDF, the server deadline of the
event-driven tasks grows by each workload, without a bound. Two workloads near 2^30,
minutes each, could take it past INT32. Under EDF\*, an event-driven task ready
across a wrap keeps its release time unshifted until its next release. This changes only
a tie between two equal absolute deadlines.

**The flash images and the tools that write and check them.** The second stage, its
CRC, the RP2350's IMAGE_DEF and the four layouts in flash were read, and had no fault.
Seven findings:

- The power-aware check of the STM32U3, added the same day, left the board's long run
  reading the board during the check. The run's reader would have taken the checked
  image for a restart, and loaded its own image over it in the middle of the check. The
  check of cc1a4ac ran with the run stopped by hand, and passed. `BOARD_SOAK_SERVICE=none`
  now stops the run.
- `tools/board_ci.sh` read GitHub's answers through a pipe into jq. The pipe's status
  was jq's, which is 0 on an empty input, and it stood for the request's. So a request
  that failed marked the commit as checked, with the status `error`, instead of being
  tried again. The answer is now kept first.
- `tools/pico_flash.sh` and `pico2_flash.sh` always ended with 0. A write that failed
  left the previous image running, for the next tool to read. They now end with the
  verification's outcome.
- Three comments said that the images run from SRAM, where `FLASH=1` puts them in the
  flash. `board_ci.md` said that a check takes 20 minutes, where the last took 28.

Left open:

- In the RP2040's flash image, libgcc's division stays in the flash. The kernel's queue
  in SRAM calls it through a veneer, the first call through a cold cache.
- `tools/soak.py` loads a Pico image as an SRAM image, whichever it is. It is used by
  hand only.
- `tools/nucleo_flash.sh` writes again when its verification fails for any reason, a
  read error included. At worst that costs one counted writing.

**What checking the fixes found.** The STM32U3 starts its LSE once, at start. The fix to
that start moved the code by a few bytes, and the Renode suite then hung in
`SleepWrapU3`: the chip asleep in Stop 2 for good, LPTIM1 counting, its compare at 0.
The wake-up had fallen on a count of 0, once in 65,536. Renode's model of LPTIM1 refuses
a compare of 0 ("Compare value cannot be 0"). The chip matches it as the counter passes
0 at each reload (RM0487, LPTIMx_ISR, CC1IF, p. 1925). The U5 uses the same driver, and
has entered Stop 2 some 150,000 times an hour on its boards without hanging. The suites
had passed only because of where the wake-ups happened to fall. The platforms of both
STM32 ports now take a fixed copy of the model
(`emulation/renode/Escapement_STM32L0_LpTimer.cs`), as they took one of the timer's. The
driver stays as the boards ran it.

**The mutants on the candidate.** Run whole on c0ff963, at 300 task sets a build:

- Hard: 87.6 % (424 of 484), and 97.0 % of the 437 not marked as equivalent, as before
  the review.
- Soft: 84.0 % (609 of 725), and 96.7 % of the 630 not marked as equivalent. Its one new
  survivor is the bound that the review put after the share for events (`totalWork >=
  0x3FFFFFFF`). It is marked as equivalent, as its two twins are.
- Power-aware: 83.0 % (664 of 800), and 96.2 % of the 690 not marked as equivalent.

One of those marks was wrong, and `tools/mutants.py` said so. DM_SLACK's slack, left
negative once run out, was read on 2026-10-10 as harmless. In fact it overflows its 32
bits after two wraps idle, and `TestLongIdle` kills it. The mark is removed.

Two survivors are new. Both were killed before the review. Both have been hidden since
by the update that the review added to the handler when idle, which brings DRA's
simulation to the present at each pass:

- The pair of the simulation left pending by an interrupt and not completed on entry
  (117). `endinside` caught it. Now the handler's first update completes that pair in
  place of its own.
- The time of the last excess left unshifted at the wraparound (151). Set 116 of
  `pa_drote` caught it.

Each now costs one update of the simulation computed from a time behind, until the next
update: less excess and less slack, a faster speed, never a later end. They stay
recorded as behaviours no test reads.

### Two fixes that were wrong

The endurance test (`SoakPico`, `tools/soak.py`) showed that two of those fixes were
wrong. It did so the same day, once an interrupt and phases of high load had joined it.

The first fix set a slot buffer's status after its slot, rather than before. A reader
could then take the new slot early, while the status still said unread from the slot
before. It could take it again once the writer had marked it unread. On the board, 37
slots were read twice in 79 s, none torn. No order is right for a status kept apart from
the slot. Each slot now carries its number. A reader that takes each slot once compares
that number with the last one it took.

The second fix assumed that an event-driven task, signalled while it suspended itself,
was the task the timer handler had interrupted. The handler then finished its suspension
in its place. But a task of higher priority could have preempted it and signalled it
instead. The context of that higher-priority task was then discarded. The soft kernel
hung under Renode, and the host test segfaulted under deadline-monotonic scheduling.
From 2026-09-25 until #102, interrupts were masked from the enqueue of the
suspending task until it left the ready queue, so the handler never saw such a task.
Since #102, the task only asks, and the handler suspends it. Both defects have a host
test that fails on the code from before (`test/host/README.md`).

### Races and limits closed after the audit

The audit left races open and listed limits of the design, seven in all. They were
closed on 2026-09-25 and 26. The host reached each of them, except strict aliasing,
which is turned off.

The counter can wrap while the timer handler runs, after the handler has found no
overflow. The host reaches that window with a hook (`wrapinside`). The handler then
reads a time from after the wrap, while its arrivals are not yet shifted, and releases
nothing. It serves them once it finds that the overflow flag was raised in the meantime.
It now tests that flag again before it returns. The test fails when that second test is
taken out.

In the power-aware kernel, a task that ended between two interrupts left the next task
at the speed of the task that ended. The flag that told the handler to set the next
task's speed was raised before the task became a zombie. A first interrupt found the
task still running, and cleared the flag. A second interrupt, once the task was a
zombie, took the next task for one that had been running. The handler now reads
`_OSNoSaveContext`, which only the context switch clears. The host takes the timer
interrupt at the kernels' compiler barriers (`endinside`). With a barrier in the old
window, the kernel from before the fix fails that test (`test/host/README.md`).

Under DM_SLACK, a task that ended read the time before its reservation. An interrupt in
between could shift the clock at a wrap. The task was then left with a time from before
the wrap, against a last update from after it. The slack, left for the task that ended
after an idle time, then grew by the 2^30 of the shift at the next arrival. The time is
now read inside the reservation. The host runs a task set in which a task ends at the
last tick before the wrap. It takes the interrupt at each time read and each barrier of
that task's end (`timewrap`). The kernel from before the fix misses a deadline there.

An optional instance can still be ready at its next arrival, never started. The host
reaches that case with tasks that take time: the mandatory instances keep the processor
busy across its period (`firmwait`). The kernel takes the instance out of the ready
queue, as it should, under both algorithms.

An optional instance that has already started at that point is still an overload. The
kernel stops on it (`DEBUG_MODE`), by design. The schedulability test lets an instance
start only if it ends in time. Only a task that runs past its declared WCET can then
bring this case, or work that the test leaves out. Under EDF, the test left out the
event-driven tasks when no share of the processor was declared for them, although each
declared its WCET and workload. An optional instance started, an event delayed it, and
the kernel stopped on that guard at its next arrival (`firmeventwait`). The test now
reserves at least the share that each event-driven task takes: its WCET over its
workload.

The indices of the wait-free queue had 16 bits. An operation can be completed by another
that preempts it. That operation could still move an index it had read, once 65,000
operations during the preemption had brought the index back to the same value. The queue
then lost an item. The host reaches this by running those operations inside the LL of a
dequeue (`test_ipc`). With 32 bits, as the queue between the cores already had, it takes
2^32 operations (2026-09-26). Under Renode, once the code had grown longer, the
preemptions of the FIFO example no longer fell inside the queue's operations. The
example now varies the length of its loop for that reason. Strict aliasing, which GCC
does exploit here, is turned off (below).

### Scale

The execution tests run three or four tasks, and the host test ten. Nothing here shows
how the scheduler behaves with thirty. The kernel clock wraps at 2³⁰, about eighteen
minutes away on hardware. That wrap is crossed on the host, under Renode, and on the UNO
Q's STM32U5 by its endurance test (2026-09-26): four times in its first hour and a
quarter.

### Between the cores

The RP2350 port was audited line by line on 2026-09-29 (above). Its emulated platform
acknowledges its clocks blindly (`emulation.md`). A Pico 2 has run the port since
2026-09-28, with its clocks checked and its outputs timed on a frequency counter
(`architecture.md`).

Between the cores, the models cover the orders of access that the architecture allows.
`tools/check_order.py` checks that the compiled code keeps the order the models need. It
runs in the CI, on every path through the buffers' functions. It reads:

- the variants of the four ports in the matrices of `build.yml` that the suites under
  Renode run (`emulation.md`);
- those the job `riscv` makes for the Hazard3 cores, the kernel's on Xh3edf among them;
- those the job `second-compiler` makes under GCC 14.2, the only ones it reads of the
  STM32U3's DRA, DR_OTE and DM_SLACK.

Among the builds it does not read are those with `TRACE=1` or `FLASH=1`, the
NUCLEO-U575ZI-Q's, and the STM32U3's at 48, 24 or 12 MHz or with `SLEEP_SPEED=0`. The
check covers:

- the Pico and the Pico 2;
- the STM32U5, since its port (2026-09-25);
- the STM32U3, since its port (2026-10-06);
- the Hazard3 cores of the Pico 2, since 2026-11-07 (#78).

`tools/check_order_mutants.sh` shows the check failing without any one of the barriers.
The two buffers' source has had nine of them since 2026-09-25, when the status of a
buffer came to be set after its slot is handed over. The models leave that status out.

The queue between the cores had no such check until 2026-09-30. Only its source and its
model named its seven barriers. The check now follows the queue through its LL and SC,
which are calls. Each barrier removed from the source is caught by the pair of accesses
it stands between. An independent review found two holes in the check the same day, and
both were closed:

- A path went on past a return that GCC writes as `ldmia.w sp!, {..., pc}`. The check
  took that return for an ordinary load.
- The pairs let the E5 of the next round stand for the E10 that must follow the LL of
  the place. A queue without E10, or with E10 before the LL, therefore passed.

Changes to the algorithm that keep its order, such as a test turned around at E11, are
not for the check to find.

The check cannot see a reordering by the processor that the architecture does not allow:
that is the models' premise. Nor can it see the code that the compiler might emit for
another version or optimisation level, until it runs there. Without the barriers' memory
clobber, GCC 16.2 happened to keep the same order at -O2 (2026-09-25). The clobber is a
guarantee, not a fix to an observed fault.

### Between the cores, on a processor that reorders

The Pico 2 keeps its accesses in order: `LitmusPico2.c` found none reordered. On the
board, then, the queue between the cores shows that it runs, not that its seven barriers
are needed.

`test/litmus` (2026-10-04) compiles `Escapement_CoreQueue.c` unchanged for an Apple M3
Pro. Its LL and SC become LDXR and STXR, and its DMB a `DMB ISH`. That processor does
use the freedom that Armv8-M gives Normal memory. Two threads first run the three
classic litmus tests. Then each thread enqueues its own numbered items, and dequeues in
turns. Throughout, a check covers each item's contents and each producer's order. At the
end, it checks that every item was dequeued once. Each mutant then leaves one barrier
out of the processor, while keeping it in the compiler.

| Run, 2026-10-04 | Result |
|---|---|
| SB, MP, LB without a DMB, 19,999,744 instances each | 12,233,728 SB and 26,428 MP reordered; LB never |
| The same with a DMB | none |
| The queue, two places, its seven barriers, 4 runs of 1 to 20 million items each way | 0 errors |
| Without the barrier after E9 | caught in 5 runs of 5: an enqueuer's items out of order |
| Without the barrier after D9 | caught in 1 run of 5, with four pairs of threads running |
| Without the one after E5, E15, D5, D6 or D15 | caught in none of 2 runs each |

Two barriers are now shown to be needed on a real processor, not only in the model. The
five that the bench does not catch are no less needed. For each one, `fifo_mp.py` finds
a run that the architecture allows and that fails without it. This processor does not
happen to take that run. The bench stands for a processor that reorders, not for a
Cortex-M. No Cortex-M is known to reorder as far.

The kernel's 3-slot buffer was run on the same bench the same day
(`test/litmus/slots.c`). `EscapementHard.c` is compiled as it stands, through the host
port of `test/host` built with `HOST_LITMUS`. Its barriers become a `DMB ISH`, and its
LL and SC an LDXRB and an STXRB. A writer writes items of 16 bytes, each with a number
and a check word. A reader copies the latest item out. A slot written while it is read,
or named before it is filled, comes out torn or short. The numbers read must never go
backwards.

| Run, 2026-10-04 | Result |
|---|---|
| The buffer, its five barriers, 4 runs of 5 to 20 million items | 0 errors, some 64 million reads in 5 s |
| Without the barrier before `Latest` is written | caught in 5 runs of 5: a slot read short |
| Without the one before the reader's LL of `Reading` | caught in 5 runs of 5: a torn slot |
| Without the one after `Latest`, the one before `Status`, or the one before `Reading = 3` | caught in none of 5 runs each |

The two caught are the two for which the model gives the plainest reason: the slot must
be filled before it is named, and the reader's request must be seen before it reads the
slot.

The 4-slot buffer was run on the bench next (`slots.c -4`). It has no LL or SC: each
side writes only words of its own.

| Run, 2026-10-04 | Result |
|---|---|
| The buffer, its five barriers, 4 runs of 5 to 20 million items | 0 errors, some 56 million reads in 4 s |
| Without the barrier before the writer names its slot in `Index` | caught in 5 runs of 5: a slot read short |
| Without the one before it names the pair in `Latest` | caught in 5 runs of 5: a slot read short |
| Without the one before the reader takes the slot from `Index` | caught in 5 runs of 5: a slot read short |
| Without the one before `Status`, or the one before the reader names its pair in `Reading` | caught in none of 5 runs each |

Of the three structures, the 4-slot buffer shows the most of its barriers needed on this
processor: three of five. The 3-slot buffer shows two of five, and the queue two of
seven. The barrier before `Status`, common to both buffers, is never caught. It matters
only for the first item, and the bench reads that item among millions.

The first version of the bench had a fault of its own. In place of the barrier it left
out, it counted the passes with an atomic add. That exclusive access, between an LDXR
and its STXR, cleared the reservation. Every SC then failed, and the mutant without the
barrier after E9 looped for ten minutes. The bench looked as if it had found a livelock
in the queue. Its mutants now add no access to memory, and a watchdog stops a thread
that makes no progress for 10 s.

### Store order on one core

The same holds on one core, for the stores a task makes that the timer interrupt may
find half done. The processor keeps their order. The compiler need not, and did not.

Besides `OSEndTask` (above), the soft kernel's `ScheduleNextTask` promotes an optional
instance in three stages. It marks the instance `STATE_ACTIVATE`, moves it to the head
of the ready queue in three steps, and sets it `STATE_INIT`. The interrupt completes a
promotion that it finds marked. GCC saw the mark overwritten and dropped it, on the
Cortex-M0+, the M33 and the M4 alike. A promotion interrupted there left the task both
at the head of the queue and in the list of optional instances. No test had shown it.

Compiler barriers now order these stores. They also order those of the two drops in the
same function, and the clearing of `SetActiveTaskRemainingTime` in the power-aware
kernel (a flag since removed, above). `tools/check_order.py` checks the compiled order
of each one on every path, on every build of the Pico, the Pico 2 and the F4
(2026-09-25). The F4 port was removed on 2026-09-26, and the STM32U5's builds are
checked in its place. Run on the kernels of the day before, the check reports exactly
the faults found by hand: `OSEndTask` on the M33 and the M4, and the promotion on all
three. The mutants script shows each rule failing on a source whose order is turned
around. An audit of the ports found no other such sequence, apart from one latent in the
UART, which is now ordered as well.

An independent review of the kernels found one more on 2026-09-30, in the power-aware
kernel under DRA and DR_OTE. A task that ends makes two compare-and-stores. They keep
their operands, and the step they reached, in static variables, so that the timer
interrupt can complete a pair that the task left half done. GCC kept the step in a
register, and wrote only its last value: the disassembly held no store of step 0 or 1.
An interrupt between the two stores found no pair pending. The simulation of DRA
then fell behind, and chose too low a speed. The variables are now volatile, and a
compiler barrier follows each store. The step is now set to the one after the step done,
instead of moving up by one from what it holds. Moving up by one had taken the step past
its end when a task resumed after the interrupt had completed its pair. The host test
takes an interrupt at each of those barriers.

The same review found that the soft kernel, under EDF, admitted an optional instance
that could not end in time. With an event-driven task whose server deadline lay far
ahead, `IsTaskSchedulable` subtracted the events' term from the work that the instance
and the mandatory instances need. Events due later, though, take nothing from that work.
The instance started, was still in the ready queue at its next arrival, and was inserted
again: the queue looped. The host test `firmdiscount` reproduces it, and fails on the
code from before.

### What else -O2 could take

What else -O2 could take was checked the same day. The host tests pass at -O2 under the
whole of UndefinedBehaviorSanitizer, with Clang on the Mac. The CI now does the same
with GCC. Every inline assembly statement that must keep its place among memory accesses
now declares it: `CLREX`, the `WFI` of the idle task, the `SEV` and `WFE` of the launch
of core 1. The 88 images of every build came out byte for byte the same, so these
declarations too are a guarantee rather than a fix.

The board machine ran `tools/check_order.py` on what its own GCC 16.2 built, while the
CI's compiler was 14.2. Since 2026-09-26, the CI builds with 16.2, and also checks the
order under 14.2. The job `second-compiler` lists the variants; `WCET=1`, `LIVE=4` and
four more builds of the power-aware kernel joined them with #237. The bench is now an
Arduino UNO Q with no GCC 16. It runs the CI's images.

The code breaks the strict-aliasing rule, and GCC uses that rule. Built with
`-fno-strict-aliasing`, all 88 images change. Among them are functions of the kernels,
which access the same memory as `TCB`, `ETCB` and the port's `MinimalTCB`. The one
difference read, in `OSEndTask`, is a value reused instead of read again. It is correct
either way. No fault has been traced to aliasing. Every firmware is now built with
`-fno-strict-aliasing` anyway. This insures against what another version of GCC could
draw from the rule that the code breaks. On the board, that cost 68 bytes. Over two runs
of each, the mean round went from 3.4 to 3.5 µs, and the worst from 11 to 12 µs.

Built with `-Wextra -Wnull-dereference -Warray-bounds=2`, no variant gave any of the
warnings that the optimiser computes. A comparison of signedness, though, led to the
timer events of the STM32 port. On its 32-bit timers, the counter and the comparator
were read through pointers that were not volatile. GCC could therefore reuse the counter
read in the loop, and the comparator just written. It could then take an event whose
time had passed for one to come, 71 minutes later. GCC 16.2 happened to read them again.
The eleven accesses are now volatile, as those of the 16-bit path already were.

### The differential test's self-test at the STM32U3's operating points

`tools/differential.py --self-test` checked faulty traces of the hard, the soft and the
power-aware kernel. Every power-aware trace it read, of `pa_edf` and `pa_dra`, was at
the RP2040's operating points, speeds 0, 1 and 2. Since #142, six builds run at the
STM32U3's two points, 128/256 and 256/256, and no self-test read a trace at those.

On 2026-12-05 it began to read the kernel's traces of one task set at those points,
which must pass. `pa_edf_u3`, `pa_dm_u3`, `pa_edfstar_u3`, `pa_drote_u3` and
`pa_dmslack_u3` print the same trace; `pa_dra_u3` prints another. Six faulty traces
must fail, each for its own reason, checked by its message:

- the trace of `pa_edf_u3` read at the RP2040's points;
- a speed of 2, which the STM32U3 does not have, given to a task;
- the same speed given to the idle task;
- a task run faster than OTE needs;
- a task run slower than OTE allows;
- a task run slower than DRA allows.

The traces that pass hold only if both the check and `tools/speed_reference.py` take
the STM32U3's points. Each of two faults made by hand fails them: the RP2040's points
given to every build, and 102/256 in place of 128/256.

Two faults were found, both on a speed the build does not have. No test had given the
check such a speed: the kernels never print one, and the self-test's power-aware
traces had speeds 0, 1 and 2 only. Each case was added first, and seen to fail.

- Given to a task, the speed stopped the check on a `KeyError`, not on its own
  failure. `tools/differential.py` then stopped with a Python traceback, without naming
  the task set.
- Given to the idle task, the speed passed without a word: the check reads the rate
  of a task's segment only, and `tools/speed_reference.py` skips the idle task.

The check now names the speed and the build, on every segment of a power-aware build,
the idle task's included. The self-test caught 28 faulty traces, 22 before.

### The speed field of the hard and the soft kernel's traces

On 2026-12-05 the differential test began to check the speed field of the hard and the
soft kernel's builds. They run at one speed. The host test prints a task's as 0
(`Speed()` in `test/host/test_scheduler.c`), and writes 0 in each line of the idle task,
on every build. The check read no speed on those builds: a segment at speed 2 passed.
Two faulty traces now must fail, a speed of 2 on a task of `hard_edf` and a speed of 1
on the idle task of `soft_edf`; each was seen to pass first. The fault would be the host
test's, not a kernel's: no kernel prints this field. The self-test's own trace of
`hard_edf`, written by hand, had its task at speed 2, where the build prints 0. It now
has 0, as the kernel's trace. The self-test caught 30 faulty traces; with the two of
the order of releases made at one instant, which the model of Xh3edf brought on
2026-12-17 (`self_test()` in `tools/differential.py`), it catches 32.

### Every small task set (#19)

`tools/differential.py` draws its task sets at random, 300 a build. On 2026-10-10 that
missed two faults, which sets drawn beyond the 300 caught (`KEPT`): EDF*'s release times
left unshifted in the ready queue at the wraparound, which broke a tie between equal
deadlines the wrong way (set 1200 of `pa_dra`); and a periodic release and a signal of
the same instant (set 19989). Ties and instants that coincide are what a draw rarely
makes, and what an enumeration of small sets covers.

The second fault was the reference's, not the kernel's. Since #116 (2026-12-03), each
release brings DRA's simulation up to date before it sets the server's deadline, in the
kernel and in the reference, and the order of the releases of one pass no longer counts:
on 2026-12-10 the reference made to serve them in one pass again still passed the whole
of `differential.py`, set 19989 included. The fault of the kernel it stands for is
#116's: the simulation brought up to date after the server's deadline moves, at a
signal, which loses the server's excess.

Both faults show on two tasks, as cut down on 2026-12-10. Set 1200, cut down while the
first fault still failed it, kept five tasks. Set 148 of seed 1 of `pa_dra`, the first
of the 300 random sets to catch #116's fault, kept a periodic task of period 487 and an
event-driven one. Grids of a periodic and an event-driven task then found each on short
periods: `P(6,9,9,6)` and `E(1,4,[5])`, the wraparound at the first tick, for the first;
`P(5,10,10,5)` and `E(1,2,[14])` for the second. `tools/exhaustive.py` runs every pair
within the bounds below. On 2026-12-10, with periods up to 8 they caught neither fault,
up to 9 the first, and up to 10 both, under DRA and DR_OTE alike:

- a periodic task of period 2 to 10, deadline 1 to its period, WCET 1 to its deadline,
  each instance taking its WCET;
- an event-driven task of workload 2 to 4, taking 1, signalled once, from 0 to twice the
  period less one;
- the pair schedulable by density;
- each run from 0, and across the wraparound at each periodic release after 0 up to the
  signal, the tick before it, the tick after, at the first tick, and at the signal.

That makes 24,304 sets a build, each checked by `differential.check()`, the speeds
included. On 2026-12-10, on home, an Apple M1 of 8 cores, the 13 builds of
`differential.py` that schedule by EDF or EDF* (`--all`) held every trace, in
18 min 38 s. The CI runs `pa_edfstar`, `pa_dra` and `pa_drote`: 4 min 18 s on home with
8 workers, `pa_dra` alone 1 min 48 s with 4. Then `--mutants` puts each fault back in a
copy of the kernel, and the sets must fail it under DRA and under DR_OTE, the set that
fails it holding on the kernel as it is: each is caught, in 1 min 47 s on home, the
builds included. #116's fault is put back on the path of a signal only: the release from
the arrival queue served late, the other path #116 fixed, takes a second signal, which
the bounds leave out.

What the bounds leave out: more than two tasks, more than one signal, a task that takes
less than its WCET, the deadline-monotonic builds and the soft kernel's (m,k)-firm
tasks. `differential.py` keeps drawing those.

### Task sets a fuzzer draws (#184)

`differential.py` draws its sets at random, and `exhaustive.py` walks every small one.
Neither goes towards the code the kernel has not run yet. AFL++ does: it keeps an input
that reaches a branch no input reached before it, and changes those it keeps.

The host test's mode `fuzz` makes a task set of any bytes, drawn within the same
bounds as `differential.py`'s:

- one to six periodic tasks;
- up to two event-driven ones;
- half the sets started short of the 2^30 wraparound.

It takes tasks off the end until the set passes the test of its algorithm, density
under EDF, response times under DM. It then runs the set, and aborts if:

- the run stopped short of its end;
- an instance of a periodic task ended past its deadline, counted from the start of
  the run or from the deadline the kernel gave it, across the wraparound too;
- a check of the host test failed on the way, such as those of the ready queue, which
  exit, or those `main` makes at its end, which return 1;
- a count the host test keeps as the run goes on reads more than 0: a queue that does
  not end, a deadline of the simulation queue of DRA and DR_OTE out of reach, a speed
  that is no operating point.

AFL++ takes the abort as a crash, and the kernel stopped in its loop as a hang. It runs
each input in a process of its own, since the kernel's state is in globals that
nothing resets.

`tools/fuzz.py` then runs the inputs AFL++ kept again, on the host test's build, and
puts each trace through `differential.check()`: who runs, when the processor idles, the
work each instance receives, the speeds, and the deadlines of the event-driven tasks,
which the mode itself does not check.

The mode was seen to fail before it was trusted, on home, an Apple M1, on 2026-12-11.
With the test of the algorithm turned off, and each instance taking half its deadline,
it caught 27 of 40 random inputs on `hard_edf` and 25 of 40 on `pa_dra`, as an abort or
a hang. AFL++ saved its first crash after 2.6 s, 140 instances having ended past their
deadline. An `exit(1)` put into the run became an abort.

The first review of the mode, the same day, found three of its checks unable to fail,
and a fourth that AFL++ could not see:

- instances started late and deadlines out of reach are counted only where the host
  test elects tasks one by one, which a trace does not;
- ends past the deadline the kernel gave were counted only for a task marked so, and
  the mode marked none;
- the checks of the ready queue exit with 1, which AFL++ does not count as a crash.

The checks of the first point left the mode: `tools/fuzz.py` checks each instance
against its deadline, across the wraparound too. The mode now marks its periodic tasks,
and makes an exit an abort.

On home, an Apple M1, on 2026-12-11, one AFL++ alone ran some 19 inputs a second with
AddressSanitizer, 52 ms an input, of which the run itself took 14 ms; without it, 932.
Four at once with it ran 11.6 a second each. `tools/fuzz.sh` therefore builds under
UndefinedBehaviorSanitizer alone, and the replay runs under AddressSanitizer. The
replay also runs each crash and hang again on the binary AFL++ ran, whose
UndefinedBehaviorSanitizer is whole where the host test's build has it in part.

On 2026-12-11, on home, eight builds ran 10 min each at once, one to a core:

| | runs | inputs kept | edges reached |
|---|---|---|---|
| `hard_edf` | 270,980 | 217 | 392 |
| `hard_dm` | 272,819 | 193 | 401 |
| `soft_edf` | 274,956 | 224 | 416 |
| `soft_dm` | 278,681 | 187 | 427 |
| `pa_edf` | 268,092 | 234 | 443 |
| `pa_dra` | 254,159 | 350 | 496 |
| `pa_drote` | 261,778 | 314 | 507 |
| `pa_dmslack` | 263,268 | 257 | 478 |

The edges are AFL++'s, over the whole binary, the host test's own code included. No
run crashed or hung. The 1,976 inputs kept held every check of `differential.py`,
replayed in 2 min 31 s with the analysis of #186. An earlier run the same day, before
the second review added the counts of the run to the mode, kept 1,948. One of them
failed on `hard_edf`: four tasks of 3 every 12, which load the processor fully. The
kernel kept every deadline, each task responding in 12. The fault was in the reference:
`tools/response_times.py` gave no busy period at a load of 1, so no bound, and
`differential.py` failed the trace as past it. EDF schedules such a set, and its busy
period ends. The analysis was corrected (#186), and its self-test holds the set. Of
the 6,300 sets `differential.py` drew by default, 300 a build, none loaded the processor
to exactly 1; none of the 300 of `xh3_model`, drawn since 2026-12-17, does either.

The sets leave out (m,k)-firm tasks, the overruns, and the timer interrupt taken at the
kernel's barriers. `differential.py` still draws all three.

The mode runs an input through `LLVMFuzzerTestOneInput` since 2026-12-27, libFuzzer's
entry. It aborts at a second input in one process, the kernel's state being that of the
first. So the drivers that call it again and again in one process do not do as they are,
libFuzzer's nor AFL++'s own; the latter needs `AFL_FUZZER_LOOPCOUNT=1`. `tools/fuzz.sh`
uses neither: it starts the mode anew for each input.

**Why it is not in the CI.** A minute a build at each pull request was drafted, then
measured first, on 2026-12-27, on home. AFL++ had a minute each time, 65 s for the first
line below, from its four seeds, at low priority, the runs of the table two at a time:
110 to 180 runs a second, against some 450 on 2026-12-11.

Each of the two faults of `exhaustive.py --mutants` was put back in the power-aware
kernel. The runs of `fuzz.sh`, their inputs replayed by `fuzz.py`, were set against the
300 sets a build `differential.py` draws, with those it keeps:

| fault | build | `fuzz.sh`, then `fuzz.py` | `differential.py` |
|---|---|---|---|
| EDF*'s release times at the wraparound | `pa_dra` | missed, 10,939 runs | caught, by a set it keeps |
| the same | `pa_drote` | missed, 8,722 runs | missed |
| DRA's excess lost at a signal (#116) | `pa_dra` | caught by `fuzz.py`, 6,751 runs | caught |
| the same | `pa_drote` | missed, 9,758 runs | caught |

`exhaustive.py --mutants`, in the CI, catches both on both builds.

On `hard_edf`, 300 inputs drawn at random reach 384 edges, 10,598 reach 385, and AFL++
392 in as many runs, the count its 10 min reached on 2026-12-11. The lines and the
branches of `EscapementHard.c` run are the same for the 300 and for AFL++'s: 53.97 % and
35.59 %.

Of the three `differential.py` caught, two were by its 300 sets, and one by a set kept
for that very fault. `exhaustive.py`'s bounds were set on both. So the table does not
say which finds an unknown fault better. It says that a minute of AFL++ missed three
known ones of four. One trial each, but the first line, tried twice: a longer run may
find more.

A minute from the same four seeds, at each pull request, would keep nothing from one run
to the next. A failure drawn at random could also hold a pull request that has nothing
to do with it. The fuzzer stays a tool to run by hand. The overruns, the (m,k)-firm
tasks and the barriers, once in the mode, would be a reason to measure again.

## The mutant campaigns, by date

### 2026-10-04 and 05: the first run

The first run, on 2026-10-04, killed these shares of the mutants that compiled:

- hard kernel: 355 of 484, 73.3 %;
- soft kernel: 487 of 718, 67.8 %;
- power-aware kernel: 536 of 798, 67.2 %.

The survivors of the hard kernel were read one by one. They fell in five kinds:

| Kind | Hard | What they were |
|---|---:|---|
| Equivalent: nothing a run can see changes | ~20 | ties broken the other way, a field set to the 0 it already held, a bound moved where no value reaches it |
| The target's only | ~30 | interrupts masked, compiler and memory barriers, the timer started, PendSV pended: the host's port does nothing there, and `check_order.py`, Renode and the boards are what read them |
| Hidden by the host | ~30 | every field a creation sets: the host's `OSMalloc` handed out zeroed blocks, where the target's SRAM holds what the last image left, so a field left unset read 0 and passed |
| The helpers of the wait-free queue | 7 | an operation finding its work done, which two nested interrupts reach: `test/model/fifo.py` explores them |
| Behaviour no test read | ~30 | below |

The last kind was the work. Beyond tests to write, it found three things:

- The host test's blocks are now filled with 0xA5, since SRAM is not zeros. No field
  that the kernels set turned out forgotten, but leaving one out now fails.
- `RunAcross` is the loop that jumps the host's clock from event to event. It ran a task
  whose period is past 2^30 a whole turn late, and no test had such a task. It is fixed,
  and `longperiod` tests it (`test/host/README.md`).
- No build compiled the variant of `EnqueueRescheduleQueue` for a port without
  `NonMaskableSoftwareTimer`: the three ports and the host defined it. The variant was
  ZottaOS's. It was removed on 2026-10-05, and the 97 images of the examples stayed the
  same byte for byte.

Tests were added for the rest:

- the edges of what a creation accepts (`createbounds`);
- a period past 2^30, run over three wraps (`longperiod`);
- two events signalled at once (`twosignals`);
- an event-driven task started at its signal, and spaced by its workload from the
  arrival queue (`eventspacing`);
- the edges of the slot buffers;
- the harness, which checks that a task that ends leaves its context unsaved and asks
  for a switch, as the timer handler must; the host's port only counts these requests.

`tools/differential.py` now also draws event-driven tasks: a workload apart under DM,
and a total bandwidth server under EDF. It also draws (m,k)-firm sets that overload
unless optional instances are dropped. Each task takes its WCET, so an optional instance
wrongly admitted misses its deadline.

Run again on the survivors, the scores rose:

- hard kernel: 79.5 % (385 of 484);
- soft kernel: 74.2 % (533 of 718);
- power-aware kernel: 71.8 % (573 of 798).

### 2026-10-05 and 06: the speeds held to a reference

A quarter of the power-aware kernel's survivors were in the choice of speed
(`GetProcessorSpeed`, DRA's simulation, DM_SLACK's slack). A mutant that picks a faster
speed than it needs keeps every deadline. Nothing held the policies to the speeds that
their specification gives.

Since 2026-10-05, `tools/speed_reference.py` does. It computes the speed of each
dispatch from chapter 6 of the ZottaOS manual. It was written before the kernel's code
was read. `tools/differential.py` fails a speed other than the reference's.

Run against the kernel, the reference first disagreed on most builds. Each disagreement
was read in the kernel before anything was changed. Three were the reference's own
mistakes:

- the releases past the end of the run, which the kernel knows;
- the work received, which the kernel keeps in whole ticks, as the manual's figure does
  in integers;
- when an end decides, before the release at the same instant.

The rest were the kernel departing from the manual. Each went towards a faster speed,
and none towards a missed deadline:

- The kernel set the speed only when the task to run changed, where the manual does it
  at every timer interrupt. A release that did not preempt thus reclaimed nothing.
- DM_SLACK took its slack only for an instance that was not alone, where DR_OTE takes
  the slower of its two speeds.

Both were ZottaOS's. Both were corrected the same day, and the reference agreed again.
Two departures stay, recorded in the reference. Its EDF* breaks ties the other way from
the paper, as its header says. DM_SLACK keeps one slack, the last left, where the manual
keeps one per task.

The reference agreed with the kernel on 1,000 task sets of each of the five builds,
before and after the corrections, on the Mac and in the CI's image before. Of the 171
mutants of the code that chose a speed before the corrections:

- 100 were killed without the reference;
- 109 with it;
- 112 at the CI's 300 task sets a build (`tools/mutants.py --sets`).

After the corrections, 104 of the 164 mutants of the same code were killed. The
survivors left were mostly of two kinds. Some were code of the event-driven tasks under
DRA, which the reference then left out, since the manual does not say where they stand
in its simulation. The others were comparisons whose edge gives the same speed.

Since the same evening, the reference also takes in event-driven tasks under OTE and
DM_SLACK: their next release bounds the stretch. Under DM_SLACK, it takes in the slack
that an event-driven instance leaves too. Of the 17 mutants of the code that bounds the
stretch, the 6 left are such comparisons.

Two of DM_SLACK's survivors were first recorded as behaviours no test reads. Read again
on 2026-10-06, neither is:

- Leaving out the `CompilerBarrier()` before the SC that hands a slack over changed
  nothing that GCC emitted for the RP2040, then the only target that built DM_SLACK:
  `DMSlackCalculateSlack` disassembled the same with and without it. Since #136
  (2026-12-03), the three stores are made in `DMSlackTemporaries`, and the STM32U3 has
  built DM_SLACK since 2026-10-11. Read again on 2026-12-04 on both targets, with the
  GCC 16.2 of a Mac, not the CI's 14.2: without the barrier, one move between registers
  changes place, before the call to `DMSlackTemporaries`. GCC does not inline that call,
  so the three stores stay before the SC. The barrier stays as a guard against a
  compiler that would inline the call and sink the stores past the SC. Read again under
  GCC 14.2: "2026-12-05: the barriers under the CI's GCC 14.2".
- A task given its own slack back (`>=` for `>` on the priorities) never meets one. A
  task keeps every deadline when it runs its remaining WCET at the fastest speed from
  any point. Its end, plus the slack it leaves, is then at most its deadline. The slack
  runs out with the time elapsed, and is gone by the task's next release, at least a
  deadline after the one before.

On 2026-10-06, the reference took in the event-driven tasks under DRA and DR_OTE, where
the manual is silent. It took them as the kernel has them:

- an instance in the simulation, by the server's deadline;
- the server's share of the time it has nothing pending, taken as excess.

The excess is counted and rounded at each update of the simulation, at the instants the
kernel makes them.

With the instances in the simulation but no excess yet, the reference disagreed, the
kernel always slower. Before the excess was added to the reference, 10,000 task sets
under the two builds, checked for deadlines only, missed none. With the excess, DRA
agreed on 3,300 sets.

DR_OTE disagreed once more, the kernel faster. An event-driven task that might be
released at once sent it to the fastest speed, with DRA's time left out. Only OTE should
have lost its time, as DM_SLACK has it since 80cc6dc. Corrected with the user's
agreement, DR_OTE agreed on 3,000 sets. A kernel made to count no excess fails its first
task sets under both builds.

### 2026-10-06: the survivors read, and the wraparound

On 2026-10-06 the mutants were run whole, at the 300 task sets a build that the CI runs,
rather than 100. The soft kernel scored 74.2 % again (533 of 718), and the hard one 79.5
% (385 of 484).

The hard kernel's score had first been written 80.4 % (389 of 484), and the run of
2026-10-06 seemed to lose four mutants. Its survivors were run again at f7622b7, the
source of that day. They gave 30 killed, not 34, and left the same 99 survivors as the
run of 2026-10-06. The 389 was miscounted, and nothing was lost. Under the hard kernel's
builds, 300 task sets cannot kill fewer mutants than 100: the first 100 are the same
sets, drawn from the same seed.

The power-aware kernel was run whole the same evening, at 300 task sets: 76.9 % (610 of
793), up from 71.8 %. Of the mutants that both runs hold, 85 survived on 2026-10-04 and
are killed now. The tests and the speed reference added since, and the larger runs,
killed them together; the runs do not tell which did. 12 of the 85 are in
`DRASimUpdateElapseTime`, the excess of the event-driven tasks that the reference took
in that day. The 183 left are mostly in the timer's handler (28), the choice of speed
(21) and the initialisation of the slot buffers (15).

The 21 in the choice of speed, `GetProcessorSpeed`, were read one by one that evening.
None is a behaviour left unchecked:

- One is the task given its own slack back, read above.
- Fourteen move the edge of a comparison where both sides give the same speed: a bound
  set to the value it is compared with, or a time left equal to the work. Only the
  fastest speed does that work in that time, at the operating points of the RP2040 and
  the host, 24 and 102 in 256ths.
- Two read DRA's excess with the opposite sign. `DRASimUpdateElapseTime`, called before
  each choice, has already spent it. A build made to trap on a non-zero excess there ran
  4,000 task sets under DRA and DR_OTE, and the host test, without trapping.
- Two give DM_SLACK a slack of 0 or 1 tick, which the fastest speed absorbs at those
  points.
- One starts the slack's bound at 1 rather than 0, which is the same again.
- The last runs a task with no work left on record at the slowest speed. That task ends
  at the instant it is dispatched, and no trace shows it run.

The same evening, the random task sets were taken across the wraparound. The host test's
trace now starts at any phase of the counter. Half the sets of `tools/differential.py`
now start just short of 2^30. The trace still counts time from the start, so every check
and the speed reference read the traces unchanged. Until then, every set had run within
its first 6,000 ticks, far from the wraparound. Only the hand-written tests `timewrap`,
`firmwrap` and `longperiod` reached it. The hard kernels held. The others did not, in
three ways:

- **OTE lost its time before each wraparound.** The power-aware kernel read the next
  arrival from its low part alone. An arrival past 2^30 then seemed past, and the last
  instance before each wraparound ran at the fastest speed. That was faster than needed,
  with no deadline at risk. `GetNextArrival` now counts the wraparound in.
- **A task that ended at the very tick of the wraparound read a time 2^30 short.** The
  counter had wrapped, but the timer's handler had not yet shifted the kernel's times.
  DM_SLACK credited the slack that the task left with 2^30, and the handler then took
  that from the work of the next task. The soft kernel saw every deadline 2^30 ahead. It
  admitted an optional instance that could not end in time, and the host test's
  scheduler never returned. Slowed down on 2^30 of slack, tasks of lower priority could
  miss their deadlines. The window is the few cycles between the counter's wrap and the
  handler, every eighteen minutes on the RP2040. A time read by a task is now taken past
  2^30 when it lies half the range of the counter before the last time the kernel set
  (`GetTaskTime`, in both kernels). `timewrap` and `firmwrapend` end a task at that
  tick, and the second fails without the correction.
- **The reference was wrong twice, and the kernel right.** First, the handler zeroes the
  server's deadline, and the time the excess was counted to, when it shifts them below
  zero. This loses the excess counted before the wraparound, as the kernel's comment
  says. Second, a task whose WCET the simulation has used up, dispatched again at the
  wraparound, gets no time from DRA, as the comment of `GetDRASlackTime` says. The
  reference now takes both in.

Both corrections of the kernels were made with the user's agreement.

Run again across the wraparound:

- the power-aware kernel's mutants scored 77.5 % (621 of 801);
- the hard kernel's survivors lost 3 more, in the code that shifts its times (388 of
  484, 80.2 %);
- the soft kernel's survivors lost 4 of the 179 found again, all in the code that
  carries the arrivals of its mandatory instances past the wraparound.

Since then, a mutant that was read and shown equivalent is marked as such in
`test/host/equivalent-mutants.jsonl`, with its reason. A mutant marked as equivalent is
found by what it changes, as `--survivors` finds survivors. The marked mutant still
runs. If one marked as equivalent is killed, it is reported, since the mark is then
wrong. The score is given twice: of all the valid mutants, and of those not marked as
equivalent. The power-aware kernel's 26 read that evening are the 21 of the choice of
speed and 5 of DM_SLACK's slack. They give 80.1 % of the 775 others. No mutant is marked
as equivalent that has not been read, and none for being hard to kill. The two mutants
of the excess changed a term that is always 0 there. That term was then taken out of
`GetProcessorSpeed`, with the user's agreement, and its mutants with it: 24 remain
marked as equivalent.

The hard kernel's 96 survivors were read the same evening. Each was settled, where it
could be, by a build of the mutant, a model given the fault, or a crafted task set:

- 47 change nothing that the kernel promises: stores to zeroed sentinels, or stores
  overwritten before any read; ties that the algorithm leaves open; compiler barriers
  whose ARM code is the same without them; assertions of DEBUG_MODE. 46 of them are
  marked as equivalent, giving 88.6 % of the 438 others, from 80.2 % of all. One was
  left out: the mutant that shifts all the deadline-monotonic priorities by one. Its
  argument near 255 tasks is not tight enough.
- 5 more the host cannot see, and `tools/check_order.py` kills them on the ARM builds.
- The 44 left are behaviours no test reads. 17 of them are visible only on a board,
  where any example would catch most (the timer never started, the idle task left
  masked).

Of these 44, those that the host can reach, ranked by what they would cost:

- an event-driven task elected while still a zombie, its context then discarded;
- queue indices taken from leftover SRAM, which the host's uniform fill of 0xA5 hides;
- an event released late across the wraparound;
- the 3-slot writer taking the slot being read;
- a signal dropped until the next interrupt.

The reading also found a fault of the host test, not of the kernel. A deadline armed
past the wraparound made `HostTicksToNextEvent` skip the interrupt of the wrap. The
random task sets, whose signals are far apart, never met it.

Tests were then written for the survivors that the host can reach. Each kill was checked
by running the mutant again:

- A task that the kernel elects is never a zombie, except while it ends (212).
- The host's port asks for what a board needs at start: the timer initialised, then
  started with interrupts masked; the handler, only once it is; the start asking for a
  context switch and unmasking; the idle task sleeping; the comparator's flag raised at
  the deadline armed. Eighteen mutants seen only on a board die so (12 to 19, 89, 222,
  241 to 248).
- Memory from OSMalloc is filled with a small count in each word, rather than one byte.
  Under that fill, two forgotten indices no longer read equal, and a forgotten size no
  longer reads huge (338, 340, 348, 370). It hid two others: a forgotten narrow field
  read the 0 of a small count's upper bytes as if set (46, 385). No fill sees all. The
  IPC tests run under both, and 0xA5 stays the default.
- Queues of 2 to 4 nodes are taken across the wrap of their indices from 12 phases (250
  to 254, 330, 331), and a slot of one byte is read by reference (460).

Two mutants of the 3-slot buffer's table, 413 and 416, have the writer take the slot
being read. They still survive a reference held from every state. The models and the
litmus tests catch them; `mutants.py` does not.

Since the same night, `tools/differential.py` also draws an event-driven task signalled
at the edges: a signal just before the wraparound and a second within its workload, a
signal at the very tick of the wrap, or one at time 0. Its first run failed on most
builds. Read with the trace, no failure was the kernel's:

- Its model gave the server's deadlines in the order of the signals. The kernel gives
  them in the order of the releases: a signal before its task's last deadline is
  released at that deadline, after later signals of other tasks.
- It counted signals that the kernel coalesces: one kept pending per event, the rest
  dropped (TestSignals). Sets that may coalesce are now left out.
- A ninth task, past the host's eight, was dropped unseen. The host now refuses it
  aloud.

2,000 sets a build agree.

### 2026-10-07: 9d9157c, and the test of optional instances

Run whole on 9d9157c, at 300 task sets a build, the mutants scored:

- hard kernel: 86.4 % (418 of 484), and 95.4 % of the 438 not marked as equivalent;
- power-aware kernel: 81.5 % (651 of 799), and 84.0 % of the 775 not marked as
  equivalent;
- soft kernel: 79.0 % (572 of 724).

The run also showed a fault of `tools/mutants.py`. A test that ran past its time limit
was reported killed, but only `make` was stopped. Three soft mutants (217, 218, 247)
kept spinning an hour and forty minutes after the campaign, their parent gone. Each step
now runs in a process group of its own, killed whole on the limit. Since #250, a mutant
past the limit is no longer recorded as killed. A results file from before keeps its
verdicts.

Most of the soft kernel's survivors are in the test of its optional instances,
`IsTaskSchedulable`. A mutant that leaves out a task's last partial instance in the
window under-counts by one WCET at most. Random task sets seldom come that close. A
reference of that test, computed apart and compared decision by decision, would read
them; it is not written. Since 2026-10-05, what the test promises is checked instead.
`tools/differential.py` runs each (m,k)-firm set a second time, with tasks taking less
than their WCET. From each optional instance admitted, it simulates the schedule in
which every instance takes its WCET. The instance must end by its deadline. Some kernels
were made to leave out the instance's own WCET, half the mandatory work, or the partial
instance. They fail this check under DM, and hang on the overload guard under EDF. The
survivors pass: they under-count within what still fits.

On 2026-10-07, a question from the user about instances ending early found two things
that kept that check short. Every instance of a task took the same time, so an end never
came earlier than the one before. Nothing compared the kernel's decisions with its test
either.

The kernel tests an optional instance once, when it first reaches the head, and drops it
for good. In `firmonce`, an instance dropped at 100 would pass the same test at 121,
since the task before it ended in 1 tick of its 50. It is never tested again. That is no
fault of safety, and the test pins it as the kernel has it.

Since then, the host's trace takes a time for each instance (`D task instance takes`),
drawn apart for the second run of each (m,k)-firm set. `tools/differential.py` holds the
kernel to its test, written from the header of `IsTaskSchedulable` rather than from its
code. The kernel's count of mandatory instances rounds up: ceil(n m / k) over n whole
periods, where an even pattern may hold fewer. The reference rounds as the kernel does.
That rule was taken from the kernel's code after the pattern alone had admitted
instances that the kernel dropped; two of them were read in the trace, and traced to
that rounding.

An optional instance that starts must pass the test at its start, or at an earlier end.
It may have been admitted at that end, then preempted by a release at the same instant.
An instance dropped must fail the test where the trace shows when it was decided. That
is the first point where the kernel considered optional instances while it waited, if
the dropped instance was the only one undecided there. The first version took for such a
point an end where an instance admitted before, then preempted, was still due. It failed
the kernel twice in 2,000 sets; read in the trace, the kernel was right.

On 1,000 sets of each build:

| Optional instances dropped | Under EDF | Under DM |
|---|---:|---:|
| In all | 2,794 | 2,072 |
| Checked where the trace shows the decision | 2,231 | 1,789 |
| Could have run, every instance taking its WCET and keeping its deadline | 2,141 | 1,441 |
| Would have passed the test at a later point the kernel scheduled from | 331 | 224 |

Testing a dropped instance again would win the last row. A tighter test could win most
of the row before. It could not do so by leaving out the instances due after the
optional one's deadline, as tried the same day (see "Hypotheses that were wrong"). It
has to hold the deadlines of the instances it delays.

Under EDF, the test that does so is the processor demand criterion, from the instant of
decision. The instances released from then on are feasible without the optional one.
With it, each deadline from its own on must be at least the instant, plus its WCET, plus
the work of the mandatory instances due by that deadline. This holds until the processor
would first be free. From there, the schedule is the one without it.

A prototype in `tools/differential.py` (`demand_test`) was judged against the schedule
as it was. It admitted 2,140 of the 2,141 drops that could have run, and none that could
not. It refused none of the 23,481 instances that the kernel admitted. The one left was
due past the end of the run, which the simulation does not see.

As admitting an instance changes what follows, `tools/firm_admission.py` runs the whole
schedule again under each test, on 2,000 sets: every instance taking its WCET, then a
time of its own.

- With the kernel's test, 75.4 % of the optional instances run.
- With the demand test, 81.3 %.
- With no test at all, admitting whatever fits by itself, 81.3 % as well, but 279
  deadlines are missed. The other two miss none.

The demand test costs the walk of the instances released in that busy stretch: one in
the mean, and 75 at most over 5,000 sets of `tools/differential.py`. The kernel's test
walks the tasks once. It was not put in the kernel at first: a busy stretch has no bound
but the load. A kernel would have to stop the walk at a bound of its own, and refuse
past it, which stays safe.

It went into the kernel the same evening, with the user's agreement, as `DemandFits`. It
applied under EDF when no event-driven task had bandwidth reserved. The old count stayed
for the rest, and for DM. `DemandFits` computed the busy stretch, as the fixed point of
the work released before it. It then computed the demand at the optional instance's
deadline, and at each mandatory one's, up to the end of the stretch. The mandatory
instances of an interval were counted as ceil(j m / k) over the pattern's numbers. That
formula was checked against the pattern for every m and k up to 40.

`OS_FIRM_DEMAND_BOUND`, 16, was chosen on `tools/firm_admission.py`. On 1,000 sets, a
bound of 8 ran 81.4 % of the optional instances, and 16 or more ran 81.8 %, as with no
bound. The reference of `tools/differential.py` followed the kernel, bound included. On
5,000 sets, the kernel admitted none that the reference refused, dropped none that the
reference admitted where the instant was sure, and kept every deadline. Under EDF, the
drops fell from 2,794 to 856 on the first 1,000 sets. `tools/firm_admission.py` ran 81.1
% of the optional instances, from 75.4 %. The Pico's images under DM are the same byte
for byte.

Two host tests reach what the random sets do not:

- a refusal at the optional instance's own deadline, with an event-driven task of WCET
  0, which alone reserves no bandwidth, waiting in the arrival queue (`firmdemand`);
- a period past 2^30 in the busy stretch (`firmdemandlong`).

What a decision costs was measured on the Pico the same night, at 125 MHz, by
`BenchAdmissionPico` (`make KERNEL=SOFT bench-admission`, `tools/admission_cost.py`). It
runs the eight tasks of the costliest set that the simulation of
`tools/firm_admission.py` found among 1,500. Each instance spins a pseudo-random share
of its WCET, from a quarter to all of it. SysTick times each test in cycles.

- The count that `DemandFits` replaced, on the same tasks: 16.6 µs in the mean and 33.9
  at most, over 20,000 tests. The board ran on.
- `DemandFits`, with interrupts masked around each test: 78 µs in the mean and 419 at
  most, over its first 42 tests. Then the kernel's overload guard stopped the board, an
  instance still running at its next release.
- `DemandFits`, with interrupts left as the kernel has them: 67.7 µs and 420, over 634
  tests. Then the guard again, a mandatory instance not started by its next release.

The test takes the instant it is called for the instant the optional instance would
start. Its own time, up to 420 µs where the shortest period is 283, is counted nowhere.
The count's pessimism covered the count's own 34 µs. The RP2040's core divides in
software, and each count of an interval divides several times.

With the user's agreement, the kernel went back to the count the same night, under EDF
as under DM. The reference of `tools/differential.py`, `docs/api.md` and the host tests
went back with it. `DemandFits` stays in the history. Its prototype stays in
`tools/differential.py` and `tools/firm_admission.py`, to count what a test that counted
its own cost might gain. The bench stays, now timing the count. On the same tasks, the
count took 13.8 µs in the mean and 31.0 at most over 20,000 tests with interrupts
masked, and 13.9 and 31.7 with them unmasked. The board ran on both times. The 16.6 µs
of the run before went through the share reserved for event-driven tasks, which the
bench no longer reserves.

Of the 60 mutants of `DemandFits` that compiled, the random sets killed 40. The 20 left
were read:

- 7 were faults that no set had met, killed by host tests. Four, at the edges, were
  found again by simulating the schedule under the fault (the simulation of
  `tools/firm_admission.py`, with the kernel's test written in Python). They were
  confirmed with the kernel so made. They are: a demand equal to a deadline refused, at
  the optional instance's own or at a later one; an instance released at the very end of
  an interval, or a period before it, counted (`firmdemandset`, three sets whose count
  of instances run over 6,000 ticks changes). Three were read: a period past 2^30 left
  out of the stretch, which admitted an instance that delayed another past its deadline
  (`firmdemandlongdue`); and, twice, a division by a task of WCET 0, which reads 0 on
  this Mac's arm64 and refuses, and traps under UndefinedBehaviorSanitizer
  (`firmdemand`).
- 2 more died with them: an event-driven task read as a periodic one, and an instance
  released at the end of the stretch counted against the bound.
- 3 are marked as equivalent: the demand at the end of the stretch, which is at most the
  stretch by its fixed point; the optional instance's deadline checked twice; a WCET of
  1 divided by itself.
- 8 stay, counted. 5 change only how long the fixed point may take before the walk of
  the stretch refuses past the bound, which no test times. 2 are overflow guards at
  2^30. The last checks the deadlines past the stretch. Those hold only as long as the
  mandatory instances can be scheduled at all, which the kernel assumes and does not
  check.

That makes 49 of 60, 86 % of the 57 not marked as equivalent. The two mutants of the
call to `DemandFits` both die.

The soft kernel's 152 survivors were run again at 300 sets a build. The reference killed
4:

- a mandatory arrival one tick before the deadline left out (151);
- a test that admits at the deadline itself (213);
- an optional instance put at the head of their queue, rather than by its deadline
  (364);
- a partial instance counted whole (169), killed by a drop that the test refuses.

Of the survivors left in the periodic part of the test, 8 were read and change nothing:
a scan that goes past the deadline adding 0, and ties where both branches add the WCET.
They are marked as equivalent, with the guard of the test, 107, which
`IsTaskSchedulable` makes redundant. 3 more are overflow guards, weakened or skipped for
a WCET of 1. They would differ only near 2^30 ticks of work, and stay counted. The rest
are in the event-driven part, which the reference leaves out. The kernel scores 79.6 %
(576 of 724), 80.6 % of the 715 not marked as equivalent.

### 2026-10-10: every survivor read

Eight of the hard kernel's survivors had never been read: 0, 127, 130, 206, 225, 226,
236 and 459 of the run on 9d9157c. They were read on 2026-10-10, each against a build of
the mutant. Six are killed since, each by a test that fails on it:

- The server's deadlines start from 1 rather than 0 (0). An event-driven task signalled
  at time 0 got the deadline 301 for 300. A periodic one arriving at 151 with the
  deadline 301 then preempted it, one tick behind (`signalzero`).
- The comparator's alarm falls in the window between the timer handler arming it and its
  PENDSTCLR, as when the next arrival is a tick away (130). The clear drops the soft
  interrupt that the alarm raised. The handler looked at the alarm's flag only with an
  event-driven task to reschedule. The handler therefore left the arrival to the next
  interrupt, the wraparound: 18 minutes on the RP2040. The host's clear did nothing. It
  now drops the requests made so far, as the clear of the target's single pending bit
  does, and `windowalarm` raises the alarm just before it. The same test finds the clear
  left out (127), which on the target only runs the handler again for nothing.
- The start no longer sets the stack's base (226). For an application that allocated
  nothing before the start, the stack's base would then have been 0. The host's OSMalloc
  keeps that base as the port's does, and `notask` and every start check it.
- The indices of an event's queue are left to wrap at what OSMalloc held (236). Under
  the count fill, three tasks on one event lose their turns after 8 operations, since 8
  is not a multiple of 3 (`eventturns`).
- A slot of no byte, which `OSInitBuffer` takes, is read by reference as data (459). The
  reference must be NULL, as the function's comment says.

One was marked as equivalent (206). An event-driven task signalled at the very instant
of its previous deadline goes to the arrival queue for that instant, rather than
straight to the ready queue. The same pass of the handler finds the timer already past
it, and releases it at once. The deadline was taken to be the same, and only the order
of the releases of one pass to change, which the list they come from, last in first out,
already leaves open. That holds only while the clock stands still between two reads, as
the host's does unless a test moves it. The second turn of the handler's loop reads the
time again, and when the task was the last one served, its deadline counts from that
read. The declaration was removed on 2026-12-06, and a check of `TestSuspend` kills the
mutant since: "2026-12-06: the declarations that rest on a tie, read again".

One is a behaviour no test reads (225): the start allocates 4 bytes rather than 0. The
heap is then 4 bytes smaller, and the stacks start 4 bytes lower. The host's OSMalloc,
taken from the C library, does not count this.

The survivors were run again at 300 task sets, and the six died. The hard kernel's
mutants score 87.6 % (424 of 484), and 97.0 % of the 437 not marked as equivalent.

That run showed a fault of `tools/mutants.py`. When it scored a part of the mutants, it
ranked alike mutants among that part alone. An equivalence entry for the second of two
alike mutants, 98, then matched no survivor. Alike mutants are ranked among the whole
source's since. The same fault chose the mutants to run. Given a file of part of them,
as its own `-again.jsonl` is, `--survivors` ranked alike mutants among that part. It ran
the soft kernel's `totalWork += tmp` left out at line 619, killed long before, in place
of the same left out at line 646. A record whose number still names the same mutant is
now taken by that number.

The soft kernel's 152 survivors of 9d9157c were run again the same day. The tests added
for the hard kernel killed 10, since the code is shared. The 142 left were read; 9 of
them had been marked as equivalent before. Each was set against its twin in the hard
kernel, found by the function it lies in and its rank there. A twin's recorded reason
was reused only where the code is the same and the reason holds in the soft kernel's
frame.

Of 19 barriers:

- 9 are caught by `tools/check_order.py` on the ARM builds. Among them is the one after
  a task's zombie state in `OSEndTask`, whose twin in the hard kernel keeps its order
  without it.
- 5 leave the memory accesses, the calls and the barriers in the same order on the eight
  ARM builds, compared one by one. They are marked as equivalent.
- The others move loads, register reuse or an inlining decision, which `check_order.py`
  does not follow. They are listed below.

Then:

- 26 are killed by tests written for them:
  - a deadline of 0 with a WCET of 0 (30);
  - the soft kernel's edges of creation (`createevents`): a first arrival of 65,535
    turns; the 127 tasks that a byte of DM priorities holds; an event-driven task with
    no utilization; a workload computed past 2^30; the shares of 1/256 and 255/256;
    under DM, a WCET equal to its workload (49, 52, 378 to 381, 391, 401);
  - the first instance numbered 0 for a k of 255 and of 200, and mandatory with blocks
    of zeros (63, 65, 66);
  - a first instance a turn and a remainder away (87, 468);
  - a mandatory instance at the last tick before the counter wraps, which a bound of
    `>=` read a turn later, so that the test of another task's optional instance left
    it out (294, `firmatwrap`);
  - under DM, the test's count of the event-driven tasks of higher priority: the
    earliest release and every workload after, the last in part, above and below its
    WCET; an instance that would end late dropped, and one that fits run (180 to 197,
    `firmeventsdm`);
  - under EDF, the share reserved for the events, counted from their server's last
    deadline (202, `firmeventsedf`).

  The host's timed tasks now count the ends past the deadline of the instance that the
  kernel elected. That deadline is taken from the next arrival the kernel had set then,
  which holds whatever was dropped, and across the wrap of the counter.
- 78 are marked as equivalent, the reason of each in
  `test/host/equivalent-mutants.jsonl`: ties and bounds that no value reaches; guards
  against an overflow that WCET <= deadline <= period already rules out; a pre-test that
  `IsTaskSchedulable` makes again, strictly; the idle task's priority, which nothing
  reads; the next mandatory arrival of a task found at a shift with no turn left, which
  the same pass releases and recomputes before any test reads it; and the twins.
- 20 are behaviours no test reads:
  - Barriers that the compiler moves loads or registers across, or inlines differently
    without, which `check_order.py` does not follow. They were read by hand on the
    RP2040 build, with no store crossing (111, 122, 124, 508, 540, 542, 544).
  - The wait-free queue's helpers finding their work done, which `test/model/fifo.py`
    explores (528, 530, 566, 568), and two entries of the 3-slot table that the models
    and the litmus tests catch (655, 658), as in the hard kernel.
  - The 4 bytes of the start's allocation (463).
  - `STATE_DROP` left unset, an optimisation by its own comment. It is read again only
    by a re-entry between the mark and the removal (130).
  - A reserve of 1/256 for an event-driven task of WCET 0 (387).
  - Under EDF, the share reserved for events computed short: a utilization of 1/256
    left out, or a part of a tick (199, 203, 204, 206). An optional instance is tested
    once the events due before it have run. Those released after it get a later
    deadline than its own, so it ends in time. What the share protects is the events'
    own deadlines, and no test sets events dense enough to reach them.

Run again with those tests, the 142 gave the 26 kills and 87 survivors marked as
equivalent. The soft kernel's mutants score 84.0 % (608 of 724), and 95.4 % of the 637
not marked as equivalent.

The power-aware kernel's 148 survivors of 9d9157c were run again the same day, and gave
5 kills. The 143 left were read as the soft kernel's were; 24 of them had been marked as
equivalent before. For the barriers, the power-aware kernel's only target then, the
RP2040, was compiled under each of its five builds. Those that reading could not settle
ran again at 2,000 task sets a build instead of 300 (`--sets`). That killed two: EDF*'s
arrival times left unshifted in the ready queue at the wraparound, which broke a tie the
wrong way in set 1200 of `pa_dra`. Since then, `tools/differential.py` checks that set
at every run, beside its 300 (`KEPT`). Then:

- 2 more are killed by tests: a deadline of 0 with a WCET of 0 (39), and an event-driven
  task whose WCET is its workload, which the power-aware kernel takes (287). 4 barriers
  of the slot buffers are caught by `tools/check_order.py` (810 to 816).
- 84 are marked as equivalent:
  - The twins of the hard kernel's equivalent ones whose code and frame are the same.
  - Barriers that leave the memory accesses, the calls and the barriers in the same
    order on the five builds. Among them is the one after a task's zombie state in
    `OSEndTask`, which `check_order.py` needs on the Cortex-M33 for the hard kernel, but
    the RP2040 does not.
  - Statics read only after a creation or a dispatch sets them.
  - The arguments of a pair completed with `check`, which only completes the pair
    stored.
  - The simulation brought up to date twice at one instant.
  - The halves of a pair swapped, which are independent.
  - An excess that is always 0 when an update begins.
  - A slack of one tick, which the fastest speed absorbs at the RP2040's operating
    points.
  - The flag that keeps the speed saved once per pass of the handler, set and cleared
    within it (107). It was first recorded as a stale saved speed that the speed
    reference missed. It was not: the lines read were one off.
- 27 are behaviours no test reads, still alive at 2,000 sets where they were run so:
  - The handler, and the idle task after it, left at the speed before rather than the
    fastest. This costs energy only, since every task's dispatch sets its own speed
    (106).
  - EDF*'s ties in the simulation queue after the wraparound, its zombies and the
    event-driven tasks waiting in the arrival queue, all left unshifted (129, 130, 140).
  - A slack computed and not yet installed at the wraparound, credited with 2^30 (143,
    144). The tests that take the wrap at each point of an ending task reach it, but
    without a task slow enough to show it.
  - The time that a slack runs out from, taken earlier; and the work of an event-driven
    task released at once, kept from the instance before. Both make the slack smaller
    (229, 362).
  - The time of the last update left behind by `UpdateRemainingWork`, which every
    caller sets, except on a second turn of the handler's loop (368).
  - One tick of excess more or less at the first update of DRA's simulation (3, 4).
  - The simulation's clock taken back when it ran ahead (409), and the path that its
    own comment says only an interrupting call reaches (412, 413).
  - The time of an ending task's dispatch, taken from the slack just installed rather
    than read again, the same on the host (96, 331).
  - The wait-free queue's helpers, two entries of the 3-slot table and the 4 bytes of
    the start, as in the hard kernel (619, 621, 657, 659, 746, 749, 558).
  - The priorities all shifted by one, as in the hard kernel (74).
  - The event FIFO's barriers, without which the compiler inlines differently (631,
    633, 635).

Run again with those tests and the set kept, the 143 gave the 4 kills and 107 survivors
marked as equivalent; 108 since, mutant 107 among them. The power-aware kernel's mutants
score 82.6 % (660 of 799), and 95.5 % of the 691 not marked as equivalent.

The three kernels, on the code of 2026-10-10:

| Kernel | Mutants killed | Of those not marked as equivalent |
|---|---:|---:|
| Hard | 87.6 % | 97.0 % |
| Soft | 84.0 % | 95.4 % |
| Power-aware | 82.6 % | 95.5 % |

Every survivor is read. Each is killed, marked as equivalent with its reason, caught on
the ARM builds by `tools/check_order.py`, or recorded above.

The work was taken further the same day, at the user's request (roadmap, task 6). The
barriers left on that list settle in two ways:

- `ScheduleNextTask` runs in a context marked not to be saved, which `OSEndTask` sets
  before it calls it, or in the timer's handler, which no such interrupt preempts.
  `OSSuspendSynchronousTask` called it too until #102. Any interrupt that touches the
  ready queue ends the first context. Only the order of `ScheduleNextTask`'s stores then
  reaches anyone, which `check_order.py` checks, and the loads its barriers order do not
  matter (soft 111, 122, 124, marked as equivalent).
- The event FIFO's posting of an operation, the call of its helper, the clearing, and
  the descriptor written before the posting keep their order on every build without each
  of its barriers. This was compared from the disassembly, with three faulty variants,
  each caught on every build: a posting left out, a posting moved after the call, and a
  field of the descriptor written after it (soft 508, 540, 542, 544; power-aware 631,
  633, 635; marked as equivalent).

Three tests came with it:

- `slackatwrap`: under DM_SLACK, a task ends one tick before the wrap, and the wrap is
  taken at each point of its end, with a slack computed and not yet installed. An alarm
  at the handler's clear turns its loop once more. That credited the slack with 2^30
  when its time was left unshifted, and a task of lower priority was then slowed to the
  slowest speed (power-aware 143, 144).
- `spuriousturn`, on every build: an alarm with nothing due in every pass of the handler
  must change neither the schedule nor the speeds. It caught the time of the last update
  left behind by `UpdateRemainingWork`, which counted the work run twice (power-aware
  368).
- `firmeventsedf 2`: an event-driven task due before the optional instance, its share
  left out when the server's last deadline lay ahead (soft 203).

EDF*'s ties in the simulation queue after the wraparound (power-aware 129, 130, 140) ran
at 20,000 task sets a build. The first set that failed them, 19989 of `pa_dra`, failed
the kernel as well, with a speed below the reference's, and killed nothing. Read as task
7, the fault was the reference's:

- A periodic release and a signal come at one instant. On the host, the kernel's handler
  serves them in two passes, an interrupt each. The first pass brings DRA's simulation
  up to date, and counts the server's excess since the last update, 2 ticks there,
  before the signal sets the server's deadline.
- The reference served both in one pass, the signal first setting that deadline, and
  lost the excess. A task with one tick of work left was then due at the fastest speed,
  where the kernel, rightly, took the slack.

Since then, the reference serves each signal in a pass of its own, and
`tools/differential.py` keeps the set. Since #116 (2026-12-03), each release brings the
simulation up to date before it sets the server's deadline, in the kernel and in the
reference: the order of the releases in a pass no longer loses that excess. Power-aware
129, 130 and 140 stay recorded. Soft 199, 204 and 206 stay recorded too: a share
computed short by less than a tick, or at 1/256, which the reservation's own pessimism
covers in the cases set up.

The scores then:

| Kernel | Mutants killed | Of those not marked as equivalent |
|---|---:|---:|
| Hard | 87.6 % | 97.0 % |
| Soft | 84.1 % (609 of 724) | 96.7 % of 630 |
| Power-aware | 83.0 % (663 of 799) | 96.4 % of 688 |

### 2026-12-04: the power-aware kernel at the STM32U3's operating points (#142)

The STM32U3 has built the power-aware kernel since 2026-10-11. The equivalent mutants of
2026-10-06 and 10 had been read for the ARM builds of their day, the power-aware ones
for the RP2040 alone, and some reasons held there only.

The host gained the STM32U3's operating points: one slow point, 48 MHz, that does half
the work of the fastest, 96 MHz. The six builds of the power-aware kernel run with them
too (`*_u3`). `tools/speed_reference.py` and `tools/differential.py` know them, and
each runs the task sets of its twin, the kept ones among them. The kernel kept every
speed of the reference on 2,000 task sets of each of the six.

A slack of one tick never slows a task down at the RP2040's operating points. At the
STM32U3's, a task of one tick of work with a slack of one has two ticks for it, and the
slow point does it. Five mutants marked as equivalent for that reason were not:

- a slack of 1 at the start (power-aware 7);
- a slack of 1 left when it runs out, in the handler's two places (232, 243);
- a slack of 1 left after an overrun (402);
- a slack of 1 ignored (536).

New modes of the host test kill each of them at the STM32U3's operating points, and
none at the RP2040's: `slacktickstart`, `slacktickgone`, `suspendslackgone`,
`slacktickover` and `slacktick1`. Their declarations were removed.

The 33 mutants of the lines that choose the speed were run again with the six new
builds, on home: 14 killed, the five above and the 9 not marked as equivalent, and 19
survivors, all marked as equivalent. Fifteen of these were marked for the RP2040's
operating points: the edges of a comparison, and a time of 1 tick. They survived the
host test and `tools/differential.py` at the STM32U3's operating points too. Their
reasons say so; they were not read by hand for it. The scores at the top of this page
were not run again whole.

The barriers were compiled with the GCC 16.2 of a Mac, not the CI's 14.2: for the five
builds of the power-aware kernel on the STM32U3, and for EDF and DM of the hard and the
soft kernel on the STM32U3 and the STM32U5. Each was left out in turn, and the memory
accesses, the calls and the barriers were compared function by function:

- Two barriers of the power-aware kernel's `OSEndTask` are needed there, and
  `tools/check_order.py` catches each. Without the one between the zombie state and
  `_OSNoSaveContext`, GCC stores the flag first, as it did in 2026-09 (4 builds of 5,
  all but DM_SLACK). Without the one after the flag, it unlinks the task from the ready
  queue first (2 builds of 5, OTE under EDF and under DM). Neither is marked as
  equivalent any longer.
- In the hard kernel, the twin of the second keeps the stores in order: the flag's
  store moves past loads only. Not on the Hazard3 cores, where its declaration was
  removed: "2026-12-05: the barriers on the Hazard3 cores". The soft kernel's twins
  were never marked as equivalent: `check_order.py` catches both there too.
- The other barriers keep the order of their stores, calls and barriers. Only loads,
  their addressing, moves between registers or an inlining change. Their reasons now
  name the Cortex-M33 targets.

Read again under GCC 14.2: "2026-12-05: the barriers under the CI's GCC 14.2".

### 2026-12-04: five mutants of the power-aware kernel marked as equivalent, killed

The reason of one mutant marked as equivalent was a reading of the RP2040's code: GCC
emitted no store for `LastRemainingWorkUpdate = currentTime;` in the DM_SLACK branch of
the timer's handler where no slack is installed (read 2026-10-10). In the C, the next
turn of the handler's loop reads it. `UpdateRemainingWork` is not called when the task
that ran ended or was suspended, when the task elected has not started yet, or when the
processor was idle: that store alone then dates the slack's last reduction. Without
it, the next turn takes that time again.

The mode `suspendslackturns` of the host test turns the loop twice more after the turn
that installs the slack, the time 1 tick on for both. At the RP2040's operating points
the mutant leaves 4 ticks of slack instead of 5, and the fastest speed in place of 50
MHz. At the STM32U3's, both give 48 MHz. The declaration was removed.

The power-aware kernel's 102 other declarations were then run again on the six
builds at the STM32U3's operating points and on `pa_dmslack`, on home. Four
were killed, and their declarations removed. Each was then applied by hand, to see
which builds kill it:

- `LastRemainingWorkUpdate` starting at 1 (power-aware 6): the handler's first pass,
  at 0, takes 0 - 1 from no slack, which leaves a slack of 1. `slacktickstart` sees it
  on `pa_dmslack_u3`, not on `pa_dmslack` (#142).
- `<` in place of `<=` in EDF's order (286): an arrival no longer preempts a task of
  the same deadline. `TestOverrunSkip` (2026-10-12) sees it on `pa_edf` and
  `pa_edf_u3`, of the twelve builds.
- `<=` in place of `<` when a signalled task waits for its previous deadline (371):
  `TestSuspend` (2026-11-21) sees it under DRA and DR_OTE, at both operating points,
  of the twelve builds.
  Its twins in the hard and the soft kernel still survive on their EDF builds. Killed
  since 2026-12-06: "2026-12-06: the declarations that rest on a tie, read again".
- `< 0` in place of `<= 0` for a task with no work left on record (544): a task past
  its WCET still runs, at the slowest speed in place of the fastest. The speeds of the
  sets that overrun, which `tools/differential.py` checks since 2026-12-03 (#119), show
  it on `pa_edf` and on every build at the STM32U3's operating points but `pa_dm_u3`
  and `pa_edfstar_u3`. Its line was not among those of the 33 mutants run again above.

The last three were killed by tests written after they were read: a declaration is not
read again when a test is added. The kernel is unchanged.

### 2026-12-05: the hard and the soft kernel's equivalent mutants run again

The declarations of the hard and the soft kernel were run again too, on home, each on
every build of its kernel: 51 of the hard kernel, 94 of the soft one.

Two were killed, the twins of 286 in the power-aware kernel: `<` in place of `<=` in
EDF's order, where an arrival no longer preempts a task of the same deadline.
Applied by hand, it fails `TestOverrunSkip` (2026-10-12) on every EDF build of both
kernels, and no DM build. Both were read on 2026-10-06 and 10, before that test: as
above, a declaration is not read again when a test is added. Their declarations were
removed. The 143 others survived, those of other ties among them. The
scores at the top of this page were not run again whole. The kernels are unchanged.

The two sections above first said their runs were on the MacBook, home being out of
reach: they were on home, as `CLAUDE.md` asks. Corrected 2026-12-05.

### 2026-12-05: the barriers under the CI's GCC 14.2

The barriers marked as equivalent were read on the RP2040 and the RP2350 from
2026-10-06, and on the STM32U3 and the STM32U5 on 2026-12-03 and 2026-12-04, as their
reasons date them, the last time with the GCC 16.2 of a Mac. The CI builds with GCC
16.2, and with Ubuntu's GCC 14.2, `14.2.rel1`, where it checks the order that
`tools/check_order.py` reads. On 2026-12-05 they were read again on home, under Arm's
build of the same release, `14.2.1 20241119`. The CI keeps no object of its own 14.2, so
the two builds were not compared.

Each `CompilerBarrier()` of the three kernels was left out in turn, 39 in all, each on
the builds of its kernel, 26 builds in all: EDF and DM of the hard and the soft kernel
on the Pico, the Pico 2, the STM32U5 and the STM32U3, and the five builds of the
power-aware kernel on the Pico and the STM32U3. The stores, the calls and the barriers
were compared function by function, as on 2026-12-04. GCC 16.2 was run the same way,
on the same builds.

- Under both compilers, a barrier left out changes the code on the same builds, except
  for four barriers, where 14.2 changes nothing and 16.2 does: the second barrier of
  `FIFODequeue`, in each of the three kernels, and the third of the power-aware kernel's
  `InterruptibleINT32CAS2`.
- The 34 barriers marked as equivalent keep the order under 14.2. Without one of the
  three around the posting of an enqueue, GCC inlines `FIFOEnqueue` into
  `OSEnqueueFIFO`, its stores and calls in the function's order. That holds on each of
  the 26 builds, the Pico's and the Pico 2's included: 78 cases, on each compiler.
  Without the barrier of the hard kernel's `OSEndTask` before the ready queue, the
  flag's store moves past loads only, as under 16.2. Not on the Hazard3 cores, where
  its declaration was then removed: 33 remain ("2026-12-05: the barriers on the
  Hazard3 cores"). Elsewhere the stores, the calls and the barriers keep their order
  among themselves: only loads, their addressing, branches or moves between registers
  change, or a store moves past loads.
- The five others are not marked as equivalent, so no reason rests on their code.

The reasons of those 34 declarations then named GCC 14.2 and the builds read; the pass
of GCC 16.2 is in this section alone. The kernels are unchanged. The Pico 2's builds for
its Hazard3 cores were read next: "2026-12-05: the barriers on the Hazard3 cores".

### 2026-12-05: the barriers on the Hazard3 cores

The CI builds the hard and the soft kernel for the Pico 2's Hazard3 cores with Ubuntu's
GCC 14.2 for RISC-V, `14.2.0+19`, and runs `tools/check_order.py` on the objects. The
example's `Makefile` takes Homebrew's GCC 16.2 by default. Ubuntu's build does not run
on a Mac. The barriers were read on home under xPack's build of the same release,
`14.2.0`, and under GCC 16.2. The CI keeps the eight Hazard3 images it gives the board,
all of the hard kernel under EDF (`board-images`, 3b95cfa). Built under xPack's GCC,
each has the same code as the CI's, function by function. Under GCC 16.2, six of the
eight differ, in `FIFODequeue`.

Each `CompilerBarrier()` of the hard and the soft kernel was left out in turn, 22 in
all, on EDF and DM of its kernel built with `ARCH=riscv`: 44 cases on each compiler. The
loads, the stores, the atomics, the fences, the CSR accesses and the calls were compared
function by function, as on the Arm builds. Each object was also given to
`tools/check_order.py`.

- The two compilers agree in each case: the same functions change, and the same ones in
  their stores, calls, fences or CSR accesses.
- Without the barrier of the hard kernel's `OSEndTask` before the ready queue, GCC
  stores `_OSNoSaveContext` after the task leaves the ready queue, EDF and DM.
  `tools/check_order.py` catches it: "head->Next with no _OSNoSaveContext = TRUE before
  it". On the Arm builds, the flag's store moves past loads only. Neither the host test
  nor `tools/differential.py` kills its mutant (`tools/mutants.py hard --only
  583-583`). Its declaration was removed, as those of the power-aware kernel's twins
  were on 2026-12-04.
- The 18 other barriers marked as equivalent keep the order, and
  `tools/check_order.py` passes on each object. Without one of the three around the
  posting of an enqueue, GCC inlines `FIFOEnqueue` into `OSEnqueueFIFO`, its stores and
  calls in the function's order: 12 cases. Elsewhere only loads change, or nothing.
- The three others are not marked as equivalent. `tools/check_order.py` catches each,
  EDF and DM, under both compilers.

No mutant of `tools/check_order_mutants.sh` stored the flag after the task left the
ready queue: a check that lost that step passed on all of them. "Flag after the unlink"
now does so, in the three kernels, under EDF. A copy of the check without that step
misses it on each example, the Hazard3 cores included. The check as it is catches it
on each, under GCC 16.2 on 2026-12-05, and under Arm's 14.2.rel1 and xPack's 14.2.0 on
2026-12-06. Its mutant of the hard kernel's line 583 survives the host and
is caught on the Hazard3 builds only, by `tools/check_order.py`.

The reasons of the 18 declarations now name the Hazard3 cores. The hard kernel has 49
declarations. The scores at the top of this page were not run again. The kernels are
unchanged.

### 2026-12-06: the declarations that rest on a tie, read again

Two declarations of a tie were killed on 2026-12-05, by a test written after they were
read. The declarations whose reason is a tie, equal values or priorities that are never
equal were then read again against the code: 37 in all, most read last on 2026-10-06 and
10. The 37 were found by the words of their reasons, then by the reviews of the work.
The list is not complete: other reasons rest on an equality and say so, such as "at
equality the largest is stored again" or "a 0 set to 0", and were not read. The numbers
below are those of `tools/mutants.py`.

Three reasons hold only while the handler's loop turns once. A signalled task that
meets its previous deadline under EDF (hard 361, soft 513), or the end of its period
under DM (power-aware 373), goes through the arrival queue with `<=` in place of `<`.
The handler then releases it in a second turn of its loop, which reads the time again.
The host's clock stands still between two reads unless a test moves it through
`HostTimeReadHook`. The target's moves. `TestSuspend`'s modes `suspendturn` and
`suspendaloneturn` move it 3 ticks in this very case, but no check reads the deadline
of the instance released, until this reading:

- Under EDF, when the task was the last one served, `SynchronousTaskDeadlines` is the
  time of the first read, and its new deadline counts from the second: later by the
  ticks the handler took. Hard 361 and soft 513 were applied again on 2026-12-04 and
  survived; their twin in the power-aware kernel, 371, was killed then under DRA and
  DR_OTE. `TestSuspend` and `TestSuspendAlone` now check, under EDF, the deadline of
  each instance the task signals itself: the previous deadline, or the end of the
  instance if later, plus the workload. Applied by hand on `hard_edf`, 361 fails it in
  `suspendturn` (201 instances) and `suspendaloneturn` (189), the modes that turn the
  loop; `tools/mutants.py` kills 361 and 513.
- In the power-aware kernel under DM, the second turn takes the time since the first
  from the active task's work, then the next entry the rest: two roundings in place of
  one, which can leave a tick more of work and change the speed that OTE or DM_SLACK
  chooses; DM_SLACK takes its slack at each turn too. This is the case of the table
  above, "the instant is the same within one turn of the handler's loop only".

The three declarations were removed. Power-aware 373 survives the host's tests
(`tools/mutants.py pa --only 1379-1379`, 2026-12-06): no test reads the work rounded
twice. The DM twins in the hard and the soft kernel (363, 515) keep their declarations:
the next arrival counts from the key, not from the time read again, and these kernels
count no work at each turn. With `TRACE=1`, the trace shows the extra turn's timer set
in the past.

The 34 other reasons hold, those of 363 and 515 above among them:

- `>=` in place of `>` in `GetTaskPriority` (hard 136 and 139, soft 95 and 98,
  power-aware 78 and 81): two equal deadlines are ordered the other way, but still in
  one total order. The priorities stay unique, from 0 to n - 1, and the idle task's is
  n: a deadline stays below 2^30, by `ValidTiming` for a periodic task and by
  `OSCreateSynchronousTask`'s test of the workload for an event-driven one.
- `<=` in place of `<` on DM's priorities (hard 294, soft 414, power-aware 281): two
  priorities are never equal. The live tasks, which come and go while the kernel runs,
  are for the hard kernel under EDF only: the headers refuse them anywhere else.
- `<=` in place of `<` in the soft kernel's `IsTaskSchedulable` (186): only an optional
  instance calls it, and only periodic tasks have one. The active task is never one of
  the event-driven tasks it compares, whose priorities differ from its own.
- `<` in place of `<=` in the arrival queue's key (hard 308, soft 428, power-aware
  309): equal keys are released in the same pass, in the other order. Among equal
  deadlines, the ready queue takes the other order; under DRA, so does the simulation
  queue, which sorts with the ready queue's own test. Two event-driven tasks never
  share a key under EDF: their deadlines grow with each release, by a workload above 0.
  Two tasks that overrun at the same instant reach the overrun hook in the other order
  too, which is the same tie; their reasons now say so.
- `>` in place of `>=` where the same key places an event-driven task past 2^30 (hard
  305, soft 425, power-aware 306): only a time of exactly 2^30 changes side, against an
  equal one, released in the same pass.
- The soft kernel's `NextArrivalTimeHigh` at creation under DM, left as `OSMalloc` gave
  it (77) or set to 1 (76): `GetTaskPriority` reads the deadline in
  `NextArrivalTimeLow` alone, and `OSStartMultitasking` sets the field again from the
  first mandatory arrival. Only the order among equal keys at the start can change,
  which the priorities then settle.
- A comparison made `<=` or `>=` where, at equality, both branches give the same value
  (power-aware 410, 419, 433 and 561, 563; hard 372; soft 172, 178, 187, 196, 206, 441,
  461 and 525): `SynchronousTaskDeadlines` plus the workload equals the time plus the
  workload; the excess counts from the same instant, or is 0 with no time left to
  simulate; a window, a remainder or a release equal to the WCET or the time read adds
  the same; of two equal times or utilizations, the same value comes out.

Their reasons now say they were read again. The hard kernel has 48 declarations, the
soft one 92, the power-aware one 97. Only the mutants of the lines of 361, 513 and 373
were run, and the scores at the top of this page were not run again. The kernels are
unchanged.

### 2026-12-11 and 12: the candidate of release 0.2

The mutants of `v0.2.0-rc1` (e94b33b) ran on home on 2026-12-11, 300 task sets a build,
every line of the three kernels that the host compiles. They killed 90.3 % of the hard
kernel's (574 of 636), 86.0 % of the soft kernel's (683 of 794) and 85.7 % of the
power-aware kernel's (710 of 828): 97.6, 97.3 and 97.1 % of the 588, 702 and 731 not
marked as equivalent. Every survivor was read on 2026-12-12. Two outcomes changed, and
the reading left one question open.

Power-aware 78, `>=` in place of `>` in `GetTaskPriority` for periodic tasks, declared
equivalent as a tie in one total order (2026-12-06, above), was killed:
`tools/differential.py pa_dmslack_u3`, the overrunning set 85 of seed 1. Under DM_SLACK,
the task the tie puts first may take a slack that the reference, which orders the tie by
creation, does not give it. Its declaration was taken out.

Power-aware 366, `_OSActiveTask = OSQueueTail;` of `ServeSuspendRequest` left out,
survives, and is declared equivalent. Under #102 its removal failed five suspension
tests. Since #107 and #108, between that function and `ElectTask`, the handler reads
`_OSActiveTask` only in `UpdateWork`, which skips it while `_OSNoSaveContext` is set,
and in `OSGetTaskOverruns` if the overrun hook calls it, which returns 0 for the
suspended task as for `OSQueueTail`. The suspension tests pass without the statement
under the twelve power-aware builds.

The twins of 78 keep their declarations for now: power-aware 81, the same tie among
event-driven tasks, and the ties of the hard and the soft kernels. The reviews found
that 81 and the soft kernel's 95 and 98 rest on the same argument as 78, and that no
test reads them: #194.

The hard and the soft kernels keep 48 and 92 declarations, the power-aware kernel 97.

### 2026-12-19: the kernel on Xh3edf, its events, queues and buffers (#207)

The mutants of `EscapementHardXh3edf.c` ran on home on 2026-12-19 at 100 task sets, once
the kernel had its event-driven tasks, the FIFO queues and the slot buffers, these two
`EscapementHard.c`'s code copied byte for byte. Of 382, 344 were killed. 28 are declared
equivalent: the loop of the start that disarms one slot past the unit's; six compiler
barriers of the copied queue and one store of the 4-slot buffer, read on the Hazard3
build, the barriers under GCC 16.2 on 2026-12-19 and under xPack's GCC 14.2.0 on
2026-12-20; and 20 of the copied code on the hard kernel's reason, where it holds.

The other 10 survive on the hard kernel too, and are settled as there:

- The four memory barriers of the buffers' readers (374, 376, 378, 380): the host's
  port does nothing there. `tools/check_order_mutants.sh` removes each of the kernel's
  nine on the Hazard3 build, and `check_order.py` catches each.
- Two entries of the 3-slot buffer's table (310, 313), which have the writer take the
  slot being read: the models and the litmus tests catch them, `mutants.py` does not.
- The queue's helpers finding their work done (183, 185, 221, 223), which two nested
  interrupts reach: `test/model/fifo.py` explores them, the host does not make them.

### 2026-12-20: the ties of the deadline-monotonic priorities (#194)

Under DM, `GetTaskPriority` ranks a task created later after those of its deadline: of
two tasks of one deadline, the one created first has the higher priority. The host's
check of the order, "tasks released together run in priority order", compares the
priorities the kernel gave, and could not see a tie ranked the other way. Six mutants
did so, `>=` in place of `>` in that function, for periodic and for event-driven tasks:
hard 144 and 147 (136 and 139 on 2026-12-06, above), soft 95 and 98, power-aware 78 and
81, the numbers of `mutants.py --list` on `main` at 741a7e5. All but 78 were declared
equivalent, "a tie the algorithm leaves open". The tie is no longer open:
`tools/speed_reference.py` gives the slack of DM_SLACK by the order of creation, and the
soft kernel admitted an optional instance counting the event-driven tasks of higher
priority only (`IsTaskSchedulable`; all of them since 2027-01-02). The hard kernel takes no slack and admits nothing;
there the tie only orders two tasks released together, and the mode makes the order of
creation the rule for all three kernels.

The host's mode `ties`, in each build under DM, creates a periodic task, an event-driven
task signalled before the timer starts, and a second periodic task, all of deadline 100,
released at time 0. They must run in the order of their creation, `AEB`. Each of the six
mutants, made by hand in its kernel, fails it: those of the periodic tasks give `EBA`,
those of the event-driven tasks `ABE`, under `hard_dm`, `soft_dm`, `pa_dm` and
`pa_dmslack` (2026-12-20). The five declarations were taken out: the hard and the soft
kernels keep 46 and 90 declarations, the power-aware kernel 96.

### 2026-12-20: the kernel on Xh3edf, its pool of tasks created as it runs (#207)

The mutants of the lines this change touched in `EscapementHardXh3edf.c` ran on the Mac
on 2026-12-20 at 100 task sets, `tools/mutants.py xh3 --only` over each range,
`test_xh3kernel_live` among the builds: the pool, the macro of the timings, the slots
the other tasks take and the start's arming of the pool. A first run left three of 85
alive: the initial value of a variable the loop always set, and the two calls that give
the caller its interrupts back, which no test read. The loop was written without that
value, and the modes `live` and `livehook` now read the interrupts after the calls: a
task's after those of each instance, the hook's and a handler's after one of theirs;
seen to fail without either. The second run, on the code changed so, planted 78, and the
host test killed each. A review then found that a hook could give a task of the pool the
slot of an overrun still to count; the kernel now keeps such a slot out of the pool
(`test_xh3kernel_live liveovr`, seen to fail before). The third run, over every line
changed since `main`, planted 83: 82 killed, and the initial value of the bits still to
count left alive: its mutant, `= 1`, marked slot 0, outside the pool of the host's build
(`ESCAPEMENT_LIVE_TASKS=4`, slots 4 to 7), which no creation of the pool reads. That
value was removed, the variable left to `.bss`. A fourth run, the same day, on that code
and over the same lines, planted 82, and the host test killed each.

### 2026-12-26: the code of release 0.3

The mutants of 04654b8e ran on home on 2026-12-26, 300 task sets a build, every line of
the four kernels that the host compiles: the table at the top of this page. The code of
the hard, the soft and the power-aware kernels is 0.2's, but for a comment. As many of
their mutants survive without being marked as equivalent as on 0.2's candidate: 14, 19
and 21. The ties of #194, marked as equivalent then, are now killed. On Xh3edf, the 10
that survive so are those told on 2026-12-19, above. No mark was added.

At first 272 mutants went past the limit of 600 s. The load was suspected; for most it
was not the cause. The tests of the six then running slept, using no processor. Two were
run by hand. Each had crashed, and hung in AddressSanitizer's report unless it was told
not to name the functions, which it asks of `atos`: with
`ASAN_OPTIONS=detect_leaks=0:symbolize=0` it stopped within a second. The Mac had gone
to macOS 27.3 on 2026-12-20, then to 27.3.1; whether that is the cause was not tested.
The late mutants, and those not yet run, were then run so, by `MAKEFLAGS=e`, which has
make take the variable from the environment, and with `ASAN_SYMBOLIZER_PATH` empty, for
`tools/differential.py`. The 141 on Xh3edf and the 114 of the hard kernel were all
killed. Of the power-aware kernel's 17, 15 were killed and two survive, 89 and 91,
compiler barriers left out: they do not crash, and why they were late is not known.

Four still go past it: soft 521 and 522, power-aware 385 and 386, the same line changed,
`etcb->NextArrivalTimeLow = currentTime + etcb->PeriodLow;`. 522 and 386 were run by
hand under DM. The test `wrapevents` does not return: 522 was still running after 4
minutes, half of them in system calls, and 386 after 50 s. The test's watchdog should
have ended it after 20 s of user time. It counts that time since #235 (2026-12-22); on
0.2 it counted the time gone by. On this macOS its timer, `ITIMER_VIRTUAL`, set to 5 s,
ends a bare loop on time, and has not fired after 21 s of user time in a loop that calls
`getppid` every 200 turns. That may be what keeps it from ending `wrapevents`; it was
not shown there. In the campaign the watchdog did end the hard kernel's mutants of the
same line, 369 and 370; run by hand, `wrapevents` on 370 was not ended after 25 s of
user time. The four stay out of the scores.
