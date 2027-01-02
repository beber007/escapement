# Building

Every example builds with a bare-metal ARM toolchain and `make`, from its own directory.
This page lists the build options, the memory footprint and how an image reaches a
board.

## Toolchain

```sh
brew install arm-none-eabi-gcc         # macOS
sudo apt install gcc-arm-none-eabi     # Debian / Ubuntu
```

The Pico 2's examples also build for its RISC-V cores, with `make ARCH=riscv` and a
RISC-V toolchain (`riscv.md`, "Building"):

```sh
brew install riscv64-elf-gcc           # macOS
sudo apt install gcc-riscv64-unknown-elf   # Debian / Ubuntu
```

The toolchain prefix can be overridden:
`make CROSS_COMPILE=/path/to/arm-none-eabi-`.

The code is compiled freestanding and linked without a C library (`-nostdlib`). Only
`libgcc` is linked. It supplies the routines that the hardware lacks, such as integer
division on the Cortex-M0+, which has no divide instruction. No newlib is needed.
Everything is built at `-O2`. The kernel did not survive that level until the
exception-pending barriers were added (`method.md`).

## Examples and footprint

```sh
cd Escapement/CORTEX-Mx/RP2040/Examples/pico
make
```

There are five example directories. The CI builds four, `pico`, `pico2`, `uno-q` and
`nucleo-u385`, on each push to `main` and each pull request. The fifth,
`STM32U5/Examples/nucleo-u575`, is built by its job for the board's images
(`tools/board_images.sh`) and, for three images, by its Renode job of the STM32U5. The
sizes below are with GCC 16.2 at commit a174639, on 2026-12-08, read in the CI's log of
that commit, and the same in the log of 04654b8e, on 2026-12-25:

| Example | Core | MCU | Tasks | `text` / `data` / `bss` |
|---|---|---|---|---|
| `RP2040/Examples/pico` | Cortex-M0+ | RP2040 | 4 | 5,108 / 8 / 2,048 |
| `RP2350/Examples/pico2` | Cortex-M33 | RP2350 | 4 | 4,676 / 8 / 388 |
| `STM32U5/Examples/uno-q` | Cortex-M33 | STM32U585 | 4 | 6,156 / 8 / 668 |
| `STM32U3/Examples/nucleo-u385` | Cortex-M33 | STM32U385 | 4 | 5,768 / 8 / 660 |

The figures are the bytes of the `TaskLED` target with the hard kernel: the whole kernel
plus the periodic tasks of the example. On 2026-09-27, the earlier figures were rebuilt
with GCC 16.2, each at the commit that published it. They match byte for byte. The row
of 2026-10-26 was not rebuilt: it is the table above as it was published until
2026-12-08:

| Published | Commit | Pico | Pico 2 | STM32U5 | STM32U3 |
|---|---|---|---|---|---|
| 2026-09-22 | 4dede39 | 5,156 / 8 / 240 | | | |
| 2026-09-25 | 6f90fa2 | 5,164 / 8 / 240 | 4,288 / 8 / 344 | | |
| 2026-09-26 | ff4fd7b | | | 5,596 / 8 / 640 | |
| 2026-09-27 | bf447b8 | 4,716 / 8 / 240 | 4,324 / 8 / 344 | 5,656 / 8 / 648 | |
| 2026-10-26 | 2ade62a | 5,248 / 8 / 1,912 | 4,824 / 8 / 380 | 6,304 / 8 / 668 | 5,916 / 8 / 660 |

From 2ade62a to a174639, the Pico's `text` lost 140 bytes and its `bss` gained 136.
Where each came from was not looked for.

Rebuilt on 2026-10-26, bf447b8 gives the same figures on the three boards. From bf447b8
to 2ade62a, the Pico's `bss` grew from 240 to 1,912 bytes. Of that growth, 1,628 bytes
are the `.stack_guard` section, added on 2026-10-05. That section is the 1 KB that the
MPU guards below the stack (`api.md`, "Memory"), aligned on its size (`RP2040_SRAM.ld`).

## Build options

The hard kernel under EDF is the default everywhere. The other kernels and algorithms
are chosen on the command line (`architecture.md`):

