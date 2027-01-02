# State of the project and direction

Escapement continues ZottaOS, a real-time kernel by Claude Evéquoz and Bertrand Hurst.
Its code last changed in 2014 and was published in 2016. `NOTICE` gives the lineage and
the third-party components.

This page gives the direction and what is done. Since 2026-10-12, the open work is in
the repository's issues ("Open work" below). Each done item says where its result is
measured or checked. A result counts as measured only where a page gives its date and
conditions.

## Direction

Development goes to **ARM Cortex-M**. The power-aware variant is the point of the
project, and its target is the **RP2040**. `power-aware.md` argues that dynamic voltage
and frequency scaling has a niche there, because the chip sleeps poorly. Its board, the
Pico, is also at hand. Measured on 2026-10-10, the niche is small: up to some 5 % with
the idle task in WFI, nothing once it sleeps in SLEEP. The STM32U3 is where DVFS has
paid (`power-aware.md`).

New work goes to the **Pico**, the **Pico 2**, the **STM32U5** and the **STM32U3**. The
RP2350 of the Pico 2 has a switching core regulator, and two cores with exclusive
accesses. Its port was begun on 2026-09-24, for the cores. By the currents measured on
2026-10-03, a DVFS driver would save some 10 % with a tenth of the processor busy, and
19 % with a quarter, at 37.5 MHz, a point the driver written since does not have. This
counts the idle task in SLEEP and PLL_SYS running, and is less than sleeping deeper
saves (items 3 and 5, issues #23 and #6). The RP2350 also has two Hazard3 RISC-V cores.
Their port was begun on 2026-11-05, to compare the two architectures on one chip (#77,
`riscv.md`). It was merged on 2026-11-07 (#79), with the hard and the soft kernel. The
power-aware kernel is part of that comparison, so #23 was reopened on 2026-11-05. A
kernel target for escapement-core, a Hazard3 core whose unit Xh3edf schedules earliest
deadline first, was begun on 2026-12-17 (#207), with a model of that unit on the host;
its kernel, periodic tasks first, has run on that model since 2026-12-18, and on
escapement-core's simulated SoC since 2026-12-19, then with event-driven tasks, queues
and buffers, and with live tasks since 2026-12-20 (Done, below), and on a ULX3S since
the night of 2026-12-24. It is experimental, out of a release's 8 hours of endurance
while no ULX3S is on the bench (`CLAUDE.md`, "Before a release").

Among the STM32, the **STM32U5** is the one kept. Its port was begun on 2026-09-25, for
the STM32U585 of the Arduino UNO Q (`stm32u5.md`). It was written anew in the manner of
the RP2350's. The older STM32 ports were removed on 2026-09-26 (9783ab4), the F4 last,
once the U5 ran on its board with a check of each commit. The U5 sleeps too well for
DVFS to gain (`power-aware.md`). Measured on 2026-10-03, a cycle costs least at 160 MHz.
Racing to Stop 2 beats every slower speed, on the U5's SMPS and LDO alike (item 4). The
**STM32L4** is set aside.

The **STM32U3** port is for a NUCLEO-U385RG-Q, ordered on 2026-10-06. It was written
from RM0487, and the board came on 2026-10-09. Its endurance test first ran some minutes
on it without an error, hard and soft (`stm32u3.md`, "On the board"). On the candidate
of release 0.1, each of the STM32U3's three kernels ran 8 hours without an error (task
14).

## Release 0.1

Written on 2026-10-07 from every note of the project, after the user set the rules of
`CLAUDE.md`: one task at a time (withdrawn on 2026-11-27), carried to its end; a release
when it is coherent, with no date. Coherent means two things. Each claim the release
makes is checked on the code it ships. Each endurance run and measurement it cites was
made on that code, or is marked as made on an older version (for endurance runs too
since 2026-12-23).

**Scope.** The hard, soft and power-aware kernels, each under EDF and DM, on the boards
that check every new head of `main` and of a pull request:

- the RP2040, with all three kernels;
- the RP2350;
- the STM32U5;
- the STM32U3, added by the user on 2026-10-09, with all three kernels. The power-aware
  one came in once task 11 found DVFS worth it there.

The API (`api.md`) is not yet stable: 0.x, as semantic versioning has it.

**Tasks, in order, each finished before the next begins.** Since 2026-10-09, a task left
with nothing but a wait may be set aside for the next, two at most, as `CLAUDE.md` had
it until 2026-11-27. The wait may be an endurance run, the CI or the user's work at the
bench. Task 2 waited so, and task 3 does. Task 4 began the same day.

1. **What the soft kernel's test of an optional instance costs on the Pico — done on
   2026-10-07** (`method.md`, after "It went into the kernel"). `DemandFits` took up to
   420 µs, and the board missed deadlines. The kernel went back to the count, as the
   user decided. The count took 13.8 µs in the mean and 31.0 at most over 20,000 tests,
   and kept every deadline (`make KERNEL=SOFT bench-admission`,
   `tools/admission_cost.py`).
2. **An endurance run that exercises the soft kernel's optional instances — done on
   2026-10-10.** `SoakPico` and `SoakU5`, built with `KERNEL=SOFT`, give every task m =
   k = 1. No optional instance runs, and no test of one. The task: a variant with
   (m,k)-firm tasks, under a load that forces drops, checking that no mandatory instance
   misses its deadline.

   Written on 2026-10-08: each port's soft build adds `SoakFirm` to its endurance test
   (`SoakFirmPico`, `SoakFirmPico2`, `SoakFirmU5`, `SoakFirmU3`, `SoakU5.c`). It is a
   (2,5)-firm task of 5 ms, working 1.5 ms of each. A long task declares 7 ms of its 10.
   The kernel's test refuses the optional instances whenever the long task arrives
   before their deadline. Each instance checks from the clock the instances dropped
   before it. It counts an error for a mandatory one among them, a number other than
   `OSGetTaskInstance`'s, or an end past the deadline. Under Renode, EDF and DM, 3.5 s
   of `SoakFirmU5` ran 280 mandatory instances and some 200 optional ones, and dropped
   some 215, without error. A kernel given m = 3 where the task counts 2 made 4 errors.
   `make -C .../nucleo-u575 KERNEL=SOFT` builds it for the NUCLEO-U575ZI-Q, and
   `tools/soak.py` reads its counts.

   On the board from 2026-10-08 05:28 UTC, at 98d8051. After 23 h 46 min: 6.85 million
   mandatory instances, 6.34 million optional ones run and 3.93 million dropped. Every
   count of the kernel was at 0, and the latest end 4,016 µs into the 5 ms. The link
   lost a byte. The fault was the UART driver's, from the STM32U5 port on (`stm32u5.md`,
   "The endurance test").

   Run again on the fix, d9bad06, from 2026-10-09 05:53 UTC. At 16:55, the reader
   mistook one report with some 20 bytes missing from its middle for one from an older
   image. Its numbers were shifted: 67,879,873 errors for one line. The board's counts,
   kept from the start of the run, were at 0 the minute after. The bytes were lost by
   `tools/soak.py`. It read the port once a minute: 18 kB of reports, against Linux's 4
   kB. It now drains the port as they come, and takes only the image's own length
   (9597205, d1a6c86). The run went on under it from 19:51 UTC, continued without a
   reload, the link's count at 0 errors.

   At 24 h, 2026-10-10 05:53 UTC: 6.91 million mandatory instances, 6.40 million
   optional ones run and 3.98 million dropped. Every count of the board was at 0, and
   the latest end 4,016 µs into the 5 ms. The link had 0 errors and 0 overruns. The
   reader had rejected no line since 19:51. The `errors` total of `tools/soak.py` for
   this run still holds the 67,879,873 of the line misread.
3. **The STM32U3 on its board — done on 2026-10-10, but for D0, D1 and JP4.** Added by
   the user on 2026-10-09, the day the NUCLEO-U385RG-Q came. `SoakU3` ran 329 s and
   `SoakFirmU3` 182 s without an error (`stm32u3.md`, "On the board"). `SleepU3` ran
   60 s through Stop 2, within every bound of `tools/unoq_sleep.py`.

   Written the same day (2e7f0b6): the board check of each commit, `board/u3`, as
   `board/u5`. It passed by hand. Its images are built by the CI, and its long run is
   the service `escapement-soak-u3`. The points of "What only the board can decide" that
   it answered are in `stm32u3.md`, "On the board". Left then:

   - 24 h of `SoakFirmU3` without an error, then `BOARD_CI_U3=1` on the bench;
   - the pins D0, D1, D7, D8, D12 and D13, and the current on JP4, which need the user
     at the bench;
   - the LSE's start, R1RDY and BOOSTRDY timed, or recorded as open.

   The run from 07:14 UTC was stopped at 12 h 32 min. The reader of 9597205 had
   continued that run without a reload. It took the link's count from a report left a
   minute in the buffers, behind the board's, and the board counted an error of the link
   (task 2 says why). The run was loaded again under d1a6c86 at 19:51 UTC, its 24 h to
   end on 2026-10-10 at 19:51 UTC.

   Done then: 24 h 2 min and 80 wraps. Every count of the board was at 0. The run had
   6.92 million mandatory instances, 6.53 million optional ones run and 3.85 million
   dropped. The latest end was 4,029 µs into the 5 ms, and the pulse at most 92 µs late.
   The link carried 55.3 MB with no error and no overrun, and the reader rejected no
   line. The MSI locked again 3 times (`stm32u3.md`, "On the board"). The same evening,
   `ClockU3` timed the set-up, and the PPK2's logic inputs found D7, D8, D12 and D13 on
   their pins. Left for the user to do at the bench: D0 and D1, LPUART1, which need the
   FTDI cable, and the current on JP4, with task 11's measure. `BOARD_CI_U3=1` was
   turned on in task 4.
4. **The examples from flash, on every board that allows it — done on 2026-10-10.** They
   ran from SRAM, loaded over SWD. The task: run them from flash on the Pico, the Pico
   2, the NUCLEO-U575ZI-Q (`SleepU5Flash` already does there) and the NUCLEO-U385RG-Q.
   The task also covers what flash brings in: the RP2040's and RP2350's execute-in-place
   cache, the STM32's wait states as the clock changes, DVFS with code read through XIP.
   Not on the UNO Q's STM32U585: its flash holds Arduino's firmware, which stays. The
   STM32U5's flash takes some 10,000 erasures. A board check may not program it at each
   commit, and how often it may is part of the task.

   Begun on 2026-10-09 with the Pico 2, the one board free of an endurance run: `make
   FLASH=1`, built by the CI, and `tools/pico2_flash.sh`. From its flash, the examples
   that count in memory and those of the UART pass. The exception is the overlapping
   outcome of LB, which `LitmusPico2` meets from SRAM only (`rp2040.md`, "From the
   flash"). That criterion is checked from SRAM only, as the user decided on 2026-10-09.

   The Pico the same day (`rp2040.md`, "The Pico from its flash"): a second stage of our
   own, `tools/pico_flash.sh`. The timer events and DVFS on one core pass from the
   flash. The plain array of `FourSlotCoresPico` never tears there, and its criterion is
   checked from SRAM only, as the user decided. Under the power-aware kernel, the first
   rounds took hundreds of microseconds, the XIP cache cold, and the reader overran its
   first period. The kernel and the port now run from SRAM in a flash image of the
   RP2040 and the RP2350, as the user decided the same day.

   The two NUCLEO boards take `make FLASH=1` too. It was not yet run then: their boards
   held endurance runs. How often their flash may be written was set on 2026-10-09. Both
   take 10,000 erasures a page (RM0456 rev. 7, 7.3.8; RM0487 rev. 3). Some 21 commits a
   day since 2026-09-19, 63 at most, would wear out a flash written at each commit in
   about a year. `tools/nucleo_flash.sh` reads the flash against the image first, and
   writes only what differs. It counts each write on the bench, and stops at 1,000 in
   all, a tenth of the endurance. It also takes a cap a day, `NUCLEO_FLASH_PER_DAY`. The
   board CI was to set it to 1, as the user decided on 2026-10-09, its other checks
   staying in SRAM: some 365 writes a year. The script's paths were checked on
   2026-10-09 against a stand-in for OpenOCD, and its Tcl in OpenOCD.

   On the NUCLEO-U575ZI-Q on 2026-10-10, once its run of task 2 ended: both paths on the
   board, one write, and one image found identical. `tools/soak.py` starts an image
   linked into the flash through `tools/nucleo_flash.sh`. `SoakFirmU5` and `SoakU5` ran
   10 min each from the flash, every count at 0 (`stm32u5.md`, "The endurance test from
   the flash").

   The board CI, as the user decided on 2026-10-10:

   - no check of each commit on the NUCLEO-U575ZI-Q, as before;
   - on the NUCLEO-U385RG-Q, the check stays in SRAM. The board's long run runs from the
     flash, written only when the commit's image differs, once in 24 hours at most
     (`tools/unoq_check.sh`, `board_ci.md`). Its three outcomes, written, held back and
     failed, were checked with stand-ins for the boards.

   The user lifted both caps the same day, the day's and the 1,000 in all, on every
   board. Each commit that changes the long run's image writes it, each write still
   counted.

   Done on 2026-10-10, once task 3's run ended: `SoakFirmU3` and `SoakU3` ran 10 min
   each from the NUCLEO-U385RG-Q's flash, written by `tools/soak.py` through
   `tools/nucleo_flash.sh`. Every count was at 0, and the link without an error
   (`stm32u3.md`, "The endurance test from the flash"). Its long run since is the
   service `escapement-soak-u3`, `SoakU3` of c7c8afa from the flash. `BOARD_CI_U3=1` is
   on the bench, which checks the board at each commit.
5. **Every mutant read — done on 2026-10-10.** The task: every survivor of each kernel
   at 300 task sets killed by a test, marked as equivalent with its reason
   (`test/host/equivalent-mutants.jsonl`), or recorded in `method.md` as a behaviour no
   test reads, and why. The hard kernel's unread ones first (0, 127, 130, 206, 225, 226,
   236, 459), then those of the soft and power-aware kernels never read. The scores
   measured again on the code as it then is.

   Begun on 2026-10-10, before tasks 3 and 4 ended, as the user allowed:

   - the hard kernel's eight read: six killed, one marked as equivalent, one recorded
     (`method.md`); 87.6 %, and 97.0 % of those not marked as equivalent;
   - the soft kernel's 142 read the same day: 84.0 %, and 95.4 % of those not marked as
     equivalent;
   - the power-aware kernel's 119 too: 82.6 %, and 95.5 % of those not marked as
     equivalent.

   Every survivor is killed, marked as equivalent, caught by `tools/check_order.py` on
   the ARM builds, or recorded in `method.md`, "The mutant campaigns, by date".
6. **The mutants further — done on 2026-10-10.** Added by the user on 2026-10-10, the
   day task 5 ended, from what its survivors left. The task: teach
   `tools/check_order.py` the loads and the event FIFO's posting. The soft and
   power-aware kernels' barriers order them, and the tool does not follow them (soft
   111, 122, 124, 508, 540, 542, 544; power-aware 631, 633, 635). Then write scenarios
   for the narrow ones: the share reserved for events under EDF (soft 199, 203, 204,
   206), EDF*'s ties after the wraparound (power-aware 129, 130, 140), and a slack
   pending at the wraparound (143, 144). Task 8 was set aside meanwhile, its first part
   done (6a4f138).

   Done on 2026-10-10. The loads need no rule, since `ScheduleNextTask` runs in a
   context not to be saved. The FIFO's barriers keep its order on every build, checked
   from the disassembly. Three tests kill six (`method.md`). Soft: 84.1 %, and 96.7 % of
   those not marked as equivalent. Power-aware: 83.0 %, and 96.4 %.
7. **The power-aware kernel against its reference under DRA — done on 2026-10-10.**
   Added by the user on 2026-10-10. Task 6's search at 20,000 task sets found set 19989
   of `pa_dra` (seed 1). In it, a task with one tick of work left resumes at 4674 at
   speed 1, where `tools/speed_reference.py` gives the fastest. No deadline is missed.
   The task: find which of the two is wrong, in the code and in the ZottaOS manual. If
   it is the kernel, correct it with the user's agreement. Keep the set in
   `tools/differential.py` once both agree.

   The reference was wrong. It served a periodic release and a signal of one instant in
   one pass of the handler, where the host makes two. It lost the server's excess that
   the first pass counts. It is corrected, and the set kept (`method.md`). Since #116
   (2026-12-03), each release counts the excess before it sets the server's deadline.
8. **The documentation against the code — done on 2026-10-10.** The task:

   - each claim of `README.md` checked again against what checks it (`method.md`, "What
     the README claims"), on the code as it then is;
   - `api.md` stating that the API is not yet stable;
   - the known limits stated where a reader meets them: an optional instance tested
     once, DM keeping the count, DVFS worth nothing on the STM32U5 and some 10 % on the
     RP2350, and the energy verdict on the RP2040 as task 9 finds it.

   Checked again on 2026-10-10 (`method.md`, "What the README claims"). Every claim of
   behaviour holds, and the stale rows are corrected (6a4f138). The boards checked at
   each commit become four when task 4 turns on the NUCLEO-U385RG-Q's check. The
   RP2040's verdict is task 9's to write.
9. **The energy verdict on the RP2040 — done on 2026-10-10.** Added by the user on
   2026-10-10, who had put it off until after this release on 2026-10-07. It is item 1
   below, on its bench: a plain Pico powered and measured by the PPK2. The task: whether
   DVFS beats racing to sleep, and what the same bench settles with it. That is the idle
   task at 12 or 125 MHz, DRA, DR_OTE and DM_SLACK against OTE, the regulator's
   settling, and the core undervolted. The verdict written where `README.md`,
   `power-aware.md` and `rp2040.md` list it as open. It needed the user at the bench: a
   plain Pico, probe2's, whose endurance run the user stopped on 2026-10-10 for it, and
   the PPK2 wired to it.

   Prepared on 2026-10-10: `SleepPico` (`rp2040.md`, "For the PPK2: SleepPico") was
   checked on probe1's Pico W without the PPK2. That covered its phases, its operating
   points and the lock of PLL_SYS, 55 µs. Measured the same day on probe2's Pico
   (`power-aware.md`, "Measuring the RP2040"):

   - a cycle costs least at 125 MHz;
   - DVFS saves up to some 5 % with the idle task in WFI, nothing in SLEEP;
   - the sleep is the lever, 73 %, and a SLEEP with PLL_SYS stopped would save more:
     task 10.
10. **The RP2040's idle task in SLEEP with PLL_SYS stopped — done on 2026-10-10.** Added
    by the user on 2026-10-10, from task 9's verdict: 1.22 mA against 5.07 in SLEEP with
    PLL_SYS running. The task, as the RP2350's idle task does it
    (`Escapement_SleepGate.c` there):

    - PLL_SYS stopped for each sleep long enough;
    - the sleep ended early by an alarm of its own, so that the lock, some 55 µs, is
      over by the kernel's next alarm;
    - clk_sys's auxiliary source moved off PLL_SYS first, without which the chip faulted
      waking from SLEEP (`rp2040.md`, "For the PPK2: SleepPico");
    - under the power-aware kernel too, at whichever operating point.

    Checked on the board: the timer events and the deadlines on time, and the current
    with the PPK2. Done on probe2's Pico (`rp2040.md`, "SLEEP with PLL_SYS stopped").
    The timer events' figures are unchanged under the hard and power-aware kernels,
    every event 0 µs late. `TaskLEDPico` draws 2.18 mA against 5.49 with PLL_SYS running
    (−60 %), and 2.22 and 2.41 under OTE and DR_OTE. Alarm 3 is now kept out of the
    timer events once the sleep uses it. The same holds on the RP2350, whose port lacked
    the guard.
11. **DVFS on the STM32U3: measured, then the power-aware kernel if it pays.** Added by
    the user on 2026-10-10. First the measure (`stm32u3.md`, "Measuring DVFS"):
    `DVFSU3Flash` (0b17ba9) on the NUCLEO-U385RG-Q, the PPK2 in place of JP4, after the
    pins of task 3. DVFS pays if a CRC at 48 MHz in range 2 costs less charge than at
    96 MHz in range 1, by more than the Stop 2 that the time saved at 96 MHz would
    sleep. The verdict is written in `power-aware.md` either way.

    If it pays, the power-aware kernel is added to the port:

    - `OSSetProcessorSpeed` on the sequences `DVFSU3.c` checks;
    - TIM2 and TIM4 rescaled at each change, so that the kernel's time does not slip
      (plan §5.3);
    - USART1 on HSI16, so that its rate does not follow the clock;
    - the wake-up from Stop 2 at the point in effect;
    - the Renode platform and the board check with it, and the kernel's run of task 14
      on the board.

    If it does not, the port stays hard and soft. It needed the user at the bench for
    the PPK2.

    Measured on 2026-10-10 (`stm32u3.md`, "Measuring DVFS"). On the SMPS, a CRC costs
    14.2 % less at 48 MHz in range 2 than at 96 MHz in range 1. That is far more than
    the Stop 2 given up: DVFS pays.

    **Done on 2026-10-11** (`stm32u3.md`, "The power-aware kernel"; the verdict in
    `power-aware.md`). There are two operating points, 48 MHz in range 2 and 96 in
    range 1. The speeds of 24 and 12 MHz cost more a cycle than 48. The plan had TIM2
    and TIM4 rescaled. Instead, they count the MSIK, 12 MHz whatever the core runs at:
    rewriting a prescaler loses the fraction of a microsecond under way at each change.
    On the board, `BenchDVFSU3` lost no microsecond over 5.8 million changes in a
    minute. A raise took 15.2 µs, a fall 4.3. The board check on the power-aware images
    passed by hand. `board/u3` checks them at each commit from this one on, before the
    hard kernel's. Renode runs the whole suite on a `KERNEL=PA` build. The kernel's run
    of task 14 was to come with the others.
12. **A review of the whole, code and documentation.** Added by the user on 2026-10-10,
    before the freeze, so that what it found would be fixed before the candidate and its
    runs. The review was made by agents on Claude Fable 5.1. Each was given one part,
    and none the conclusions of another:

    - the three kernels;
    - the RP2040 and RP2350 ports;
    - the STM32U5 and STM32U3 ports;
    - the flash images and their tools (second stages, linker scripts, `pico_flash.sh`,
      `nucleo_flash.sh`, `unoq_check.sh`);
    - the documentation against the code: each claim of `README.md` and of the pages it
      links to, against the code and the measurement it rests on.

    First came what no audit had read: the STM32U3 port, the flash images, the RP2040's
    sleep with PLL_SYS stopped, and the kernels' changes since the review of 2026-09-30
    (`method.md`, "Audits, and what they leave unproved"). Each finding was checked
    against the code before it counted. It was then fixed, judged not a fault, with its
    reason, or left open in the notes. What the review found, and how it was checked, is
    recorded in `method.md`.

    **Done on 2026-10-11** (`method.md`, "The review before release 0.1"): five agents
    at fef9d5e, each finding read against the code or the data.

    - The documentation had nineteen things out of date, all corrected.
    - The ports and tools had, among smaller ones: a timer written while still in reset
      by the RP2040's and RP2350's sleep; a power-aware check of the STM32U3 that left
      the board's long run reading it; and Makefiles that linked one kernel's objects
      into another's images.
    - The kernels had an overflow of the power-aware kernel's times after two wraps
      idle, reproduced by `TestLongIdle` and fixed.

    Each finding was fixed, or left open with its reason.
12b. **The entry pages made plain and inviting.** Added by the user on 2026-10-11, after
     the review. The task: `README.md` and the pages a visitor reads first
     (`architecture.md`, `build.md`, `api.md`) in short sentences, one idea each and the
     conclusion first, the detail left to the technical pages. The README's opening and
     its figures laid out to catch the eye, with simple diagrams where they help. No
     fact added, removed or changed: each figure and date checked unchanged against the
     diff.

    **Done on 2026-10-11.** The README opens on three points and the Pico's DVFS figure.
    A diagram shows what each push goes through, and the energy measured on each chip is
    a table. `architecture.md` opens its targets with a table too. The numbers of the
    README are the same before and after.
13. **The freeze.** A tag `v0.1.0-rc1` on a commit whose CI and board checks pass. The
    tools that task 14 needs went in first, as the user agreed on 2026-10-11, so that
    the candidate carries what tests it. `tools/soak.py` runs a Pico from its flash and
    drives a Pico 2 (`pico2`), each checked on its board for 3 minutes.
    `tools/endurance.sh` runs one platform's kernels in turn, each under a status of its
    own.

    **Done on 2026-10-11**: `v0.1.0-rc1` on c0ff963, its CI and its four board checks
    passed. From it on, fixes only. Until the runs of task 14 had run every kernel
    again, `EscapementHard.c` was to stay as it was at 041af76, the commit of its
    week-long run.
14. **Endurance on the candidate — done on 2026-10-12.** 8 hours for each kernel on each
    platform, as the user decided on 2026-10-10. It was a week until then, cut to 24
    hours, then to this (rule 3 of `CLAUDE.md`, "Before a release"). Ten runs, one board
    a platform: in turn on each board, and in parallel across them, from flash once task
    4 was done. The soft kernel ran the (m,k)-firm variant of task 2 (`SoakFirm*`), the
    others `Soak*`:

    - RP2040, probe2's Pico: hard, soft, power-aware, 24 hours in all. The PPK2 of task
      9 was unwired first, and the board powered by its USB again.
    - RP2350, probe3's Pico 2: hard, soft, 16 hours. The board CI skips the Pico 2 while
      a run holds `lock-probe3`, as it skipped probe2's Pico (`board_ci.md`).
    - STM32U5, the NUCLEO-U575ZI-Q: hard, soft, 16 hours.
    - STM32U3, the NUCLEO-U385RG-Q: hard, soft, power-aware, 24 hours in all.

    The runs before the candidate are cited beside, not in their place:

    - the hard kernel's week on the Pico, at 041af76;
    - the power-aware kernel's 4 d 18 h 47 min at 80cc6dc, stopped on 2026-10-10 for
      task 9's PPK2: no restart, no error, 384 wraps;
    - the soft kernel's day on each NUCLEO board (tasks 2 and 3).

    A fix to a kernel was to make an `rc2`, and start that kernel's runs again on every
    platform.

    Begun on 2026-10-11 at 14:27 UTC: the ten images built from the tag,
    `tools/endurance.sh` on each platform. The two NUCLEO boards kept running the image
    they had instead of the tag's: `soak.py` loads a NUCLEO only if it is silent.
    Stopped two minutes in, both started again at 14:29 with `BOARD_SOAK_RELOAD`, which
    `endurance.sh` sets since. That was a fix to the tools alone, its commit held back
    so as not to start the board CI meanwhile.

    All ten passed, each status `endurance/<platform>-<kernel>` posted on c0ff963 in
    success. Each ran 8 hours. None had an error, a restart or a reading REJECTED. Each
    counted 26 wraps of the kernel clock. The hard kernels ended on 2026-10-11 near
    22:30 UTC. The Pico 2's and the STM32U5's soft kernels ended on 2026-10-12 near
    06:30, and the Pico's and the STM32U3's power-aware kernels at 14:30. The logs stay
    on the UNO Q, in `~/endurance-rc1/images`. `escapement-soak-u3` started again after,
    and the commits held back were pushed.
14b. **What the STM32U3's power-aware kernel saves — item 7, brought into 0.1 — done on
     2026-10-12.** Added by the user on 2026-10-11, during the runs of task 14. It was
     measured on the candidate's own images, so that the verdict is on the code
     released. `SleepU3` was built from the tag with `FLASH=1 PHASES=30`. It ran under
     the hard kernel racing to Stop 2, against the power-aware kernel under each policy
     (`KERNEL=PA`, `POWER=` OTE, DRA, DR_OTE, DM_SLACK), as on the RP2040
     (`power-aware.md`, "Measuring the RP2040"): five images. `TaskLEDU3` was set aside:
     it drives LD2 on D13, whose current the PPK2 in place of JP4 would count. The
     measure was to come after the U3's runs ended, the board free, the PPK2 put in
     place of JP4 by the user. The verdict written in `power-aware.md` and `stm32u3.md`,
     and in the release's notes. A fault the measure found in the code would make an
     `rc2`, and start the U3's runs again.

    Measured from 15:24 to 15:51 UTC, then again from 15:56 to 16:23, 300 s an image
    (`tools/pa_u3.py`):

    - 3.3 to 4.0 % less charge than the hard kernel with the idle task in Stop 2;
    - 6.6 to 6.8 % less in Sleep;
    - the two runs within 0.15 % of each other;
    - DRA some 2 µA above the other policies in both;
    - no fault in any image, and no `rc2` (`stm32u3.md`, "The power-aware kernel").

    Each image was written through the PPK2, CN1 left in, then powered down 6 s. The
    ST-LINK's virtual COM port hands over what it held while no one read it, which the
    tool drops.
15. **The release — done on 2026-10-12.** Its notes, from `git log` since the fork and
    from this page; the tag `v0.1.0`; a GitHub release. Then, as the user decided on
    2026-10-11, `main` takes changes through pull requests only. A GitHub ruleset on it
    requires a pull request with the CI's `build` passed, and a linear history. It
    allows neither a force push nor a deletion on `main`, and no push straight to it,
    the user's included, unless the rule is turned off on purpose. The rule is written
    in `CLAUDE.md`, "Rules that do not change". The board checks still ran once a change
    was merged: `tools/board_ci.sh` built `main` alone, and a pull request ran nothing
    on the bench (its header). Pull requests let work go on while an endurance run holds
    `main` still, as the eight commits waiting through task 14's runs did not.

    The tag `v0.1.0` is on 8f3f794. Its CI and its four board checks passed. Its code is
    the one the candidate's runs and measures were made on, but for the number of the
    release in `Escapement.h` (`ESCAPEMENT_RELEASE`). Its 31 board images are byte for
    byte those before. The release was published the same day. The rule on `main`, a
    GitHub ruleset, requires the job `build` that the workflow gained for it, which
    passes only if every other job did.

**Not in 0.1**, open after it:

- DORMANT on the RP2350 with the external 32.768 kHz oscillator (item 5, step 3);
- the PPK2 as a check of each commit on the STM32U5 (item 4);
- how often a wake-up byte of LPUART1 comes out wrong (item 6);
- testing a dropped optional instance again;
- an exhaustive enumeration of small task sets, and fuzzing;
- a test of optional instances by processor demand that counts its own cost, bounded and
  measured on each target, and costs less (`DemandFits`, taken out on 2026-10-07,
  `method.md`).

## Release 0.2

Decided by the user on 2026-12-10, in place of a 0.1.1 (#175). `v0.1.0` ships faults
fixed since on `main` alone (#106, #107, #108, #109, #110, #116, #117, #118, #121, #136,
#165): carried one by one to `release/0.1`, each would have cost a candidate, the board
checks and the endurance of its kernel, as much as a release. The steps are those of
`CLAUDE.md`, "Before a release"; #175 keeps their list.

**Scope.** As 0.1, plus the RP2350's Hazard3 cores with the hard and the soft kernel
(#77). Out of it: the power-aware kernel on the RP2350 (#23), a deeper sleep (#6), the
Hazard3's current (#77's last part).

**Before the freeze, done by 2026-12-11.** The stack guard's texts (#172); the CI's
image taken by its digest (#173) and what it is built from pinned (#177); the Hazard3's
`SoakPico2` run by `tools/soak.py` (#176); the fuzzer's first part (#184, PR #188) and
the fault of `tools/response_times.py` it found (#186); the release's files signed by
`release.yml` (#185, PR #189); the README's checks and figures brought up to date (PR
#190).

1. **The freeze — done on 2026-12-11.** `v0.2.0-rc1` on e94b33b, once its CI and its
   four board checks passed (`CLAUDE.md`'s step 2). From it on, fixes only, each a new
   candidate.
2. **The candidate's runs — done on 2026-12-13.** The mutants of the three kernels, on
   home from 2026-12-11 at 300 task sets a build: hard 90.3 %, soft 86.0 % and
   power-aware 85.7 % of the valid mutants, 97.6, 97.3 and 97.1 % of those not declared
   equivalent, each above 0.1's; every survivor read by 2026-12-12, two outcomes changed
   then, one question left to #194 (`method.md`). The twelve endurance runs of 8 hours
   ran from 2026-12-11 to 2026-12-13: the NUCLEO boards and, as decided by the user on
   2026-12-12, the Pico 2 on the UNO Q (home's failing again, #179), and the Pico on
   home. Each ran its 8 hours with neither an error nor a restart, 26 wraps each. The
   three statuses of home's Pico were posted by hand on 2026-12-14: home has no token,
   and `tools/soak.py` posts none without it, and says nothing (#200).
3. **What the release cites, checked on the candidate — done on 2026-12-12.** The
   coverage: every line run or excluded with its reason, 30 excluded, and 1,509 of 1,622
   branches taken, 93.03 %, the floor (`tools/coverage.py`). The README's figures drawn
   again from the host's runs, the same (`tools/host_figures.py --check`). The sizes of
   the code read in the candidate's CI (run 48823379182), the same as `docs/build.md`'s.
   The measurements made on a board before the candidate are not made again, as the user
   decided on 2026-12-12, but for the bounds the board checks hold the candidate to: the
   README dates each, or names the change it came before, and says they were made on an
   older version of the code. Its claims were checked on the candidate: those a test or
   a tool reads held in its CI run and its four board checks (`method.md`, "What the
   README claims"), and "Hypotheses that were wrong" brought up to date with #179
   (05cb302) and power-aware 78. The known limits stay where a reader meets them, and
   `api.md` keeps the API at 0.x.
4. **The release's text and number — done on 2026-12-14.** `NOTICE` and the headers:
   the pico-sdk's notice kept where its interrupt handler is carried over (PR #192),
   `LICENSE` and `NOTICE` in the images' archive (PR #197); the release numbered in
   `Escapement.h`, `ESCAPEMENT_RELEASE` "0.2.0" (PR #201), the 39 board images byte for
   byte the candidate's (compared on 0205c6f); `SECURITY.md` supporting 0.2 in place of
   0.1 (PR #203).
5. **The release — done on 2026-12-14.** The tag `v0.2.0` on 172f8e8, the merge of
   PR #203; `release.yml` built the release's files and signed them (run 49343366522),
   four in its draft, which was published with its notes. `release/0.2` was made from
   the tag, the user turning the rule off for the push, then on again: the rule on
   `main` and `release/*` wants a linear history, which `main`'s, with ZottaOS's 15
   merge commits of 2012 and 2013, does not have, and the check `build` on the commit.

## Release 0.3

Prepared from 2026-12-26. The steps are those of `CLAUDE.md`, "Before a release".

**Scope.** As 0.2, plus the power-aware kernel on the RP2350's Arm cores (#23, its first
half), tasks created while the hard kernel runs on the Hazard3 cores, and the kernel on
escapement-core's Xh3edf (#207, #238), experimental. Out of it: the power-aware kernel
on the Hazard3 cores (#23), a deeper sleep on the RP2350 (#6), the early release on
Xh3edf (#285).

The code of the hard, the soft and the power-aware kernels is 0.2's: from `v0.2.0` to
04654b8e, `EscapementHard.c` and `EscapementSoft.c` have not changed, and
`EscapementHardPA.c` by a comment alone. What is new lies in the ports, the kernel on
Xh3edf, the examples' Makefiles, the tests and the tools.

**The endurance.** Thirteen images: 0.2's twelve, and the power-aware kernel on the Pico
2's Arm cores. On 2026-12-26 they were built on home from 04654b8e with `Escapement.h`
numbered 0.3.0, with the same compilers as 0.2's (GCC 16.2). The twelve are byte for
byte those that ran their 8 hours from 2026-12-11 to 2026-12-13 (`objcopy -O binary`,
against the files kept on home and on the UNO Q, which ran them).

The user decided two exceptions for 0.3 on that day (`CLAUDE.md`, "Before a release",
item 3). The twelve are not run again, as long as the candidate's are still the same
bytes: the thirteenth alone runs its 8 hours, on the UNO Q's Pico 2, home's still
failing (#179). And the kernel on Xh3edf stays experimental, held to no endurance: the
ULX3S that ran it is driven by hand, and is not on the bench.

**0.3.0 — published on 2026-12-27.** The tag `v0.3.0` on d4921dc5: the candidate
`v0.3.0-rc1` (673a89a6) and `SECURITY.md` supporting 0.3 in place of 0.2. The thirteenth
image ran its 8 hours on the candidate without an error.

**0.3.1 — published on 2026-12-27.** The tag `v0.3.1` on ffbb1d4e, the commit of its
candidate `v0.3.1-rc1`: the fix of #283 and `SECURITY.md`'s corrections on how a release
is verified, both from `main` (PR #295). Of the 43 images of the release, 32 are byte
for byte 0.3.0's (`objcopy -O binary`); the eleven others are the `Sleep*`, which sleep
in Stop 2. The user decided that day that it goes out without a new endurance run: no
kernel is touched, and the thirteen images are 0.3.0's.

## Open work

Since 2026-10-12, the open work is in the repository's issues, in order on its project
board (github.com/beber007/escapement/issues; github.com/users/beber007/projects/1).
This page keeps the direction and what is done. The open items of the list kept here
until then became these issues:

| Item | Issue |
|---|---|
| 0. Two weeks of endurance on a board | #4 |
| 4. The STM32U5's energy (now the STM32U3's) | #5 |
| 5. A deeper sleep on the RP2350 | #6 |
| 6. How often a wake-up byte of LPUART1 comes out wrong (what was left of it) | #7 |
| 7. Why DRA draws some 2 µA more on the STM32U3 (what was left of it) | #8, closed as not planned |
| 8. A reset of the NUCLEO-U385RG-Q that nothing asked for | #9, closed as not planned |
| 10. A tool to measure each task's WCET | #10, done |
| 11. What a visitor of the repository sees | #11 (done), #12, #13 |
| 12. Lock-free mechanisms beyond the slot buffers and the queues | #14, merged into #15 |
| 13. The drivers, and the description of the boards | #15, #16 |
| 14. Noticing an overrun as it happens | #17 |
| 2 and 3. The power-aware kernel and DVFS on the RP2350 | #23, reopened on 2026-11-05; the Arm cores done on 2026-12-14 |

and, from "Not in 0.1", #18, #19 (done; its fuzzing dropped at the review of the open
issues, 2026-11-29, `differential.py` already drawing the signals at random) and #20.
The items done are kept below, under Done.

## Done

### Issues closed

- **(m,k)-firm tasks for the kernel on Xh3edf (after #207), 2027-01-01.** `make
  ARCH=riscv KERNEL=XH3EDF FIRM=1` gives it the soft kernel's calls, for a unit built
  with `EDF_MK` (`docs/api.md`, "On escapement-core's Hazard3"). escapement-core's
  check of it passes on its simulated core and on the ULX3S, its SoC built so.

- **Deadline-monotonic scheduling for the kernel on Xh3edf (after #207), 2026-12-31.**
  escapement-core's unit has, since its 6cfb149, deadline-monotonic priorities when
  built with `EDF_DM` 1. `make ARCH=riscv KERNEL=XH3EDF
  SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING` builds the kernel for them; its start refuses
  a unit without them. `test_xh3kernel_dm` and `tools/differential.py xh3_dm` check it
  on the model of the unit, which `test/host/xh3edf/dm.txt` ties to its Verilog. The
  images under EDF are the same bytes as before (`objcopy -O binary`). escapement-core's
  SoC is not built with `EDF_DM` yet.

- **A task deleted as it runs no longer held to its budget (#292), 2026-12-27.** The
  texts said that the kernel on Xh3edf still counted it. The unit counts nothing for a
  slot disarmed until its next arrival: on escapement-core's simulated SoC, 75 cycles of
  some 3,000, and the hook not called. `docs/api.md` and `EscapementHard.h` say so now,
  and the host's model of the unit, which counted them, does as the unit.

- **The early release of the kernel on Xh3edf's periodic tasks (#285), 2026-12-27.**
  Under `make ARCH=riscv KERNEL=XH3EDF LEAD=1`, the unit releases each a tick before its
  arrival, and the handler waits for the arrival once its entry is over: a steadier
  start, for up to a tick of processor time a release (`docs/api.md`, "On
  escapement-core's Hazard3"). `LatencyTickPico2` times it, and four modes of
  `test_xh3kernel` check the rest on the model of the unit.

- **A wake-up from Stop 2 missed under a large margin (#283), 2026-12-27.** On the
  STM32U5 and the STM32U3, `OSSetStop2Wake` given a margin near 5 ms could leave
  LPTIM1's alarm met before the sleep: the chip slept 2 s, which the kernel's clock lost
  without a word. The idle task waits in Sleep for an event that near. The default, 3
  ms, was not concerned. No test ran another margin than the default: `Stop2MarginU3`
  and `Stop2MarginU5` show it under Renode (`docs/stm32u5.md`).

- **The fuzzer stays by hand (#184), 2026-12-27.** `tools/fuzz.sh` and `tools/fuzz.py`,
  there since 2026-12-11, were to run in the CI, AFL++ in its image. Measured first,
  with two faults put back in two builds each, a minute a build found one case of four,
  where `tools/differential.py` found three, one of them by a set kept for it. On
  `hard_edf` it reached no more lines of the kernel than 300 inputs at random
  (`docs/method.md`, "Task sets a fuzzer draws"). The CI is left as it is. Also left out
  of the issue's plan: the (m,k)-firm tasks, and seeds from `differential.py`'s sets.
  The order of priorities is checked by `fuzz.py`, not in the binary, and
  `tools/fuzz.sh` stands for a target of the Makefile. The host test's mode `fuzz` goes
  through `LLVMFuzzerTestOneInput`, libFuzzer's entry, by which OpenSSF Scorecard also
  knows a project in C that is fuzzed: it does not see AFL++ run by hand.

- **Bounds for the values of options (#272, #274), 2026-12-24.** On the STM32s, `RUN`
  and `WAKE` are now whole numbers from 1: `RUN=010000` was read in octal, and `RUN=0`
  built a phase that computes nothing. `PHASES`, `RUN`, `WAKE`, `DVFS_PHASE_S` and
  `PHASE_PERIODS` have a largest value, given in `Options.mk`: `WAKE=5000` was brought
  back to 4,999, and `PHASES=2148` overflowed. Some bounds are below what failed. A
  space after `ARCH=riscv` on the command line is refused, where it built the Arm
  images. `tools/check_options.sh` tries these. `SleepWrapU3` and `SleepWrapU5`, whose
  times are scaled, divided by zero under `PHASES=30`: they are now built without
  phases, whatever the options, and the CI compares the images. The other images do not
  change.

- **Tasks in user mode for the kernel on Xh3edf (#238, its third part), 2026-12-24.**
  Under `make ARCH=riscv KERNEL=XH3EDF BUDGET=1 UMODE=1`, a periodic task can run in the
  core's user mode, where the PMP lets it write one region alone. A fault, or its budget
  spent, ends its instance and nothing else, and a function of user mode can take the
  idle loop's place. The event-driven tasks, the queues and the buffers stay in machine
  mode: escapement-forth, for which this is made, needs none of them in user mode.
  `UserPico2` checks it on escapement-core's simulated SoC, and `test_xh3kernel_user`
  the kernel's part on the host. Without the option, the images are the same to the
  byte.

- **The core's windows of registers for the kernel on Xh3edf (#238, its second part),
  2026-12-22.** Under `make ARCH=riscv KERNEL=XH3EDF WINDOWS=1`, the handlers leave the
  registers of what they interrupt in the core's windows. On escapement-core's simulated
  SoC, `LatencyPico2` counts 40.0 cycles from the idle loop to the task rather than
  68.0. The peripherals keep 5 levels of priority, so that the 16 windows cannot run
  out. `WindowsPico2` nests the 8 tasks and those 5 levels, and checks every register
  the windows keep. Without the option, the images are the same to the byte.

- **Budgets of cycles for the kernel on Xh3edf (#238, its first part), 2026-12-22.**
  `make ARCH=riscv KERNEL=XH3EDF BUDGET=1` gives tasks a budget, which the unit counts
  in cycles: an instance that runs past it is counted and told to a hook, and goes on.
  Without the option, the images are the same to the byte. A unit built without budgets
  traps on their registers, which the kernel touches under the option alone. The host's
  model of the unit counts them now, and `test_xh3kernel_budget` checks them. On
  escapement-core's simulated SoC, `BudgetPico2` checks the unit's own count
  (`docs/riscv.md`, "The kernel on Xh3edf").

- **`make -n` with a long option (#267), 2026-12-23.** `make -n --no-print-directory
  KERNEL=SOFT`, after a build of the hard kernel, removed the examples' images on macOS,
  whose make 3.81 mixes the short options with the long ones in `MAKEFLAGS`: the guard
  against `-n` read the first word alone. `Options.mk` now looks for `-n` among all the
  options there, once for the five Makefiles, and `tools/check_options.sh` tries it
  before, after and between others.

- **The Pico's tools no longer read the run before (#261), 2026-12-23.** The fault of
  #208, in the tools that load the Pico's images: an image that never started left in
  its `.bss` the values of a run before, and its tool read them. Each now clears the
  `.bss` first. The two scripts that write the flash do it before the reset, `.data`
  with it, which an image in the flash copies as it starts. The tools that call them
  stop when they fail, `tools/soak.py` excepted, which goes on but counts an error: a
  load that failed could pass for a run without one. `tools/fourslot_cores.sh` and
  `tools/measure_cost.sh`, which stopped without a word when the image was not loaded,
  now print what OpenOCD said.

- **Options taken without effect, or with a value that cannot work (#257), 2026-12-23.**
  The examples' Makefiles took options without the one they depend on, each now refused,
  with what to give: on the Pico, `UNDERVOLT=1` without `KERNEL=PA`, `RUN=1` and
  `PHASE_PERIODS` without the target `sleep` too, or together; on the Pico 2, `DEEP` and
  `PHASE_PERIODS` with `RUN=1`, and `RUN_VSEL` without it; on the STM32s, `RUN` and
  `WAKE` without `PHASES`; on the STM32U3, `DVFS_PHASE_S` with `KERNEL=PA`. So are a
  `PHASES`, a `PHASE_PERIODS` or a `DVFS_PHASE_S` that is not a whole number from 1, a
  `RUN_VSEL` other than 9, 10 or 11, and a `KERNEL` with a space after it, or one of the
  environment that is none of the names, which built the hard kernel. The Pico's rules
  now link with `LDFLAGS`, as the others do: given there, it did nothing.
  `tools/check_options.sh` tries each.

- **Checks that skipped a part, or failed without saying where (#264), 2026-12-23.**
  `tools/check_order_mutants.sh` skipped the power-aware kernel's mutants wherever its
  `make` failed: with a Makefile of the Pico made to refuse `KERNEL=PA`, it left out
  eight and passed. It did the same of the queue between the cores. It now names the
  ports that build each, and fails when one of them does not. The CI's job
  `second-compiler` prints each build and each port it checks, and `test/litmus/run.sh`
  runs the binaries of the `BUILD` it is given.

- **The Pico 2's check no longer judges the run before (#208), 2026-12-22.** OpenOCD's
  `load_image` does not write an image's `.bss`, which the image clears as it starts.
  One that never started left there the `Results` of a run before, its own or that of an
  image that kept them at the same address, and `tools/pico2_check.py` could print "ok"
  on them. It now clears the `.bss` before each load, for the Cortex-M33 and for the
  Hazard3, and before the reset that boots an image written into the flash: on zeros,
  each image's check fails. `tools/soak.py` does the same for a Pico 2's image in SRAM.
  `tools/pico2_flash.sh` now fails too when the image is written but not reset.

- **The host tests under another compiler or other options (#256), 2026-12-23.** In a
  directory already built, `make -C test/host CC= OPT=` compiled nothing, and ran the
  binaries of the build before; the litmus bench did the same. Each binary now keeps
  the command that made it beside it, in `<binary>.flags`, and is made again when that
  changes, its kernel's path (`HARD=`) included; the others are left alone. The
  examples' own flags now hold `LDFLAGS` too, on the four that have it.
  `tools/check_options.sh` tries one binary of each rule with a stand-in for the
  compiler, and fails with the check taken out of any one of them.

- **cppcheck reads the scheduling cost's build on the Hazard3 (#231), 2026-12-22.** With
  a `-D`, cppcheck reads the one configuration the options set, so the RISC-V passes
  left out `ESCAPEMENT_MEASURE_SCHEDULING_COST`'s code, `CYCLES()` through `mcycle`
  among it. A pass now reads the timer's file with it. A write past an array planted
  under `__riscv`, beside `CYCLES()`, is found by that pass and by none without the
  option; one in `CloseCostRound`, which both cores share, was found on Arm already. The
  pass takes 0.02 s on home (2026-12-23). Of the other options that open code the RISC-V
  passes leave out, the Makefile refuses `KERNEL=PA`, `TRACE`, `WCET` and `SLEEP_GATE`
  for RISC-V, `SOAK_FIRM` is read on Arm, and `ESCAPEMENT_MEASURE_ADMISSION_COST` is the
  Pico's alone.

- **`UNDERVOLT=0` and the other switches given 0 (#255), 2026-12-22.** The examples'
  Makefiles test a switch with `ifdef`, which takes any value: `KERNEL=PA UNDERVOLT=0`
  built the Pico's image below the specified voltage, `FLASH=0` one for the flash,
  `TRACE=0` one with the trace, without a word. `Options.mk` now refuses a switch that
  is not 1, on the command line or in the environment, which `ifdef` reads too. `RUN` is
  a switch on the Pico and the Pico 2, a time on the STM32s. `tools/check_options.sh`
  checks each switch of each board.

- **The compiled order under GCC 14.2 with `WCET=1` and `LIVE=4` (#237), 2026-12-22.**
  The CI's job for that compiler said it built every variant of each port. It never
  built the execution times measured, read the pool of live tasks only as it planted its
  mutants, and left out four builds of the power-aware kernel, EDF* under OTE and
  `POWER=NONE` under EDF, DM and EDF*. It now builds and checks them: `WCET=1` with the
  hard and the soft kernel, under EDF and DM, on the four ports; `LIVE=4`, alone and
  with `WCET=1`, on the Pico and the Pico 2; those four builds on the Pico, the Pico 2
  and the STM32U3. The power-aware kernel refuses the first two options, and on the Arm
  cores `LIVE=4` is for the hard kernel under EDF alone. The job's comment says what is
  built. The step goes from 31 builds to 63; the 31 took 40 to 52 s in four runs of the
  CI on 2026-12-22.

- **Another compiler, or an edited linker script (#249), 2026-12-22.** The flags kept in
  `$(B)/flags`, whose change removes the images, held neither: `make CROSS_COMPILE=`
  with another compiler answered that nothing was to be done, and an edit of a `.ld`
  linked nothing again. They now hold the compiler's name and a checksum of the port's
  linker scripts, on the five examples. Another compiler of the same name, updated or
  found first in the `PATH`, is still not seen. `tools/check_options.sh` checks both on
  a copy of each Makefile and of its scripts: on the Makefiles before, it found the
  image kept in 22 cases.

- **A limit of time gone by no longer reads as a fault caught (#250), 2026-12-22.**
  `tools/mutants.py` recorded a mutant as killed when a step went past 600 s, or when
  `tools/differential.py` went past 60 s on one trace. A loaded machine can do either
  with a kernel that returns. Such a mutant is now late: out of the score, and run again
  when the same command is given again. `differential.py` waits 300 s for a trace, and
  exits with 3, not 1, when nothing but that limit failed. `tools/fuzz.py` takes the
  same limit and the same status: it counted an input past its limits, 60 s for a trace
  and 15 s for AFL++'s binary, as failed. A kernel that loops is ended by the tests'
  watchdog (#235), after 20 s of its user time: before the limit, unless that time is
  less than a fifteenth of the time gone by, under a heavy load or in a loop that
  prints. In the CI, `mutants.py --self-test` checks the verdicts and which mutants
  `--survivors` runs again, and `differential.py --self-test` its exit status.

- **`FLASH=1` in a directory already built (#243), 2026-12-22.** Each Makefile removes
  its objects and images when its flags change, but the linker script was not among
  them. With the same `B=` given to both builds, one could keep the images of the other
  memory without a word: on the Pico 2, `make` after `make FLASH=1`, and on the
  NUCLEO-U575 and the NUCLEO-U385, `make FLASH=1` after `make`. The other order linked
  again, for an object that one memory alone takes, unless an earlier build had left
  that object there. The script is now among the flags kept in `$(B)/flags`. The Pico
  was right: `FLASH=1` defines `IMAGE_IN_FLASH` there. The default directories, `build/`
  and `build-flash/`, are apart. `tools/check_options.sh` now checks that both orders
  remove the images, on the four boards.

- **The host tests on a loaded machine (#235), 2026-12-22.** Their alarm of 10 s, there
  for a kernel that loops, counted the time gone by. Under macOS's background priority,
  tests of a kernel that returned went past it, those of `coverage.py` and the plain
  ones: one that takes 1.1 s took over 10. A watchdog now counts the user time, the
  test's own on the processor (`test/host/watchdog.h`), which a loop uses up whatever
  the load, up to 20 s: at that priority, the slowest seen took 3.3, and 7.4 as
  `coverage.py` builds it. A child process sets its own, which ends the test too; the
  three places whose child checks that the kernel stops, in a loop, keep a limit of 1 or
  2 s, which ends the child alone.

- **`make bin` converts each image `all` builds (#226), 2026-12-21.** The Pico's and the
  Pico 2's `bin` listed images by hand, apart from `all`, and had not followed it:
  `ReadmeExample` and `StackGuardPico`, among others, had no `.bin`. Each of their
  Makefiles now gathers `all`'s images in `IMAGES`, and `bin` converts them all; the
  NUCLEO-U575's, which had no `bin`, takes one the same way. `all`'s images are those of
  `main` under every option. No tool nor CI job calls `bin`.

- **cppcheck reads deadline-monotonic scheduling and each power algorithm on Arm too
  (#229), 2026-12-22.** On Arm, cppcheck kept `SCHEDULER_REAL_TIME_MODE` and
  `POWER_MANAGEMENT` at their defaults, EDF and OTE: no pass read, in a configuration a
  build makes, the blocks of deadline-monotonic scheduling, nor those of the power-aware
  kernel's other algorithms. `tools/cppcheck.sh` now adds, on each of the four ports, a
  pass a kernel under deadline-monotonic scheduling, and on the RP2040, the RP2350 and
  the STM32U3, a pass of the power-aware kernel under each of `NONE`, `DRA`, `DR_OTE`
  and `DM_SLACK`. An out-of-bounds write was planted in a block of deadline-monotonic
  scheduling of each of the three kernels, then in a block of each of the four
  algorithms: on every port that builds the kernel, the pass of its configuration found
  it (the STM32U5 has no power-aware kernel). A first version took `--force`, under
  which cppcheck reports no `#error`: with an algorithm renamed in the kernel alone, its
  pass found nothing and said so. Without it, that pass fails. The new passes found
  nothing in the code. The script goes from 14 passes to 37, and its CPU time on home
  from 318 s to 347 s (`user` of `time`, under `taskpolicy -b`, 2026-12-22).

- **The bench's tools refuse an image of `KERNEL=XH3EDF` (#222), 2026-12-22.** `make
  ARCH=riscv KERNEL=XH3EDF` writes into `build-riscv/` under the names of the Pico 2's
  Hazard3 images, and the tools would have loaded such an image on the Pico 2, which has
  no Xh3edf: the kernel traps there at its first access to the unit, read as a failure
  of the board. `tools/pico2_check.py` now refuses an ELF of RISC-V holding
  `_OSXh3edfOverrun`, and `pico2_uart.py`, `pico2_latency.py`, `pico2_soak.py` and
  `soak.py pico2` call the same check, each before it touches the board. Checked on
  2026-12-22 without a board, a script in OpenOCD's place: the five refuse such an image
  without a call to it, and the check passes images of `ARCH=riscv` and of the
  Cortex-M33.

- **The compiled order's mutants are planted in a `LIVE=4` build too (#221),
  2026-12-21.** `tools/check_order_mutants.sh` unset `LIVE` and planted its mutants in
  builds without the hard kernel's pool of live tasks, whose code changes
  `EscapementHard.c`'s object: nothing showed `check_order.py` could fail on a `LIVE=4`
  object. On the Pico and the Pico 2, the two that take it, it now plants again in a
  build of `LIVE=4` the removals of the hard kernel's barriers and four of its
  task-level mutants, and under `ARCH=riscv` those of the barriers of the kernel on
  Xh3edf and its two task-level mutants, a build without the pool failing the script.
  None is of the pool's own code, for which `check_order.py` has no rule. The Renode
  jobs already run `check_order.py` on `LIVE=4` builds (run 50852319943, "order kept").
  On home on 2026-12-21 every mutant was caught, 41 on the Pico, 48 on the Pico 2 and 62
  on its Hazard3 cores, of which 13, 13 and 24 in a build of `LIVE=4`.

- **The kernel on Xh3edf is experimental in a release (part of #236), 2026-12-21.**
  Step 9's third decision (escapement-core's `docs/step9.md`, "Decisions") wanted
  the target out of the 8 hours of endurance until a ULX3S, the FPGA board that carries
  escapement-core's SoC, is on the bench. The pull request that made the target was to
  write that exception to `CLAUDE.md`, "Before a release", item 3, and did not. The user
  wrote it on 2026-12-21: the target is experimental and the release's notes are to say
  so, it is held to no endurance, and its images are left out of the release's files, as
  `release.yml` already does (`tools/board_images.sh` builds none). `docs/api.md` and
  `docs/riscv.md` call it experimental, without endurance or images.

- **The kernel on Xh3edf clears the overrun of a budget it did not set (#217),
  2026-12-20.** A budget of cycles an image before left in `EDFBUD` sets its slot's
  bit in `EDFOVR[31:16]` once an instance runs past it, and that bit raises the timer's
  interrupt; `_OSXh3edfOverrun` cleared only the slots' bits, so the interrupt would be
  taken again at once, for ever. It now clears the high half it reads too, counted
  nowhere. Writing `EDFBUD` 0 at the start was left aside: a unit built without budgets
  traps on that register. The host's model keeps that half of `EDFOVR`, and
  `test_xh3kernel budget`, seen to fail before, checks the handler clears it.

- **cppcheck reads the soft kernel and deadline-monotonic scheduling on the Hazard3
  cores (#211), 2026-12-21.** With `-D__riscv`, cppcheck read only the configuration the
  options set: the hard kernel under EDF. `tools/cppcheck.sh` now makes a RISC-V pass a
  configuration, the hard and the soft kernels, each under EDF and under
  deadline-monotonic scheduling. An out-of-bounds write planted in the soft kernel's
  code, then in a block of deadline-monotonic scheduling of the hard and of the soft
  kernel, passed the old pass and failed the new one of its configuration. On Arm,
  deadline-monotonic scheduling and the power-aware kernel's algorithms but OTE were
  read by no pass until #229 (above). The new passes found nothing in the code; the
  whole script took 51 s on home.

- **Each self-test of the tools stops its step when it fails (#220), 2026-12-20.**
  `build.yml`'s step "Self-tests of the tools" ran `response_times.py --self-test &&
  soak.py --self-test` on its first line, under `bash -e`: a failure on the left of `&&`
  does not stop the step, which took the status of its last line. Each runs on a line of
  its own now; with the first replaced by `false`, the step went on and passed before,
  and fails after. Both self-tests pass on `main` (2026-12-20). Elsewhere in the
  workflows a `&&` before a run's last line ends inside a subshell, whose status stops
  the step (`build.yml`'s runs of Renode on the NUCLEO-U385, `release.yml`'s checksums).

- **Tasks created while the kernel on Xh3edf runs (#207, one of its pull requests),
  2026-12-20.** `make ARCH=riscv KERNEL=XH3EDF LIVE=4` gives the kernel on Xh3edf the
  hard kernel's pool of four, in the unit's last slots. `OSCreateTaskLive` arms the
  slot itself, the unit releasing the task; `OSDeleteTaskLive` stops its arrivals, and
  the slot goes back to the pool once the instance under way has ended and an overrun
  read for it is counted (`docs/api.md`, "On escapement-core's Hazard3"). The host test
  runs it on the model of the unit, and the 82 mutants of the lines changed were each
  killed. `LiveTasksPico2` ran on escapement-core's simulated SoC (`docs/riscv.md`, "The
  kernel on Xh3edf").

- **A release's tag checked against `Escapement.h` (#202), 2026-12-20.** `release.yml`
  named the files of a release after its tag alone. On a tag set on a commit whose
  `release.yml` has the step, from this change on `main`, it runs
  `tools/check_release.sh` first: a tag `vX.Y.Z` builds nothing unless
  `ESCAPEMENT_RELEASE` is "X.Y.Z" and agrees with the three numbers above it; a
  candidate's tag may differ from the header's number, said beside it, as
  `v0.2.0-rc1`'s source carried "0.1.0", but the header's four lines must agree. The
  script's `--self-test`, in `build.yml`'s job `tools`, checks each case on headers it
  makes, and the header of the tree.

- **The ties of the deadline-monotonic priorities, tested (#194), 2026-12-20.** Of two
  tasks of one deadline, the one created first has the higher priority under DM; the
  slack of DM_SLACK and the soft kernel's admission of an optional instance read that
  order. Of the six mutants that rank the tie the other way, only power-aware 78 was
  killed, by `differential.py` under DM_SLACK on 2026-12-11; the other five survived,
  declared equivalent. The host's mode `ties` kills all six, in the hard, the soft and
  the power-aware kernels, and the five declarations left were taken out (`method.md`,
  "2026-12-20: the ties of the deadline-monotonic priorities").

- **Event-driven tasks, queues and buffers for the kernel on Xh3edf (#207, one of its
  pull requests), 2026-12-20.** `OSCreateSynchronousTask` gives an event-driven task a
  slot of the unit, which `OSScheduleSuspendedTask` releases by writing `EDFREL`: the
  unit gives it the server's deadline, the later of the time and the last deadline
  given, plus its workload. The FIFO queues and the slot buffers are the hard kernel's
  code, copied byte for byte (`tools/check_shared.py`). On 2026-12-19, of 382 mutants of
  the kernel, the host test and `differential.py` killed 344, 28 declared equivalent.
  `make ARCH=riscv KERNEL=XH3EDF` builds the fourteen examples the hard kernel builds
  there, `LiveTasksPico2` aside. Thirteen of them ran on escapement-core's simulated
  SoC, all but `TaskWrapPico2`, and passed their checks: no deadline missed, and no
  fault but the one `StackGuardPico2` makes on purpose (`docs/riscv.md`, "The kernel on
  Xh3edf").

- **The kernel on Xh3edf ported to escapement-core's Hazard3 (#207, one of its pull
  requests), 2026-12-19.** `make ARCH=riscv KERNEL=XH3EDF` builds it with
  `Escapement/RISC-V/Escapement_Xh3edf_a.S`, a handler derived from escapement-core's
  `sw/edf/edf_a.S`: the tasks run inside the external interrupt, which claims the
  unit's lines, and the core's timer interrupt brings the unit's overruns. Three of
  its four examples of periodic tasks ran on escapement-core's simulated SoC, all but
  `TaskWrapPico2`: `LatencyPico2` 68.0 cycles from the idle loop to the task, where
  the soft timer's port of v0.2.0 took 460 (`docs/riscv.md`, "The kernel on Xh3edf").

- **A kernel on Xh3edf, its periodic tasks, on the host (#207, one of its pull
  requests), 2026-12-18.** `Escapement/EscapementHardXh3edf.c` keeps
  `EscapementHard.h`'s calls and leaves the releases, the choice of the task that runs
  and the overruns to the unit: eight periodic tasks at most, a slot each, under EDF.
  Event-driven tasks, the queues, the buffers and the tasks created as it runs come in
  later pull requests, the port to the Hazard3 next. It runs on the host's model of
  the unit only: `test_xh3kernel` stands for its port (`test/host/README.md`, "The
  kernel on Xh3edf"), and `tools/differential.py xh3_edf` checks it against EDF. On
  2026-12-19, of 93 mutants of the kernel, the host test and `differential.py` killed
  92, one equivalent. `docs/api.md`, "On escapement-core's Hazard3", says where it
  schedules otherwise than the hard kernel.

- **A model of Xh3edf on the host (#207, one of its pull requests), 2026-12-17.** A
  kernel built for escapement-core's scheduling unit has no ready queue, no arrival
  queue and no timer handler of its own: the host needs the unit to test it.
  `test/host/xh3edf_model.c` models it in C from `hazard3_edf.v` at escapement-core's
  c187de2, the budgets among what it leaves out. `test_xh3edf` tests the model alone and
  replays eight scripts of CSR accesses, which escapement-core's
  `tools/xh3edf_replay.sh` runs on the unit too; `tools/differential.py xh3_model`
  checks it against EDF with the unit's order of releases made at one instant. Of 27
  faults planted in the model, the test caught 27. No kernel uses it yet
  (`test/host/README.md`, "The model of Xh3edf").

- **Tasks created while the kernel runs, on the Hazard3 cores (#207, its second pull
  request), 2026-12-17.** `ARCH=riscv` refused `LIVE`. `make ARCH=riscv LIVE=4` now
  gives the hard kernel under EDF its pool of four tasks and builds `LiveTasksPico2`,
  which only had to leave VTOR alone; the kernel's code for the pool is that of the Arm
  cores. The CI builds it and checks its compiled order. `tools/pico2_check.py DIR
  --only LiveTasksPico2` holds it to the criteria of `escapement_pico2.robot`; on the
  bench's Pico 2 it passed on both pairs of cores, 654 tasks created and 654 deleted in
  2.09 s on the Hazard3, none late, none due after its deletion (`riscv.md`, "Tasks
  created while the kernel runs"). The board CI does not run it.

- **`StackGuardPico2` on the Hazard3 cores (#207, its first pull request), 2026-12-17.**
  The example wrote VTOR and `ARCH=riscv` did not build it. It now builds there, its
  recursion not inlined, as in `StackGuardPico`; a level takes 528 bytes, where the
  Pico's takes 520; the Arm images are the same, byte for byte. On escapement-core's
  simulated SoC, the PMP region stopped the overflow 112 levels deep in 64 KB, on a
  store refused, `Sentinel` kept; with the region left open the stack ran through the
  globals into the code (`riscv.md`, "The stack's guard"). `tools/pico2_check.py DIR
  --only StackGuardPico2` judges the fault of either pair of cores, DIR holding the
  images of one; on the bench's Pico 2 the same day it passed on both pairs, 996 levels
  deep on the Hazard3 and 513 on the Cortex-M33. The board CI does not run it.

- **The power-aware kernel on the Pico 2's Arm cores (#23, its first half),
  2026-12-14.** #77 compares the RP2350's two pairs of cores, the power-aware kernel
  included. The RP2350 now has a DVFS driver on the model of the RP2040's: 12, 75 and
  150 MHz, the PLL kept at 1500 MHz. The core stays at 1.10 V, at which alone the
  datasheet says the chip runs reliably (6.3.2), so the driver changes the frequency
  alone. 37.5 MHz, which would save the most by the currents measured on 2026-10-03,
  would take the divider of clk_sys: no pair of post dividers makes it. A change takes
  1.9 to 4.3 µs on the board. A round costs 367.0 cycles under the power-aware kernel
  and 306.3 under the hard one (`riscv.md`). The board check `board/pico2` runs three
  examples under it, and the times of the driver. Left, and #23 open for it: the Hazard3
  cores.

- **`tools/soak.py` refuses a status it cannot post (#200), 2026-12-14.** Without a
  token it posted nothing, and said nothing: the three endurance runs of 0.2 on home's
  Pico left no status, and theirs were posted by hand. A run that names its status, by
  `BOARD_SOAK_SHA` or `BOARD_SOAK_CONTEXT`, as `tools/endurance.sh` does, now refuses
  to start without a token, unless `BOARD_SOAK_STATUS=none` makes its log the record. A
  post GitHub refuses, such as a token without "Commit statuses", is said on the
  standard error, once until its error changes. `--self-test` checks both, and failed
  on `main`.

- **Each release's files signed from its tag (#185), 2026-12-11.** `release.yml`, on a
  tag `vX.Y.Z` or `vX.Y.Z-rcN`, builds the source and the board images in the CI's
  image, writes their `SHA256SUMS`, signs them with a SLSA build provenance through
  Sigstore (`actions/attest`), and puts the four files in a draft release (PR #189). Its
  first run, on `v0.2.0-rc1` (run 48828938200), passed. On home, both archives matched
  `SHA256SUMS`, and `gh attestation verify` read on each a provenance of `release.yml`
  on the tag, at e94b33b, with the bundle and without it. An archive with bytes added
  was refused. The source matched `git archive` of e94b33b, file by file.
  `SECURITY.md`, "Verifying a release", says how.
- **What the CI's image is built from, pinned (#177), 2026-12-11.** `ci/Dockerfile` took
  most of its inputs by name. The fifth tag of the image takes `ubuntu:26.04` by its
  digest, the apt packages from a snapshot of Ubuntu's archive (20261211T000000Z), the
  .NET 10.0.405 SDK and Renode's two tarballs by their hashes, brew and homebrew-core by
  their commits, and the four Python packages by the hashes of their wheels
  (`ci/requirements.txt`). Only `ca-certificates`, `openssl` and its library are still
  of the day: the snapshot is reached through them. `ci-image.yml` built it on
  2026-12-11 (run 48741459144): GCC 16.2.0 and 14.2.1, cppcheck 2.19.0, .NET 10.0.16;
  `build.yml` takes it by its digest, and so does `tools/soak_emulated.sh`, which pulled
  the third tag by its name.

- **The CI's image taken by its digest (#173), 2026-12-10.** `build.yml` took
  `ghcr.io/beber007/escapement-ci:4` by its tag, which a push under the same name
  replaces, and `ci-image.yml` pushed under the tag it names whether it existed or not.
  The jobs now take the image by its digest, the tag beside it, as the actions are taken
  by commit; `ci-image.yml` refuses a tag that exists, or one it cannot tell exists,
  before the build, and prints the digest to write into `build.yml`. It has no
  permission above its job's, and a second run waits for the first. The
  `actions/checkout` of the job `host-exhaustive` (#19), merged after #170 pinned the
  others, is pinned too: Scorecard found it on 2026-12-10, when it scored the repository
  6.6, Pinned-Dependencies 7. What `ci/Dockerfile` builds from is still taken mostly by
  name: the base image, the apt and Homebrew packages, .NET, and three of its four
  Python packages take the versions of the day the image is built (#177). The digest
  covers the CI's jobs; `tools/soak_emulated.sh` still pulls the image by its tag 3.

- **A security policy, and the workflows' actions pinned by commit (#170), 2026-12-10.**
  The first run of Scorecard on `main`, 2026-12-10, scored 5.8, Security-Policy 0 and
  Pinned-Dependencies 1. `SECURITY.md` says how to report a vulnerability privately,
  through GitHub's private vulnerability reporting, which the user turned on that day,
  which versions take fixes, and what counts as one in a kernel whose tasks run
  privileged. Every action of `build.yml`, `codeql.yml` and `ci-image.yml` is now pinned
  by its commit, the version in a comment, as `scorecard.yml` was: `actions/checkout`
  v7.0.1, `actions/upload-artifact` v7.0.2 and `github/codeql-action` v4.39.6, the
  commits their tags `v7` and `v4` named that day, so that no action changes; Dependabot
  (`.github/dependabot.yml`) keeps them current, its updates of the actions grouped into
  one pull request a week, since a pin by commit makes each minor or patch version one.
  The score after the change is stated only once a run on `main` has given it.

- **Every small task set run, beside the random ones (#19), 2026-12-10.**
  `tools/exhaustive.py` runs every pair of a periodic task, of period 2 to 10, and an
  event-driven task signalled once, of workload 2 to 4, from 0 and across the wraparound
  at each periodic release and at the signal: 24,304 sets a build, each checked by
  `differential.check()`. Of the two faults that 300 random sets missed on 2026-10-10,
  EDF*'s release times unshifted at the wraparound shows on such pairs; the other was
  the reference's and has no effect since #116, whose own fault, DRA's excess lost at a
  signal, stands for it and shows on them too. A new job of the CI runs `pa_edfstar`,
  `pa_dra` and `pa_drote`, then `--mutants` puts each fault back and must see it caught
  under DRA and DR_OTE. On home, on 2026-12-10, the 13 EDF builds held every trace
  (`--all`, 18 min 38 s); the CI's three took 4 min 18 s, the mutants 1 min 47 s
  (`docs/method.md`, "Every small task set").

- **OpenSSF Scorecard on the repository (#164), 2026-12-10.** `scorecard.yml` runs
  `ossf/scorecard-action` on each push to `main`, each week and by hand; a change of the
  ruleset of `main` fires no event, and the next run scores it. Its alerts land in the
  Security tab, and its results are published (`publish_results: true`) to the OpenSSF's
  API, which the README's badge and
  https://scorecard.dev/viewer/?uri=github.com/beber007/escapement read. The publication
  is confirmed, and a score stated, only once a run on `main` has given one.

- **The RP2350's sleep gate releases TIMER0 through its own RESETS (#165), 2026-12-10.**
  `OSInitSleepGate` wrote and waited on `0x4000C000`, the RP2040's base of RESETS, where
  the rest of the RP2350's port has `0x40020000`: it never released the timer a power-on
  leaves in reset. The fault came with the fix of 2026-10-11 (4d9b4da) that had the gate
  release the timer; no board has run it: IdlePico2 built with `SLEEP_GATE=1` was last
  measured on 2026-10-04, and the board checks do not run it. What the board would read
  at that address was not checked. IdlePico2 now calls the gate first, so that the gate
  meets TIMER0 in reset. The Pico 2's Renode platform reads TIMER0 in reset in
  RESET_DONE until it is released, and a test runs IdlePico2 built with `SLEEP_GATE=1`
  (a new variant of the CI's RP2350 emulation): under Renode it failed on `main`'s base,
  its wait never ending on an address with no RESETS, and fails with the write that
  releases the timer taken out. Only IdlePico2's images built with `SLEEP_GATE=1`
  change.

- **The power-aware kernel's timer handler split into its parts (#162), 2026-12-10.**
  `_OSTimerInterruptHandler` of `EscapementHardPA.c` had grown to some 310 lines, the
  four power policies mixed in it. Its parts are now five static functions, inlined:
  `EnterTimerHandler`, `ShiftTimes`, `ReleaseInstance`, `UpdateWork` and `ElectTask`,
  and the handler is some 60 lines. Built with GCC 16.2 of a Mac for the Pico and the
  NUCLEO-U385, 2026-12-10, the images under DRA, DR_OTE and DM_SLACK, under OTE with DM,
  and without a policy under DM, are those of `main`. Under OTE and without a policy,
  under EDF and EDF*, a few instructions differ, a comparison with its operands swapped
  or loads in another order, no store among them: 85 images of those compared, and the
  10 of the Pico under OTE with EDF*, each of the same size. In `EscapementHard.c`, the
  `while` that closes the handler's loop is no longer cut in two by an `#ifndef`: its
  images are those of `main`. Of the 139 mutants of the lines changed in
  `EscapementHardPA.c` that the host compiles, 123 were killed, 3 did not build and 11
  are equivalent. The other two survived on `main` too, and new tests kill them: the
  runs that check the speeds through `CheckSpeeds` (the task set, `wrap`, `events`,
  `lull`, `busy`, `busyagain`, `endagain` and `early`) now check that each pass of the
  handler ends at the fastest speed, and DRA's excess at a wrap served late is checked
  (`excesswrap`). 13 more fall on lines no build of the host compiles. The 8 mutants of
  `MoreToServe()` in `EscapementHard.c`, as many as on `main`, were killed.

- **The ports reach PRIMASK and the NVIC through the shared helpers, and a check keeps
  the shared code identical (#161), 2026-12-10.** The RP2040, the STM32U5 and the
  STM32U3 masked the interrupts and set the NVIC by hand, and the RP2350's sleep gate
  defined the NVIC's registers again, where the rest of the RP2350's port called the
  helpers of `Escapement_CortexMx.h`. The ports' drivers and the Cortex-M0's emulated
  SCs call them now, and the RP2040 defines `OS_NVIC_PRIORITY_BITS`. The STM32's
  priority bytes are still written one by one, and the examples keep their own NVIC
  registers. Every image is byte for byte that of `main`: 395 images, and 123 under
  `TRACE=1`. `tools/check_shared.py` fails in the CI when the code the three kernels
  share differs, or one of 66 functions that 11 pairs of port files share, signature and
  body, comments out and blanks made one. Core 1's launch and the examples are not
  compared.

- **The dates of history taken out of the code's comments (#160), 2026-12-10.** The
  comments of the kernels, the ports and the examples had grown into a log of reviews,
  audits and code gone. The dates of the reviews and audits, and of code since changed,
  are gone; each comment keeps its invariant, its reason and the test that guards it.
  Each figure measured or counted that a comment keeps has the date it had; where a
  figure went, the comment points to docs/, which records it with its date. Of 173
  dates, 85 remain. Only comments changed: the 395 images are byte for byte those of
  `main` at d988e60.

- **The README's claims checked again (#156), 2026-12-08.** `docs/method.md` sets each
  claim the README gained since 2026-10-10 against what reads it, at a174639. The
  figure's speeds were false: in its trace the 10 ms task also runs at 50 MHz, and the
  20 ms task at 125. The STM32U3's 5.8 million speed changes were measured without the
  kernel. The size of the code and the share of branches had moved: 5,108 bytes and
  93.02 %, the floor raised to it. The README now dates the measurements that had no
  date.

- **The board checks read decimal figures with a point in any locale (#155),
  2026-12-08.** The awk of macOS (20200816) reads and prints them by the locale. On
  home, a Mac, under `fr_CH.UTF-8`, the awk of `cost()` passed a mean of 43.0 µs against
  the bound of 5.0, and printed 3,5 µs where `measure_cost.sh` prints 3.5. Under
  `LC_ALL=C` it refused 43.0 and printed 3.5. No check ran the tools under another
  locale. `board_ci.sh`, `measure_cost.sh` and `unoq_check.sh` now export `LC_ALL=C`.
  The bench was not affected: on 2026-12-08 the UNO Q ran in `en_US.UTF-8`, with mawk.

- **The cost build's round no longer counted from a start after its end (#154),
  2026-12-07.** The alarm could preempt `_OSSetTimer` after it read the time, and the
  call closed the round the alarm had just opened: some 2^32 µs. The alarm now numbers
  its rounds, and the call closes only the one it saw before the time, on the Pico and
  the Pico 2. A test on the Pico forced the alarm there: `main` read 2^32 - 1 µs as the
  most, the fix 12. The board check now bounds the most at 50 µs. The cycles are read
  with the time: 509.1 a round, and the bound went from 540 to 529. The Pico 2 was
  built, not measured.

- **The Pico's scheduling round counted in cycles (#76), 2026-12-07.** The cost build
  read the round on the timer only, and a few cycles could move it by a whole
  microsecond (#47). The round is now counted in cycles too, as on the Pico 2. The
  Cortex-M0+ has no cycle counter: SysTick's counter stands for one. The board check
  bounds the hard kernel's round at 300 to 540 cycles on average on the CI's images,
  and still at most 5 µs on average. The hard kernel took 520.1 cycles, the power-aware
  one 620.1 (`rp2040.md`).

- **The power-aware kernel's equivalent mutants read again for the STM32U3 (#142),
  2026-12-04.** Some had been read for the RP2040 alone. The host now runs the
  power-aware kernel at the STM32U3's operating points too, 48 and 96 MHz, in six
  builds, and `tools/differential.py` checks their speeds. Five mutants marked as
  equivalent, each a slack of one tick, were not: at 48 MHz, a slack of 1 slows a task of
  one tick down. New modes of the host test kill them. Two barriers of `OSEndTask`,
  marked as equivalent, are needed on the STM32U3: `tools/check_order.py` fails without
  them, with the GCC 16.2 of a Mac. The other barriers of the three kernels keep their
  order on the STM32U3 and the STM32U5, and their reasons say so.
  The kernel is unchanged, and so are the images.
- **`LitmusPico2`'s rounds placed on the Cortex-M33 too (#113), 2026-12-03.** On the
  Pico 2's Cortex-M33 cores, the loop of core 0 sat where the linker put it, after the
  kernel. A change of the kernel's size could still stop a test from overlapping, as
  #102 did on the Hazard3. `Rounds` and `Core1` are now aligned on 64 bytes there too,
  and a row of `nop` before the loop of core 0 sets its place. Built by Homebrew's GCC
  16.2, rows of 0 to 31 each ran one boot on 2026-12-03. The result repeats every 8
  `nop`, 16 bytes, as on the Hazard3. With 0, 2 and 7, LB never overlapped, with 5 and 6
  it did in 2,000 and 4,400 rounds of 2.2 million. The test that overlapped the least
  did so in 23,197 rounds with 1, 22,598 with 3, and 40,091 with 4, LB. The CI's GCC
  14.2 compiles `Rounds` and `Core1` to the same code. The row has 4, as on the Hazard3.
  With it, every test overlapped in 4 boots, and in 2 more with 0x340 bytes of code
  added before the rounds, the counts the same to a few rounds. Why the place counts is
  still a guess: the two cores may meet on the same bank of SRAM at each round. The
  Hazard3's image is the same, byte for byte, and among the Pico 2's Arm images only
  `LitmusPico2` changes.
- **No check of a suspension by the wrong task (#109), 2026-12-03.** Closed without a
  change, by the user's decision. `ServeSuspendRequest` assumes the task that asked is
  the head of the ready queue. A check under `DEBUG_MODE` would catch a periodic task
  or the idle task calling `OSSuspendSynchronousTask`. No such misuse was ever seen:
  `api.md` says the call comes last in an event-driven task. The kernel checks no other
  misuse of its API, `OSEndTask` included.
- **DM_SLACK's lost time at the end of a task, measured (#106), 2026-12-03.** Under
  DM_SLACK, `OSEndTask` dates the slack it leaves from its computation. When another
  task follows, `OSEndTask` then dates the next task's work from a later time, read
  after the task leaves the ready queue. The time in between is taken neither from the
  slack nor from that work: the slack is too large by that much, the unsafe side. On the
  NUCLEO-U385, `SoakU3` built with `KERNEL=PA POWER=DM_SLACK` ran from SRAM, with two
  hardware breakpoints at the two reads of the clock and the DWT's cycle counter
  (`tools/u3_cycles.tcl`). The 13 ends measured gave 116 or 124 cycles. A breakpoint
  costs some 10 cycles of its own: two instructions in a row, the first a 1-cycle
  `movs`, gave 11 in 20 pairs of 24, and 887 in the other 4, an interrupt between them.
  No such value came between A and B. That leaves 106 to 114 cycles: 1.1 to 2.4 µs if
  the same count holds at 96 and 48 MHz, up to three ticks of the 1 µs timer. The speed
  the cycles were counted at was not read. The shortest deadline of `SoakU3` is 1 ms.
  Another interrupt in between lengthens the time by its own. The RP2040's kernel runs
  the same code on a Cortex-M0+ at 12, 50 and 125 MHz, and was not measured: at 12 MHz
  the time is the longest. Both runs stopped early, after 24 and 13 pairs, on an error
  of the debug port, the cause not found; `SoakU3`'s watchdog, which the tool does not
  freeze, is a suspect. The issue's second case, a timer interrupt in between, is gone
  since #136. `_OSNoSaveContext` is set, so the handler never resumes the ending task.
  It installs the slack, or computes it if the task had not handed it over yet, and
  takes from it the time up to the one it reads in its loop. A fix would keep the
  slack's date in `OSEndTask`, with no LL/SC pair. The time would then come off the
  slack, but count as the next task's work too, as each pass of the handler does with
  its own time: neither side is safe. The time is left as a known limit, written in the
  kernel and in `power-aware.md`. Only a comment changes in the kernel.
- **DM_SLACK ends a task in one step for the timer's handler (#136), 2026-12-03.**
  `OSEndTask` computed the slack the task leaves, through the barrier of its LL/SC loop,
  before it marked the task a zombie. A timer interrupt taken there found the task still
  ready. OTE then saw two tasks where one was left and took the fastest speed, and a
  release of the same task at that instant was skipped as an overrun. The task is now a
  zombie first, and its context not to be saved, then it computes the slack. A task
  interrupted after that never runs again: unless its loop had handed the slack over,
  the handler computes it in its place, at the speed the task ran at and from the time
  of its entry. To find the task, the handler reads `DMSlackEndings`: the task puts an
  entry there on its own stack before it becomes a zombie, and takes it off once its
  slack is handed over, before it installs it. Each entry points to the one before: a
  task preempted between its entry and its zombie finds its own again when the end of
  the task above it takes that task's off. A first version kept one name, which that end
  cleared: the reviews found that the slack of the task below was then lost.
  `test/model/dmslack.py` checks the end over every interleaving with a task that
  preempts it and three interrupts: each slack installed once, and never while its task
  is still ready. It catches the single name, the code before #136, and four other
  faulty orders. The host never takes an interrupt between a task's entry and its
  zombie, so only the model covers a task preempted there. Every access to the entry is
  volatile, so that the compiler keeps the order without a barrier, where the host would
  take an interrupt. Two barriers keep the entry's removal between the call that hands
  the slack over and the task's own installation: GCC put it after the ready queue's
  removal for the NUCLEO-U385, still in time. `tools/check_order.py` checks that order
  in the compiled code, and five mutants that break it are caught. The mutants of the
  lines changed are killed, or declared equivalent: the two barriers, and those of
  `main` that moved. One more survives the 100 sets of `tools/mutants.py`, on `main` as
  here: the scaling of the time run left out of the slack. The 300 sets of a run of
  `differential.py` kill it (set 258). The tests had let it pass: only the sets that
  overrun take the interrupt at the barriers, and their speeds were not checked until
  #119, which then left DM_SLACK's out there. `differential.py` checks them again. Of
  1,000 sets that overrun, 116 gave the fastest speed and 4 broke the order on `main`;
  none on the fix (2026-12-03). The 4, beyond the 100 of a run, are kept: 747, 814, 906
  and 963 of `pa_dmslack`. Each fails on the kernel of `main`. `TestTimeWrap` took the
  wrap at the first 4 points of an end, and the computation of the slack moved past
  them: it now takes 7, every point of an end under DM_SLACK, and the coverage is whole
  again. The images under NONE, OTE, DRA and DR_OTE are the same as `main`'s, byte for
  byte (Pico and NUCLEO-U385, 96 images). `OSSuspendSynchronousTask` computes the slack
  before its request, the task still ready, as `OSEndTask` did. No set of
  `differential.py` has an event-driven task at the barriers, so whether it shows the
  same effect was not measured.
- **The window of the context switch is no fault of its own (#123), 2026-12-03.** The
  context switch clears `_OSNoSaveContext`, or sets `STATE_RUNNING`, a few instructions
  before the task runs. An interrupt above the switch that enters the timer's handler
  after the last of these stores takes from that task the time since the last update.
  The issue saw in it a fault like #107 and #121, in a narrower window. It is not one.
  An entry just after the task starts takes the same time, and the few instructions the
  task ran: the last update was made at the end of the pass, or of the task, before the
  switch. So the switch, and any interrupt that delays it, an application's included,
  count in the work of the task it hands the processor to, whenever the handler updates
  that work after the switch. Closing the window, for example with the interrupts
  masked from the stores to the exception's return, would only move that time to the
  next entry. An entry before the switch takes it from no task's work, since #121. The
  two differ, and neither is exact: only a time read by the switch itself would leave
  that time out of the task's work, and no port reads one. Only comments change in the
  kernel: its images are the same as `main`'s, byte for byte, under the five policies
  (Pico and NUCLEO-U385, 120 images, 2026-12-03). No test is added: on the host, an
  entry in the window and one just after the task starts are the same entry.
- **`differential.py` checks the speeds of the sets that overrun (#119), 2026-12-03.**
  The fault of #108 lay on a path that only a task past its WCET reaches, and
  `differential.py` checked the speeds only in sets where none was. It now checks them
  in the sets that overrun too. `tools/speed_reference.py` is told the releases skipped:
  the kernel only moves such a task's next release on, and adds no work and no
  simulated instance. The 100 sets that overrun of a run did not catch #108's fault
  undone. Three sets that do are now checked by every run, as `KEPT` keeps sets for
  the others: 206 and 283 of `pa_dra`, and 612 of `pa_drote`, at the barriers. With
  #108 undone in the current kernel, each of them fails, where the `differential.py`
  of `main` passes. Under DM_SLACK the speeds are not checked at the barriers:
  `OSEndTask` computes the slack before it marks the task a zombie, through a barrier.
  A release taken there finds the task still running, and OTE sees two tasks ready
  where the trace has one. That gives the fastest speed: 116 of 1,000 sets that overrun
  failed so, all at the barriers. The other five builds passed those 1,000 sets, the
  barriers included. #136 corrected it the same day, and the check was put back (above).
  The reference also takes the previous instance of a task out of DRA's simulation, as
  `DRASimQueueInsert` does. No set of `differential.py` reaches it. A self-test does:
  a trace of the kernel with WCETs that overload the processor, which the reference
  failed without it.
- **EDF*'s ties shift with the clock for event-driven tasks too (#118), 2026-12-03.**
  EDF* breaks a tie between equal deadlines on the release time: the instance released
  last goes first. At the wraparound of the counter, the timer's handler shifted the
  release times of the periodic tasks back by 2^30, in the ready queue and in DRA's
  simulation. It did not shift those of event-driven tasks there, only in the arrival
  queue, bounded at 0. Such a task then read as released 2^30 ticks later. A periodic
  instance released after the wraparound, due at the same time, went after it where EDF*
  puts it first. Only ties were affected, under EDF* wherever it is built: with DRA and
  DR_OTE, which impose it, and with NONE or OTE when `SCHEDULER` names it. The handler
  now shifts every release in the ready queue, and that of every instance ended in the
  simulation. It no longer shifts those of event-driven tasks in the arrival queue: the
  release is set again when the task leaves it. A host build of EDF* with OTE,
  `pa_edfstar`, now runs the modes of every build and `wraptie`, and `differential.py`
  checks it. `wraptie` fails on `main` under DRA, DR_OTE and EDF* with OTE, and
  `wraptiezombie`, an event-driven zombie in the simulation, under DRA and DR_OTE; both
  pass on the fix. The images built under EDF or deadline-monotonic scheduling are the
  same as `main`'s, byte for byte (NONE, OTE and DM_SLACK, Pico and NUCLEO-U385, 18
  images).
- **A release served late enters DRA's simulation at that instant (#117), 2026-12-03.**
  Under DRA and DR_OTE, an instance the timer's handler serves late, or in a second turn
  of its loop, enters the simulation whole at `currentTime`. The time since its release
  drains the instances then at the head of the simulation, even those due after it.
  Released at its own time in the simulation, it would have run first there. It is
  allotted up to that gap more. The instances due after it end at the same time in the
  simulation either way. That is right: the task is really released when the handler
  serves it. DRA's guarantee, no instance ending after its simulated end, needs the
  simulation to release each instance when the kernel does. The issue's idea, to
  simulate the release at its own time, would count the instance as run before the
  handler released it. The instances due after it would then be allotted time that it
  takes from them. This is reasoned, not measured. `simlate` serves a release 30 ticks
  late: the new instance enters with its 20, the other task's instance is left 290,
  where a release at 300 in the simulation leaves it 310, and under DRA the new one ends
  at 350, as at the fastest speed. Only a comment changes in the kernel.
- **DRA's excess counted before the server's deadline moves (#116), 2026-12-03.** Under
  DRA and DR_OTE, the server's excess is the time it reserves past its last deadline,
  with nothing pending. That time drains no instance of the simulation. When the timer's
  handler released an event-driven task, it set the server's new deadline first, then
  brought the simulation up to date. The update found no excess, and the time since the
  last update drained the instances instead: less slack, a higher speed. Both paths did
  it: a task served at its signal, and one that waited in the arrival queue and was
  served late. The handler now brings the simulation up to date first, and
  `tools/speed_reference.py` does the same. `excessrelease` fails on `main` under DRA
  and DR_OTE (500 left of 800 for 530, 290 drained for 265) and passes on the fix.
  `differential.py` with the old reference fails on the fix, so its sets reach the path.
  On its 300 sets (seed 1), the speeds change in 4 of the 216 sets with event-driven
  tasks under DRA and in 6 of 208 under DR_OTE. The time at the fastest speed drops by
  16 ticks of 255,658 under DRA and by 64 of 247,896 under DR_OTE. The time at the
  slowest drops by 27 and 100. The middle speed takes both (2026-12-03). The images
  under NONE, OTE and DM_SLACK are the same as `main`'s, byte for byte (Pico and
  NUCLEO-U385, 18 images).
- **The header of `UpdateRemainingWork` points to its calls (#125), 2026-12-01.** The
  header said to call `UpdateRemainingWork` when the timer's handler dispatches another
  task. Only the handler calls it, once under DM_SLACK and once under the other
  policies. The comments at these calls say for which tasks, and when a task may not
  have run: the context switch leaves a window where it takes work from a task not yet
  run (#107, #121, #123). #123 later found that window no fault of its own (above). The
  header now points to them rather than repeating them, and states the scaling by
  `currentSpeed` and the move of `LastRemainingWorkUpdate`. The comment under DM_SLACK
  adds the window of #123, and that event-driven tasks have work to update there too.
  Only comments change in the kernel: its images are the same as `main`'s, byte for
  byte, under the five policies (Pico and NUCLEO-U385, 120 images).
- **The host tests refuse the power-aware kernel without a policy (#126),
  2026-12-01.** The host's mirror of the power-aware TCB under deadline-monotonic
  scheduling kept the deadline fields without a policy, where the kernel drops them.
  That build of the host tests did not compile either: they call
  `OSSetMinimalProcessorSpeed`, which the kernel does not declare without a policy
  (measured on `main` under EDF, DM and EDF*, 2026-12-01). They now refuse it with an
  `#error` of their own, and `make -C test/host refused` checks it under the three. The
  conditions left in the mirrors that a policy now always meets are gone.
- **Tests keep the work of a task that resumes after an end or a suspension (#124),
  2026-11-29.** Since #121, the handler updates the work only of a task in
  `STATE_RUNNING`, which protects a new instance. Its test of `_OSNoSaveContext` (#107)
  then guards only a task preempted before, which resumes after the end or the
  suspension of the one above it. No test checked the work of that task: `suspendagain`
  runs no task preempted by another. Taken out of the branch of OTE, DRA and DR_OTE, the
  test of `_OSNoSaveContext` still failed `endinside`, and `endinsidebusy` under every
  build but DRA: their trace changed. Taken out of the DM_SLACK branch, it failed no
  test; the issue said both. `endagain` runs `busy` and enters the handler 3 ticks after
  each end that no timer event, signal or end of the run follows within those ticks,
  before the context switch, `_OSNoSaveContext` still set as on the target (500 times
  under each build it runs on). Each task preempted must resume with the work it had
  then: 140 resumes under each of the five power-aware builds, each after such an entry.
  `suspendedagain` does the same after a suspension, in the run of `eventagain`: the
  periodic task resumes 3 times after the event-driven task that preempted it suspends.
  It checks under every build it runs on that the handler is entered after each of the 3
  suspensions. `busyagain` and `eventagain` (#121) ran 3 ticks past the end of their
  run: their entry before the switch now stops short of it, as the entry after an end in
  `endagain` and `suspendedagain` does, and the four modes check that the run stops at
  its end. `busyagain` now enters the handler 319 times under each build, 320 before.
  With the test taken out of either branch, the 140 and the 3 resume short under the
  builds of that branch; under DM_SLACK these two are the only tests that fail. Neither
  runs under the builds that measure times: the 3 ticks count in the time of the
  instance ended until the switch, as on the target. The kernel is not changed.
  `tools/mutants.py` has no operator that drops one term of a condition, so its score
  did not show the gap.
- **The power-aware kernel charges no work to a task not yet switched to (#121),
  2026-11-29.** A pass of the timer's handler can elect an instance just released over
  the running task, then an interrupt enter the handler again before the context switch.
  `_OSNoSaveContext` is then clear, and every policy, DM_SLACK when no slack was
  pending, took the time since that pass from the work of the instance, which had not
  run. The handler now updates the work only of a task in `STATE_RUNNING`, which only
  the context switch sets. A task preempted before comes back to the head only through
  an end or a suspension, which set `_OSNoSaveContext`, the case of #107: the issue
  thought `STATE_RUNNING` would not be enough, and with the test of `_OSNoSaveContext`
  that #107 added it is. The tests had let it pass: no test entered the handler between
  a pass and the switch that follows. `busyagain` takes that interrupt 3 ticks after
  each such pass (300 to 320 times). Under the five power-aware builds it failed on
  `main`, 299 to 319 instances started short of their work, and passes on the fix; the
  other kernels pass both. `eventagain` does the same for an event-driven task that
  preempts a periodic one: on `main`, 5 instances started short under DM_SLACK, the
  event-driven task's 3 among them, and 2 under the four other builds. The host now
  mirrors the work left under OTE, DRA and DR_OTE too, and `suspendagain` checks it
  under the five builds. The 9 mutants of the lines changed, and of the calls they
  guard, are killed. `differential.py` gave the same traces on `main` and on the fix
  under the five builds, for 1,000 sets and 300 that overrun (2026-11-29): its runs
  never take an interrupt there. The images under NONE are the same as `main`'s, byte
  for byte (Pico and NUCLEO-U385, 24 images). A window is left, inside the context
  switch: it clears `_OSNoSaveContext` or sets `STATE_RUNNING` a few instructions before
  the task runs. An interrupt above the switch that enters the handler there takes the
  time since the last update from the work of that task, however long the switch was
  delayed. #123 later found it no fault of its own (above). The host does not model it.
  Nor does it check a task that resumes after an end or a suspension: taking out the
  test of `_OSNoSaveContext` would fail no test. How often either window is met on a
  board, and the cost of the test added, were not measured.
- **DM_SLACK charges no work to a task that has not run (#107), 2026-11-29.** Under
  DM_SLACK, the timer's handler took the time since the last update from the work of
  `_OSActiveTask` whenever no slack was pending. The other policies skip that update
  while `_OSNoSaveContext` is set. An interrupt can enter the handler after a task ends
  (`OSEndTask`) or is suspended, and before the context switch. `_OSActiveTask` is then
  the next task, which has not run, and it lost that time from its work. The issue named
  the suspension only; the host test found the end of a task too. In `suspendagain` on
  `main`, 268 instances started short of their work, 67 of them periodic. DM_SLACK now
  tests `_OSNoSaveContext` as the other policies do. `suspendagain` and
  `suspendaloneagain` fail on `main` under DM_SLACK and pass on the fix, and the 14
  other builds pass both. The three mutants of the line changed are killed. The tests
  had let it pass: no test entered the handler after a task ended or was suspended and
  before the switch, and the host clears `_OSNoSaveContext` before it serves a pending
  soft timer interrupt. `differential.py` gave the same traces on `main` and on the fix,
  for 1,000 sets and 300 that overrun, under DM_SLACK (2026-11-29): its runs never take
  an interrupt in that window. The images under NONE, OTE, DRA and DR_OTE are the same
  as `main`'s, byte for byte (Pico and NUCLEO-U385, 96 images). How often the window is
  met on a board was not measured.
- **DRA's simulation brought up to date before each insertion (#108), 2026-11-29.**
  Under DRA and DR_OTE, the timer's handler brought the simulation up to date before an
  insertion only if the head of the ready queue changed, and once a pass at most. A task
  past its WCET runs on, and the time since the last update belonged to a zombie behind
  it. The new instance sorted ahead of the zombie and was charged that time: 20 of its
  60 ticks were left (`simorder`, `simorderevent`). A second turn of the handler's loop
  chose the speed on a simulation behind by that turn (`suspendturn`,
  `suspendaloneturn`). The handler now brings the simulation up to date before each
  insertion and at the end of each pass, and `tools/speed_reference.py` does the same.
  The three mutants declared equivalent on 2026-10-10 went with the flag. The four
  mutants of the lines changed are killed. The speeds changed in 2 of the 300 sets that
  overrun under DRA, drawn as `differential.py` draws them: after an instance that took
  195 and 528 ticks for a WCET of 26 and 54, a later task ran 16 ticks at the middle
  speed, where `main` ran it at the fastest. `differential.py` checks neither the
  deadlines nor the speeds of a set that overruns, which an overload breaks. The 1,000
  other sets under DRA and DR_OTE, and the 300 that overrun under DR_OTE, gave the same
  traces on `main` and on the fix (2026-11-29). In `simorder` the new task needs the
  fastest speed either way. The tests had let both faults pass. No test ran a task
  past its WCET with a release behind it. `suspendturn` checked that the instance was in
  the simulation, and the update skipped kept it there. Its task's WCET is 1 tick: the 3
  ticks of the turn use it up, and it now leaves the simulation. `simbehind` takes the
  path that removes a previous instance still in the simulation. After the fix, only a
  set whose WCETs overload the processor reaches it. The images under OTE and DM_SLACK
  are the same, byte for byte. The handler now makes one update per release and one at
  the end of each pass, where it made one per pass at most. Its cost under DRA and
  DR_OTE in `docs/rp2040.md`, measured on 2026-09-24, was not measured again.
- **An event-driven task suspended without masking interrupts (#102), 2026-11-22.** The
  task only asks, and the timer's handler suspends it, as it releases a task
  `OSCreateTaskLive` asks for. The interrupts masked since 2026-09-25 are gone from the
  three kernels. `signalinside` fails on the suspension done by the task unmasked, under
  all fifteen builds. `test/model/suspend.py` catches it, a request stored after the
  interrupt is raised, a request left in place once served, and a task left in the
  ready queue. In the power-aware kernel, `_OSActiveTask` is the idle task's TCB from
  the suspension to the handler's end. Left on the task, it charged the time of the
  instance ended to the next one under DRA and DR_OTE (`suspend`, `suspendalone`), and
  under DM_SLACK a second turn of the handler's loop took the handler's time from the
  new instance (`suspendturn`, `suspendaloneturn`). Two more were
  found by the third review. Under DRA and DR_OTE, the handler reset the WCET of a task
  released again before it updated the simulation, which then took the last slice of
  the instance ended from the new one (`suspendsim`). Under DM_SLACK, the slack the task
  left was dated from its end, and the delay before the handler never ran it out
  (`suspendslack`). The tests had let both pass. In `suspend` and `suspendalone` the
  task's WCET is 1 tick, so no slice of it was charged before its end. `suspendturn`
  advances the time before the handler, but with the comparator's flag raised: the
  second turn of its loop ran the slack out. The cost on the
  Pico 2: 181 cycles more on the Cortex-M33, 248 on the Hazard3 (`riscv.md`); on the
  Pico, 302 (`rp2040.md`). On 2026-11-22, `SoakPico` and `SoakPico2` ran 40 minutes
  each, two wraps of 2^30, with no error: hard and soft on the Pico, on the Cortex-M33
  and on the Hazard3, and power-aware on the Pico.
- **An image of the Pico linked before its objects under `make -j8` (#98), 2026-11-19.**
  The rules of `ReadmeExample.elf` came before the definition of `COMMON`, and make
  expands a prerequisite when it reads the rule: the image depended on none of its
  objects. `make` alone built them first, for the other images; `make -j8` linked it
  before them, and failed, on `main` too. `COMMON` is now defined before any rule, on
  the Pico and on the Pico 2, whose Makefile had the same layout without the fault.
  `tools/check_prerequisites.sh`, a step of the CI, makes each image the examples build
  alone, in the variants it lists, the benches included, under `make -n` and checks that
  it builds every object it links. On the code before, it found `ReadmeExample.elf`
  only, with each of its objects. The CI builds without `-j`, so nothing had seen it.
  The images are unchanged, byte for byte.

- **A `SCHEDULER` the power policy replaced without a word (#96), 2026-11-19.** Under
  `KERNEL=PA`, `DRA` and `DR_OTE` build EDF*, `DM_SLACK` deadline-monotonic scheduling:
  `EscapementHardPA.h` replaces the scheduler. `make KERNEL=PA POWER=DRA
  SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING` built EDF*, without a word. The header cannot
  tell a choice from the examples' default, EDF. `Escapement/CORTEX-Mx/Options.mk` now
  refuses a `SCHEDULER` these policies would replace, and names the one they build. It
  reads both from the command line or the environment: the Makefiles pass them to the
  compiler from either. A `SCHEDULER` not given stays as it was: the CI builds
  `KERNEL=PA POWER=DRA`, and gets EDF*. `tools/check_options.sh` had no case with both.
  Its fifteen new refused cases, three of them from the environment, failed on the code
  before. `docs/build.md` names `POWER=NONE`, EDF* and the scheduler each policy builds.
  The images are unchanged.

- **A `LIVE` other than 4 on the Pico and the Pico 2 (#91), 2026-11-18.** `make LIVE=2`
  built the pool of two into every image, and not `LiveTasksPico` or `LiveTasksPico2`,
  whose pool is of four tasks, without a word. Both Makefiles now refuse another value,
  with the reason, from the command line or the environment: either way it goes into
  every image. `tools/check_options.sh` checked `LIVE=4` only. Its eight new refused
  cases failed on the code before. The images of the valid options are unchanged, byte
  for byte.

- **Options the Pico 2 took under `ARCH=riscv` without reading them (#90), 2026-11-18.**
  `make ARCH=riscv DEEP=1` built the usual images without a word: `DEEP`, `RUN`,
  `RUN_VSEL` and `PHASE_PERIODS` are read by `SleepPico2` only, which `ARCH=riscv` does
  not build. The Pico 2's Makefile now refuses them there, as it did `FLASH`, `TRACE`,
  `WCET`, `LIVE` and `SLEEP_GATE`, and names in its message the options given.
  `tools/check_options.sh` had no case under `ARCH=riscv` but one taken. Its nine new
  cases failed on the code before: four options were taken, and the five others were
  refused with a message the script did not take for a refusal. The images are
  unchanged.

- **A `SCHEDULER` or a `POWER` the code does not name (#92), 2026-11-18.** The Makefiles
  passed both to the compiler as they were given, and a name the code does not define
  reads as 0 in each `#if`. `make SCHEDULER=DM` built parts of EDF and parts of DM,
  `make KERNEL=PA POWER=DRAA` no power management, without a word. A `POWER` without
  `KERNEL=PA` went to kernels that do not read it. Each kernel's header now refuses,
  with an `#error`, a `SCHEDULER_REAL_TIME_MODE` it does not name, EDF* outside the
  power-aware kernel, and the power-aware kernel's header a `POWER_MANAGEMENT` outside
  its policies, whatever their source: a Makefile, the environment, an
  `Escapement_Config.h`. `NONE` is 5, no longer 0, so that an unknown name cannot pass
  for it. `Escapement/CORTEX-Mx/Options.mk` refuses them on the command line too, with
  the reason, and a `POWER` without `KERNEL=PA`. A number, such as `SCHEDULER=2`, is
  refused there: the Makefiles and the CI give names. `tools/check_options.sh` checked
  the options a Makefile takes and the values of `KERNEL` and `ARCH`, but not these two,
  and nothing compiled a wrong name. It now checks each case, and `make -C test/host
  refused`, a step of the CI, compiles each kernel with a wrong name. On the code
  before, the first found 34 values taken that are now refused, the second 10. The
  images of the valid options are unchanged, byte for byte.

- **The options a Makefile does not take (#86), 2026-11-17.** An example's Makefile
  dropped an option it did not take, without a word, and built another image. A `KERNEL`
  it did not know built the hard kernel. Each Makefile now names the options it takes.
  `Escapement/CORTEX-Mx/Options.mk` refuses, on the command line, any other option of
  the project, and a `KERNEL` or an `ARCH` the Makefile does not build. A misspelt name
  is not checked. The UNO Q's Makefile refuses `FLASH=1` with its reason: Arduino's
  firmware stays in the flash. The default images are identical to the byte.
  `tools/check_options.sh`, in the CI's job `tools`, checks each case. On the code
  before, it found 52 faults.

- **A mutant of the DM code missed on the NUCLEO-U575 (#84), 2026-11-08.** The check
  was right. The example's Makefile dropped `SCHEDULER`, so the mutant was built under
  EDF, where the code it changes is not compiled. The Makefile now takes `SCHEDULER`, as
  the UNO Q's does. `tools/check_order_mutants.sh` now says "NOT BUILT under DM" when
  the command has no DM. The example stays out of the CI's loop: its kernel objects are
  the same code as the UNO Q's, in all four variants. Its Makefile also built the hard
  kernel under `KERNEL=PA`; it now refuses it, as the UNO Q's does.

- **The compiled order on the Hazard3 cores (#78), 2026-11-07.** `tools/check_order.py`
  read the Arm disassembly only. It now reads the RISC-V objects of the Pico 2 too, and
  the CI's job `riscv` runs it on the four variants. Each barrier removed is caught, and
  each mutant of the task-level stores (`riscv.md`).

- **The Pico's scheduling round as fast as before 7cbc700 (#47), 2026-10-30.** From
  2026-10-13 the bench read 4.4 µs a round, against 3.5 before. The cause was 7cbc700:
  it moved the next release of a periodic task into a function, which GCC kept as a
  call. Declared `inline`, the function goes back into the timer's handler, under GCC
  14.2 and 16.2, in the hard and the power-aware kernels. Counted in cycles, the
  change was small: under GCC 16.2, 7cbc700 added 28 cycles a round. The timer counts
  in microseconds, and it read those 28 cycles, about 0.23 µs, as 0.9 µs (`rp2040.md`,
  "Cost of one scheduling round").

- **Tasks created and deleted while the hard kernel runs (#45), 2026-10-24.** Built with
  `make LIVE=N`, the hard kernel under EDF keeps a pool of N periodic tasks (the
  examples take `LIVE=4` only since #91). `OSCreateTaskLive` releases one at once.
  `OSDeleteTaskLive` stops its releases: at once between two instances, otherwise after
  the one under way. A task asks. The timer's handler serves the request at the time it
  reads, once it has shifted the others at the wraparound. The kernel tests no
  schedulability: that is the caller's to decide. DM, the soft and the power-aware
  kernels refuse the option. The Forth console of #40 wanted it. It lets the console's
  slots come and go.

  The host test's eight modes caught each of twenty-one faults made by hand in the
  kernel's new lines. The reviews found three defects the modes had let pass, each now
  caught by a mode of its own:

  - a block given back while still asked for (a deletion from the overrun hook);
  - a creation served between the counter's wrap and the shift;
  - the caller's masked interrupts unmasked.

  The reviews also found a check of the example that never ran. The Robot Framework
  suites now require that check to run. On the Pico W, LiveTasksPico created and deleted
  37,564 workers in two minutes, none late nor released after its deletion. Under
  Renode, LiveTasksPico2 created and deleted 626 in 2 s. Without the option, every image
  is the same, byte for byte.

- **The endurance test's heartbeat as short as it declares, on the Picos (#41),
  2026-10-24.** It scanned the whole of core 0's painted stack each second. That took
  4.4 ms on the Pico W and 6.5 ms on the Pico 2, against the 50 µs it declared. It now
  scans a slice of 128 words a second, from where it stopped. It also checks the 128
  words at the bottom each time, where an overflow shows first. The free stack it
  reports is that of a whole pass: some eight minutes on the Pico W, seventeen on the
  Pico 2. It is that of two passes when the stack grew below the scan during a pass. At
  the start, it is that of a scan made in `main` before the kernel starts.

  Measured with `make WCET=1` over three minutes: 47 µs on the Pico W and 33 on the Pico
  2 under the hard kernel. Under the soft kernel, 65 and 39: that kernel counts its
  admission test in the instance that ends. Each Soak declares 80 µs. SoakU5 and SoakU3
  have the same code, not measured: their boards run their endurance tests, which a
  measure would stop. Their heartbeat's first instance waits for the IWDG to take its
  settings, most likely past the 80 µs.

- **Each task's execution times measured (#10), 2026-10-23.** Built with `make WCET=1`,
  the hard and soft kernels count the ticks each instance holds the processor. They
  count from one context switch to the next, the soft timer interrupt left out, and keep
  each task's largest. `tools/wcet.py` reads them over SWD without stopping a core. A
  task reads its own with `OSGetTaskMaxTime()`. Each figure is one word, which the probe
  reads whole, so the sequence count the issue planned for 64-bit times is not needed.
  On the Pico W, SoakFirmPico's (2,5)-firm task, which works 1.5 ms, measured 1499 to
  1503 µs. SoakPico's heartbeat measured 4.4 ms, against the 50 µs it then declared
  (#41). The power-aware kernel refuses the option: its ticks would need scaling by the
  speed. Without the option, every image is the same, byte for byte.

- **The Pico's two figures for a dark page too (#38), 2026-10-23.**
  `tools/schedule_figure.py` and `tools/dvfs_figure.py` write a light and a dark
  version, from the palettes of `tools/figure_svg.py`. The README and `rp2040.md` show
  the one the page's theme asks for, as the banner and the figures of how the kernels
  schedule do. The light versions are the former images byte for byte.

- **No descriptor of the queue used once its operation returned (#26), 2026-10-23.** A
  descriptor lives on its operation's stack. `test/model/fifo.py` checks that each read
  and write of a descriptor is for an operation still running, or preempted by the one
  touching it. A variant that returns with `PendingOp` still set is caught.
  Linearizability alone let it pass. CodeQL's alerts 25 to 27
  (`cpp/stack-address-escape`) were dismissed on reasoning that is now checked.

- **The figure scripts share one module (#31), 2026-10-23.** `tools/figure_svg.py` holds
  what `tools/host_figures.py`, `tools/schedule_figure.py` and `tools/dvfs_figure.py`
  wrote three times: the font, the light and dark palettes, the page, the time axis, and
  a lane's label and its bars. `tools/differential.py` takes the span of a run as a
  parameter, `duration`. The figures used to set that constant on a copy of
  `tools/differential.py`. Each trace of the figures is read once. The six SVG files,
  the README's four and the Pico's two, come out byte for byte as before.

- **The boards checked side by side (#32), 2026-10-18.** `tools/board_ci.sh` runs the
  Pico, the Pico 2, the STM32U5 and the STM32U3 at once, each through its own debugger.
  It puts their logs together afterwards. A check takes 16 minutes, against 28 in turn.
  The STM32U3's two kernels take the longest. The clocks against Linux's read the same
  as in turn: +36.2, -80.7 and -91.9 ppm, against +36.2, -81 and -92.3.

- **How it schedules, drawn by the kernel itself (#11), 2026-10-18.** The README has two
  figures, from the host build's trace:

  - (50, 25) and (80, 35) at 94 % of the processor: every deadline kept under EDF, and
    the second task unfinished at 80 under DM;
  - the same periods at 110 %, declared (m,k)-firm: every deadline kept by the soft
    kernel, and two optional instances dropped in the 400 ticks shown.

  `tools/host_figures.py` checks those statements on each run before drawing. It refuses
  traces made wrong (`--self-test`). The CI fails if the figures differ from what the
  kernels draw.

- **The bench's results on the pull request (#28), 2026-10-13.** `tools/board_ci.sh`
  leaves one comment on each pull request it checks, replaced at each check. The comment
  holds the statuses, the key figures and the whole log, serial numbers and local paths
  taken out.

- **Board checks on pull requests (#21), 2026-10-13.** `tools/board_ci.sh` checks the
  head of each open pull request from a branch of this repository, after `main`, one per
  run. It posts the same four statuses on it as on `main`. A fork's pull request is
  never checked: its head must be that of a branch here. The long runs of the STM32
  boards stay on `main`'s image, stopped for the check and started again. The ruleset on
  `main` requires the four statuses.

- **CodeQL and Dependabot (#22), 2026-10-13.** CodeQL reads the C code as
  `tools/clang_check.sh` compiles it: the three kernels under both algorithms, the
  Cortex-M layer and each port. It uses the `security-and-quality` queries
  (`codeql.yml`). It reads the whole code on every push to `main`. On a pull request, it
  reports only the alerts on the lines changed. Dependabot follows the actions of the
  workflows each week. The CI image is left out: Dependabot would read only its base
  image, and the image changes only when rebuilt by hand under a new tag
  (`dependabot.yml`).

Closed without work, on 2026-10-23:

- **Why DRA draws some 2 µA more than the other policies on the STM32U3 (#8).** It is
  0.45 %, with no fault, and nothing needs the cause. The measurement stays in
  `stm32u3.md`.
- **A reset of the NUCLEO-U385RG-Q that nothing asked for (#9).** It did not come back.
  Since 2026-10-11, none of the ten 8-hour runs of release 0.1 restarted, and neither
  did the STM32U3's long run on af88a34 (4 d 22 h). Reopen it if such a reset comes
  back. Then look at RCC_CSR and the bench's journal at that time.
- **Lock-free mechanisms beyond the slot buffers and the queues (#14).** Merged into
  #15. Its likeliest need was a driver's: LPUART1 received by DMA through Stop 2. #15
  carries that need now, with the table of gaps.
- **The kernels' mutants at night on GitHub (#34).** No need. The kernels change little,
  and the rule before a merge already runs the mutants of the kernel lines changed.
  Reopen it if the kernels start changing often, or if a survivor slips through that
  rule.

### Items of the open list, done when it moved to the issues (2026-10-12)

- **The energy verdict on the RP2040** — in release 0.1 as its task 9, done on
  2026-10-10 (`power-aware.md`). The idle task in SLEEP with PLL_SYS stopped was task 10
  of release 0.1, done the same day (`rp2040.md`, "SLEEP with PLL_SYS stopped").

   The item was to build the bench of `power-aware.md`: a plain Pico rather than a Pico
   W, powered and measured by a Power Profiler Kit II. The Power Profiler Kit II was
   chosen on 2026-09-24 over an INA226. Then the item was to answer whether DVFS beats
   race-to-sleep. The same bench was to settle what the documentation left open:

   - whether the idle task should sleep at 12 MHz rather than 125 (`rp2040.md`);
   - whether DRA, DR_OTE or DM_SLACK save anything over OTE;
   - how long the regulator really takes to settle;
   - whether the core, undervolted, still computes right, checked by a computation whose
     result is verified.

   For the idle task, the RP2040 datasheet (build of 2025-02-20) was read on 2026-09-27.
   SLEEP is entered when both cores wait in WFI. SLEEP gates the clocks that the
   SLEEP_EN registers name, while the oscillators and the PLLs run on and the state is
   kept (§2.11.2, p. 161). The kernel's timer and its tick, from clk_ref, can stay on
   (SLEEP_EN1, CLK_SYS_TIMER, p. 211-213). The kernel's time then stays exact, and the
   timer's alarm can wake the core. The datasheet's example of SLEEP draws 0.39 mA
   typical, against 9.0 mA idle in BOOTSEL (table 637, p. 623). In that example, every
   clock is on the 12 MHz crystal, the PLLs are stopped and the timer is gated off.
   DORMANT stops every clock, clk_ref and the timer with them (§2.11.3). A timed wake-up
   from DORMANT can come only from the RTC, to the second. That wake-up also works only
   on an external clock on a GPIN (§4.8). That is no use to an idle task that keeps time
   to the microsecond. No erratum touches SLEEP, DORMANT or the RTC.

   The idle task in SLEEP (`make SLEEP_GATE=1`) kept every deadline on the board on
   2026-09-28 (`rp2040.md`, "SLEEP rather than WFI alone"). What it drew was left for
   the bench to measure.

   Built with `SLEEP_SPEED=0`, the power-aware kernel's idle task sleeps at 12 MHz with
   the PLL still locked (`power-aware.md`), but the 0.39 mA of the datasheet had the PLL
   stopped. The datasheet gives no lock time (§2.18). The steps on the bench were then:

   1. the idle task as it is, at 125 and at 12 MHz;
   2. SLEEP, with the timer and the interrupts in use left on: the tick, from clk_ref,
      needs no more (`rp2040.md`, "SLEEP rather than WFI alone");
   3. the PLL's lock time, to decide whether a long sleep pays for stopping the PLL, as
      the U5 stops its clocks in Stop 2.

- **The Pico 2 on the board — done on 2026-09-30.** Every example has run on a Pico 2.
  The bench checks six of them and the UART at each commit (Done). Left: the power-aware
  kernel and DVFS (item 3).

- **DVFS on the RP2350 — the currents measured on 2026-10-03: some 10 % to save with a
  tenth of the processor busy, 19 % with a quarter, at 37.5 MHz.** The RP2350's
  regulator and power manager differ from the RP2040's, and a driver would be written
  from the pico-sdk headers. DVFS on the RP2350 was not planned: SLEEP came first
  (item 5). It was planned again on 2026-11-05, for the comparison of #77 (#23).

   The Pico 2 was measured on 2026-10-03, with `SleepPico2` built with `RUN=1`:

   - the core computed without a pause, 30 s at each point;
   - the PPK2 powered the board at 5 V on VSYS, its regulator included;
   - the speeds of 75 and 37.5 MHz are PLL_SYS's 150 divided in clk_sys, the VCO still
     at 1.5 GHz;
   - the speed of 12 MHz is the crystal, with PLL_SYS stopped.

   | core voltage | 150 MHz | 75 MHz | 37.5 MHz | 12 MHz |
   |---|---|---|---|---|
   | 1.10 V | 15.99 mA, 107 pC a cycle | 8.84 mA, 118 pC | 5.79 mA, 154 pC | 2.94 mA, 245 pC |
   | 1.00 V | | 7.60 mA, 101 pC | 5.11 mA, 136 pC | 2.69 mA, 225 pC |

   As on the U5, a cycle costs least at full speed at a given voltage, but what decides
   is the sleep that the time saved goes to. Racing at 150 MHz beats 75 MHz at 1.10 V
   only if that sleep draws under 1.7 mA. Racing beats 37.5 MHz only if that sleep draws
   under 2.4 mA: SLEEP, at 4.2 mA (item 5), does not, but DORMANT, at 0.36 mA, does.
   With a tenth of the processor busy and the idle task in SLEEP, 75 MHz would save some
   5 % and 37.5 some 10 %, at 1.10 V: computed from these currents. SLEEP itself took
   61 % off WFI.

   At 1.00 V, 75 MHz costs less a cycle than 150 at 1.10 and beats racing to any sleep,
   but the datasheet guarantees 1.1 V only (6.3.2), and the chip's brown-out detector
   resets the chip under some 0.95 V. So a core at 1.00 V is a bench setting, as
   UNDERVOLT is on the RP2040.

   Within the specification, then, DVFS on the RP2350 is worth some 10 % if the idle
   task sleeps in SLEEP with PLL_SYS running, but next to nothing once the idle task
   stops PLL_SYS: that sleep draws 1.99 mA, just over the 1.7 that 75 MHz needs. DVFS is
   also worth next to nothing once DORMANT keeps the time (item 5, step 3). SLEEP comes
   first, PLL_SYS stopped.

- **LPUART1 at 115,200 baud through Stop 2 — done on 2026-10-02** (Done, "LPUART1 at
  115,200 baud through Stop 2"). Left: how often a wake-up byte comes out wrong. No
  check of a minute can bound that.

- **What the STM32U3's power-aware kernel saves — done on 2026-10-12, as task 14b of
  release 0.1.** The kernel saves some 4 % with the idle task in Stop 2 on `SleepU3`,
  and some 7 % in Sleep (`stm32u3.md`, "The power-aware kernel"). Left: why DRA draws
  some 2 µA more than the other policies there, in both runs. The gap is 0.45 %, with no
  fault: #8 was closed on 2026-10-23 as not needed.

- **An overrun stops the kernel.** This was found on 2026-10-11, while drawing on the
  host the curve of a demonstration. A mandatory instance unfinished at its next release
  freezes the system, interrupts disabled, as in ZottaOS (`api.md`, "When an instance
  overruns"). The choice to make, in all three kernels, was to keep that stop, or to
  drop the late instance, count the drop and let the application know.

   On the host on 2026-10-11, every task was slowed past its `wcet` by time stolen from
   it, as an interrupt load would steal it. Once the margin was gone, that froze the
   soft kernel within seconds: the soft kernel's test of optional instances reads the
   declared figures, and does not see that time. The soft kernel under DM did not stop
   for a mandatory instance that never started: the soft kernel dropped that instance in
   silence (`api.md`).

   **Decided and done on 2026-10-12**, after two reviews the user asked for. A first
   design skipped by default and dropped a late instance that never started. A second
   design moved the late instance's deadline a period on under EDF, with a budget to
   demote the instance. Each design was found wrong on the same ground: all tasks share
   one stack, so an instance that started can be neither dropped nor given a later
   deadline, its frames lying above those of the instances it preempted. Also, skipping
   by default protects no one under EDF, where the late instance keeps the earliest
   deadline.

   What was kept, in the three kernels:

   - the stop stays the default;
   - a hook of the application (`OSSetOverrunHook`), called at the overrun with the
     task's argument: the hook may set outputs safe, signal an event, and answer
     `OS_OVERRUN_STOP` or `OS_OVERRUN_CONTINUE`, the latter skipping the release, the
     late instance keeping its deadline;
   - counts, `OSGetOverruns` and `OSGetTaskOverruns`.

   The silent drop of the soft kernel under DM is now an overrun, told and counted. The
   reinsertion that the soft kernel's EDF build would have made without `DEBUG_MODE` is
   gone.

   The work was checked on the host, in nine builds, by:

   - `overrunskip` and `overrunstop` (the stop met in a child process, with and without
     a hook);
   - `differential.py` drawing a third as many sets that overrun: every release skipped
     was the one that found an instance unfinished, computed apart (5,257 over 900
     sets).

   This is not protection: an instance looping for ever still holds the processor
   (`api.md`, "When an instance overruns").

   A review the user asked for before merging found two faults the tests had let pass,
   each with the reason why (`method.md`, "Hypotheses that were wrong"):

   - an admitted optional instance, preempted before it started, was inserted twice into
     the ready queue under EDF;
   - test/host never setting STATE_RUNNING.

   After the review, a skipped release also leaves the deadline of the instance still
   under way as it was. Before, under DM, a skipped release rewrote that deadline. That
   was no fault: nothing read that deadline then, and so no test could show it. The
   review led to:

   - (m,k)-firm sets that overrun;
   - the timer taken at the kernel's barriers;
   - a check that the ready queue stays whole;
   - `overrunadmitted`.

   Then came the mutants of the lines changed: 232 at 300 task sets on home. Six
   survived the tests and showed four holes in them. Each hole was closed by a test seen
   to fail on its mutant first. The holes were these:

   - the admitted optional instance inserted twice (`overrunadmitted`, above);
   - the stop did not check that it masks interrupts (`overrunstop` does now);
   - no test had the timer's handler late by several periods, where a kernel that kept
     the task it had just put back removed that task from the arrival queue
     (`overrunlate`);
   - no set dropped an optional instance from behind another of an earlier deadline
     (`optionalbehind`): the deadlines of the (m,k)-firm sets were drawn equal to their
     periods.

   Every other survivor was marked as equivalent, with its reason. Four such marks, on
   the code that this work removed, were taken out. One mark was re-ranked: the
   identical statements added before its mutant had moved that mutant's rank. The tests
   covered 91.97 % of the branches.

### Before

- **No periodic tick, checked (2026-10-05).** The host test's trace prints each
  interrupt of the comparator. `tools/differential.py` fails a trace in which the timer
  interrupts where nothing is released, or twice at an instant. Every build passes, but
  a host port made to interrupt every 500 ticks fails its first task set.
- **A day of endurance under Renode (2026-10-04).** Four instances ran a day of virtual
  time each at 1b67f30, 80 wraps, with no error (`emulation.md`, status
  `emulation/soak`). The four instances were the hard, soft, deadline-monotonic and DRA
  kernels, each with its own build and seed.
- **The Pico 2 on the board (2026-09-28 to 30).** The Pico 2 was on probe3, driven by
  Raspberry Pi's OpenOCD. It showed (`rp2040.md`, "The Pico 2 on the board";
  `tools/pico2_check.py`, `tools/pico2_uart.py`, `tools/pico2_soak.py`):

  - its clocks right;
  - the six examples that count in memory passing the criteria of the Renode suite;
  - the litmus tests showing no reordering between the cores;
  - the periods right on the frequency counter;
  - the UART echo and the two senders through the probe's UART;
  - `SoakPico2` across two 2^30 wraps in 40 minutes without an error.

  At each commit, the bench checks all of it but the wrap, which takes 18 minutes each
  time (status `board/pico2`).

- **A stack that faults (2026-10-04 and 05).** The one stack grows down toward the
  globals, with nothing between them. ZottaOS's comment said an overflow corrupted
  nothing. Since 2026-10-04, the Cortex-M33 ports set MSPLIM at the end of the globals
  (`_OSResetHandler`). The Renode suites of the Pico 2 and of the STM32U5 still pass
  with that limit. Renode does not model MSPLIM, so showing that the limit holds was
  left to the board.

  On the Pico 2, the board showed it on 2026-10-04, with `StackGuardPico2` loaded on
  probe3 from the Mac over the gateway. With the limit, the core ended in its HardFault
  handler, with CFSR 0x00100000 (STKOF) and HFSR FORCED. The main stack pointer stopped
  at 0x20001600, above the end of the globals at 0x20001210, 513 levels deep. Built
  without the limit, the stack went three levels further, to 0x20000a24. The stack went
  through the globals and into the image's code, which runs from SRAM below them. The
  core was lost at 0x20000fce, with no fault recorded. `Sentinel` read 0xA5A5A5A5 both
  times, under Renode too: `Sentinel` is no witness, the stack pointer is.

  On the STM32U5 of the UNO Q, `StackGuardU5` showed it too, the same evening. With the
  limit, the core ended in the HardFault handler, with CFSR 0x00100000 (STKOF) and HFSR
  FORCED. The main stack pointer was at 0x20001b70, above the end of the globals at
  0x20001878, 759 levels deep. Without the limit, the stack went three levels further,
  to 0x20000f70. `Sentinel` was written over (0xFAFAFAFA, the low byte of level 762).
  The core faulted on an undefined instruction, because the stack's bytes were run as
  code. That fault says nothing of the cause.

  The Cortex-M0+ of the RP2040 has no stack limit: since 2026-10-05, the linker script
  keeps 1 KB between the globals and the stack. A region of the MPU closes that 1 KB to
  any access. On the Pico (probe1), `StackGuardPico` ended in the HardFault handler, 507
  levels of 520 bytes deep. The stack pointer was at 0x20001780, inside the region,
  above the end of the globals at 0x20001258. `Sentinel` was kept. Without the region,
  the stack went five levels further, to 0x20000f84, through the globals and into the
  code. `Sentinel` was written over (0xFFFFFFFF), and the core was still recursing. The
  core does not lock up, contrary to what was expected: HFNMIENA at 0 turns the MPU off
  at the HardFault's priority, and the HardFault's stacking lands in the region.

  A frame of 1 KB or more steps over the region: GCC first put three levels of the test
  in one frame of 1,552 bytes. That frame wrote over `Sentinel` in the
  deadline-monotonic build under Renode. The test now keeps its function from being
  inlined. Renode stops the overflow too, but in a MemManage handler, a fault that
  ARMv6-M does not have. `SoakPico` paints and reads its stack from the end of the
  region.

- **Sleep on the RP2350, measured and gated (2026-10-03 and 04).** These were steps 1
  and 2 of item 5. `SleepPico2` (Examples/pico2) measured WFI, SLEEP and DORMANT on
  2026-10-03, with:

  - no kernel;
  - some 100 µs of work every 100 ms on core 0, core 1 off;
  - the ring oscillator, PLL_USB and the USB, ADC and HSTX clocks stopped;
  - 30 s of each phase, told apart on the PPK2's D0 and D1.

  The PPK2 powered the board at 5 V on VSYS, its regulator included, with the LED off.
  There were three phases of each, in one run:

  | | mean | median, the level between wake-ups |
  |---|---|---|
  | WFI, every clock running | 13.15 mA | 12.6 mA |
  | SLEEP, every clock gated but the tick and TIMER0 | 5.10 mA | 4.2 mA |
  | DORMANT, the crystal and PLL_SYS stopped | 1.29 mA | 0.36 mA |

  SLEEP alone takes 61 % off WFI, and keeps the kernel's time exact: step 2 was worth
  doing. DORMANT's mean is mostly its wake-ups, every 100 ms: the crystal's start of
  6 ms, and PLL_SYS locked again. The start of 6 ms is the crystal's STARTUP delay, 6
  times the millisecond, as the port sets it.

  Two things turned up on the way. First, the always-on timer's alarm did not wake this
  DORMANT: the timer's count runs on LPOSC, but its alarm is compared on the power
  manager's clock, which follows clk_ref, here the stopped crystal. The alarm fired
  while the chip was awake, and never while it slept. The image is woken instead by a
  byte that the UNO Q sends every 100 ms on the probe's UART. The byte's falling edge on
  GP1 is a DORMANT wake-up (`tools/pico2_sleep_load.sh --wake`). A kernel would run
  clk_ref from LPOSC first, as the pico-extras do, or take step 3's external clock.

  The cheaper sleeps a kernel could take were measured the same night, with `make
  DEEP=1`. There were three phases of each, in one run:

  | | mean | median |
  |---|---|---|
  | SLEEP, PLL_SYS running (the first run read 5.10 mA) | 4.47 mA | 4.1 mA |
  | SLEEP, clk_sys on the crystal, PLL_SYS stopped, locked again on waking | 1.99 mA | 1.4 mA |
  | DORMANT, the crystal's start at 1 ms rather than 6 | 1.23 mA | 0.35 mA |

  Stopping PLL_SYS through the sleep takes 55 % more off SLEEP, 85 % off WFI in all,
  with TIMER0 still counting the crystal: that was the idle task to write, as the U5's
  idle task sleeps through its wake-up's margin on the MSIS. The crystal's start is a
  small part of DORMANT's mean: 1.29 to 1.23 mA. The rest of DORMANT's wake-ups was not
  told apart.

  The second thing: TIMER0 ran at half speed. The firmware in the Pico 2's flash leaves
  clk_ref divided by 2, and a debugger's reset keeps that divider. Neither port set the
  divider back. Since then, both ports set it back for clk_ref, clk_sys and, on the
  RP2350, clk_peri.

  Step 2 was written on 2026-10-04: `Escapement_SleepGate.c` on the RP2350, as on the
  RP2040. The idle task is called through `_OSIdleHook`. The idle task:

  - gates every clock but those the image keeps;
  - moves clk_sys onto the crystal and stops PLL_SYS;
  - sleeps until 150 µs before the first alarm of TIMER0 armed, waking on TIMER0's
    alarm 3;
  - locks the PLL again on waking.

  ALARMn cannot be read back: the port keeps what it wrote in `_OSAlarmTime`.
  `IdlePico2` (Examples/pico2) runs a task of some 100 µs every 100 ms, and a timer
  event 40 ms after each. `IdlePico2` was measured on the PPK2 as `SleepPico2` was, 30 s
  of each, in one run:

  | `IdlePico2` | mean | median | instances' jitter, events' offset |
  |---|---|---|---|
  | WFI (`make`) | 13.76 mA | 13.3 mA | 1 µs, 5 µs |
  | SLEEP, PLL_SYS stopped (`make SLEEP_GATE=1`) | 2.46 mA | 1.8 mA | 0 µs, 4 µs |

  The idle task's current fell by 82 %, and the kernel's time was kept: the jitter and
  offsets were read while the idle task ran, over 251 instances. Without the early
  wake-up, the PLL's lock made them 56 and 61 µs.

  Two defects turned up on the way, both fixed in the RP2040's port too:

  - an image loaded after one that gated its clocks slept with the bus gated, as
    SLEEP_EN outlived the debugger's reset: `OSInitializeSystemClocks` now sets SLEEP_EN
    back;
  - core 0, its gates and deep sleep already set, entered SLEEP while waiting for core
    1's bootrom on the inter-core FIFO, whose clock was gated: `OSInitSleepGate`
    launches core 1 first.

- **LPUART1 at 115,200 baud through Stop 2 (2026-10-02).** LPUART1 ran at 57,600 baud
  until then. The rate of 57,600 stays the default, but `SleepU5` and `SoakU5` run at
  115,200 (below). LPUART1's margin on waking was read on 2026-10-02 (`stm32u5.md`,
  "LPUART1 through Stop 2"):

  - With its FIFO on, an overrun comes when a byte is complete and the 8 places are full
    (RM0456, LPUART, "Overrun error"). From the byte that wakes the chip, that is 8
    frames: 1.39 ms at 57,600 baud, 694 µs at 115,200.
  - Interrupts stay masked meanwhile: leaving Stop 2 takes 20 to 60 µs (DS13086, table
    74). Then comes `_OSRaiseSystemClock`: 18 to 29 ticks of LPTIM1 measured over
    454,487 wake-ups, at most 916 µs. Then comes the timer's interrupt, of a higher
    priority. That makes some 1.0 ms: a margin of about 30 % at 57,600 baud, and none at
    115,200.
  - The HSE dominates, and has no maximum: 2 ms typical, "can vary significantly with
    the crystal manufacturer" (DS13086, table 80). On this board at room temperature,
    the HSE has always started in less, but nothing guarantees that elsewhere or in the
    cold.

  `SoakU5` never enters Stop 2, its pulse being due every millisecond, so the overrun of
  2026-10-01 does not come from this margin. The ways weighed that day:

  - Hardware flow control: PG6, the LPUART's RTS and the Linux side's CTS, left to the
    LPUART. The FIFO never overflows, but the first byte is still sampled while HSI16
    starts, so this way stays at 57,600 baud.
  - PG6 held at "stop" in Stop 2, with two frames of silence checked before, and at
    "ready" after the clock is raised. That gives 115,200 baud and some 20 µA, but the
    UART no longer wakes the chip, and Linux waits up to the length of a sleep, 1.83 s
    at most.
  - HSI16 kept on in Stop 2 (HSIKERON). That gives 115,200 baud, and the UART wakes the
    chip, at some 150 µA against 20.5. The FIFO still needs flow control or draining.
  - The LPDMA, autonomous in Stop 2, filling a ring in SRAM4. That way has no limit, and
    is a new receive path.
  - The FIFO drained in the waits of `_OSRaiseSystemClock`. The handler is then called
    with the kernel's clock stopped.
  - A wake-up byte, followed by an acknowledgement from the MCU before the message.

  The way chosen and built on 2026-10-02: **a wake-up byte without acknowledgement**.
  The client sends one byte, waits T, then sends its message. This way holds on three
  conditions:

  1. T is bounded by the code, not only measured: the wait for the HSE is capped at 64
     ticks of LPTIM1, 1.95 ms. Beyond the cap, that wake-up runs on PLL1 from the MSIS,
     as on a board without the HSE: 160.017 MHz, some 100 ppm off. The HSE is tried
     again at the next wake-up. Until then, `NoHSE` gave the HSE up for good after some
     20 ms, as it still does at reset. T is then made of leaving Stop 2, the capped HSE,
     and the maxima of the voltage range, booster and PLL1 lock, to read in DS13086. For
     the client, T is some 5 ms.
  2. The MCU stays awake W after each byte received, `_OSUARTIdle` refusing Stop 2
     meanwhile. Otherwise the MCU sleeps again as soon as the wake-up byte is read. W
     covers T, the jitter of a Linux process and the gaps in a message: some 20 ms.
  3. The wake-up byte can be dropped without doubt. Sampled while HSI16 starts, the
     wake-up byte's value is anything. Received awake, the wake-up byte looks like data.
     And "the first byte after a silence" does not tell the wake-up byte apart, since
     the message's first byte comes T after it. A framed protocol does tell it apart:
     COBS with a CRC. The client sends 0x00, waits T, then sends 0x00, the frame and
     0x00. Whatever the wake-up byte became ends in an empty or invalid frame, dropped
     as noise.

  This way keeps 115,200 baud, 20 µA in Stop 2, and the UART waking the chip in some
  5 ms. This way relies on no flow control. The work went in this order:

  - The cap on the HSE came first. The cap also keeps one slow start from leaving the
    chip on the MSIS for good, and is testable under Renode. The cap was done on
    2026-10-02 (`stm32u5.md`, "A bound on the HSE's start"), and seen on the board the
    same day.
  - Then the window W, done under Renode on 2026-10-02 (`stm32u5.md`, "The window after
    a byte").
  - Then the link of `SleepU5` and `tools/unoq_sleep.py` framed, at 115,200 baud, done
    under Renode on 2026-10-02 (`stm32u5.md`, "The wake-up byte").

  The window and the framed link were both seen on the board the same day, every byte
  received at 115,200 through Stop 2. `SoakU5`, which never enters Stop 2, moved to
  115,200 too on 2026-10-02, its link raw as before. Awake, `SoakU5` ran without an
  overrun up to 921,600 baud the same day (`stm32u5.md`, "Faster, awake"). A rate above
  115,200 is open to a link that needs it.

- **The order between the cores, as far as it can be verified (closed 2026-09-30).** The
  queue between the cores (`Escapement_CoreQueue.c`) had a DMB between any two of its
  accesses to different words, fifteen in all. A model of weakly ordered cores
  (`test/model/fifo_mp.py`, 2026-09-26) kept six of them (a6f8b6e, 2026-09-27). On
  2026-09-29, the model stopped assuming that a store is never performed before an SC
  ahead of it. Armv8-M does not promise that (DDI0553B.y, B7.2.3): two more barriers
  were needed, after E15 and D15, and the barrier before a dequeue returns was removed.
  The queue has seven. Each is shown to be needed, and the seven are shown to be enough
  at the full windows (`fifo_mp.py --wide`, some 40 minutes; the CI explores a part).

  The 3-slot buffer holds under the same model (`threeslot.py`): after its SC, each core
  reads Reading again. What the core stores next takes its slot from that read. Since
  2026-09-30, the CI holds the queue's compiled code to the same seven, as it did the
  slot buffers' code. Each barrier's removal is caught (`tools/check_order.py`,
  `tools/check_order_mutants.sh`).

  On the Pico 2, the queue ran with each core both producer and consumer
  (`FIFOCoresPico2`, four runs on 2026-09-28). Every record was taken once, whole and in
  order. The checks of each commit run `FIFOCoresPico2`. No instrument can show more:
  the litmus tests found no reordering between the RP2350's cores in 69.4 million rounds
  each (`architecture.md`), and Renode's cores keep program order. The barriers stay
  because the architecture allows what the chip did not show. The models are what show
  that each barrier is needed.

- **Response times against their analysis, on the Pico (2026-09-27, 42db832).** The
  bound of ZottaOS's manual (eq. 2.3) held for every response seen under DM and EDF. The
  kernel's costs in the bound were taken from the trace: 7 to 16 µs from an alarm to the
  task it releases. The responses were 58, 140 and 526 µs under DM, and 58, 141 and 527
  under EDF. The bounds were 123, 220 and 620 µs. The last figures, 526, 527 and 620 µs,
  were for the 60 ms task's longest instances, traced four minutes after start. A figure
  sets the schedule computed from the task set beside the trace. The schedule and the
  trace agree within 2 µs (`rp2040.md`, "Response times against their analysis";
  `tools/response_times.py`, `tools/schedule_figure.py`).

- **The STM32U5 port, under Renode (2026-09-25).** `Escapement/CORTEX-Mx/STM32U5` runs
  the hard and the soft kernel under both algorithms. The port has its examples with the
  endurance test. The port also has `SleepWrapU5` and `Stop2EventWrapU5`, scaled to
  cross the 2^30 wrap under Renode. The port's Renode platform is our own
  (`escapement_u5.repl`). The suite passes under each of the four builds, in the CI
  (`stm32u5.md`).

- **The STM32U5 on the board (2026-09-26).** It ran on the Arduino UNO Q, from SRAM. On
  the first day, the clock set-up ran, and `SoakU5` ran 22 s without error. The clock
  has come from the board's 16 MHz crystal since 2026-09-26, within some 25 ppm of NTP
  (`stm32u5.md`). A board check of each commit has run on the UNO Q's own Linux since
  2026-09-26 (`tools/unoq_check.sh`, status `board/u5`). Since 2026-09-27, the check
  runs the idle task in Stop 2 for a minute (`SleepU5`). Since 2026-10-02, the check
  runs a minute more without the HSE (`SleepNoHSEU5`). Then the check runs the endurance
  test for two minutes, and checks the clock to within 300 ppm over five minutes. The
  long endurance run then goes on with the commit's image.

  - Step 1 of the Stop 2 plan, the LPTIM1 driver on the LSE (`Escapement_LPTimer.c`) and
    its example `TestLPTimerU5`, was done on 2026-09-27. On the board, the LSE ran 15
    ppm slow against the HSE over 30 s, with no compare missed. Under Renode, the model
    STM32L0_LpTimer is used.
  - Step 2, the idle task in Stop 2 (`Escapement_Stop2.c`, example `SleepU5`), was done
    the same day. On the board, there were 388 entries in 43 s. Every start came one
    period after the last, to the microsecond. The longest wake-up took 885 µs. TIM2 ran
    2.1 ppm ahead of LPTIM1 (`stm32u5.md`). Since that day, TIM5 is carried through Stop
    2, and LPUART1 receives through Stop 2 (item 4).

- **The kernel runs, and is run in CI.** The Makefiles were repaired. Every example is
  built on each push to `main`, and executed under Renode as a regression test
  (`emulation.md`, `emulation/renode/RP2040.md`):

  - the STM32F4 on Renode's platform, with two fixes to its timer model, until the
    STM32F4's removal on 2026-09-26;
  - the RP2040 on the models of matgla/Renode_RP2040 with a fixed timer, since
    2026-09-21;
  - the RP2350, the STM32U5 and the STM32U3 on platforms of our own.
- **Every kernel and algorithm.** The algorithms are EDF and deadline-monotonic. The
  examples claimed EDF, and none ran it until the host test showed it. The hard and the
  soft kernel run on every target. The power-aware kernel runs on the RP2040, the
  STM32U3 and the host, under its four policies (`architecture.md`, `method.md`).
- **The scheduler on the host.** Every kernel runs under AddressSanitizer, crossing the
  2^30 wrap three times. The host test also covers what no example runs
  (`test/host/README.md`):

  - event-driven tasks;
  - the queue;
  - the slot buffers;
  - tasks that take time.
- **Every interleaving of the lock-free mechanisms**, in exhaustive models. The models
  found six defects, all fixed. Two of the defects were in the queue between the cores
  (`method.md`).
- **The RP2040 port on the board**:

  - all three kernels;
  - the DVFS driver on the silicon;
  - the timer events;
  - the cost of a scheduling round;
  - the periods on a frequency counter;
  - the regulator's response;
  - the 4-slot buffer between the cores.

  All of it was watched through a trace rather than a halted core (`rp2040.md`).
- **Checks on the board on every change of `main`**, on the images the CI builds. The
  bench pulls the images rather than being pushed to a self-hosted runner. Since
  2026-09-26, the bench is an Arduino UNO Q. The UNO Q checks (`tools/board_ci.md`):

  - the Pico (status `board/pico`);
  - the UNO Q's own STM32U5 (status `board/u5`);
  - since 2026-09-28, the Pico 2 (status `board/pico2`);
  - since 2026-10-10, a NUCLEO-U385RG-Q (status `board/u3`).
- **The RP2350 port (from 2026-09-24).** The generic layer was ported to ARMv8-M. Both
  cores run under Renode, with `ACTLR.EXTEXCLALL` set and memory barriers between the
  cores (`architecture.md`). The CI checks the barriers' compiled order against the
  models (`tools/check_order.py`). The 3-slot buffer runs across the cores under Renode,
  with the RP2350's exclusive monitor emulated in place of Renode's (`emulation.md`). A
  FIFO queue between the cores adapts Figure 3 of Evéquoz's paper to the RP2350's LL/SC
  (`Escapement_CoreQueue.c`, `test/model/fifo_mp.py`).
- **`-O2` (2026-09-20)**, once the barrier that makes a pended exception take effect was
  added (`method.md`). A round takes 3.2 µs instead of 7.0.
- **The queue sentinels made whole task control blocks (2026-09-22).** Two defects came
  from reading a task field through the idle task, past a block allocated to the few
  fields the idle task used. The head and the tail are now whole TCBs in `.bss`, for
  about sixty bytes of RAM per kernel. GCC's `-fanalyzer` was tried first. `-fanalyzer`
  reported nothing on the code before or after the change, because the blocks came from
  `OSMalloc` and were reached through casts.
- **A defined start for the STM32 timer (2026-09-20).** `_OSStartTimer` clears the
  counter. Started under Renode at 0x3FFFF000, the kernel produced no output at all.
  Since the fix, the kernel produces the 164 pulses in 80 ms of a normal start. The U5
  port's timer does the same.
- **A user guide**, `api.md`, written from the headers. Where the headers and the code
  disagree, the guide was checked against the code. For instance, on Cortex-M the kernel
  does not mask the source of an interrupt, as the headers say of the original port.
- **Reported upstream (2026-10-02): the two defects of Renode's STM32 timer**, as
  renode/renode#1023, with the reproducer of `emulation.md`. Reporting them had been
  dropped on 2026-09-24, and was taken up again once the defects were found still in
  Renode's `master`. The fixed copy lives in `emulation/renode`, where the CI loads it,
  now for the U5 and U3 platforms, so nothing waits on the issue. The older STM32 port
  was kept at the time because, until the RP2350 port, that port was the only one to run
  `LDREX`, `STREX` and `CLREX`.

## The MSP430 port was removed

Escapement began life on the TI MSP430. The port was removed on 2026-09-20 with its
three examples (8276933): 19,406 lines across 58 files. The port had not been built once
since the takeover. The original IAR and Code Composer projects are not in the
repository. Neither is the configurator that produced the port's per-derivative headers.
No test could reach the port.

What was lost is the FRAM of the MSP430FRxx parts. FRAM is non-volatile,
byte-addressable and nearly free to write. FRAM still has no equivalent for intermittent
computing under energy harvesting. FRAM was the one reason to keep the port. TI adds no
new MSP430 families. TI steers new designs towards MSPM0, a Cortex-M0+ that the generic
layer already covers. The history keeps it all, and so does the archived
`beber007/zottaos`.
