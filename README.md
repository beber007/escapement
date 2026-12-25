<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/banner-dark.svg">
    <img src="docs/images/banner-light.svg" alt="Escapement — tickless EDF and DM real-time kernel for microcontrollers" width="100%">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/beber007/escapement/actions/workflows/build.yml"><img src="https://github.com/beber007/escapement/actions/workflows/build.yml/badge.svg" alt="build"></a>
  <a href="https://scorecard.dev/viewer/?uri=github.com/beber007/escapement"><img src="https://api.scorecard.dev/projects/github.com/beber007/escapement/badge" alt="OpenSSF Scorecard"></a>
  <img src="https://img.shields.io/badge/language-C-555555" alt="C">
  <img src="https://img.shields.io/badge/RP2040-Cortex--M0%2B-c51a4a?logo=raspberrypi&logoColor=white" alt="RP2040">
  <img src="https://img.shields.io/badge/RP2350-Cortex--M33-c51a4a?logo=raspberrypi&logoColor=white" alt="RP2350">
  <img src="https://img.shields.io/badge/RP2350-Hazard3%20RISC--V-c51a4a?logo=raspberrypi&logoColor=white" alt="RP2350, RISC-V">
  <img src="https://img.shields.io/badge/STM32U5-Cortex--M33-03234b?logo=stmicroelectronics&logoColor=white" alt="STM32U5">
  <img src="https://img.shields.io/badge/STM32U3-Cortex--M33-03234b?logo=stmicroelectronics&logoColor=white" alt="STM32U3">
  <img src="https://img.shields.io/badge/emulated-Renode-2f6f9f" alt="Renode">
  <a href="https://github.com/beber007/escapement/commit/soak-pico"><img src="https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fapi.github.com%2Frepos%2Fbeber007%2Fescapement%2Fcommits%2Fsoak-pico%2Fstatuses%3Fper_page%3D1&query=%24%5B0%5D.description&label=Pico%20endurance&color=2f6f9f&cacheSeconds=600" alt="Pico endurance"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-permissive-3fb950" alt="licence"></a>
</p>

<p align="center">
  <a href="docs/architecture.md">Architecture</a> ·
  <a href="docs/method.md">Method</a> ·
  <a href="docs/api.md">API</a> ·
  <a href="docs/rp2040.md">Pico</a> ·
  <a href="docs/riscv.md">RISC-V</a> ·
  <a href="docs/stm32u5.md">STM32U5</a> ·
  <a href="docs/stm32u3.md">STM32U3</a> ·
  <a href="docs/power-aware.md">Energy</a> ·
  <a href="tools/board_ci.md">Board checks</a> ·
  <a href="docs/roadmap.md">Roadmap</a>
</p>

**A preemptive deadline-driven real-time kernel for microcontrollers with a few
kilobytes of RAM.**

- **Deadlines first.** Tasks are scheduled by earliest deadline first (EDF) or by
  deadline-monotonic priorities (DM).
- **No tick.** The timer is set for the next task release, and the processor sleeps
  until then.
- **Power-aware.** A variant lowers the processor's frequency, and its core voltage
  where the port moves it (not on the RP2350). Each task declares its worst-case
  execution time. The kernel slows down only as far as every deadline still holds when
  each task runs for that time.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/pico-dvfs-dark.svg">
  <img src="docs/images/pico-dvfs-light.svg" alt="The power-aware kernel moving the clock of a Raspberry Pi Pico between 125, 50 and 12 MHz around its tasks" width="100%">
</picture>