| Option | Directories | Effect |
|---|---|---|
| `SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING` | all five; with `KERNEL=XH3EDF`, for a unit built with `EDF_DM` | deadline-monotonic scheduling |
| `KERNEL=SOFT` | all five | the (m,k)-firm kernel |
| `KERNEL=PA` | `pico`, `nucleo-u385`, `pico2` (not with `ARCH=riscv`) | the power-aware kernel |
| `SCHEDULER=EARLIEST_DEADLINE_FIRST_STAR` | `pico`, `nucleo-u385`, `pico2`, with `KERNEL=PA` | EDF*, which `DRA` and `DR_OTE` build |
| `POWER=NONE`, `DRA`, `DR_OTE`, `DM_SLACK` | `pico`, `nucleo-u385`, `pico2`, with `KERNEL=PA` | no power management (`NONE`), or another policy than OTE, the default. `DRA` and `DR_OTE` build EDF*, and `DM_SLACK` deadline-monotonic scheduling: these three refuse another `SCHEDULER` |
| `KERNEL=XH3EDF` | `pico2`, with `ARCH=riscv` | the kernel on escapement-core's Xh3edf (`api.md`, "On escapement-core's Hazard3") |
| `ARCH=riscv` | `pico2` | for the Hazard3 cores, in `build-riscv/` (`riscv.md`) |
| `LIVE=4` | `pico`, `pico2`, with the hard kernel or `KERNEL=XH3EDF`, under EDF | a pool of tasks created while the kernel runs (`api.md`) |
| `WCET=1` | all but `nucleo-u575`, not with `KERNEL=PA` nor `ARCH=riscv` | the execution times measured (`api.md`, "Measuring execution times") |
| `UNDERVOLT=1` | `pico`, with `KERNEL=PA` | below the specified core voltage, bench only |
| `SLEEP_SPEED=0` | `pico`, `nucleo-u385`, `pico2`, with `KERNEL=PA` | the idle task's WFI at the slowest point, 12 MHz on the Pico and the Pico 2, 48 on the U3; another point of the port by its number, any other value refused |
| `MHZ=` | `nucleo-u575`, `uno-q`, `nucleo-u385` | another system clock (80, 40 or 16 MHz on the first two rather than 160, 48, 24 or 12 on the U385 rather than 96), not with `KERNEL=PA` |
| `BUDGET=1` | `pico2`, with `ARCH=riscv KERNEL=XH3EDF` | the budgets of cycles of the kernel on Xh3edf, and, without `LIVE=4`, `BudgetPico2`, which checks them (`api.md`, "On escapement-core's Hazard3") |
| `WINDOWS=1` | `pico2`, with `ARCH=riscv KERNEL=XH3EDF` | the registers of what an interrupt stops kept in the core's windows rather than on the stack, and, without `LIVE=4`, `WindowsPico2`, which checks them (`api.md`, "On escapement-core's Hazard3") |
| `LEAD=1` | `pico2`, with `ARCH=riscv KERNEL=XH3EDF` | the periodic tasks released that many ticks early, 1 to 65535, for a steadier start; an example's task whose period is no longer is refused, which most examples do not check (`api.md`, "On escapement-core's Hazard3") |
| `FIRM=1` | `pico2`, with `ARCH=riscv KERNEL=XH3EDF`, not with `BUDGET`, `LEAD`, `LIVE` or `UMODE` | the soft kernel's calls and its (m,k)-firm tasks on the kernel on Xh3edf, for a unit built with `EDF_MK` (`api.md`, "On escapement-core's Hazard3") |
| `UMODE=1` | `pico2`, with `ARCH=riscv KERNEL=XH3EDF BUDGET=1` | tasks in the core's user mode, and, without `LIVE=4`, `UserPico2`, which checks them (`api.md`, "On escapement-core's Hazard3") |
| `FLASH=1` | all but `uno-q`, not with `ARCH=riscv` | the images linked into the flash, in `build-flash/` |
| `TRACE=1` | `pico`, `pico2`, `uno-q`, `nucleo-u385`, not with `ARCH=riscv` | a scheduling trace in RAM; the CI builds it for the Pico alone, `TestTimerEventPico` under the three kernels |
| `PHASES=30` | `uno-q`, `nucleo-u575`, `nucleo-u385` | `SleepU5` or `SleepU3` alternates 30 s in Stop 2 and 30 s in Sleep |
| `FAST=1` | `nucleo-u385` | the MSI's PLL mode kept through Stop 2 (MSIPLL0FAST) |
| `SMPS=1` | `nucleo-u575` | the STM32U575's SMPS rather than its LDO |

