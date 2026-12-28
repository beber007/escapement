# How it schedules

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="images/edf-dm-dark.svg">
  <img src="images/edf-dm-light.svg" alt="Two tasks at 94 % of the processor: under EDF every deadline is kept; under deadline-monotonic scheduling the second task is unfinished at 80, its deadline" width="100%">
</picture>

Two tasks take 94 % of the processor. The first runs 25 ticks every 50, the second 35
every 80. Under EDF the hard kernel keeps every deadline. Under deadline-monotonic
scheduling the first task always comes first. The second has done only 30 of its 35
ticks when its deadline comes at 80. Neither task ran longer than declared: the
algorithm fails, not a task. By default the kernel stops at such an overrun. Here the
overrun hook lets it go on, and the second task skips its release at 80
([`api.md`](api.md#when-an-instance-overruns)).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="images/firm-dark.svg">
  <img src="images/firm-light.svg" alt="Two (m,k)-firm tasks asking for 110 % of the processor: the soft kernel drops two optional instances in the 400 ticks shown and keeps every deadline" width="100%">
</picture>

Make each task 5 ticks longer, and the same two ask for 110 %. Now declare them
(m,k)-firm: 2 of every 3 instances of the first are mandatory, and 1 of every 2 of the
second. The soft kernel still keeps every deadline. It starts an optional instance
only if every mandatory deadline still holds with it
([`api.md`](api.md#soft-kernel)). It drops the others: two in the 400 ticks
shown.

Nothing in these figures is drawn by hand. `tools/host_figures.py` runs the kernels on
the host, where time is a variable counted in ticks. It checks each trace against its
algorithm and against what this page says, then draws it. The CI fails if a kernel
would draw a different figure.

## EDF without a tick

FreeRTOS, for example, uses fixed priorities and a periodic tick. Its tickless mode
stops the tick only while the processor is idle. Here each task declares a period and a
deadline. The scheduler runs the task whose deadline is nearest. The timer interrupts
the processor only when a task is released. DM scheduling is also available. The
application's configuration chooses. If it says nothing, it gets DM
([`architecture.md`](architecture.md#scheduling-algorithm)).

## Overload that degrades by design

A second kernel schedules (m,k)-firm tasks. Out of every k instances of a task, m are
guaranteed. The others run only if a test on the declared execution times shows they
will finish in time. Under overload the kernel drops instances it has chosen, rather
than missing deadlines at random. The test runs once, when an optional instance first
reaches the processor, and a drop is final. It counts every mandatory instance released
before the deadline. This is safe, but it drops more instances than an exact test would
([`api.md`](api.md#soft-kernel), [`method.md`](method.md)).

## Energy management driven by the scheduler

Tasks declare their worst-case execution time. From it, the OTE, DRA, DR_OTE and
DM_SLACK policies compute how far the kernel can slow the core without putting a
deadline at risk. DRA and DR_OTE schedule by EDF\*, an EDF that breaks ties in a fixed
way, so that they can predict when each task will finish. DM_SLACK schedules by DM. OTE
works under EDF, EDF\* or DM.

Whether this saves energy depends on the chip. Each chip was measured
([`power-aware.md`](power-aware.md), [`roadmap.md`](roadmap.md)):

| Chip | Measured | DVFS |
|---|---|---|
| STM32U5 | 2026-10-03 | saves nothing. A cycle costs least at full speed, and racing to Stop 2 wins at every load |
| RP2350 | 2026-10-03 | computed from the currents measured, for a tenth of the processor busy, the idle task in SLEEP with PLL_SYS running and the voltage at 1.10 V: about 5 % at 75 MHz, a point of its driver, and 10 % at 37.5 MHz, which is not one. Next to nothing once SLEEP stops PLL_SYS |
| RP2040 | 2026-10-10 | up to 5 % with the idle task in WFI, nothing with it in SLEEP. SLEEP instead of WFI cuts the current by 73 %. Stopping PLL_SYS in SLEEP cuts 60 % of the rest (`make SLEEP_GATE=1`) |
| STM32U3 | 2026-10-10 | pays. A cycle costs 14 % less at 48 MHz in the lower voltage range than at 96 MHz, more than racing to Stop 2 gives back. The power-aware kernel has run there since 2026-10-11. On a light task set, it draws 3 to 4 % less than the hard kernel racing to Stop 2 (2026-10-12, [`stm32u3.md`](stm32u3.md)) |

## A time base independent of the core, on the RP2040 and the STM32U3

On the RP2040 the kernel's counter ticks every microsecond, from the reference clock. A
change of processor frequency does not move it, and the power-aware kernel depends on
that. The STM32U3's timers normally follow the core's clock. Under the power-aware
kernel they count the MSIK instead, which stays at 12 MHz. On the board, 5.8 million
speed changes in a minute, without the kernel, did not cost its timer a single
microsecond, on 2026-10-11 ([`stm32u3.md`](stm32u3.md)).

## An idle task in Stop 2, on the STM32U5 and the STM32U3

The Picos sleep between tasks with the kernel's timer running. On the STM32U5, if the
application asks for it, the idle task stops the clocks. When the next event is at least
5 ms away, it sets a low-power timer on the 32.768 kHz crystal to wake 3 ms early, then
enters Stop 2. The kernel's timer stops too. On waking, the idle task restarts the
clocks and moves the kernel's timer forward by what the low-power timer counted. The
UART to the board's Linux keeps receiving. In three hours on the board (2026-09-27),
every task still started on time to the microsecond, and no wake-up was late
([`stm32u5.md`](stm32u5.md)). On a NUCLEO-U575ZI-Q at 3.3 V on its SMPS, a
Power Profiler Kit II measured about 7 µA in Stop 2, against 6.2 mA in Sleep
(2026-10-03). The STM32U3 port has an idle task in Stop 2 too
([`stm32u3.md`](stm32u3.md)).

[`results.md`](results.md#in-four-figures) says on which version of the code the boards
were measured.
