<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/banner-dark.svg">
    <img src="docs/images/banner-light.svg" alt="Escapement — tickless EDF and DM real-time kernel for microcontrollers" width="100%">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/beber007/escapement/actions/workflows/build.yml"><img src="https://github.com/beber007/escapement/actions/workflows/build.yml/badge.svg" alt="build"></a>
  <a href="https://scorecard.dev/viewer/?uri=github.com/beber007/escapement"><img src="https://api.scorecard.dev/projects/github.com/beber007/escapement/badge" alt="OpenSSF Scorecard"></a>
  <a href="https://github.com/beber007/escapement/commit/soak-pico"><img src="https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fapi.github.com%2Frepos%2Fbeber007%2Fescapement%2Fcommits%2Fsoak-pico%2Fstatuses%3Fper_page%3D1&query=%24%5B0%5D.description&label=Pico%20endurance&color=2f6f9f&cacheSeconds=600" alt="Pico endurance"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-permissive-3fb950" alt="licence"></a>
</p>

<p align="center">
  <a href="docs/getting-started.md">Run it</a> ·
  <a href="docs/api.md">Write an application</a> ·
  <a href="docs/results.md">Measurements</a> ·
  <a href="docs/README.md">Documentation</a> ·
  <a href="https://beber007.github.io/escapement-forth/">Try it in a browser, from Forth</a>
</p>

Escapement is a real-time kernel in C, for microcontrollers with a few kilobytes of RAM.
Each task gives its period and its deadline. An application chooses how they are
scheduled. With EDF (earliest deadline first), the task with the nearest deadline runs
first. With DM (deadline monotonic), each task has a fixed priority, higher for a
shorter deadline. It can miss a deadline that EDF keeps, as below. The examples here
choose EDF; an application that does not choose gets DM.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/edf-dm-dark.svg">
  <img src="docs/images/edf-dm-light.svg" alt="Two tasks at 94 % of the processor: under EDF every deadline is kept; under deadline-monotonic scheduling the second task is unfinished at 80, its deadline" width="100%">
</picture>

<sub>Both halves are drawn from runs of the kernel.
[How it schedules](docs/scheduling.md) explains them.</sub>

The timer is set for the next release of a task, with no periodic tick. When nothing is
left to run, the processor sleeps until then.

There are three kernels to choose from, and an experimental fourth for the RISC-V core
[escapement-core](docs/riscv.md#the-kernel-on-xh3edf):

- **Hard**: every deadline is to be met. With four periodic tasks, it takes [5,108
  bytes](docs/build.md#examples-and-footprint) of code on a Cortex-M0+.
- **Soft**: a task may say how many of its runs can be dropped. Under overload, the
  kernel drops only those. The others keep their deadlines if the algorithm chosen can
  schedule them.
- **Power-aware**: the kernel slows the processor down, but only as far as every
  deadline still holds. It runs on the Pico, the Pico 2's Arm cores and the STM32U3.
  Whether it saves energy depends on the chip ([measured on
  four](docs/scheduling.md#energy-management-driven-by-the-scheduler)).

To drop runs or to slow down, the kernel relies on the longest execution time that each
task declares.

## Where it runs

| Board | Processor |
|---|---|
| Raspberry Pi Pico | RP2040, Cortex-M0+ |
| Raspberry Pi Pico 2 | RP2350, Cortex-M33 or RISC-V (Hazard3) |
| Arduino UNO Q, NUCLEO-U575ZI-Q | STM32U5, Cortex-M33 |
| NUCLEO-U385RG-Q | STM32U3, Cortex-M33 |

[Run it](docs/getting-started.md) has the commands for a Pico, for an Arduino UNO Q, and
for the [Renode](https://renode.io) emulator if you have no board.

## An application

A whole program for the Pico, with the hard kernel, which blinks its LED. Periods and
deadlines are in microseconds. The CI builds it from this page and checks under Renode
that the LED blinks at 1 Hz. The rest of the API is in [`docs/api.md`](docs/api.md).

<details>
<summary>The program</summary>

```c
#include "Escapement.h"

#define VTOR             *((volatile UINT32 *)0xE000ED08)
#define RESETS_RESET     *((volatile UINT32 *)0x4000C000)
#define RESETS_DONE      *((volatile UINT32 *)0x4000C008)
#define IO_AND_PADS      ((1u << 5) | (1u << 8))
#define GPIO25_CTRL      *((volatile UINT32 *)0x400140CC)
#define SIO_GPIO_OE_SET  *((volatile UINT32 *)0xD0000024)
#define SIO_GPIO_OUT_XOR *((volatile UINT32 *)0xD000001C)

static void Blink(void *argument);

int main(void)
{
  extern void (* const CortexMxVectorTable[])(void);
  VTOR = (UINT32)CortexMxVectorTable;   /* the image runs from SRAM */
  OSInitializeSystemClocks();           /* crystal, PLL, 125 MHz */
  RESETS_RESET &= ~IO_AND_PADS;         /* the GPIO out of reset */
  while ((RESETS_DONE & IO_AND_PADS) != IO_AND_PADS);
  GPIO25_CTRL = 5;                      /* GPIO 25, the LED, driven by the SIO */
  SIO_GPIO_OE_SET = 1u << 25;
  OSCreateTask(Blink,0,500000,500000,NULL);   /* every 0.5 s, due within it */
  return OSStartMultitasking(NULL,NULL);
}

static void Blink(void *argument)
{
  SIO_GPIO_OUT_XOR = 1u << 25;          /* the LED, toggled */
  OSEndTask();
}
```

The addresses are the RP2040's registers (datasheet, sections 2.14, 2.19 and 2.3.1.7).

</details>

## How it is checked

This project is developed with the help of an AI, so what it writes is checked by other
means: tests on the host, exhaustive models, the emulator, the boards and a frequency
counter ([`docs/verification.md`](docs/verification.md)).

## Origin and licence

The name comes from watchmaking. The escapement releases the energy of the mainspring in
regular steps. The scheduler releases the processor to its tasks in the same way.

Escapement continues ZottaOS, a real-time kernel that Claude Evéquoz and Bertrand Hurst
developed at the MIS institute of the HEIG-VD. Its code last changed in 2014, and it was
published on GitHub in 2016. Its sources and its user manual of May 2012 stay in the
archived repository [beber007/zottaos](https://github.com/beber007/zottaos). Escapement
takes the kernel up again as a personal project. `LICENSE` and `NOTICE` keep the
original copyright and describe the lineage and the third-party components.