<sub>A Raspberry Pi Pico under the power-aware kernel, traced on the board
([details below](#on-the-silicon)).</sub>

> The name comes from watchmaking. The escapement releases the energy of the
> mainspring in regular steps. The scheduler releases the processor to its tasks in
> the same way.

## What it shows

- EDF and DM scheduling without a periodic tick. The cost of a scheduling round is
  measured on the board ([`docs/rp2040.md`](docs/rp2040.md)).
- A kernel that updates its queues without masking interrupts, with three exceptions.
  The Cortex-M0+ has no load-linked/store-conditional instructions. There the port
  emulates them, and each emulated store-conditional masks interrupts for a few
  instructions. The hard kernel's pool of tasks created as it runs (`make LIVE=4`)
  masks them for a few instructions too. The experimental kernel on Xh3edf masks them
  more ([`docs/architecture.md`](docs/architecture.md#synchronisation)).
- Lock-free buffers and queues checked over every interleaving by small exhaustive
  models, weak memory ordering included. Each model must also catch variants broken on
  purpose. One model cut the memory barriers of a queue between two cores from fifteen
  to seven, and showed that each of the seven is needed
  ([`docs/method.md`](docs/method.md)).
- Voltage and frequency chosen from the declared execution times, traced on real
  silicon ([below](#on-the-silicon), [`docs/power-aware.md`](docs/power-aware.md)).
- An idle task that puts an STM32U5 into Stop 2 and still keeps the kernel's time to the
  microsecond, over three hours (2026-09-27, [`docs/stm32u5.md`](docs/stm32u5.md)). On
  an STM32U3, with the same idle task, every start stayed within 3 µs of its period
  (2026-10-12, [`docs/stm32u3.md`](docs/stm32u3.md)).
- The same kernel on the Arm and the RISC-V cores of one chip, the RP2350. A scheduling
  round costs the same on both, within 3 %, measured before
  [#154](https://github.com/beber007/escapement/issues/154). From the alarm to the task,
  the RISC-V cores take 103 cycles more: they save their registers in software
  (2026-11-06, [`docs/riscv.md`](docs/riscv.md)).
- An experimental kernel that leaves the scheduling to the processor, on
  [escapement-core](https://github.com/beber007/escapement-core), a Hazard3 with a
  scheduling unit, Xh3edf. On a ULX3S, from the arrival to the task, it takes 68 cycles
  where the kernel that schedules in software takes 460 (2026-12-25,
  [`docs/riscv.md`](docs/riscv.md#the-kernel-on-xh3edf)).
- Four boards, checked at each new head of `main` and of each pull request from a branch
  of this repository: a Pico, a Pico 2, an STM32U5 and an STM32U3. A change to Markdown
  files alone keeps the checks of its base, if all four passed. A board held by an
  endurance test is not checked. The bench polls GitHub for new work by itself
  ([`tools/board_ci.md`](tools/board_ci.md)).
- In the CI, the host test runs every line of the kernels, except a few lines
  excluded with a written reason. The CI also checks the traces of random task sets
  against EDF, DM and the bound of EDF's response-time analysis
  ([`docs/method.md`](docs/method.md)).

## In four figures

| | |
|---|---|
| **5,108 bytes** | of code for the whole kernel plus four periodic tasks, on a Cortex-M0+ (GCC 16.2, 2026-12-08, [`docs/build.md`](docs/build.md)) |
| **4.0 µs** | for one scheduling round of the hard kernel on the Pico, some 500 cycles, and 12 µs at worst (2026-10-30). At 1,000 rounds a second, that is 0.40 % of the processor. Since 2026-12-07 the bench counts the cycles too, 509 with its reads, and bounds their mean at 300 to 529 on the CI's images ([#76](https://github.com/beber007/escapement/issues/76), [#154](https://github.com/beber007/escapement/issues/154)). The bench's timer gives 3.5 µs (2026-12-08). From 2026-10-13 that reading was 4.4 µs: a function call the compiler kept ([#47](https://github.com/beber007/escapement/issues/47), [`docs/rp2040.md`](docs/rp2040.md)) |
| **+28 ppm** | on the periods, read by an external frequency counter (2026-09-20). A Pico 2 reads the same (2026-09-29), so the error comes from the counter's reference, not from the boards ([`docs/rp2040.md`](docs/rp2040.md)) |
| **108,000** | task activations in three hours on an STM32U5, none off its period by a microsecond (2026-09-27). In between, the idle task entered Stop 2 454,487 times, with the kernel's clock stopped each time ([`docs/stm32u5.md`](docs/stm32u5.md)) |

The measurements on this page made on a board, but for the ULX3S's, come before the
candidate of release 0.2, `v0.2.0-rc1` of 2026-12-11: each by its date or by the change
it names, and the badge of the Pico's endurance by the tag of its run, `soak-pico`, on
`v0.1.0`. They were made on an older version of the code, and not again since. The board
checks hold each new head of `main` to some of their bounds: a mean of 300 to 529 cycles
a scheduling round of the hard kernel on the Pico, no record of the four-slot buffer
torn between its cores, and the clocks of the STM32U5 and the STM32U3 within 300 ppm.
The sizes of the code were read again on 2026-12-25: the same.

## How it schedules

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/edf-dm-dark.svg">
  <img src="docs/images/edf-dm-light.svg" alt="Two tasks at 94 % of the processor: under EDF every deadline is kept; under deadline-monotonic scheduling the second task is unfinished at 80, its deadline" width="100%">
</picture>

Two tasks take 94 % of the processor. The first runs 25 ticks every 50, the second 35
every 80. Under EDF the hard kernel keeps every deadline. Under deadline-monotonic
scheduling the first task always comes first. The second has done only 30 of its 35
ticks when its deadline comes at 80. Neither task ran longer than declared: the
algorithm fails, not a task. By default the kernel stops at such an overrun. Here the
overrun hook lets it go on, and the second task skips its release at 80
([`docs/api.md`](docs/api.md#when-an-instance-overruns)).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/firm-dark.svg">
  <img src="docs/images/firm-light.svg" alt="Two (m,k)-firm tasks asking for 110 % of the processor: the soft kernel drops two optional instances in the 400 ticks shown and keeps every deadline" width="100%">
</picture>

Make each task 5 ticks longer, and the same two ask for 110 %. Now declare them
(m,k)-firm: 2 of every 3 instances of the first are mandatory, and 1 of every 2 of the
second. The soft kernel still keeps every deadline. It starts an optional instance
only if every mandatory deadline still holds with it
([`docs/api.md`](docs/api.md#soft-kernel)). It drops the others: two in the 400 ticks
shown.

Nothing in these figures is drawn by hand. `tools/host_figures.py` runs the kernels on
the host, where time is a variable counted in ticks. It checks each trace against its
algorithm and against what this section says, then draws it. The CI fails if a kernel
would draw a different figure.

## Where it runs

| Board | Core | Kernels | Run on |
|---|---|---|---|
| Raspberry Pi Pico (RP2040) | Cortex-M0+, 125 MHz | hard, soft, power-aware with DVFS | the board, on `main` and each pull request; Renode |
| Arduino UNO Q (STM32U585) | Cortex-M33, 160 MHz | hard, soft; the idle task in Stop 2 | the board, on `main` and each pull request; Renode |
| Raspberry Pi Pico 2 (RP2350) | Cortex-M33, 150 MHz; also its Hazard3 RISC-V cores ([`docs/riscv.md`](docs/riscv.md)) | hard, soft; power-aware on the Cortex-M33, its frequency scaled and its voltage left at 1.10 V; two cores sharing lock-free buffers | the board, on `main` and each pull request: the six examples that count in memory, and the UART, on both pairs of cores; three of them and the DVFS driver under the power-aware kernel; Renode, on the Cortex-M33 only |
| NUCLEO-U575ZI-Q (STM32U575) | Cortex-M33, 160 MHz | hard, soft: the endurance tests, from the flash too; the hard kernel's idle task in Stop 2, to measure the current | the endurance tests on the board since 2026-09-28; Renode |
| NUCLEO-U385RG-Q (STM32U385) | Cortex-M33, 96 MHz | hard, soft, power-aware with DVFS between 48 and 96 MHz; the idle task in Stop 2 ([`docs/stm32u3.md`](docs/stm32u3.md)) | the board since 2026-10-09, on `main` and each pull request, with its endurance test; Renode, which also checks the clock set-up and the wake-up from Stop 2 against the reference manual |

## An application

Each task gives its period and its deadline in microseconds. Here is a whole program
for the Pico, using the hard kernel ([`docs/api.md`](docs/api.md)). The CI builds it
from this page and checks under Renode that the LED blinks at 1 Hz:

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

## On the silicon

The figure at the top of this page shows a Raspberry Pi Pico under the power-aware
kernel, which changes the speed as the tasks run. In this trace, taken on 2026-09-23 on
the code of that day, the 1 ms probe runs at 12 MHz when it runs alone. The 10 and 20 ms
tasks run at 50 or 125 MHz, and the 60 ms task at 125 MHz. The firmware writes the trace
into RAM, and the debugger reads it without stopping a core. `tools/dvfs_figure.py`
draws the figure from [the data](docs/data/pico-pa-trace.csv).

On this board DVFS saves little. With the idle task in WFI, it saves up to 5 %. With
the idle task in SLEEP, it saves nothing. SLEEP instead of WFI cuts the current by 73 %
(measured on 2026-10-10, [`docs/power-aware.md`](docs/power-aware.md)).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/pico-schedule-dark.svg">
  <img src="docs/images/pico-schedule-light.svg" alt="TaskLEDPico's schedule, computed from the task set above, traced on a Raspberry Pi Pico below, at a release of all four tasks" width="100%">
</picture>

This second figure shows the same board under the hard kernel, at an instant when its
four tasks are released together. The top half is the schedule computed from the task
set and from the kernel's costs, as the trace measures them. The bottom half is the
trace (2026-09-27). They agree within 2 µs. Every response time in the trace stays under
the bound of the analysis in ZottaOS's manual: 526 µs at most, for a bound of 620
([`docs/rp2040.md`](docs/rp2040.md#response-times-against-their-analysis)).

## Verified at six levels

The levels answer different questions. The frequency counter says the periods are
right. The host test says the scheduler made the decisions it should have. Every push
to `main` goes through the first five by itself:

```mermaid
flowchart LR
  push["push to main"] --> ci["GitHub Actions"]
  ci --> build["4 ports built<br>2 GCCs + clang"]
  ci --> host["host test<br>coverage, differential, exhaustive"]
  ci --> models["exhaustive models"]
  ci --> renode["Renode suites"]
  ci --> images["board images"]
  images --> bench["bench<br>Arduino UNO Q"]
  bench --> pico["Pico"]
  bench --> pico2["Pico 2"]
  bench --> u5["STM32U5"]
  bench --> u3["STM32U3"]
```

| Level | What it establishes |
|---|---|
| Compilation | every Arm example of the four ports built by two versions of GCC, except the NUCLEO-U575ZI-Q's, and the RISC-V images by one, at each push to `main` and each pull request; the kernels and the ports compiled by clang too |
| The scheduler alone | every kernel and algorithm run on the host under AddressSanitizer; every line run or excluded with its reason, 93.55 % of the branches taken (2026-12-25); random task sets, and every small pair of the power-aware kernel's, checked against the algorithms |
| Every interleaving | the lock-free buffers and queues explored exhaustively, weak memory included |
| Replayable execution | the four ports under Renode, as regression tests |
| Internal state on hardware | the scheduling traced on a running board, and four boards checked on `main` and each pull request |
| Independent instrument | the periods read by a frequency counter, outside all the project's software |

<details>
<summary>What each level covers</summary>

| Level | Means | What it establishes |
|---|---|---|
| Compilation | GitHub Actions, with the developer's GCC and a second one, 14.2, and clang | the examples of the Pico, the Pico 2, the STM32U5 and the STM32U3, the NUCLEO-U575ZI-Q's and the RISC-V images by one GCC alone, on each push to `main` and each pull request; the kernels and the ports also compiled by clang without a warning (`tools/clang_check.sh`) |
| The scheduler alone | the kernel built for the host, with time as a variable and AddressSanitizer watching memory | the three kernels, each under EDF and DM: activations on time, ties in priority order, three wraps of the kernel clock, event-driven tasks, the queue and the slot buffers, (m,k)-firm overload, the power-aware kernel's speeds;<br>every line run or excluded with its reason, branches above a floor (`tools/coverage.py`);<br>random task sets, half of them across the 2^30 wrap, every trace checked against EDF or DM and Spuri's bound, and the power-aware kernel's speeds against a reference of its policies (`tools/differential.py`);<br>every pair of a periodic and an event-driven task within bounds, under the power-aware kernel's EDF* (`pa_edfstar`, DRA, DR_OTE), checked the same way (`tools/exhaustive.py`);<br>by hand, not in CI: task sets AFL++ steers towards the code not yet run (`tools/fuzz.sh`) |
| Every interleaving | small models explored exhaustively in CI (`test/model`) | the 3- and 4-slot buffers, the FIFO queue and the suspension of an event-driven task preempted at every access, the slot buffers and Evéquoz's queue between two cores free to reorder;<br>no read mixes two records or goes backwards, every run of the queue is linearizable;<br>faulty variants each model must catch |
| Replayable execution | Renode and `renode-test` | on the four chips: tasks at their periods, the UART, timer events, the 2^30 wrap;<br>the RP2040's DVFS driver raising the voltage before the frequency;<br>the RP2350's DVFS driver taking its two points on the PLL, the core at 1.10 V;<br>the RP2350's slot buffers and queue between its cores;<br>the STM32U5's idle task in Stop 2, across the wrap too;<br>the STM32U3's clock set-up and DVFS driver against the rules of its reference manual |
| Internal state on hardware | OpenOCD and SWD on the Picos; the reports of an STM32U5 to the Linux of its Arduino UNO Q | a trace read without stopping a core: deadlines armed ahead of the counter, timer events on the microsecond, the speeds of the power-aware kernel;<br>cost counters read back from SRAM;<br>endurance runs, every part checked each second;<br>on `main` and each pull request, four boards checked on the CI's images (`tools/board_ci.md`) |
| Independent instrument | frequency counter of a Bus Pirate v4 | periods measured outside the kernel, outside the emulator and outside the debugger |

</details>

On that counter, the outputs of the 1, 20 and 60 ms tasks read 500.02 Hz, 50.0014 Hz and
16.66713 Hz (2026-09-20). The 10 ms output of the timer events reads 100.0031 Hz
(2026-09-23) under each of the three kernels ([`docs/rp2040.md`](docs/rp2040.md)).

Later levels have caught bugs that the earlier ones missed. The host test found the
kernel scheduling by DM while this page said EDF. The models found six bugs in the
lock-free code that every test had let through. Coverage showed a branch that no test
took. The test written for it found an event-driven task released late under DM, a
defect inherited from ZottaOS. The stories are in [`docs/method.md`](docs/method.md).

## Watch it run

The scheduler on its own, on your machine:

```sh
make -C test/host run
```

The whole kernel in the [Renode](https://renode.io) emulator, no hardware needed:

```sh
make -C Escapement/CORTEX-Mx/RP2350/Examples/pico2
renode-test emulation/renode/escapement_pico2.robot
```

On a Raspberry Pi Pico, loaded into SRAM over SWD (no BOOTSEL button):

```sh
cd Escapement/CORTEX-Mx/RP2040/Examples/pico && make
openocd -f interface/cmsis-dap.cfg -c 'adapter speed 5000' -f target/rp2040.cfg \
        -c 'init; reset halt; load_image build/TaskLEDPico.elf; resume 0x20000000; exit'
```

On the STM32U585 of an Arduino UNO Q. The board's own Linux loads the image into SRAM
over SSH, and Arduino's firmware stays in the flash:

```sh
make -C Escapement/CORTEX-Mx/STM32U5/Examples/uno-q
tools/unoq_load.sh Escapement/CORTEX-Mx/STM32U5/Examples/uno-q/build/TaskLEDU5.elf
```

## Design

### Scheduling

<details>
<summary>EDF without a tick</summary>

FreeRTOS, for example, uses fixed priorities and a periodic tick. Its tickless mode
stops the tick only while the processor is idle. Here each task declares a period and a
deadline. The scheduler runs the task whose deadline is nearest. The timer interrupts
the processor only when a task is released. DM scheduling is also available, chosen in
the application's configuration.

</details>

<details>
<summary>Overload that degrades by design</summary>

A second kernel schedules (m,k)-firm tasks. Out of every k instances of a task, m are
guaranteed. The others run only if a test on the declared execution times shows they
will finish in time. Under overload the kernel drops instances it has chosen, rather
than missing deadlines at random. The test runs once, when an optional instance first
reaches the processor, and a drop is final. It counts every mandatory instance released
before the deadline. This is safe, but it drops more instances than an exact test would
([`docs/api.md`](docs/api.md#soft-kernel), [`docs/method.md`](docs/method.md)).

</details>

<details>
<summary>Energy management driven by the scheduler</summary>

Tasks declare their worst-case execution time. From it, the OTE, DRA, DR_OTE and
DM_SLACK policies compute how far the kernel can slow the core without putting a
deadline at risk. DRA and DR_OTE schedule by EDF\*, an EDF that breaks ties in a fixed
way, so that they can predict when each task will finish. DM_SLACK schedules by DM. OTE
works under EDF, EDF\* or DM.

Whether this saves energy depends on the chip. Each chip was measured
([`docs/power-aware.md`](docs/power-aware.md), [`docs/roadmap.md`](docs/roadmap.md)):

| Chip | Measured | DVFS |
|---|---|---|
| STM32U5 | 2026-10-03 | saves nothing. A cycle costs least at full speed, and racing to Stop 2 wins at every load |
| RP2350 | 2026-10-03 | computed from the currents measured, for a tenth of the processor busy, the idle task in SLEEP with PLL_SYS running and the voltage at 1.10 V: about 5 % at 75 MHz, a point of its driver, and 10 % at 37.5 MHz, which is not one. Next to nothing once SLEEP stops PLL_SYS |
| RP2040 | 2026-10-10 | up to 5 % with the idle task in WFI, nothing with it in SLEEP. SLEEP instead of WFI cuts the current by 73 %. Stopping PLL_SYS in SLEEP cuts 60 % of the rest (`make SLEEP_GATE=1`) |
| STM32U3 | 2026-10-10 | pays. A cycle costs 14 % less at 48 MHz in the lower voltage range than at 96 MHz, more than racing to Stop 2 gives back. The power-aware kernel has run there since 2026-10-11. On a light task set, it draws 3 to 4 % less than the hard kernel racing to Stop 2 (2026-10-12, [`docs/stm32u3.md`](docs/stm32u3.md)) |

</details>

<details>
<summary>A time base independent of the core, on the RP2040 and the STM32U3</summary>

On the RP2040 the kernel's counter ticks every microsecond, from the reference clock. A
change of processor frequency does not move it, and the power-aware kernel depends on
that. The STM32U3's timers normally follow the core's clock. Under the power-aware
kernel they count the MSIK instead, which stays at 12 MHz. On the board, 5.8 million
speed changes in a minute, without the kernel, did not cost its timer a single
microsecond, on 2026-10-11 ([`docs/stm32u3.md`](docs/stm32u3.md)).

</details>

<details>
<summary>An idle task in Stop 2, on the STM32U5 and the STM32U3</summary>

The Picos sleep between tasks with the kernel's timer running. On the STM32U5, if the
application asks for it, the idle task stops the clocks. When the next event is at least
5 ms away, it sets a low-power timer on the 32.768 kHz crystal to wake 3 ms early, then
enters Stop 2. The kernel's timer stops too. On waking, the idle task restarts the
clocks and moves the kernel's timer forward by what the low-power timer counted. The
UART to the board's Linux keeps receiving. In three hours on the board (2026-09-27),
every task still started on time to the microsecond, and no wake-up was late
([`docs/stm32u5.md`](docs/stm32u5.md)). On a NUCLEO-U575ZI-Q at 3.3 V on its SMPS, a
Power Profiler Kit II measured about 7 µA in Stop 2, against 6.2 mA in Sleep
(2026-10-03). The STM32U3 port has an idle task in Stop 2 too
([`docs/stm32u3.md`](docs/stm32u3.md)).

</details>

### Concurrency without locks

<details>
<summary>A kernel that takes no lock</summary>

The three kernels update their queues with load-linked/store-conditional pairs rather
than by masking interrupts: `LDREX`/`STREX` on the Cortex-M33. No task ever waits for
another, so priority inversion cannot happen inside the kernel.

Under these three, a task suspends itself on an event without masking interrupts. It
only asks, and the timer's handler suspends it (#102). From 2026-09-25 until then, the
task did it itself, with interrupts masked: the endurance test had found a race there on
2026-09-25 ([`docs/method.md`](docs/method.md),
[`docs/architecture.md`](docs/architecture.md#synchronisation)).

The Cortex-M0+ has no such instructions. There the reservation is a flag, which every
context switch and every interrupt clears on the way out. Only the store-conditional
itself runs with interrupts masked, for a few instructions. This emulated reservation
works on one core only, so on the RP2040 the kernel runs on core 0 alone. The RP2040
port also masks interrupts in a few short places: a change of speed, the list of
pending timer events, the trace, and the idle task's sleep. The idle task masks them
around its WFI when it sleeps at a lower speed, or in SLEEP with PLL_SYS stopped. In the
latter, it also waits with interrupts masked for the PLL to lock again
(`make SLEEP_GATE=1`).

</details>

<details>
<summary>FIFO queues shared with interrupt handlers</summary>

`OSInitFIFOQueue` creates a queue for any number of producers and consumers, interrupt
handlers included. Its buffers are allocated once, when the queue is created. It is an
array-based queue built on Evéquoz's load-linked/store-conditional algorithm [1]. The
kernel announces one operation at a time. A caller that preempts an announced operation
finishes that operation before its own, so on a single core every operation completes
in a bounded number of steps. The same queue holds the tasks waiting for an event. A
signal that finds no task waiting leaves a marker in it, so the wake-up is not lost.

</details>

<details>
<summary>A reader and a writer that never wait for each other</summary>

`OSInitBuffer` passes the latest complete data from one writer, typically a sensor
interrupt, to one reader. Neither ever blocks the other. There are two versions: four
slots after Simpson [2], with no atomic instruction at all, and three slots after Chen
and Burns [3], which use less memory and one load-linked/store-conditional pair. The
four-slot version also works between the two cores of the Pico, as Simpson intended. A
task on core 0 read 320,000 records written by bare code on core 1 and found none torn,
where a plain array tore about one in twenty ([`docs/rp2040.md`](docs/rp2040.md)).
Those runs predate the memory barriers the weak-memory models called for, added on
2026-09-25.

</details>

<details>
<summary>A queue between the cores of the Pico 2</summary>

The kernel's queue relies on preemptions being nested, which two cores do not provide.
For the RP2350, `OSInitCoreQueue` provides the queue from Evéquoz's paper [1] as
published: lock-free, for any number of producers and consumers on either core. The
paper assumes an ideal LL/SC, where an SC only fails if another thread got there first,
and warns that real hardware gives less. On a chip whose SC can also fail for no
reason, the project's model showed an index left behind. The queue therefore retries
the SC that advances the index, as long as the index has not moved
([`docs/method.md`](docs/method.md)).

</details>

<details>
<summary>Checked over every interleaving</summary>

Each of the three has a model in [`test/model`](test/model), explored exhaustively in
CI. The models cover the reader and writer of the slot buffers, the queue operations
preempting each other at every access, and the load-linked/store-conditional pair as
the Cortex-M0+ emulates it. They found six bugs, all fixed:

- a 3-slot reader that could read past its array;
- a signal that could wake two tasks;
- between two cores, a 3-slot writer that could hand the reader the slot it was still
  writing;
- both slot buffers without the memory barriers that keep each core's accesses in order;
- in the queue between the cores, an index left behind by a store-conditional that fails
  for no reason;
- and an item lost to a store-conditional seen before the stores after it.

None was in the published algorithms. They came from turning a compare-and-swap into a
single store-conditional attempt, from what ZottaOS added to Evéquoz's queue, and from
code written for one core ([`docs/method.md`](docs/method.md)).

</details>

**References**

1. C. Evéquoz, [*Non-Blocking Concurrent FIFO Queues with Single Word
   Synchronization Primitives*](https://doi.org/10.1109/ICPP.2008.82), 37th
   International Conference on Parallel Processing (ICPP), 2008, pp. 397–405.
   The author worked at the HEIG-VD, where the kernel that Escapement continues was
   developed.
2. H. R. Simpson, [*Four-slot fully asynchronous communication
   mechanism*](https://doi.org/10.1049/ip-e.1990.0002), IEE Proceedings E, 137(1),
   1990, pp. 17–30. J. Rushby [model-checked
   it](http://www.cs.ox.ac.uk/ucs/rushbysimpson.pdf) (SRI, 2002): correct
   provided its control variables are atomic, which single bytes are on a
   Cortex-M.
3. J. Chen and A. Burns, [*A three-slot asynchronous reader/writer mechanism for
   multiprocessor real-time
   systems*](https://www.semanticscholar.org/paper/9329db8087ba6a3eb87ac9dc2ba75ff74ddb3076),
   Technical Report YCS-286, University of York, 1997.


## How this project is built

This project is developed with the help of an AI. The rule: the AI proposes, the
instrument decides. That is why there are six levels of verification.

The documentation therefore keeps the hypotheses that turned out wrong, not just the
results. An emulator model was blamed without evidence, until a two-register reproducer
settled the matter. A hardware cause was wrongly ruled out because the binary under
test was stale. An instrument was suspected when the bug was in the firmware. The full
account is in [`docs/method.md`](docs/method.md).

## Documentation

| | |
|---|---|
| [`docs/architecture.md`](docs/architecture.md) | kernel variants, targets, source tree |
| [`docs/method.md`](docs/method.md) | how each claim was verified: levels, hypotheses that were wrong, mutants, audits |
| [`docs/build.md`](docs/build.md) | toolchain, examples, memory footprint |
| [`docs/api.md`](docs/api.md) | writing an application: tasks, events, queues and buffers, interrupts |
| [`docs/emulation.md`](docs/emulation.md) | Renode, tests replayed in CI, fixes to the timer model |
| [`docs/power-aware.md`](docs/power-aware.md) | DVFS, energy analysis, choosing a target |
| [`docs/rp2040.md`](docs/rp2040.md) | Raspberry Pi Pico port and hardware measurements |
| [`docs/stm32u5.md`](docs/stm32u5.md) | STM32U5 port on the Arduino UNO Q: clock, errata, endurance test, idle task in Stop 2 |
| [`docs/stm32u3.md`](docs/stm32u3.md) | STM32U3 port on the NUCLEO-U385RG-Q, written from its reference manual |
| [`tools/board_ci.md`](tools/board_ci.md) | the bench: the checks run on the boards for `main` and each pull request |
| [`emulation/renode/RP2040.md`](emulation/renode/RP2040.md) | emulating the Pico under Renode |
| [`test/host`](test/host) | the scheduler built for the machine it runs on |
| [`docs/roadmap.md`](docs/roadmap.md) | current state and open work |


## Origin and licence

Escapement continues ZottaOS, a real-time kernel that Claude Evéquoz and Bertrand Hurst
developed at the MIS institute of the HEIG-VD. Its code last changed in 2014, and it was
published on GitHub in 2016. Its sources and its user manual of May 2012 stay in the
archived repository [beber007/zottaos](https://github.com/beber007/zottaos). Escapement
takes the kernel up again as a personal project. `LICENSE` and `NOTICE` keep the
original copyright and describe the lineage and the third-party components.
