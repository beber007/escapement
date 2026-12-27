# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The NUCLEO-U385RG-Q (STM32U385, Cortex-M33): the examples of the STM32U5 port,
# transposed, run from SRAM (STM32U3_SRAM.ld) and loaded by the debugger of the board's
# ST-LINK, which leaves its flash as it was. Built for a Cortex-M33 without its
# floating-point unit, so that the compiler can never use it: the generic layer saves the
# context of a Cortex-M33 as that of a Cortex-M4 without one (Escapement_CortexMx_a.S).
# Written before the board came, and run under Renode (emulation/renode/escapement_u3.robot)
# and on the board (docs/stm32u3.md).

# Bare-metal ARM toolchain. Overridable:
#   make CROSS_COMPILE=/path/to/arm-none-eabi-
CROSS_COMPILE ?= arm-none-eabi-
CC = $(CROSS_COMPILE)gcc
OBJCOPY = $(CROSS_COMPILE)objcopy

CPU = cortex-m33+nofp
LINKERFILE = ../../STM32U3_SRAM.ld
B = build
# make FLASH=1 links the same examples into the flash, in build-flash/ (STM32U3_FLASH.ld), as
# Sleep*Flash.elf already is.
ifdef FLASH
   LINKERFILE = ../../STM32U3_FLASH.ld
   B = build-flash
endif

INCLUDE_ESCAPEMENT = -I. -I../../ -I../../../ -I../../../../

# -fno-strict-aliasing: the kernel reads and writes the same blocks as TCB, ETCB and the
# port's MinimalTCB, as the RP2040 Makefile says (docs/method.md).
CFLAGS = -mcpu=$(CPU) -mthumb -mfloat-abi=soft -Wall -c -g -fdata-sections \
         -ffunction-sections -ffreestanding -Werror=comment -O2 -fno-strict-aliasing -MMD -MP
AFLAGS = -mcpu=$(CPU) -mthumb -mfloat-abi=soft -Wall -c -g -MMD -MP
LDFLAGS = -mcpu=$(CPU) -mthumb -mfloat-abi=soft -Wl,--gc-sections -nostdlib

# Build variants, which the CI also runs:
#   make SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING    the other scheduling algorithm
#   make KERNEL=SOFT                                the soft real-time kernel
#   make KERNEL=PA                                  the power-aware kernel, DVFS between
#                                                   48 and 96 MHz (Escapement_Processor.h)
# Also: make TRACE=1, a trace of the scheduling in RAM (not built by the CI), and
# make PHASES=30, SleepU3 alternating 30 s in Stop 2 and 30 s in Sleep (SleepU3.c).
ifdef SCHEDULER
   CFLAGS += -DSCHEDULER_REAL_TIME_MODE=$(SCHEDULER)
   AFLAGS += -DSCHEDULER_REAL_TIME_MODE=$(SCHEDULER)
endif
ifeq ($(KERNEL),SOFT)
   CFLAGS += -DESCAPEMENT_VERSION_SOFT
   AFLAGS += -DESCAPEMENT_VERSION_SOFT
endif
ifeq ($(KERNEL),PA)
   CFLAGS += -DESCAPEMENT_VERSION_HARD_PA
   AFLAGS += -DESCAPEMENT_VERSION_HARD_PA
   ifdef MHZ
      $(error the power-aware kernel starts at 96 MHz and chooses its own speeds: no MHZ=)
   endif
endif
# make KERNEL=PA POWER=DRA picks another power-management policy than OTE: DRA or DR_OTE,
# which impose EDF*, or DM_SLACK, which imposes deadline-monotonic scheduling; another
# SCHEDULER is refused with them (Options.mk, #96).
ifdef POWER
   CFLAGS += -DPOWER_MANAGEMENT=$(POWER)
