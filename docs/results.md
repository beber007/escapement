# What Escapement shows, and what was measured

What was checked or measured, and by which means.

- EDF and DM scheduling without a periodic tick. The cost of a scheduling round is
  measured on the board ([`rp2040.md`](rp2040.md)).
- A kernel that updates its queues without masking interrupts, with three exceptions.
  The Cortex-M0+ has no load-linked/store-conditional instructions. There the port
  emulates them, and each emulated store-conditional masks interrupts for a few
  instructions. The hard kernel's pool of tasks created as it runs (`make LIVE=4`)
  masks them for a few instructions too. The experimental kernel on Xh3edf masks them
  more ([`architecture.md`](architecture.md#synchronisation)).
- Lock-free buffers and queues checked over every interleaving by small exhaustive
  models, weak memory ordering included. Each model must also catch variants broken on
  purpose. One model cut the memory barriers of a queue between two cores from fifteen
  to seven, and showed that each of the seven is needed
  ([`method.md`](method.md)).
- Voltage and frequency chosen from the declared execution times, traced on real
  silicon ([below](#on-the-silicon), [`power-aware.md`](power-aware.md)).
- An idle task that puts an STM32U5 into Stop 2 and still keeps the kernel's time to the
  microsecond, over three hours (2026-09-27, [`stm32u5.md`](stm32u5.md)). On
  an STM32U3, with the same idle task, every start stayed within 3 µs of its period
  (2026-10-12, [`stm32u3.md`](stm32u3.md)).
- The same kernel on the Arm and the RISC-V cores of one chip, the RP2350. A scheduling
  round costs the same on both, within 3 %, measured before
  [#154](https://github.com/beber007/escapement/issues/154). From the alarm to the task,
  the RISC-V cores take 103 cycles more: they save their registers in software
  (2026-11-06, [`riscv.md`](riscv.md)).
- An experimental kernel that leaves the scheduling to the processor, on
  [escapement-core](https://github.com/beber007/escapement-core), a Hazard3 with a
  scheduling unit, Xh3edf. On a ULX3S, from the arrival to the task, it takes 68 cycles
  where the kernel that schedules in software takes 460 (2026-12-25,
  [`riscv.md`](riscv.md#the-kernel-on-xh3edf)).
- Four boards, checked at each new head of `main` and of each pull request from a branch
  of this repository: a Pico, a Pico 2, an STM32U5 and an STM32U3. A change to Markdown
  files alone keeps the checks of its base, if all four passed. A board held by an
  endurance test is not checked. The bench polls GitHub for new work by itself
  ([`tools/board_ci.md`](../tools/board_ci.md)).
- In the CI, the host test runs every line of the kernels, except a few lines
  excluded with a written reason. The CI also checks the traces of random task sets
  against EDF, DM and the bound of EDF's response-time analysis
  ([`method.md`](method.md)).

## In four figures

| | |
|---|---|
| **5,108 bytes** | of code for the whole kernel plus four periodic tasks, on a Cortex-M0+ (GCC 16.2, 2026-12-08, [`build.md`](build.md)) |
| **4.0 µs** | for one scheduling round of the hard kernel on the Pico, some 500 cycles, and 12 µs at worst (2026-10-30). At 1,000 rounds a second, that is 0.40 % of the processor. Since 2026-12-07 the bench counts the cycles too, 509 with its reads, and bounds their mean at 300 to 529 on the CI's images ([#76](https://github.com/beber007/escapement/issues/76), [#154](https://github.com/beber007/escapement/issues/154)). The bench's timer gives 3.5 µs (2026-12-08). From 2026-10-13 that reading was 4.4 µs: a function call the compiler kept ([#47](https://github.com/beber007/escapement/issues/47), [`rp2040.md`](rp2040.md)) |
| **+28 ppm** | on the periods, read by an external frequency counter (2026-09-20). A Pico 2 reads the same (2026-09-29), so the error comes from the counter's reference, not from the boards ([`rp2040.md`](rp2040.md)) |
| **108,000** | task activations in three hours on an STM32U5, none off its period by a microsecond (2026-09-27). In between, the idle task entered Stop 2 454,487 times, with the kernel's clock stopped each time ([`stm32u5.md`](stm32u5.md)) |

The measurements made on a board, here and in [`scheduling.md`](scheduling.md),
[`concurrency.md`](concurrency.md) and [`verification.md`](verification.md), but for the
ULX3S's, come before the candidate of release 0.2, `v0.2.0-rc1` of 2026-12-11: each by
its date or by the change it names, and the README's badge of the Pico's endurance by
the tag of its run, `soak-pico`, on `v0.1.0`. They were made on an older version of the
code, and not again since. The board checks hold each new head of `main` to some of
their bounds: a mean of 300 to 529 cycles a scheduling round of the hard kernel on the
Pico, no record of the four-slot buffer torn between its cores, and the clocks of the
STM32U5 and the STM32U3 within 300 ppm. The sizes of the code were read again on
2026-12-25: the same.

## On the silicon

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="images/pico-dvfs-dark.svg">
  <img src="images/pico-dvfs-light.svg" alt="The power-aware kernel moving the clock of a Raspberry Pi Pico between 125, 50 and 12 MHz around its tasks" width="100%">
</picture>

The figure above shows a Raspberry Pi Pico under the power-aware
kernel, which changes the speed as the tasks run. In this trace, taken on 2026-09-23 on
the code of that day, the 1 ms probe runs at 12 MHz when it runs alone. The 10 and 20 ms
tasks run at 50 or 125 MHz, and the 60 ms task at 125 MHz. The firmware writes the trace
into RAM, and the debugger reads it without stopping a core. `tools/dvfs_figure.py`
draws the figure from [the data](data/pico-pa-trace.csv).

On this board DVFS saves little. With the idle task in WFI, it saves up to 5 %. With
the idle task in SLEEP, it saves nothing. SLEEP instead of WFI cuts the current by 73 %
(measured on 2026-10-10, [`power-aware.md`](power-aware.md)).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="images/pico-schedule-dark.svg">
  <img src="images/pico-schedule-light.svg" alt="TaskLEDPico's schedule, computed from the task set above, traced on a Raspberry Pi Pico below, at a release of all four tasks" width="100%">
</picture>

This second figure shows the same board under the hard kernel, at an instant when its
four tasks are released together. The top half is the schedule computed from the task
set and from the kernel's costs, as the trace measures them. The bottom half is the
trace (2026-09-27). They agree within 2 µs. Every response time in the trace stays under
the bound of the analysis in ZottaOS's manual: 526 µs at most, for a bound of 620
([`rp2040.md`](rp2040.md#response-times-against-their-analysis)).
