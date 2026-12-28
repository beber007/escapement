# Documentation

The [README](../README.md) presents the project. The detail is here, by what you need:

| You want to | Read |
|---|---|
| run it, on your machine, in the emulator or on a board | [`getting-started.md`](getting-started.md) |
| write an application: tasks, events, queues and buffers, interrupts | [`api.md`](api.md) |
| build it: toolchain, options, memory footprint | [`build.md`](build.md) |
| know what Escapement shows, and what was measured | [`results.md`](results.md) |
| understand the scheduling: EDF, overload, energy, the idle task | [`scheduling.md`](scheduling.md) |
| understand the queues and the buffers without locks | [`concurrency.md`](concurrency.md) |
| find your way in the source: kernel variants, targets, tree | [`architecture.md`](architecture.md) |
| know how it is verified | [`verification.md`](verification.md) |

By board or processor:

| | |
|---|---|
| [`rp2040.md`](rp2040.md) | Raspberry Pi Pico port and hardware measurements; the Pico 2 on the board |
| [`riscv.md`](riscv.md) | the RISC-V cores: the Pico 2's Hazard3, and escapement-core |
| [`stm32u5.md`](stm32u5.md) | STM32U5 port on the Arduino UNO Q: clock, errata, endurance test, idle task in Stop 2 |
| [`stm32u3.md`](stm32u3.md) | STM32U3 port on the NUCLEO-U385RG-Q, written from its reference manual |
| [`power-aware.md`](power-aware.md) | DVFS, energy analysis, choosing a target |

For those who work on the project:

| | |
|---|---|
| [`method.md`](method.md) | how each claim was verified: levels, hypotheses that were wrong, mutants, audits |
| [`roadmap.md`](roadmap.md) | current state and open work |
| [`emulation.md`](emulation.md) | Renode, tests replayed in CI, fixes to the timer model |
| [`../emulation/renode/RP2040.md`](../emulation/renode/RP2040.md) | emulating the Pico under Renode |
| [`../test/host`](../test/host) | the scheduler built for the machine it runs on |
| [`../tools/board_ci.md`](../tools/board_ci.md) | the bench: the checks run on the boards for `main` and each pull request |