endif
# make KERNEL=PA SLEEP_SPEED=0 lets the idle task's WFI run at 48 MHz rather than 96, in
# images without Stop 2: with it installed, the idle task sleeps, in Stop 2 or in Sleep,
# at the point the last task left (Escapement_Stop2.c).
ifdef SLEEP_SPEED
   ifneq ($(KERNEL),PA)
      $(error SLEEP_SPEED=$(SLEEP_SPEED) is not an option of $(if $(KERNEL),KERNEL=$(KERNEL),the \
              hard kernel): give KERNEL=PA)
   endif
   # A point the port does not have was taken, and the idle task slept at whatever point
   # the last task left.
   ifneq ($(words $(SLEEP_SPEED))$(filter-out 0 1,$(SLEEP_SPEED)),1)
      $(error SLEEP_SPEED=$(SLEEP_SPEED) is not an operating point of this port: give 0 or 1 (48, 96 MHz))
   endif
   CFLAGS += -DOS_SLEEP_SPEED=$(SLEEP_SPEED)
endif
ifdef TRACE
   CFLAGS += -DESCAPEMENT_TRACE
endif
# make WCET=1 measures what each task's instances hold the processor, which a debugger
# reads from _OSTaskTimes (EscapementHard.h, "EXECUTION TIMES"): hard and soft kernels only.
ifdef WCET
   CFLAGS += -DESCAPEMENT_MEASURE_WCET
   AFLAGS += -DESCAPEMENT_MEASURE_WCET
endif
ifdef PHASES
   CFLAGS += -DSLEEP_PHASES=$(PHASES)
endif
# make PHASES=30 WAKE=2200: the second phase in Stop 2 too, woken 2,200 us before each
# event rather than OS_STOP2_WAKE_US (SleepU3.c).
ifdef WAKE
   CFLAGS += -DSLEEP_WAKE_B=$(strip $(WAKE))u
endif
# make DVFS_PHASE_S=n: DVFSU3Flash n seconds at each point rather than 20 (DVFSU3.c).
ifdef DVFS_PHASE_S
   CFLAGS += -DDVFS_PHASE_S=$(strip $(DVFS_PHASE_S))u
endif
# make PHASES=30 RUN=80000: the second phase computes for 80,000 us of each instance, the
# current of the core running (SleepU3.c).
ifdef RUN
   CFLAGS += -DSLEEP_RUN_B=$(strip $(RUN))u
endif
# make FAST=1: the MSI's PLL mode kept through Stop 2 (MSIPLL0FAST), the chip waking
# locked, at the cost of the MSI's current in Stop 2 (Escapement_Processor.c).
ifdef FAST
   CFLAGS += -DOS_MSIPLL_FAST
endif
# make MHZ=48: the system clock at 48 MHz rather than 96; 24 and 12 too, each in the
# lowest voltage range that runs it (Escapement_Processor.c).
ifdef MHZ
   CFLAGS += -DOS_SYSTEM_CLOCK_HZ=$(MHZ)000000u
endif

# The options taken here; any other is refused (CORTEX-Mx/Options.mk, #86).
OPTIONS = DVFS_PHASE_S FAST FLASH KERNEL MHZ PHASES POWER RUN SCHEDULER SLEEP_SPEED \
          TRACE WAKE WCET
KERNELS = SOFT PA
SWITCHES =
include ../../../Options.mk
$(call NEEDS,RUN,$(PHASES),give PHASES too)
$(call NEEDS,WAKE,$(PHASES),give PHASES too)
$(call NEEDS,DVFS_PHASE_S,$(if $(filter PA,$(KERNEL)),,1),give no KERNEL=PA$(comma) \
        which has no DVFSU3Flash)

# Every rule writes into build/ without ever creating it.
$(shell mkdir -p $(B))