On the command line, a `SCHEDULER` or a `POWER` given by another name is refused (#92).
A switch, an option given as `=1` above, is refused with any other value (#255). So is an
option given without the one it depends on, such as `UNDERVOLT=1` without `KERNEL=PA`
(#257), and a `PHASES`, `RUN`, `WAKE`, `DVFS_PHASE_S`, `PHASE_PERIODS` or `LEAD` past
the largest that `Options.mk` gives (#272).
Each Makefile lists all it takes in `OPTIONS` and comments the others, for the bench
alone (`NOHSE`, `WAKE`, `RUN`, `DEEP` and more). The Pico's and the Pico 2's take
`SLEEP_GATE`, for the bench too; the CI builds it for the Pico 2 alone, to run
`IdlePico2` under Renode (#165).

`make KERNEL=PA bench` builds the two benches of the Pico, `BenchDVFSPico` and
`BenchVregPico`. `make bin` adds a raw binary of each image `all` builds, under the
same options, in every example directory (#226).

`STM32U5/Examples/nucleo-u575` builds `SleepU5` and `SoakU5` for a NUCLEO-U575ZI-Q, from
the sources of `uno-q`. `SleepU5` is for measuring the MCU's current (`stm32u5.md`).
`SoakU5` is for a long endurance run, and it reports on the ST-LINK's virtual COM port
(`tools/board_ci.md`). With `KERNEL=SOFT`, the directory also builds `SoakFirmU5`.

Built for the soft kernel, each port adds `SoakFirm` to its endurance test
(`SoakFirmPico`, `SoakFirmPico2`, `SoakFirmU5`, `SoakFirmU3`). `SoakFirm` is the same
test with an (m,k)-firm task, under a load that makes the kernel drop some of its
optional instances. None of its mandatory instances may be missed, and no instance may
end late (`SoakU5.c`).

## On hardware and under emulation

> **All four ports have run on hardware**, and a bench checks each at each new head of
> `main` and of each pull request, with the exceptions `results.md` gives
> (`tools/board_ci.md`). Only the regulator bench and `SleepPico`, built with
> `UNDERVOLT=1`, have seen the core of the RP2040 below its specified voltage
> (`rp2040.md`). Every example runs under Renode in the CI, except those made for a
> board:
>
> - `FourSlotCoresPico`, `SleepPico`, `SuspendPico` and the four benches of the Pico;
> - `IdlePico2` unless built with `SLEEP_GATE=1`, `BusyPico2`, `SleepPico2`,
>   `DormantPico2` and its three variants (`DormantCalAsleepPico2`,
>   `AwakeCalAsleepPico2`, `RoscCalAsleepPico2`), `LposcPico2`, `StackGuardPico2`,
>   `LatencyPico2`, `SuspendPico2` and `BenchDVFSPico2`, and every image of the Pico 2's
>   RISC-V cores (`riscv.md`);
> - `StackGuardU5`;
> - `ClockU3`, `StackGuardU3`, `BenchDVFSU3` and `DVFSU3Flash` (`DVFSU3Short` and
>   `BenchDVFSU3Short` run in their place).

The images run from SRAM, loaded over SWD with OpenOCD. A Debug Probe loads the images
of the Pico and the Pico 2 (`rp2040.md`). `tools/unoq_load.sh` and the OpenOCD of the
UNO Q load the images of the STM32U5. That OpenOCD drives the MCU's SWD from the board's
Linux processor (`stm32u5.md`). `make FLASH=1` links the images into the flash on every
port. The NUCLEO-U385RG-Q has run its long run from there since 2026-10-10. The
NUCLEO-U575ZI-Q runs its endurance tests from there. `SleepU5Flash`, `SleepU3Flash` and
`DVFSU3Flash` run from there to measure the current without a debugger attached. The
UNO Q's examples refuse `FLASH=1`: its flash keeps Arduino's firmware.

## Host tests and models

The kernels also build for the host, and the lock-free mechanisms have exhaustive models
in Python. Neither needs the ARM toolchain:

```sh
make -C test/host run                # every kernel and algorithm, see test/host/README.md
python3 tools/coverage.py            # the lines and branches it runs (clang)
python3 tools/differential.py        # random task sets, each trace checked
python3 tools/exhaustive.py          # every small task set within bounds (#19)
python3 test/model/fourslot.py       # and threeslot.py, fifo.py, fifo_mp.py, suspend.py,
                                     # dmslack.py
```
