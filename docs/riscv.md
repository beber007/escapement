# The Hazard3 cores of the RP2350

The RP2350 of the Pico 2 has two Arm Cortex-M33 cores and two Hazard3 RISC-V cores. The
image chooses which pair runs. Escapement runs on both pairs. The clock, the memory and
the peripherals stay the same, and only the core changes. That makes a fair comparison
of the two architectures (issue #77).

This page says how the RISC-V port works, how it was checked on the board, and what it
measured. The Arm port of the same chip is in `rp2040.md`, "The Pico 2 on the board".

## What is shared, and what is new

The portable kernel did not change: `EscapementHard.c`, `EscapementSoft.c`, and their
FIFO queue and slot buffers. Both architectures build the same drivers of the RP2350:
the timer, the timer events, the UART, the clocks and the launch of core 1. They reach
the interrupt controller through macros, which each architecture defines
(`Escapement_CortexMx.h`, `Escapement_RISCV.h`). Some lines differ under
`#ifdef __riscv`:

- the memory barrier, `fence rw,rw` in place of `DMB` (`Escapement_Processor.h`);
- the table of the peripherals' vectors: on the Hazard3, `meinext` gives the number of
  the interrupt, and the RISC-V layer calls its handler (`Escapement_Interrupts.c`);
- the cycle counter;
- the launch of core 1, described below.

Three functions of ZottaOS are shared between the two architectures, in
`Escapement/Escapement_Port.c`: the soft timer interrupt, the end of the context
switch's preparation, and `OSMalloc`.

The RISC-V layer is new, in `Escapement/RISC-V/`. It is the counterpart of the Cortex-M
layer:

| Need | Cortex-M33 | Hazard3 |
|---|---|---|
| The timer's alarm | an interrupt of the NVIC | an external interrupt, same number |
| The soft timer interrupt | SysTick, lowest priority | SPARE_IRQ 46, forced pending, lowest level |
| The context switch | PendSV | the machine software interrupt (MSI) |
| Registers saved on an interrupt | eight, by the hardware | all that a call does not keep, by the handler |
| LL/SC | `LDREX`/`STREX` | `lr.w`/`sc.w` |
| LL/SC of a byte | `LDREXB`/`STREXB` | `lr.w`/`sc.w` on the word that holds it |
| Stack guard | MSPLIM, core 0's stack | a PMP region of 1 KB, no access, core 0's stack |
| Start from SRAM | the debugger resumes at 0x20000000 | the bootrom boots an IMAGE_DEF |

The Hazard3 has its own interrupt controller, Xh3irq (RP2350 datasheet, 3.8.6). Its
external interrupt handler is derived from the one of the pico-sdk (BSD-3-Clause,
`NOTICE`). The MSI plays the part of PendSV. That handler clears the MSI's enable while
it runs, and only the outermost one sets it back. So the MSI is taken once every
external handler has returned. A prototype showed it on the Pico 2 on 2026-11-05, with
an interrupt of a higher level nested in the soft timer's.

An interrupt between an `lr.w` and its `sc.w` makes the `sc.w` fail: the Hazard3 drops
the reservation on the way into a trap and out of it. A store of the other core drops it
too. On 2026-11-06, core 0 waited between an `lr.w` and its `sc.w` while core 1 stored
nearby. Every `sc.w` failed when core 1 stored to the same word, or 4, 8 or 12 bytes
away. None failed at 16 or 32 bytes, nor with no store. The granule of
the global monitor is 16 bytes, as on the Cortex-M33. Nothing needs to be set first,
where the Cortex-M33 needs ACTLR.EXTEXCLALL.

Core 1 starts through the bootrom's handshake on the SIO FIFO, as on Arm. The word of
the vector table is the value of `mtvec`. `sev` and `wfe` become `h3.unblock` and
`h3.block`, two hints of the Hazard3 (pico-sdk, `hardware/hazard3/instructions.h`).

## Building

```sh
brew install riscv64-elf-gcc            # macOS: GCC 16.2, as for Arm
sudo apt install gcc-riscv64-unknown-elf   # Debian / Ubuntu: GCC 14.2 on Ubuntu 26.04
cd Escapement/CORTEX-Mx/RP2350/Examples/pico2
make ARCH=riscv                         # hard kernel, EDF, into build-riscv/
make ARCH=riscv KERNEL=SOFT             # the soft kernel
make ARCH=riscv SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING
make ARCH=riscv LIVE=4                  # the pool of live tasks, and LiveTasksPico2
make ARCH=riscv KERNEL=XH3EDF           # the kernel on escapement-core's Xh3edf
make ARCH=riscv KERNEL=XH3EDF SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING   # not on the SoC
make ARCH=riscv KERNEL=XH3EDF LIVE=4    # its pool of live tasks: LiveTasksPico2 alone
make ARCH=riscv KERNEL=XH3EDF BUDGET=1  # its budgets of cycles, and BudgetPico2
make ARCH=riscv KERNEL=XH3EDF WINDOWS=1 # its windows of registers, and WindowsPico2
make ARCH=riscv KERNEL=XH3EDF LEAD=1    # its periodic tasks released a tick early
make ARCH=riscv KERNEL=XH3EDF FIRM=1    # its (m,k)-firm tasks, for a unit with EDF_MK
make ARCH=riscv KERNEL=XH3EDF BUDGET=1 UMODE=1   # its tasks in user mode, and UserPico2
make ARCH=riscv RISCV_CROSS_COMPILE=riscv64-unknown-elf-   # Ubuntu's toolchain
```

The base is RV32IMAC with Zicsr and Zifencei, and `-mstrict-align`. It asks a RISC-V
core of 32 bits for multiplication and division, atomics, compressed instructions, the
control registers and `fence.i`. The Hazard3 has more extensions, which the pico-sdk
uses (Zba, Zbb, Zbs, Zbkb, Zca, Zcb, Zcmp). With them, the images are 1.1 to 1.5 %
smaller (2026-11-06). The port keeps the base.

The images run from SRAM only. `FLASH`, `TRACE`, `WCET` and `SLEEP_GATE` are refused
under `ARCH=riscv`, as are `DEEP`, `RUN`, `RUN_VSEL` and `PHASE_PERIODS`, which only
`SleepPico2` reads, an image `ARCH=riscv` does not build (#90). So is `KERNEL=PA`:
the power-aware kernel runs on the Arm cores since 2026-12-14, not yet on the Hazard3
(#23). `LIVE=4` is taken, and builds `LiveTasksPico2` ("Tasks created while the kernel
runs" below).

`KERNEL=XH3EDF` builds the kernel that gives scheduling to Xh3edf, the unit of
escapement-core's Hazard3 (#207, `api.md`, "On escapement-core's Hazard3"). The RP2350
has no such unit: its images run on escapement-core's SoC, not on the Pico 2. The kernel
is experimental: while no ULX3S, the FPGA board that carries that SoC, is on the bench,
a release does not hold it to the 8 hours of endurance, and ships none of its images
(`CLAUDE.md`, "Before a release", item 3). This kernel takes EDF, and DM for a unit
built with `EDF_DM` 1, which that SoC's is not yet: its start returns there. It builds
the examples the hard kernel builds there but the two made for the PPK2, `IdlePico2` and
`BusyPico2`. It builds `LatencyTickPico2` besides, `BudgetPico2` with `BUDGET=1`,
`WindowsPico2` with `WINDOWS=1` and `UserPico2` with `BUDGET=1 UMODE=1`. With `LIVE=4`
it builds `LiveTasksPico2` alone, and refuses another image even named: the pool takes
four of the unit's eight slots, and `SoakPico2`, whose eight tasks fill them, does not
check its creations. It takes `LIVE` from the command line only: from the environment, a
`LIVE=4` left there would build that image alone without a word.

The CI builds the four variants of the hard and soft kernels under EDF and DM, `LIVE=4`,
`KERNEL=XH3EDF` and `KERNEL=XH3EDF LIVE=4`, these two with `BUDGET=1`, with `WINDOWS=1`,
with both, and with `BUDGET=1 UMODE=1` without `WINDOWS=1` and with it, four with
`LEAD=1`, two with `FIRM=1`, one of them under DM, and two others under DM, with
Ubuntu's GCC 14.2, and checks that a rebuild gives the same bytes (job `riscv`).
Homebrew publishes no `riscv64-elf-gcc` for Linux.

## On the board

Neither Renode nor QEMU has the RP2350's Hazard3 and its interrupt controller. The board
is the check. escapement-core's simulated SoC runs the Hazard3's RTL with the RP2350's
peripherals at their addresses, but with 64 KB of SRAM, not the RP2350's 520 KB. An
image linked for it served before the board for the stack's guard (below), and the
images of the kernel on Xh3edf, which the RP2350 cannot run, run there ("The kernel on
Xh3edf" below).

A RISC-V image is loaded from the Arm side. The tools then ask the bootrom for a RAM
image boot, through the watchdog's scratch registers. The bootrom finds the IMAGE_DEF in
SRAM and switches both cores to RISC-V. The Results are read through core 0's RISC-V
debug, without stopping it. `tools/pico2_check.py`, `pico2_uart.py`, `pico2_soak.py`,
`pico2_latency.py` and `soak.py` know a RISC-V image by its ELF header and do this on
their own; `tools/endurance.sh` runs SoakPico2 so as `riscv-hard` and `riscv-soft`.
Two traps:

- after a RISC-V image, OpenOCD cannot examine the Cortex-M33, and `reset halt` fails.
  A `rescue_reset` first gives it back;
- `reset halt` leaves VC_CORERESET set in DEMCR. A reset then stops the core in the
  bootrom before it reads the scratch registers. The tools clear DEMCR before resuming.

The board CI runs the six examples and the UART on the Hazard3 cores too, on images the
CI builds with Ubuntu's GCC 14.2 (`board/pico2`, `tools/board_ci.md`). The table below
was checked by hand, on images built with GCC 16.2. Its last line also ran the CI's
images, built with GCC 14.2.

| Date | What | Result |
|---|---|---|
| 2026-11-05 | `TaskLEDPico2`, hard kernel | runs at 150 MHz, no fault |
| 2026-11-05 | the PMP guard | a store to the first and the last word of the 1 KB faults, one on each side does not |
| 2026-11-05 | `IPCPico2` | passes; a mutant that does not restore `s5` changed 2,861 registers, caught |
| 2026-11-05 | `UARTEchoPico2`, `UARTSendersPico2` | pass |
| 2026-11-05 | `TestTimerEventPico2` | 20.1 and 19.7 % (Arm: 20.2 and 20.2) |
| 2026-11-06 | the six examples of `pico2_check.py` | pass, under the hard kernel with EDF and with DM, and the soft kernel with EDF and with DM |
| 2026-11-06 | `SoakPico2`, its writer on core 1 | 2,399 s, two wraps, no error; the pulse at most 50 µs late |
| 2026-11-06 | `SoakFirmPico2`, EDF and DM | 10 min each, no error; about 40 % of the optional instances dropped; every mandatory one on time |
| 2026-11-07 | the part of `board/pico2` on the Hazard3 cores: on the CI's images (GCC 14.2), then again with core 1's stack aligned to 16 bytes (GCC 16.2) | the six examples and the UART pass, in 80 s |

The litmus tests found no access reordered between the Hazard3 cores, with or without a
`fence`. There were 2.56 million rounds of each test, on 2026-11-06. That shows nothing
was reordered then. It does not prove the cores never reorder.

A test is worth something only if the cores' accesses overlap. The random wait between
rounds must then shift one core against the other by single cycles. Its loops on the
Hazard3 cost 2 or 4 cycles a turn, so the shift kept the parity it had at boot. On some
boots, SB never overlapped, and `board/pico2` failed (#80). The wait now jumps into a
row of 31 four-byte `nop`. The image measures 1 and 31 of them, and `pico2_check.py`
reads the counts. It fails if 1 takes an even count of cycles, or 31 take fewer than 31.
A mutant with two `nop` a step failed. On 2026-11-07, 1 `nop` took 1 cycle and
31 took 32. Three boots of 3.56 million rounds each found nothing reordered, and SB
overlapped in some 156,600 rounds each time.

The place of the code counts too. #102 grows the kernel linked before the example.
Before the rounds were aligned, it moved them by 0x318 bytes. On 2026-11-26, MP then
never overlapped in 3.4 million rounds, on four boots of four, and `board/pico2` failed
on #105. Now the rounds of each core sit in a function aligned on 64 bytes. The size of
the kernel no longer moves them modulo 64 bytes. A row of `c.nop` before the loop of
core 0 sets its place. On 2026-11-28, rows of 0 to 31 each ran one boot, without and
with #102. The images were built by the CI's image, with GCC 14.2.0. The result repeated
every 8 `c.nop`, the same on both. With 1 to 5, every test overlapped. With 0, SB and MP
never did. With 6, MP never did, and with 7, SB. The row has 4: there, the test that
overlapped the least did so the most often. With it, every test overlapped in 8 boots of
3.4 million rounds, MP the least, in 106,000 rounds. Another compiler may place the loop
elsewhere and need another row.

`tools/check_order.py` reads the RISC-V objects too, since 2026-11-07 (#78). It turns
each RISC-V instruction into the Arm one it already reads. `fence rw,rw` is the barrier.
A call is an `auipc` and a `jalr`. A variable is named by its relocations. The CI runs
it on the four variants of the hard and soft kernels under EDF and DM, `LIVE=4`,
`KERNEL=XH3EDF` and `KERNEL=XH3EDF LIVE=4`, these two with `BUDGET=1`, with
`WINDOWS=1`, with both, and with `BUDGET=1 UMODE=1` without `WINDOWS=1` and with it,
four with `LEAD=1`, and two under DM, built with GCC 14.2.
`tools/check_order_mutants.sh` with `ARCH=riscv` removes each barrier in turn. It also
moves or removes the stores of a task that the timer interrupt relies on. On 2026-11-07,
with GCC 16.2, the check caught the 9 barriers of the slot buffers, the 7 of the queue,
and the 5 mutants of the stores. On 2026-12-05, the compiler barriers of the hard and
the soft kernel were left out in turn on these builds. One of those marked as equivalent
is needed there, on the Hazard3 cores only: without the second barrier of the hard
kernel's `OSEndTask`, GCC stores `_OSNoSaveContext` after the task leaves the ready
queue, and the check catches it. The script has a mutant of that order since, "flag
after the unlink". See `method.md`, "2026-12-05: the barriers on the Hazard3 cores".

## The stack's guard

`StackGuardPico2` overflows core 0's stack on purpose. Under `ARCH=riscv` a level takes
528 bytes, an array of 512 as on the Pico and `ra`, aligned to 16: a frame well under
the region's 1 KB does not step over it.
The PMP region must refuse a store of the recursion. The port's exception handler then
stores `mcause`, `mepc` and `mtval` in `_OSFault`, and stops there. The Hazard3's
`mtval` reads 0, so the address refused is not recorded: the witness is the cause, 7,
at an instruction of the recursion.

On 2026-12-17 it ran first on the simulated SoC of escapement-core, which runs the
Hazard3's RTL with its PMP, and has 64 KB of SRAM. The image was linked for that size,
with no other change:

| | `Depth` | `_OSFault` | `Sentinel` |
|---|---:|---|---|
| With the region | 112 | cause 7, a store refused, at the store to `frame[0]` | kept |
| The region left open | 115 | cause 2, an illegal instruction, in the code run over | 0x73737373 |

That was the hard kernel under EDF. With the region, the hard kernel under DM gave
the same, 112 levels deep, and the soft kernel under EDF the same fault, 108 levels
deep.

Without the region the stack went three levels further, through the globals and into
the code. On the Cortex-M33 `Sentinel` was no witness (roadmap, "A stack that faults");
here it was written over.

`tools/pico2_check.py DIR --only StackGuardPico2` reads the same on a board: `Depth`,
`Sentinel`, and `_OSFault` on the Hazard3 or the CFSR and the HFSR on the Cortex-M33,
where it wants STKOF and FORCED. The same day it passed on the Pico 2 of the bench
(probe3), with the image of `make ARCH=riscv` and that of `make`, both under the hard
kernel and EDF:

| Cores | `Depth` | The fault | `Sentinel` |
|---|---:|---|---|
| Hazard3 | 996 | `mcause` 7, a store refused, `mepc` in `Recurse` | kept |
| Cortex-M33 | 513 | HardFault, CFSR STKOF, HFSR FORCED | kept |

The board CI does not run it.

## Tasks created while the kernel runs

`make ARCH=riscv LIVE=4` gives the hard kernel under EDF its pool of four tasks
created and deleted while it runs (`EscapementHard.h`, "LIVE TASKS") and builds
`LiveTasksPico2`, as on the Arm cores: the kernel's code for the pool is the same, and
the example needed only to leave `VTOR` alone. `tools/pico2_check.py DIR --only
LiveTasksPico2` holds it to the criteria of `escapement_pico2.robot`. On the Pico 2 of
the bench (probe3), 2026-12-17, read by an OpenOCD started 2 s after the load: 1,046
instances of the 2 ms manager on the Hazard3, 2.09 s; 1,056 on the Cortex-M33, 2.11 s.

| Cores | Created | Deleted | Instances of the workers | Fifths refused, slot creations refused | Late, ghosts, errors | Blocks |
|---|---:|---:|---:|---|---|---:|
| Hazard3 | 654 | 654 | 6,148 | 131, 0 | 0, 0, 0 | 4 |
| Cortex-M33 | 661 | 659 | 6,202 | 132, 0 | 0, 0, 0 | 4 |

The board CI does not run it.

## The kernel on Xh3edf

escapement-core's Hazard3 has Xh3edf, a unit that schedules by earliest deadline first,
or by deadline-monotonic priorities when built with `EDF_DM` 1. The SoC's unit is not,
and an image under DM does not start there.
`make ARCH=riscv KERNEL=XH3EDF` builds `EscapementHardXh3edf.c` on it (#207, `api.md`,
"On escapement-core's Hazard3"), with a layer of its own in `Escapement/RISC-V/`:

- `Escapement_Xh3edf_a.S`, the handler, derived from escapement-core's `sw/edf/edf_a.S`.
  The external interrupt serves the devices through `_OSIOHandler`, and claims the
  unit's lines: the tasks run inside it, on one stack, the user tasks of `UMODE=1` on
  another, each preempted by the line of the depth above. `OSEndTask`, and
  `OSSuspendSynchronousTask` for an event-driven task, call `_OSXh3edfEndTask` masked,
  which ends the task on top and claims the next; a user task ends by returning, a call
  that the exceptions' handler takes, which ends it and claims the next the same way.
  The core's timer interrupt, which the unit's overruns raise, takes them to
  `_OSXh3edfOverrun`, above the devices.
- `Escapement_Xh3edf.c` sets the lines, that of depth d at the core's priority d, 0 to
  7, and `Escapement_RISCV.h` gives the devices 8 to 15, 11 to 15 with `WINDOWS=1`.
  With `FIRM=1`, each of these starts one higher.
  `Escapement_RISCV.c` leaves the soft timer interrupt out.
- `RP2350/Escapement_Xh3edf_Timer.c` reads the kernel's time from the unit's.

The RP2350 has no such unit: the images run on escapement-core's SoC, which its
`make -C sw/edf port PORT_KERNEL=XH3EDF` builds from this Makefile with a linker script
of 64 KiB. A tick is 150 cycles. On the SoC, at 18.75 MHz, that is 8 us, the unit's
time and not TIMER0's. On 2026-12-20, the images of the code before #217, with its
event-driven tasks, on its simulated SoC (`soc_sim`):

| Image | Result |
|---|---|
| `LatencyPico2` | 100 instances, 68.0 cycles from the idle loop's stamp to the task, 68 to 69; the soft timer's port of v0.2.0, hard kernel, took 460.0 there on 2026-12-15 (escapement-core's `docs/results.md`) |
| `TaskLEDPico2`, 3.5 million cycles | the probe's 1,000 ticks exact, counted in ticks (escapement-core's `tools/check_gpio.py --cycles-per-us 150`); the LED and the tasks' pins as on the soft timer's port |
| `StackGuardPico2` | Depth 110, `_OSFault` 7 at `Recurse`'s store, Sentinel kept, as on the soft timer's port, where `Depth` was 112 on 2026-12-17 ("The stack's guard" above) |

With the budgets of cycles, `BUDGET=1` (`api.md`), on the same simulated SoC on
2026-12-24, `LatencyPico2` took 68.0 cycles, as the same code without them, and
`BudgetPico2` passed escapement-core's `tools/check_budget.py`, told by `--chained 16`
to allow the 16 cycles below. A task preempted 6 or 7 times counted 45,062 to 45,070
cycles. The hook was called for the three instances past their budget and for no other,
3 or 4 cycles past it. The count of a task holds 54 cycles besides its own, the
handler's before it and the call that reads it, or 38 when it starts at the end of
another.

With the core's windows of registers, `WINDOWS=1` (`api.md`), `LatencyPico2` took 40.0
cycles there on 2026-12-22, 39 to 40 over 30 instances, where the same code without the
option took 68.0, 68 to 69; the handler has not changed since. `WindowsPico2` reached
its deepest nesting, 8 tasks then 5 peripherals' interrupts, in each of its 4 rounds,
with no register changed and no overflow, on 2026-12-24. With its code changed to leave
the windows off, it found registers changed in 12 checks; changed to give the
peripherals 8 levels, it stopped on the overflow; to give its five peripherals one
level, `Deepest` stayed at 0. `BudgetPico2`, built with `BUDGET=1 WINDOWS=1`, passed the
same day without those 16 cycles allowed: the count of a task holds 45 cycles besides
its own, or 39 when it starts at the end of another.

With the periodic tasks released a tick early, `LEAD=1` (`api.md`), `LatencyTickPico2`
counted there on 2026-12-27, from the tick of the arrival to the task, over 18
instances, none before its arrival:

| `LatencyTickPico2` | Without | `LEAD=1` |
|---|---|---|
| `KERNEL=XH3EDF` | 68.5 cycles, 68 to 69 | 10.3, 10 to 11 |
| `WINDOWS=1` | 38.0 | 9.1, 9 to 10 |
| `BUDGET=1 UMODE=1` | 79.0 | 13.0 |
| `BUDGET=1 UMODE=1 WINDOWS=1` | 49.0 | 14.0 |

Its period was cut from 1,000 ticks to 100, for the length of the simulation.
`UserPico2` and `WindowsPico2` passed with `LEAD=1` too. The first instance of
`BudgetPico2`'s task 1, at 0, cannot be released early and counts the whole handler, 60
cycles besides its own, where the 39 others count 33 or 34: `tools/check_budget.py`
passes it with `--chained 20`. With `UMODE=1` the first counts 66, the others 39 or 40,
and the tool, whose limit is 60, fails; with the windows too, 55, then 37 or 38, it
passes.

With the tasks in user mode, `BUDGET=1 UMODE=1` (`api.md`), `UserPico2` found no error
there on 2026-12-24, without the windows and with them, in runs of 320,000 cycles: 14
faults ended the instances they came in and nothing else, a 15th started the idle code
again, a task that masked the interrupts and looped was ended by its budget, and the
kernel's memory stayed as it was. It found the errors of four kernels broken on purpose:
without `MWINDOWS`'s KEEP bit, without the end of a task whose budget is told in
another, with all the SRAM open to user mode, and with a budget spent as an instance
ends left to end the next. A fifth was this port's own until that day: a user task that
set its stack pointer to 0 passed for machine mode at its next interrupt, and the image
never finished.
`LatencyPico2`, whose task stays in machine mode, took 80.0 cycles with the option, 79
to 80 over 30 instances, for 68.0 without; with the windows too 49.1, 49 to 51, for
40.0. Each trap then finds which mode it came in, and which stack to take.

On 2026-12-19, before the event-driven tasks, the three images of the table gave the
same, but `Depth` 112, again on 2026-12-20. The code before those tasks takes less
memory: its `_OSStackGuard` is at 0x20000c00, that of the code with them at 0x20001000,
which leaves the latter a stack 1 KiB shorter. On escapement-core's `sim/rp2350`
`tb-edf`, one core on the RP2350's bus, its wait states and the contention of the core's
two ports, `LatencyPico2` linked for the RP2350 measured 70.8 cycles, 70 to 72, on
2026-12-19, on the code before the event-driven tasks. `TaskWrapPico2` was not run in
simulation: the kernel's time, the unit's read modulo 2^30, crosses 2^30 after 2^30
ticks, 2.4 h of the SoC. It ran on the board (below).

The examples of the event-driven tasks, the queues and the buffers ran on the SoC on
2026-12-19 and 20, their images byte for byte those of the code before #217, with no
fault and no deadline missed:

| Image | Result |
|---|---|
| `IPCPico2`, 8 million cycles | 725 records put and taken in order; 41 reads of the buffer, none repeated or torn |
| `FIFOCoresPico2`, 30 million | 500 and 500 written, their sums and squares right, none torn or out of order |
| `FourSlotCoresPico2`, `ThreeSlotCoresPico2`, 40 million, `--tick-cycles 150` | 8,543 reads each, none torn or going back |
| `LitmusPico2`, 45 million | 53,390 rounds a test or more, no weak outcome (escapement-core's `tools/check_litmus.py`) |
| `UARTEchoPico2`, `UARTSendersPico2` | 1,675 bytes echoed unchanged; 1,675 lines whole on the port |
| `SuspendPico2`, 100 instances | 252 cycles each |
| `TestTimerEventPico2`, 12.8 million, `--tick-cycles 150` | `check_gpio.py --cycles-per-us 150` passes |
| `SoakPico2`, 160 million, `--tick-cycles 150` | two heartbeats, its eight parts active, no error |

The examples count their periods in the kernel's ticks, the unit's of 8 us, and their
timer events in TIMER0's microseconds: `TestTimerEventPico2`'s pins keep their times
only with `--tick-cycles 150`, which makes the two one. `SoakPico2`'s heartbeat, a
period of 10^6 ticks, takes 8 s of the SoC, past its watchdog of 3 s, counted in the
microseconds of its own tick: without `--tick-cycles 150`, the watchdog resets the SoC
before the second heartbeat (40 million cycles, one heartbeat, no error). No example
signals an event from core 1. The `soc_sim` of then stopped at the first word of
`Results` once written unless `Results` had 5 words: the images ran with the symbol
renamed (`objcopy --redefine-sym`), their bytes the same. Since escapement-core#3,
merged into its `integration` on 2026-12-20, `soc_sim --no-stop` runs such an image
to `--cycles` as it is.

With `LIVE=4`, `LiveTasksPico2` ran on the SoC on 2026-12-20, 20 million cycles at the
native tick, built from the code before #217, once `Uncounted` and `SlotEnded` were
written, with the `soc_sim` of escapement-core's `soc-sim-no-stop` (36b31e0, its option
`--no-stop`, made for beber007/escapement-core#2, merged since by escapement-core#3),
the symbol left as it is: 67 instances of the manager, 44 creations, 40 deletions, 394
instances of the workers, 9 fifth workers refused, four blocks handed out, and no
refusal of a slot's creation, no instance late or due after its deletion, no wrong
answer. The periods the example counts in microseconds, the manager's 2,000 and the
workers', and its bound `LATE_US`, 200, are ticks there, 8 us each: the manager's period
is some 16 ms, the bound 1.6 ms, and the run some 133,000 ticks. The image built from
the tree the run's was built from and the image of the code just before #217 are the
same, byte for byte (`objcopy -O binary`, 2026-12-20): only comments, a message of
`#error` and the Makefile's guards changed then.

The images first ran on a board in the night of 2026-12-24: a ULX3S, escapement-core's
SoC at 18.75 MHz. The table gives the runs of 2026-12-25, on a bitstream made from
escapement-core's d71cc6f, with images built from this repository's 47c28b05.
escapement-core's `docs/results.md`, "Escapement's kernel on Xh3edf, and the rest
again", has the whole of it:

| Image | On the ULX3S |
|---|---|
| `LatencyPico2` | 68.0 cycles, 68 to 69; 39.0, 38 to 41, with `WINDOWS=1`; 80.0, 79 to 80, with `BUDGET=1 UMODE=1`, and 49.0, 49 to 51, with the windows too |
| `LatencyPico2`, the soft timer's port, hard kernel | 460.0 cycles |
| `SuspendPico2` | 252 cycles at every instance; 221 with `WINDOWS=1` |
| `BudgetPico2`, `UserPico2`, `WindowsPico2` | pass |
| `IPCPico2`, `FIFOCoresPico2`, `StackGuardPico2` | pass |
| `LiveTasksPico2`, an hour, `WINDOWS=1` | 140,627 tasks created and 140,625 deleted, 1,293,756 instances of them, none late nor due after its deletion, no wrong answer |
| `TaskWrapPico2` | past 2^30 ticks, at 2 h 23 min: the probe toggled at each of its 400 s, 21 times before and 4 after. On an earlier bitstream, whose unit lacked a bit of `EDFCFG` that this kernel does not write |

`SoakPico2` was not judged there, for the watchdog told above: the kernel has had no
endurance run on a board longer than those.

The early release ran there on 2026-12-27, on a bitstream of escapement-core 0.2.0.
`LatencyTickPico2`, at its period of 1,000 ticks, gave the figures of the simulation
over some 1,250 instances a build, none before its arrival: 68.5 cycles without the
option and 10.3 with it, 38.0 and 9.0 with `WINDOWS=1`, 79.0 and 13.0 with `BUDGET=1
UMODE=1`, 49.0 and 14.0 with the windows too. `BudgetPico2`'s task 1 counted besides its
own cycles 33 to 60 with `LEAD=1`, 37 to 55 with `UMODE=1 WINDOWS=1` too, and 39 to 66
with `UMODE=1` alone, where the tool passes it with its limit raised to 66. `UserPico2`
and `WindowsPico2` passed. `LiveTasksPico2` ran 20 s with `LEAD=1`, with the windows and
without, 784 tasks created and 782 deleted each time: no instance late, early or due
after its task's deletion.

#217, merged on 2026-12-22, changed `_OSXh3edfOverrun`, which now clears the high half
of `EDFOVR` too: every image of `KERNEL=XH3EDF` differs from those of the runs on the
simulated SoC of 2026-12-20. There, `LatencyPico2` alone was run again, on 2026-12-24:
68.0 cycles, as before. The runs with `BUDGET=1` are of the code after it. The function
runs only when a bit of `EDFOVR` is set; but the code after it moves, and placement
alone moves a latency: escapement-core's own `LatencyEDF` went from 40.0 to 43.0 cycles
on the SoC when its overrun handler moved the code, on 2026-12-13 (its
`docs/history.md`), and measured 43.0 again on 2026-12-15 (its `docs/results.md`, "On
the SoC").

## Measurements

On the Pico 2, at 150 MHz, under the hard kernel and EDF, on 2026-11-06.

**A scheduling round.** From the alarm's handler to the next call of `_OSSetTimer`,
which arms the next deadline or finds it passed, counted in cycles of the core: the
DWT's CYCCNT on the Cortex-M33, `mcycle` on the Hazard3. It is built with
`ESCAPEMENT_MEASURE_SCHEDULING_COST` (`Escapement_Config.h`).

| Example | Cortex-M33 | Hazard3 |
|---|---:|---:|
| `TaskLEDPico2`, three tasks | 294.9 cycles (min 260, max 919) | 286.2 (min 255, max 849) |
| `LatencyPico2`, one task | 230 | 231 |

These figures and those with the counters below come from before #154, which changed how
a round closes. The rounds cost the same within 3 %. The timer read 1.28 µs and 2.17
µs for the same rounds of `TaskLEDPico2`. The timer counts whole microseconds, and the
round falls at a different phase against them on each core (#76).

On 2026-12-14, after #154, on the Cortex-M33 alone, 10 s of `TaskLEDPico2` under the
hard kernel and under the power-aware one. A first run on 2026-12-09, on a base before
release 0.2, gave the same but for 306.4 cycles under the hard kernel:

| Kernel | Cortex-M33 |
|---|---:|
| hard, EDF | 306.3 cycles (min 271, max 937) |
| power-aware, OTE | 367.0 cycles (min 331, max 1,009) |

The power-aware kernel costs 61 cycles more a round. The Hazard3 has no power-aware
kernel yet (#23), and was not measured again.

**From the alarm to the task.** `LatencyPico2` counts the cycles from the alarm of an
arrival to the first instruction of its task. Its idle task stores the cycle counter in
a loop of three instructions, and the task reads the counter as it starts. The count
starts when the core leaves that loop. The path of the alarm from the timer to the core
is not in it. `tools/pico2_latency.py` runs it.

| | Cortex-M33 | Hazard3 |
|---|---:|---:|
| Alarm to task | 371 cycles, 371 to 373 (2.47 µs) | 474 cycles, 473 to 476 (3.16 µs) |
| The same, with the counters of the round | 452 | 531 |

The round costs the same on both. So the difference is the entry of the interrupt and
the context switch: 103 cycles, or 79 with the counters of the round. The Hazard3 saves
in software what the Cortex-M33 stacks in hardware.

**The suspension of an event-driven task.** `SuspendPico2` counts the cycles from the
call of `OSSuspendSynchronousTask` to the task it preempted running again, no signal
pending (#102). `tools/pico2_latency.py` runs it. On 2026-11-22, the first line with
the hard kernel of `main` at abdce7c, the second with that of #102:

| | Cortex-M33 | Hazard3 |
|---|---:|---:|
| The task suspends itself, interrupts masked (before #102) | 259 cycles, 256 to 259 | 307 cycles, 307 to 307 |
| The timer's handler suspends it (#102) | 440 cycles, 437 to 440 | 555 cycles, 555 to 555 |

The suspension takes 181 cycles more on the Cortex-M33 (1.21 µs), 248 on the Hazard3
(1.65 µs): the handler's round and the context switch, against the task's own steps and
the context switch. With a signal pending, that round already happened before.

**Sizes.** `text` in bytes, with GCC 16.2. The extensions are those of the pico-sdk
listed under "Building".

| | Cortex-M33 | Hazard3, RV32IMAC | Hazard3, extensions |
|---|---:|---:|---:|
| `TaskLEDPico2` | 4,596 | 4,864 | 4,792 |
| `IPCPico2` | 6,352 | 7,352 | 7,248 |
| `SoakPico2` | 8,848 | 10,008 | 9,864 |
| `FIFOCoresPico2` | 5,232 | 5,696 | 5,632 |
| the context switch and the handlers, in assembly | 112 | 612 | 610 |

**Not measured yet.** The current of the two pairs of cores compared, with the PPK2.
`IdlePico2` and `BusyPico2` are one program, a task every 100 ms; between its instances
the first sleeps in WFI and the second computes (`IdlePico2.c`). Both ran on the
Hazard3 of the Pico 2 on 2026-12-30, loaded by `tools/pico2_sleep_load.sh`: 101
instances in 10.2 s, each start on its period to the microsecond. On the Cortex-M33,
`IdlePico2` was measured in October (`roadmap.md`, "Sleep on the RP2350, measured and
gated"), core 1 held off by the loader; the image now has core 1 wait in the bootrom on
both.