# The flags of the last build, in $(B)/flags: under other flags (make, then make
# KERNEL=PA in the same directory), the objects are removed and made again rather than
# linked as they were, which the dependencies of -MMD do not see; removed, not dated, since
# make 3.81, macOS's, dates to the second. The linker script is among them: no other
# flag changes with FLASH=1, and make FLASH=1 after make in one B= kept the SRAM's
# images (#243).
# The compiler's name is there too, and a checksum of the port's linker scripts: nothing
# depends on either, and an image of another compiler, or linked before a script was
# edited, was kept (#249).
FLAGS := $(CC) $(CFLAGS) $(AFLAGS) $(LDFLAGS) $(LINKERFILE) \
         $(shell cksum $(sort $(LINKERFILE) $(wildcard ../../*.ld)))
# Not under make -n, which only prints: tools/check_order_mutants.sh asks it for the
# commands of other kernels, which would remove the images of this one.
ifeq (,$(DRY_RUN))
ifneq ($(FLAGS),$(shell cat $(B)/flags 2>/dev/null))
   $(shell rm -f $(B)/*.o $(B)/*.d $(B)/*.elf $(B)/*.bin; \
           echo '$(subst ','\'',$(FLAGS))' > $(B)/flags)
endif
endif

EXAMPLES = TaskLEDU3 UARTEchoU3 TestTimerEventU3 TaskWrapU3 IPCU3 SoakU3 StackGuardU3 \
           TestLPTimerU3 SleepU3 SleepFastU3 SleepWrapU3 Stop2EventWrapU3 \
           Stop2MarginU3 SoakStop2U3 ClockU3 SleepU3Flash DVFSU3Flash DVFSU3Short

# The soft kernel adds SoakFirmU3, SoakU3 with an (m,k)-firm task whose optional instances
# the kernel drops under load (SoakU3.c).
ifeq ($(KERNEL),SOFT)
   EXAMPLES += SoakFirmU3
endif
# The power-aware kernel: the examples with tasks, and BenchDVFSU3, which times its changes
# of speed and checks the kernel's clock across them (BenchDVFSU3.c); without the images
# that set a clock of their own (ClockU3, DVFSU3*) or another build of the MSI (SleepFastU3).
ifeq ($(KERNEL),PA)
   EXAMPLES = TaskLEDU3 UARTEchoU3 TestTimerEventU3 TaskWrapU3 IPCU3 SoakU3 StackGuardU3 \
              TestLPTimerU3 SleepU3 SleepWrapU3 Stop2EventWrapU3 Stop2MarginU3 \
              SoakStop2U3 BenchDVFSU3 BenchDVFSU3Short
endif

all: $(EXAMPLES:%=$(B)/%.elf)

clean:
	rm -f $(B)/*.o $(B)/*.elf $(B)/*.bin $(B)/*.d

bin: all $(EXAMPLES:%=$(B)/%.bin)

$(B)/%.bin : $(B)/%.elf
	$(OBJCOPY) -O binary $< $@

COMMON = $(B)/Escapement_CortexMx.o \
          $(B)/Escapement_Port.o \
          $(B)/Escapement_CortexMx_a.o \
          $(B)/Escapement_Atomic.o \
          $(B)/Escapement_Interrupts.o \
          $(B)/Escapement_Timer.o \
          $(B)/Escapement_Processor.o \
          $(B)/EscapementHard.o \
          $(B)/EscapementSoft.o \
          $(B)/EscapementHardPA.o \
          $(B)/Escapement_RamEntry.o
# Without the entry code of an image in SRAM, under make FLASH=1.
ifdef FLASH
   COMMON := $(filter-out $(B)/Escapement_RamEntry.o,$(COMMON))
endif

$(B)/Escapement_CortexMx.o : ../../../Escapement_CortexMx.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Port.o : ../../../../Escapement_Port.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_CortexMx_a.o : ../../../Escapement_CortexMx_a.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Atomic.o : ../../../Escapement_Atomic.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_RamEntry.o : ../../Escapement_RamEntry.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_%.o : ../../Escapement_%.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/EscapementHard.o : ../../../../EscapementHard.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/EscapementSoft.o : ../../../../EscapementSoft.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/EscapementHardPA.o : ../../../../EscapementHardPA.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/%U3.o : %U3.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<

$(B)/TaskLEDU3.elf : $(COMMON) $(B)/TaskLEDU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/StackGuardU3.elf : $(COMMON) $(B)/StackGuardU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/UARTEchoU3.elf : $(COMMON) $(B)/Escapement_UART.o $(B)/UARTEchoU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/TestTimerEventU3.elf : $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/TestTimerEventU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/TaskWrapU3.elf : $(COMMON) $(B)/TaskWrapU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/IPCU3.elf : $(COMMON) $(B)/IPCU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/SoakU3.elf : $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/Escapement_UART.o \
                   $(B)/SoakU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# SoakU3 with the idle task of Stop 2 installed, which its load never lets enter Stop 2
# (SoakU3.c).
$(B)/SoakStop2U3.o : SoakU3.c
	$(CC) $(CFLAGS) -DSOAK_STOP2 $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SoakStop2U3.elf : $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/Escapement_UART.o \
                        $(B)/Escapement_LPTimer.o $(B)/Escapement_Stop2.o $(B)/SoakStop2U3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/SoakFirmU3.o : SoakU3.c
	$(CC) $(CFLAGS) -DSOAK_FIRM $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SoakFirmU3.elf : $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/Escapement_UART.o \
                       $(B)/SoakFirmU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/TestLPTimerU3.elf : $(COMMON) $(B)/Escapement_LPTimer.o $(B)/TestLPTimerU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/BenchDVFSU3.elf : $(COMMON) $(B)/Escapement_LPTimer.o $(B)/Escapement_UART.o \
                        $(B)/BenchDVFSU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# The same, windows of 2 ms of LPTIM1 and 100 changes timed, for escapement_u3.robot.
$(B)/BenchDVFSU3Short.o : BenchDVFSU3.c
	$(CC) $(CFLAGS) -DBENCH_WINDOW_TICKS=66u -DBENCH_REPS=100u $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/BenchDVFSU3Short.elf : $(COMMON) $(B)/Escapement_LPTimer.o $(B)/Escapement_UART.o \
                             $(B)/BenchDVFSU3Short.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# LPUART1 at 115,200 baud: SleepU3's link wakes the chip with a byte before each frame
# (SleepU3.c); an image that does without that byte keeps 57,600 (Escapement_UART.c).
$(B)/Escapement_UARTLink.o : ../../Escapement_UART.c
	$(CC) $(CFLAGS) -DOS_LPUART1_BAUD_RATE=115200u $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SleepU3.elf : $(COMMON) $(B)/Escapement_LPTimer.o $(B)/Escapement_Stop2.o \
                    $(B)/Escapement_UARTLink.o $(B)/Escapement_TimerEvent.o $(B)/SleepU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# SleepU3 run from the flash (STM32U3_FLASH.ld), for the current measured after a power
# cycle with no debugger since: the same objects, linked at 0x08000000 without the entry
# code of an image in SRAM. Written with OpenOCD's "program ... verify reset".
$(B)/SleepU3Flash.elf : $(filter-out $(B)/Escapement_RamEntry.o,$(COMMON)) \
                         $(B)/Escapement_LPTimer.o $(B)/Escapement_Stop2.o \
                         $(B)/Escapement_UARTLink.o $(B)/Escapement_TimerEvent.o \
                         $(B)/SleepU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T../../STM32U3_FLASH.ld -lgcc
# The operating points for the PPK2, before a DVFS driver (DVFSU3.c): no kernel, the
# port's clock set-up at 12 MHz in range 2 whatever MHZ says, linked into the flash for
# the power cycle the measurement needs, as SleepU3Flash.
$(B)/Escapement_Processor12.o : ../../Escapement_Processor.c
	$(CC) $(filter-out -DOS_SYSTEM_CLOCK_HZ=%,$(CFLAGS)) -DOS_SYSTEM_CLOCK_HZ=12000000u \
	      $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/DVFSU3Flash.elf : $(filter-out $(B)/Escapement_RamEntry.o $(B)/Escapement_Processor.o,$(COMMON)) \
                        $(B)/Escapement_Processor12.o $(B)/Escapement_LPTimer.o $(B)/DVFSU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T../../STM32U3_FLASH.ld -lgcc
# The same, 1 ms a point, for escapement_u3.robot.
$(B)/DVFSU3Short.o : DVFSU3.c
	$(CC) $(CFLAGS) -DDVFS_PHASE_TICKS=33u $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/DVFSU3Short.elf : $(filter-out $(B)/Escapement_RamEntry.o $(B)/Escapement_Processor.o,$(COMMON)) \
                        $(B)/Escapement_Processor12.o $(B)/Escapement_LPTimer.o $(B)/DVFSU3Short.o
	$(CC) $(LDFLAGS) -o $@ $^ -T../../STM32U3_FLASH.ld -lgcc
# The steps of the clock set-up timed, OS_CLOCK_TIMES, for ClockU3 alone.
$(B)/Escapement_ProcessorTimed.o : ../../Escapement_Processor.c
	$(CC) $(CFLAGS) -DOS_CLOCK_TIMES $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/ClockU3.elf : $(filter-out $(B)/Escapement_Processor.o,$(COMMON)) \
                    $(B)/Escapement_ProcessorTimed.o $(B)/Escapement_UART.o $(B)/ClockU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# SleepU3 with MSIPLL0FAST, as make FAST=1 builds it, for escapement_u3.robot.
$(B)/Escapement_ProcessorFast.o : ../../Escapement_Processor.c
	$(CC) $(CFLAGS) -DOS_MSIPLL_FAST $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SleepFastU3.elf : $(filter-out $(B)/Escapement_Processor.o,$(COMMON)) \
                        $(B)/Escapement_ProcessorFast.o $(B)/Escapement_LPTimer.o \
                        $(B)/Escapement_Stop2.o $(B)/Escapement_UARTLink.o \
                        $(B)/Escapement_TimerEvent.o $(B)/SleepU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# SleepU3 with its times a thousand times longer, for the wrap under Renode (SleepU3.c),
# the margins of the idle task in Stop 2 with them; the part kept for the raise is 1.2 ms
# there, the sleep before it held under 60,000 ticks of LPTIM1, and the wait for the
# lock, in ticks of an LPTIM1 a thousand times faster, near its 16 bits. Without the
# phases of PHASES, WAKE and RUN: from PHASES=3 a phase, scaled, overflowed an int, and
# WAKE and RUN were not scaled (#272).
SCALED = -DTIME_SCALE=1000 -DOS_STOP2_WAKE_US=3000000u -DOS_STOP2_MIN_US=5000000u \
         -DOS_STOP2_RAISE_US=1200000u -DOS_STOP2_LOCK_TICKS=60000u -USLEEP_PHASES \
         -USLEEP_WAKE_B -USLEEP_RUN_B
$(B)/SleepWrapU3.o : SleepU3.c
	$(CC) $(CFLAGS) $(SCALED) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Stop2Wrap.o : ../../Escapement_Stop2.c
	$(CC) $(CFLAGS) $(SCALED) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SleepWrapU3.elf : $(COMMON) $(B)/Escapement_LPTimer.o $(B)/Escapement_Stop2Wrap.o \
                        $(B)/Escapement_UARTLink.o $(B)/Escapement_TimerEvent.o \
                        $(B)/SleepWrapU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# The idle task in Stop 2 while an event-driven task's arrival lies beyond the wrap, scaled
# as SleepWrapU3 for Renode (Stop2EventWrapU3.c).
$(B)/Stop2EventWrapU3.o : Stop2EventWrapU3.c
	$(CC) $(CFLAGS) $(SCALED) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Stop2EventWrapU3.elf : $(COMMON) $(B)/Escapement_LPTimer.o $(B)/Escapement_Stop2Wrap.o \
                             $(B)/Escapement_TimerEvent.o $(B)/Stop2EventWrapU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
# The idle task in Stop 2 with the largest margin (Stop2MarginU3.c).
$(B)/Stop2MarginU3.elf : $(COMMON) $(B)/Escapement_LPTimer.o $(B)/Escapement_Stop2.o \
                          $(B)/Escapement_TimerEvent.o $(B)/Stop2MarginU3.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc

# The .d files produced by -MMD list the headers of each object: without them, a change
# to Escapement_Config.h triggers no rebuild at all and the next test runs against a
# stale binary.
-include $(wildcard $(B)/*.d)
