# Verified at six levels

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

| Level | Means | What it establishes |
|---|---|---|
| Compilation | GitHub Actions, with the developer's GCC and a second one, 14.2, and clang | the examples of the Pico, the Pico 2, the STM32U5 and the STM32U3, by both GCCs, but the NUCLEO-U575ZI-Q's and the RISC-V images by one alone, on each push to `main` and each pull request; the kernels and the ports also compiled by clang without a warning (`tools/clang_check.sh`) |
| The scheduler alone | the kernel built for the host, with time as a variable and AddressSanitizer watching memory | the three kernels, each under EDF and DM: activations on time, ties in priority order, three wraps of the kernel clock, event-driven tasks, the queue and the slot buffers, (m,k)-firm overload, the power-aware kernel's speeds;<br>every line run or excluded with its reason, 93.55 % of the branches taken (2026-12-25), held above a floor (`tools/coverage.py`);<br>random task sets, half of them across the 2^30 wrap, every trace checked against EDF or DM and Spuri's bound, and the power-aware kernel's speeds against a reference of its policies (`tools/differential.py`);<br>every pair of a periodic and an event-driven task within bounds, under the power-aware kernel's EDF* (`pa_edfstar`, DRA, DR_OTE), checked the same way (`tools/exhaustive.py`);<br>by hand, not in CI: task sets AFL++ steers towards the code not yet run (`tools/fuzz.sh`) |
| Every interleaving | small models explored exhaustively in CI (`test/model`) | the 3- and 4-slot buffers, the FIFO queue and the suspension of an event-driven task preempted at every access, the slot buffers and Evéquoz's queue between two cores free to reorder;<br>no read mixes two records or goes backwards, every run of the queue is linearizable;<br>faulty variants each model must catch |
| Replayable execution | Renode and `renode-test` | on the four chips: tasks at their periods, the UART, timer events, the 2^30 wrap;<br>the RP2040's DVFS driver raising the voltage before the frequency;<br>the RP2350's DVFS driver taking its two points on the PLL, the core at 1.10 V;<br>the RP2350's slot buffers and queue between its cores;<br>the STM32U5's idle task in Stop 2, across the wrap too;<br>the STM32U3's clock set-up and DVFS driver against the rules of its reference manual |
| Internal state on hardware | OpenOCD and SWD on the Picos; the reports of an STM32U5 to the Linux of its Arduino UNO Q | a trace read without stopping a core: deadlines armed ahead of the counter, timer events on the microsecond, the speeds of the power-aware kernel;<br>cost counters read back from SRAM;<br>endurance runs, every part checked each second;<br>on `main` and each pull request, four boards checked on the CI's images (`tools/board_ci.md`) |
| Independent instrument | frequency counter of a Bus Pirate v4 | periods measured outside the kernel, outside the emulator and outside the debugger |

Some pull requests do not run the board checks: [`results.md`](results.md) says which,
and on which version of the code the boards were measured.

## What they found

On the frequency counter, the outputs of the 1, 20 and 60 ms tasks read 500.02 Hz,
50.0014 Hz and 16.66713 Hz (2026-09-20). The 10 ms output of the timer events reads
100.0031 Hz (2026-09-23) under each of the three kernels ([`rp2040.md`](rp2040.md)).

Later levels have caught bugs that the earlier ones missed. The host test found the
kernel scheduling by DM while the README said EDF. The models found six bugs in the
lock-free code that every test had let through. Coverage showed a branch that no test
took. The test written for it found an event-driven task released late under DM, a
defect inherited from ZottaOS. The stories are in [`method.md`](method.md).

## How this project is built

This project is developed with the help of an AI. The rule: the AI proposes, the
instrument decides. That is why there are six levels of verification.

The documentation therefore keeps the hypotheses that turned out wrong, not just the
results. An emulator model was blamed without evidence, until a two-register reproducer
settled the matter. A hardware cause was wrongly ruled out because the binary under
test was stale. An instrument was suspected when the bug was in the firmware. The full
account is in [`method.md`](method.md).
