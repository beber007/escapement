# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The core cycles from one instruction to another on the NUCLEO-U385, by two hardware
# breakpoints and the DWT's cycle counter, which does not count while the core is
# halted.
# Each A followed by B prints "PAIR <cycles>"; an A met again restarts the pair. A halt
# and resume adds some cycles of its own: measure a pair of instructions of known cost
# first, such as two that follow each other (11 for a 1-cycle movs, 2026-12-03). The
# timers are frozen while the core is halted, as in tools/nucleo_load.sh. On the UNO Q,
# after tools/bench_status.sh, holding the board's lock that tools/endurance.sh and
# tools/board_ci.sh take, with its long run stopped:
#
#   lock=~/escapement-rp2040/board-ci/lock-u3
#   mkdir "$lock" && echo $$ > "$lock/pid"     # then stop here if mkdir failed
#   systemctl --user stop escapement-soak-u3
#   ~/opt/openocd-upstream/bin/openocd -f interface/stlink-dap.cfg \
#       -c "transport select dapdirect_swd; adapter serial <serial>; \
#           gdb_port disabled; telnet_port disabled; tcl_port disabled" \
#       -f target/stm32u3x.cfg \
#       -c "reset_config srst_only srst_nogate connect_assert_srst; \
#           set ELF SoakU3.elf; set A 0x...; set B 0x...; set N 400" \
#       -f tools/u3_cycles.tcl
#   systemctl --user start escapement-soak-u3
#   rm -rf "$lock"
#
# #106 built SoakU3 with KERNEL=PA POWER=DM_SLACK (in SRAM) and took A at the call to
# _OSGetActualTime in DMSlackCalculateSlack, B at the one GetTaskTime makes after
# DMSlackUpdateSlack in OSEndTask (0x20001046 and 0x200014fa, as on 5dbe0a4). The pair
# measures the time between the two reads of the clock. The calibration, at 0x20001064
# and 0x20001066, ended after 24 pairs, the measurement after 13, each on an error of
# the debug port ("DCRDR transfer ready"). The cause was not found. A suspect is
# SoakU3's independent watchdog, which this script does not freeze: it restarts the
# board 3 s after the heartbeat stops (SoakU3.c), and the halts slow the kernel's clock,
# not the watchdog's. The board's long run started again afterwards without an error.
#
# The registers (Armv8-M Architecture Reference Manual): DEMCR.TRCENA (0xE000EDFC, bit
# 24) turns the DWT on, DWT_CTRL.CYCCNTENA (0xE0001000, bit 0) its cycle counter
# DWT_CYCCNT (0xE0001004), which does not count while the core is halted;
# ICSR.VECTACTIVE (0xE000ED04, bits 0 to 8).
proc pc {} { regexp {0x[0-9a-fA-F]+} [reg pc] v; return [format 0x%08x $v] }
proc cyc {} { return [mrw 0xE0001004] }
init
reset halt
# As in tools/nucleo_load.sh: a reset that did not reach the core leaves it in an
# exception (JP2 not fitted).
if {[mrw 0xE000ED04] & 0x1FF} {
  error "Error: the core is in an exception after the reset, which did not reach it"
}
mww 0xE0044008 0x7
load_image $ELF
mww 0xE000EDFC [expr {[mrw 0xE000EDFC] | 0x01000000}]
mww 0xE0001004 0
mww 0xE0001000 [expr {[mrw 0xE0001000] | 1}]
bp $A 2 hw
bp $B 2 hw
resume 0x20000000
set a -1
# An error of the debug port ends the loop, not the script: the breakpoints still come
# off and the board is reset.
if {[catch {
  for {set i 0} {$i < $N} {incr i} {
    if {[catch {wait_halt 10000}]} { echo "TIMEOUT"; break }
    set p [pc]; set c [cyc]
    if {$p == [format 0x%08x $A]} {
      set a $c
    } elseif {$p != [format 0x%08x $B]} {
      echo "OTHER $p"; set a -1
    } elseif {$a < 0} {
      echo "B WITHOUT A"
    } else {
      # DWT_CYCCNT is 32 bits wide, and may pass 0 between A and B
      echo "PAIR [expr {($c - $a) & 0xFFFFFFFF}]"; set a -1
    }
    resume
  }
} err]} { echo "STOPPED: $err" }
catch {halt}
catch {rbp all}
catch {reset run}
echo ESCAPEMENT-DONE
shutdown
