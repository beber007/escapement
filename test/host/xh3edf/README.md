# Scripts of CSR accesses for Xh3edf

Each `.txt` file here drives Xh3edf, the scheduling unit of escapement-core's Hazard3,
through the accesses a kernel makes, and says what the unit must answer.
`test_xh3edf script FILE...` replays them on the host's model (`../xh3edf_model.c`);
`make -C test/host run` replays them all.

They are written to be replayed on the unit itself, `hazard3/hdl/hazard3_edf.v` of
escapement-core, as its `tools/xh3edf_replay.sh DIR` does under Icarus Verilog, on its
branch `integration` (`../README.md`). A script that passes on both ties the model to
the unit.

## The format

One step a line. `#` starts a comment, to the end of the line. Numbers are decimal, or
hexadecimal after `0x`, and hold in 32 bits. A script starts from the unit's reset.

| Line | Step |
|---|---|
| `w REGISTER value` | `csrw`: the value is written to the register |
| `r REGISTER value` | `csrr`: the register is read, and must give the value |
| `t n` | n ticks of the time pass |
| `i line overrun` | the unit's outputs: `line` is the scheduler's line raised, the depth of its stack, or `-1` for none; `overrun` is 1 when it raises the timer interrupt, else 0 |

The registers a script takes are: `EDFCTRL`, `EDFTIME`, `EDFSEL`, `EDFARR`,
`EDFPER`, `EDFDL`, `EDFABS`, `EDFCFG`, `EDFOVR`, `EDFNEXT`, `EDFDONE`, `EDFREL`,
`EDFLEAD` and `EDFSTART`. A read of `EDFNEXT` claims, as on the core: `r EDFNEXT 2`
says that slot 2 is claimed, `r EDFNEXT 0x80000000` that no slot preempts. A line that
is none of these stops the replay: no step is passed over.

There is no step for the budgets, whose cycles the model counts only as a test tells it
to, nor for what the model leaves out: `EDFPHASE`, the register windows, the debugger's
halt.

## What a script means in cycles

The model works by ticks, the unit by cycles. A script states the model's order within
a tick (`../xh3edf_model.c`, at its head): the unit's own releases first, then the
steps in the order of their lines. A bench that replays a script must give the unit
the cycles to do the same:

- After each `w`, each `r` and each tick, the unit is left to settle before the next
  step, the time held meanwhile, as the unit's `halted` input holds it. Settling takes
  a cycle for the selection, which is registered; a cycle for each release that waited
  for a deadline, one slot a cycle; and a cycle for each arrival of a periodic slot
  that the time has reached, that of the time itself included. `overrun.txt` writes the
  time 60 to a slot of period 10 whose arrival is 30: 30, 40, 50 and 60, four cycles.
- The scripts write 0 to `EDFCTRL[31:16]`, the cycles of a tick less one. A bench may
  choose another length of tick: the scripts write `EDFCTRL` and never read it.
- `i` reads the unit's `irq_req`, one bit a level, and `irq_overrun`.

A script cannot say what happens within those cycles: a write made in the first cycles
of a tick, before the releases that waited are all made, or a claim made in the cycle
after a release. `tools/check_edf.py` of escapement-core checks that on the unit.

## The scripts

| Script | What it states |
|---|---|
| `slots.txt` | the unit out of reset; the last slot keeps what is written, the one past it reads 0 |
| `periodic.txt` | two periodic slots: arrivals, deadlines, the earliest first, an overrun |
| `ties.txt` | equal deadlines: the lowest slot, and `EDFCTRL` bit 1 |
| `overrun.txt` | `EDFOVR`: the release skipped, the deadline kept, write 1 to clear |
| `server.txt` | event-driven slots: the server's deadlines, a release that waits, one kept, one lost |
| `order.txt` | releases written in one tick, and waiting releases against them |
| `lead.txt` | `EDFLEAD` and `EDFSTART`; `EDFCFG` cleared on an instance released |
| `wrap.txt` | the time across its 32 bits |
| `early.txt` | `EDFREL` written with the unit disabled, the time stopped at 0: released at once |
| `early-cfg.txt` | the same, then `EDFCFG` written 0 before the enable: the instance stays |
| `dm.txt` | `EDFCTRL` bit 3, deadline-monotonic priorities: the order, equal deadlines, no server |

The values of the first eight were worked out by hand from `hazard3_edf.v` at
escapement-core's commit c187de2, not printed by the model. `early.txt` and
`early-cfg.txt` came with the kernel's event-driven tasks, whose start lets the
application signal an event before the unit's time runs (`../test_xh3kernel.c`, mode
`signals`). `dm.txt` was worked out from the unit at 6cfb149, and is for a unit built
with `EDF_DM` 1. `tools/xh3edf_replay.sh` replays the scripts named `dm*` on such a unit
alone, the others on one built with it and on one without: on 2026-12-31 the eleven
agreed.
