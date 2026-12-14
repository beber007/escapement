# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# Checks, from write hooks on the bus, what the DVFS driver of the RP2350 does, and counts
# it: the core voltage written is always 1.10 V, and clk_sys takes both operating points
# of the PLL. escapement_pico2.robot installs the hooks; the results go to scratch
# registers of the POWMAN model declared in escapement_pico2.repl, where the test reads
# them back.
#
# A hook does not compare the new value with the register: under Renode 1.17 on home, the
# register read in the hook held the value being written in some runs and not in others
# (2026-12-14), which made DRA's test fail or pass with the host's load. It compares with
# the last value it saw itself, and counts from the first time clk_sys is on the PLL,
# so that OSInitializeSystemClocks' move from the reference is never a switch, nor its
# 150 MHz a point the kernel took.

POWMAN_VREG = 0x4010000C
CLK_SYS_CTRL = 0x4001003C
PLL_FBDIV = 0x40050008
PLL_PRIM = 0x4005000C

SWITCHES = 0x40100100      # writes of CLK_SYS_CTRL that changed its source
OTHER_VOLTAGES = 0x40100104   # writes of VREG with another VSEL than 1.10 V
SPEEDS_SEEN = 0x40100108   # bit 1: 75 MHz, bit 2: 150 MHz, from the PLL
LAST_CTRL = 0x4010010C     # the last value written to CLK_SYS_CTRL, bit 31 once on the PLL

VSEL_1_10V = 11
SPEED_BITS = {75: 2, 150: 4}


def sys_mhz(bus, ctrl):
    """Frequency of clk_sys in MHz, or None when it is taken from neither the reference
    nor the system PLL. The reference counts as 12 MHz, the crystal."""
    if ctrl & 1 == 0:
        return 12
    if (ctrl >> 5) & 7 != 0:
        return None
    prim = bus.ReadDoubleWord(PLL_PRIM)
    postdiv = ((prim >> 16) & 7) * ((prim >> 12) & 7)
    if postdiv == 0:
        return None
    return 12 * bus.ReadDoubleWord(PLL_FBDIV) // postdiv


def increment(bus, address):
    bus.WriteDoubleWord(address, bus.ReadDoubleWord(address) + 1)


def on_vreg(bus, value):
    if (value >> 4) & 0x1F != VSEL_1_10V:
        increment(bus, OTHER_VOLTAGES)


def on_clk_sys_ctrl(bus, value):
    last = bus.ReadDoubleWord(LAST_CTRL)
    if last & 0x80000000 and (value ^ last) & 1:
        increment(bus, SWITCHES)
    bus.WriteDoubleWord(LAST_CTRL, (value & 0x7FFFFFFF) | (last & 0x80000000) |
                        (0x80000000 if value & 1 else 0))
    mhz = sys_mhz(bus, value)
    if last & 0x80000000 and mhz in SPEED_BITS:
        bus.WriteDoubleWord(SPEEDS_SEEN, bus.ReadDoubleWord(SPEEDS_SEEN) | SPEED_BITS[mhz])
