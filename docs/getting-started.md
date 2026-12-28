# Where it runs, and how to run it

| Board | Core | Kernels | Run on |
|---|---|---|---|
| Raspberry Pi Pico (RP2040) | Cortex-M0+, 125 MHz | hard, soft, power-aware with DVFS | the board, on `main` and each pull request; Renode |
| Arduino UNO Q (STM32U585) | Cortex-M33, 160 MHz | hard, soft; the idle task in Stop 2 | the board, on `main` and each pull request; Renode |
| Raspberry Pi Pico 2 (RP2350) | Cortex-M33, 150 MHz; also its Hazard3 RISC-V cores ([`riscv.md`](riscv.md)) | hard, soft; power-aware on the Cortex-M33, its frequency scaled and its voltage left at 1.10 V; two cores sharing lock-free buffers | the board, on `main` and each pull request: the six examples that count in memory, and the UART, on both pairs of cores; three of them and the DVFS driver under the power-aware kernel; Renode, on the Cortex-M33 only |
| NUCLEO-U575ZI-Q (STM32U575) | Cortex-M33, 160 MHz | hard, soft: the endurance tests, from the flash too; the hard kernel's idle task in Stop 2, to measure the current | the endurance tests on the board since 2026-09-28; Renode |
| NUCLEO-U385RG-Q (STM32U385) | Cortex-M33, 96 MHz | hard, soft, power-aware with DVFS between 48 and 96 MHz; the idle task in Stop 2 ([`stm32u3.md`](stm32u3.md)) | the board since 2026-10-09, on `main` and each pull request, with its endurance test; Renode, which also checks the clock set-up and the wake-up from Stop 2 against the reference manual |

Some pull requests do not run the board checks: [`results.md`](results.md) says which.

## Watch it run

Each block starts from the root of the repository. The host's test needs a C compiler.
The emulator and the boards need an Arm toolchain ([`build.md`](build.md#toolchain)),
the emulator Renode too, and the Pico a debug probe with OpenOCD.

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
make -C Escapement/CORTEX-Mx/RP2040/Examples/pico
openocd -f interface/cmsis-dap.cfg -c 'adapter speed 5000' -f target/rp2040.cfg \
    -c 'init; reset halt' \
    -c 'load_image Escapement/CORTEX-Mx/RP2040/Examples/pico/build/TaskLEDPico.elf' \
    -c 'resume 0x20000000; exit'
```

On the STM32U585 of an Arduino UNO Q. The board's own Linux loads the image into SRAM
over SSH, and Arduino's firmware stays in the flash:

```sh
make -C Escapement/CORTEX-Mx/STM32U5/Examples/uno-q
tools/unoq_load.sh Escapement/CORTEX-Mx/STM32U5/Examples/uno-q/build/TaskLEDU5.elf
```
