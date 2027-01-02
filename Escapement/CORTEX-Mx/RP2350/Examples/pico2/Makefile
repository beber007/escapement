## Copyright (c) 2006-2012 MIS Institute of the HEIG-VD affiliated to the University of
## Applied Sciences of Western Switzerland. All rights reserved.
## Permission to use, copy, modify, and distribute this software and its documentation
## for any purpose, without fee, and without written agreement is hereby granted, pro-
## vided that the above copyright notice, the following three sentences and the authors
## appear in all copies of this software and in the software where it is used.
## IN NO EVENT SHALL THE MIS INSTITUTE NOR THE HEIG-VD NOR THE UNIVERSITY OF APPLIED
## SCIENCES OF WESTERN SWITZERLAND BE LIABLE TO ANY PARTY FOR DIRECT, INDIRECT, SPECIAL,
## INCIDENTAL, OR CONSEQUENTIAL DAMAGES ARISING OUT OF THE USE OF THIS SOFTWARE AND ITS
## DOCUMENTATION, EVEN IF THE MIS INSTITUTE OR THE HEIG-VD OR THE UNIVERSITY OF APPLIED
## SCIENCES OF WESTERN SWITZERLAND HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
## THE MIS INSTITUTE, THE HEIG-VD AND THE UNIVERSITY OF APPLIED SCIENCES OF WESTERN SWIT-
## ZERLAND SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
## IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE. THE SOFT-
## WARE PROVIDED HEREUNDER IS ON AN "AS IS" BASIS, AND THE MIS INSTITUTE NOR THE HEIG-VD
## AND NOR THE UNIVERSITY OF APPLIED SCIENCES OF WESTERN SWITZERLAND HAVE NO OBLIGATION
## TO PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.
## Authors: MIS-TIC
##
## Escapement - Lightweight Power-Aware Real-Time OS, derived from ZottaOS.
## Modifications Copyright (c) 2026 Bertrand Hurst, distributed under the same terms;
## see LICENSE and NOTICE at the root of this repository.

# The Raspberry Pi Pico 2 (RP2350, Cortex-M33), transposed from ../../../RP2040/Examples/pico.
# Built for a Cortex-M33 without its floating-point unit, so that the compiler can never
# use it: the generic layer saves the context of a Cortex-M33 as that of a Cortex-M4
# without one (Escapement_CortexMx_a.S).

# Bare-metal ARM toolchain. Overridable:
#   make CROSS_COMPILE=/path/to/arm-none-eabi-
CROSS_COMPILE ?= arm-none-eabi-
CC = $(CROSS_COMPILE)gcc
OBJCOPY = $(CROSS_COMPILE)objcopy

CPU = cortex-m33+nofp
LINKERFILE = ../../RP2350_SRAM.ld
B = build

INCLUDE_ESCAPEMENT = -I. -I../../ -I../../../ -I../../../../

# -fno-strict-aliasing: the kernel reads and writes the same blocks as TCB, ETCB and the
# port's MinimalTCB, and GCC does use the rule it breaks: every image changes without it.
# It costs 68 bytes and 0.1 us per round on the Pico, as the RP2040 Makefile says
# (docs/method.md, 2026-09-25).
CFLAGS = -mcpu=$(CPU) -mthumb -mfloat-abi=soft -Wall -c -g -fdata-sections \
         -ffunction-sections -ffreestanding -Werror=comment -O2 -fno-strict-aliasing -MMD -MP
AFLAGS = -mcpu=$(CPU) -mthumb -mfloat-abi=soft -Wall -c -g -MMD -MP
LDFLAGS = -mcpu=$(CPU) -mthumb -mfloat-abi=soft -Wl,--gc-sections -nostdlib

# make ARCH=riscv builds for the two Hazard3 cores of the RP2350 instead (issue #77),
# into build-riscv/, through the RISC-V layer (../../../../RISC-V). It builds the hard
# and soft kernels from SRAM, and, for escapement-core's Hazard3 only, the kernel on
# Xh3edf (KERNEL=XH3EDF); "all" lists the examples of each. The base RV32IMAC with
# Zicsr and Zifencei: multiplication and division, atomics, compressed instructions, the
# control registers and fence.i;
# -mstrict-align, the Hazard3 having no misaligned access.
ifeq ($(ARCH),riscv)
   RISCV_CROSS_COMPILE ?= riscv64-elf-
   CC = $(RISCV_CROSS_COMPILE)gcc
   OBJCOPY = $(RISCV_CROSS_COMPILE)objcopy
   RVARCH = -march=rv32imac_zicsr_zifencei -mabi=ilp32 -mstrict-align
   CFLAGS = $(RVARCH) -Wall -c -g -fdata-sections -ffunction-sections -ffreestanding \
            -Werror=comment -O2 -fno-strict-aliasing -MMD -MP
   AFLAGS = $(RVARCH) -Wall -c -g -MMD -MP
   LDFLAGS = $(RVARCH) -Wl,--gc-sections -nostdlib
   LINKERFILE = ../../../../RISC-V/RP2350/RP2350_SRAM.ld
   B = build-riscv
   INCLUDE_ESCAPEMENT = -I. -I../../ -I../../../../RISC-V -I../../../ -I../../../../
   # Its images are built in SRAM, KERNEL, SCHEDULER, LIVE, BUDGET, WINDOWS, LEAD,
   # UMODE and FIRM their only options so far (#77). DEEP, RUN, RUN_VSEL and PHASE_PERIODS
   # are SleepPico2's only, which ARCH=riscv does not build (#90).
   RISCV_NOT = $(strip $(foreach o,FLASH TRACE WCET SLEEP_GATE DEEP RUN RUN_VSEL \
                 PHASE_PERIODS,$(if $($(o)),$(o)=$($(o)))))
   ifneq ($(RISCV_NOT),)
      $(error ARCH=riscv does not take $(RISCV_NOT): its images are built in SRAM, \
              KERNEL, SCHEDULER, LIVE, BUDGET, WINDOWS, LEAD, UMODE and FIRM their \
              only options so far (issue #77), and it \
              does not build SleepPico2, the image DEEP, RUN, RUN_VSEL and \
              PHASE_PERIODS are for)
   endif
endif

# Build variants, which the CI also runs:
#   make SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING    the other scheduling algorithm
#   make KERNEL=SOFT                                the soft real-time kernel
#   make KERNEL=PA                                  the power-aware kernel, Arm cores
#   make KERNEL=PA POWER=DRA                        another power-management policy
# Also: make TRACE=1, a trace of the scheduling in RAM (not built by the CI).
# The power-aware kernel is not ported to the Hazard3 cores yet (#23).
ifeq ($(ARCH)$(KERNEL),riscvPA)
   $(error ARCH=riscv does not take KERNEL=PA: the power-aware kernel is not ported to \
           the Hazard3 cores yet (issue #23))
endif
# Under it, only the examples the Pico has: SLEEP_GATE is IdlePico2's, DEEP, RUN, RUN_VSEL
# and PHASE_PERIODS SleepPico2's, neither of which it builds.
ifeq ($(KERNEL),PA)
   PA_NOT = $(strip $(foreach o,SLEEP_GATE DEEP RUN RUN_VSEL PHASE_PERIODS, \
              $(if $($(o)),$(o)=$($(o)))))
   ifneq ($(PA_NOT),)
      $(error KERNEL=PA does not take $(PA_NOT): it builds neither IdlePico2 nor \
              SleepPico2, the images these options are for)
   endif
endif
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
endif
# make ARCH=riscv KERNEL=XH3EDF builds for escapement-core's Hazard3, whose unit Xh3edf
# schedules the tasks, by EDF or DM (EscapementHardXh3edf.c, #207): in escapement-core's
# simulations of that core and of its SoC, or on a ULX3S, not on a Pico 2, whose cores
# have no such unit. Under DM, the unit must be built with EDF_DM 1, which that SoC's is
# not: the kernel's start returns there.
ifeq ($(KERNEL),XH3EDF)
   ifneq ($(ARCH),riscv)
      $(error KERNEL=XH3EDF is not a kernel of the Arm cores but of escapement-core's \
              Hazard3: give ARCH=riscv too)
   endif
   ifneq ($(filter-out EARLIEST_DEADLINE_FIRST DEADLINE_MONOTONIC_SCHEDULING,$(SCHEDULER)),)
      $(error SCHEDULER=$(SCHEDULER) is not a scheduler of KERNEL=XH3EDF: give \
              EARLIEST_DEADLINE_FIRST or DEADLINE_MONOTONIC_SCHEDULING)
   endif
   CFLAGS += -DESCAPEMENT_VERSION_HARD_XH3EDF
   AFLAGS += -DESCAPEMENT_VERSION_HARD_XH3EDF
endif
# make KERNEL=PA POWER=DRA picks another power-management policy than OTE: DRA or DR_OTE,
# which impose EDF*, or DM_SLACK, which imposes deadline-monotonic scheduling; another
# SCHEDULER is refused with them (Options.mk, #96).
ifdef POWER
   CFLAGS += -DPOWER_MANAGEMENT=$(POWER)
endif
# make KERNEL=PA SLEEP_SPEED=0 lets the idle task sleep at 12 MHz rather than 150.
ifdef SLEEP_SPEED
   ifneq ($(KERNEL),PA)
      $(error SLEEP_SPEED=$(SLEEP_SPEED) is not an option of $(if $(KERNEL),KERNEL=$(KERNEL),the \
              hard kernel): give KERNEL=PA)
   endif
   # A point the port does not have was taken, and the idle task slept at whatever point
   # the last task left.
   ifneq ($(words $(SLEEP_SPEED))$(filter-out 0 1 2,$(SLEEP_SPEED)),1)
      $(error SLEEP_SPEED=$(SLEEP_SPEED) is not an operating point of this port: give 0, 1 or 2 (12, 75, 150 MHz))
   endif
   CFLAGS += -DOS_SLEEP_SPEED=$(SLEEP_SPEED)
endif
# make FLASH=1 links the same examples into the flash, in build-flash/, for the bootrom to
# boot them (RP2350_FLASH.ld, Escapement_ImageDef.S; tools/pico2_flash.sh writes them).
ifdef FLASH
   LINKERFILE = ../../RP2350_FLASH.ld
   B = build-flash
endif
# make TRACE=1 records a trace of the scheduling in RAM, read over SWD
# (Escapement_Trace.h, tools/read_trace.py).
ifdef TRACE
   CFLAGS += -DESCAPEMENT_TRACE
endif
# make WCET=1 measures what each task's instances hold the processor, read over SWD
# (EscapementHard.h, "EXECUTION TIMES"; tools/wcet.py --target rp2350): hard and soft kernels.
ifdef WCET
   CFLAGS += -DESCAPEMENT_MEASURE_WCET
   AFLAGS += -DESCAPEMENT_MEASURE_WCET
endif
# make ARCH=riscv KERNEL=XH3EDF BUDGET=1 gives the kernel on Xh3edf its budgets of
# cycles (EscapementHard.h, "BUDGETS"), for a unit built with them, and builds
# BudgetPico2, which checks them, but with LIVE=4, whose example it builds alone.
ifneq ($(strip $(BUDGET)),)
   ifneq ($(KERNEL),XH3EDF)
      $(error BUDGET=$(BUDGET) is not an option of $(if $(KERNEL),KERNEL=$(KERNEL),the \
              hard kernel): give ARCH=riscv KERNEL=XH3EDF)
   endif
   CFLAGS += -DESCAPEMENT_BUDGET
endif
# make ARCH=riscv KERNEL=XH3EDF WINDOWS=1 has the handlers of the kernel on Xh3edf keep
# the registers in the core's windows rather than on the stack (Escapement_Xh3edf_a.S),
# for a core that has 16, and builds WindowsPico2, which checks them, but with LIVE=4,
# whose example it builds alone; the start refuses a core without windows.
ifneq ($(strip $(WINDOWS)),)
   ifneq ($(KERNEL),XH3EDF)
      $(error WINDOWS=$(WINDOWS) is not an option of \
              $(if $(KERNEL),KERNEL=$(KERNEL),the hard kernel): \
              give ARCH=riscv KERNEL=XH3EDF)
   endif
   CFLAGS += -DESCAPEMENT_WINDOWS
   AFLAGS += -DESCAPEMENT_WINDOWS
endif
# make ARCH=riscv KERNEL=XH3EDF BUDGET=1 UMODE=1 gives the kernel on Xh3edf its tasks in
# user mode (EscapementHard.h, "USER MODE"), and builds UserPico2, which checks them.
ifneq ($(strip $(UMODE)),)
   ifneq ($(KERNEL)$(strip $(BUDGET)),XH3EDF1)
      $(error UMODE=$(UMODE) is not an option but of the kernel on Xh3edf with its \
              budgets: give ARCH=riscv KERNEL=XH3EDF BUDGET=1)
   endif
   CFLAGS += -DESCAPEMENT_UMODE
   AFLAGS += -DESCAPEMENT_UMODE
endif
# make ARCH=riscv KERNEL=XH3EDF LEAD=1 has the unit release each periodic task 1 tick
# before its arrival, for which the handler waits once its entry is over: a steadier
# start, for up to a tick of processor time a release (Escapement_Xh3edf_a.S).
ifneq ($(strip $(LEAD)),)
   ifneq ($(KERNEL),XH3EDF)
      $(error LEAD=$(LEAD) is not an option of \
              $(if $(KERNEL),KERNEL=$(KERNEL),the hard kernel): \
              give ARCH=riscv KERNEL=XH3EDF)
   endif
   CFLAGS += -DESCAPEMENT_LEAD=$(strip $(LEAD))
   AFLAGS += -DESCAPEMENT_LEAD=$(strip $(LEAD))
endif
# make ARCH=riscv KERNEL=XH3EDF FIRM=1 gives the kernel on Xh3edf the soft kernel's API
# and its (m,k)-firm tasks (EscapementSoft.h), for a unit built with EDF_MK.
ifneq ($(strip $(FIRM)),)
   ifneq ($(KERNEL),XH3EDF)
      $(error FIRM=$(FIRM) is not an option of \
              $(if $(KERNEL),KERNEL=$(KERNEL),the hard kernel): \
              give ARCH=riscv KERNEL=XH3EDF$(if $(KERNEL),, or KERNEL=SOFT alone))
   endif
   ifneq ($(strip $(BUDGET)$(LEAD)$(LIVE)$(UMODE)),)
      $(error FIRM=$(FIRM) is not an option of KERNEL=XH3EDF with BUDGET, LEAD, LIVE \
              or UMODE)
   endif
   CFLAGS += -DESCAPEMENT_FIRM
   AFLAGS += -DESCAPEMENT_FIRM
endif
# make LIVE=4 gives the hard kernel, under EDF, a pool of 4 tasks created and deleted
# while it runs (EscapementHard.h, "LIVE TASKS"), and builds LiveTasksPico2, which uses
# it; so with KERNEL=XH3EDF, whose pool takes the last four of its unit's slots, and
# which builds that example alone then.
ifneq ($(strip $(LIVE)),)
   # LIVE goes into every image, from the command line or the environment: another
   # number would build that pool into each of them, but not the example (#91).
   ifneq ($(strip $(LIVE)),4)
      $(error LIVE=$(LIVE), from the $(origin LIVE), is not a pool of these examples: \
              LIVE=4 builds LiveTasksPico2, whose pool is of four tasks)
   endif
   CFLAGS += -DESCAPEMENT_LIVE_TASKS=4
   # Under KERNEL=XH3EDF, an image other than LiveTasksPico2 is refused even when named:
   # the pool takes four of the unit's eight slots, and SoakPico2's eight tasks, whose
   # creation it does not check, would lose four without a word (#207).
   ifeq ($(KERNEL),XH3EDF)
      ifneq ($(filter DEADLINE_MONOTONIC_SCHEDULING,$(SCHEDULER)),)
         $(error LIVE=$(LIVE) is not an option of KERNEL=XH3EDF under \
                 SCHEDULER=$(SCHEDULER): its pool of tasks is for EDF)
      endif
      # From the environment, a LIVE=4 left there would turn the other images into
      # LiveTasksPico2 alone without a word: it is taken from the command line only.
      ifneq ($(filter environment%,$(origin LIVE)),)
         $(error LIVE=$(LIVE), from the $(origin LIVE), is not taken by KERNEL=XH3EDF, \
                 under which it builds LiveTasksPico2 alone: give it on the command line)
      endif
      LIVE_OTHERS := $(filter-out LiveTasksPico2.elf LiveTasksPico2.bin \
                       %/LiveTasksPico2.elf %/LiveTasksPico2.bin, \
                       $(filter %.elf %.bin,$(MAKECMDGOALS)))
      ifneq ($(LIVE_OTHERS),)
         $(error $(LIVE_OTHERS) is not an image of KERNEL=XH3EDF LIVE=4, LIVE from the \
                 $(origin LIVE), which builds LiveTasksPico2 alone)
      endif
   endif
endif

# make SLEEP_GATE=1 has IdlePico2's idle task sleep in SLEEP, PLL_SYS stopped
# (Escapement_SleepGate.c); without it, the same image's plain WFI.
ifdef SLEEP_GATE
   CFLAGS += -DSLEEP_GATE
   SLEEPGATE = $(B)/Escapement_SleepGate.o $(B)/Escapement_Core1.o
endif
# make DEEP=1: SleepPico2's cheaper sleeps, PLL_SYS stopped or the crystal's start shorter.
ifdef DEEP
   CFLAGS += -DSLEEP_DEEP
endif
# make RUN=1 [RUN_VSEL=9]: SleepPico2 computing at four operating points rather than
# sleeping, 1.10 V or, below it, 1.00 V (SleepPico2.c).
ifdef RUN
   CFLAGS += -DSLEEP_RUN
endif
ifdef RUN_VSEL
   # The regulator takes any VSEL: 0 asked it for 0.55 V, and 15 for 1.30 (#257).
   ifneq ($(words $(RUN_VSEL))$(filter-out 9 10 11,$(RUN_VSEL)),1)
      $(error RUN_VSEL=$(RUN_VSEL) is not a voltage to run at: give 9, 10 or 11 (1.00, \
              1.05, 1.10 V))
   endif
   CFLAGS += -DRUN_VSEL=$(RUN_VSEL)u
endif
# make PHASE_PERIODS=20: SleepPico2's phases 2 s long rather than 30, to check them.
ifdef PHASE_PERIODS
   CFLAGS += -DPHASE_PERIODS=$(strip $(PHASE_PERIODS))u
endif

# The options taken here; any other is refused (CORTEX-Mx/Options.mk, #86).
OPTIONS = ARCH BUDGET DEEP FIRM FLASH KERNEL LEAD LIVE PHASE_PERIODS POWER RUN RUN_VSEL \
          SCHEDULER SLEEP_GATE SLEEP_SPEED TRACE UMODE WCET WINDOWS
KERNELS = SOFT PA XH3EDF
SWITCHES = RUN
ARCHS = riscv
include ../../../Options.mk
$(call NEEDS,DEEP,$(if $(RUN),,1),give no RUN$(comma) which does not sleep)
$(call NEEDS,PHASE_PERIODS,$(if $(RUN),,1),give no RUN$(comma) which has no such phases)
$(call NEEDS,RUN_VSEL,$(RUN),give RUN=1)

# Every rule writes into build/ without ever creating it.
$(shell mkdir -p $(B))

# The flags of the last build, in $(B)/flags: under other flags (make, then make
# KERNEL=PA in the same directory), the objects are removed and made again rather than
# linked as they were, which the dependencies of -MMD do not see; removed, not dated, since
# make 3.81, macOS's, dates to the second. The linker script is among them: no other
# flag changes with FLASH=1, and make after make FLASH=1 in one B= kept the flash's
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

# The objects every image links, defined before any rule, as on the Pico: make expands
# a prerequisite when it reads the rule (#98).
ifeq ($(KERNEL),XH3EDF)
   COMMON = $(B)/Escapement_RamEntry_rv.o \
             $(B)/Escapement_RISCV.o \
             $(B)/Escapement_Port.o \
             $(B)/Escapement_Xh3edf_a.o \
             $(B)/Escapement_Xh3edf.o \
             $(B)/Escapement_Atomic_rv.o \
             $(B)/Escapement_Interrupts.o \
             $(B)/Escapement_Xh3edf_Timer.o \
             $(B)/Escapement_Processor.o \
             $(B)/EscapementHardXh3edf.o
else ifeq ($(ARCH),riscv)
   COMMON = $(B)/Escapement_RamEntry_rv.o \
             $(B)/Escapement_RISCV.o \
             $(B)/Escapement_Port.o \
             $(B)/Escapement_RISCV_a.o \
             $(B)/Escapement_Atomic_rv.o \
             $(B)/Escapement_Interrupts.o \
             $(B)/Escapement_Timer.o \
             $(B)/Escapement_Processor.o \
             $(B)/EscapementHard.o \
             $(B)/EscapementSoft.o \
             $(B)/EscapementHardPA.o
else
   COMMON = $(B)/Escapement_RamEntry.o \
             $(B)/Escapement_CortexMx.o \
             $(B)/Escapement_Port.o \
             $(B)/Escapement_CortexMx_a.o \
             $(B)/Escapement_Atomic.o \
             $(B)/Escapement_Interrupts.o \
             $(B)/Escapement_Timer.o \
             $(B)/Escapement_Processor.o \
             $(B)/EscapementHard.o \
             $(B)/EscapementSoft.o \
             $(B)/EscapementHardPA.o
   ifdef FLASH
      COMMON += $(B)/Escapement_ImageDef.o
   endif
endif

# Under KERNEL=PA, the examples the Pico builds under it, and BenchDVFSPico2. The others
# are this chip's own, written for the hard and the soft kernel; KERNEL=XH3EDF builds
# those of the Hazard3 cores but the PPK2's. With LIVE=4, KERNEL=XH3EDF builds
# LiveTasksPico2 alone: its pool takes four of the unit's eight slots, and SoakPico2's
# eight tasks, whose creation it does not check, would lose four without a word (#207).
IMAGES =
ifeq ($(KERNEL)$(strip $(LIVE)),XH3EDF4)
IMAGES += $(B)/LiveTasksPico2.elf
else ifeq ($(KERNEL),PA)
IMAGES += $(B)/TaskLEDPico2.elf $(B)/UARTEchoPico2.elf $(B)/UARTSendersPico2.elf \
          $(B)/TaskWrapPico2.elf $(B)/TestTimerEventPico2.elf \
          $(B)/FourSlotCoresPico2.elf $(B)/IPCPico2.elf $(B)/SoakPico2.elf \
          $(B)/StackGuardPico2.elf $(B)/SuspendPico2.elf $(B)/BenchDVFSPico2.elf
else ifeq ($(ARCH),riscv)
IMAGES += $(B)/TaskLEDPico2.elf $(B)/UARTEchoPico2.elf $(B)/TestTimerEventPico2.elf \
          $(B)/FourSlotCoresPico2.elf $(B)/ThreeSlotCoresPico2.elf \
          $(B)/TaskWrapPico2.elf $(B)/FIFOCoresPico2.elf $(B)/IPCPico2.elf \
          $(B)/SoakPico2.elf $(B)/LitmusPico2.elf $(B)/UARTSendersPico2.elf \
          $(B)/LatencyPico2.elf $(B)/SuspendPico2.elf $(B)/StackGuardPico2.elf
ifneq ($(strip $(BUDGET)),)
IMAGES += $(B)/BudgetPico2.elf
endif
ifeq ($(KERNEL),XH3EDF)
IMAGES += $(B)/LatencyTickPico2.elf
else
# For the PPK2, which measures a Pico 2: not the images of escapement-core's Hazard3.
IMAGES += $(B)/IdlePico2.elf $(B)/BusyPico2.elf
endif
ifneq ($(strip $(LIVE)),)
IMAGES += $(B)/LiveTasksPico2.elf
endif
else
IMAGES += $(B)/TaskLEDPico2.elf $(B)/UARTEchoPico2.elf $(B)/TestTimerEventPico2.elf \
          $(B)/FourSlotCoresPico2.elf $(B)/ThreeSlotCoresPico2.elf \
          $(B)/TaskWrapPico2.elf $(B)/FIFOCoresPico2.elf $(B)/IPCPico2.elf \
          $(B)/SoakPico2.elf $(B)/LitmusPico2.elf $(B)/UARTSendersPico2.elf \
          $(B)/SleepPico2.elf $(B)/IdlePico2.elf $(B)/StackGuardPico2.elf \
          $(B)/LposcPico2.elf $(B)/DormantPico2.elf $(B)/DormantCalAsleepPico2.elf \
          $(B)/AwakeCalAsleepPico2.elf $(B)/RoscCalAsleepPico2.elf \
          $(B)/LatencyPico2.elf $(B)/SuspendPico2.elf
# BusyPico2 never sleeps, and refuses SLEEP_GATE.
ifndef SLEEP_GATE
IMAGES += $(B)/BusyPico2.elf
endif
ifneq ($(strip $(LIVE)),)
IMAGES += $(B)/LiveTasksPico2.elf
endif
endif
# The soft kernel adds SoakFirmPico2, SoakPico2 with an (m,k)-firm task whose optional
# instances the kernel drops under load (SoakPico2.c).
ifeq ($(KERNEL),SOFT)
IMAGES += $(B)/SoakFirmPico2.elf
endif

ifneq ($(strip $(WINDOWS)),)
ifeq ($(strip $(LIVE)),)
IMAGES += $(B)/WindowsPico2.elf
endif
endif
ifneq ($(strip $(UMODE)),)
ifeq ($(strip $(LIVE)),)
IMAGES += $(B)/UserPico2.elf
endif
endif
all: $(IMAGES)

clean:
	rm -f $(B)/*.o $(B)/*.elf $(B)/*.bin $(B)/*.d

# Each image all builds under the same options (#226).
bin: all $(IMAGES:.elf=.bin)

$(B)/%.bin : $(B)/%.elf
	$(OBJCOPY) -O binary $< $@

$(B)/Escapement_RamEntry_rv.o : ../../../../RISC-V/RP2350/Escapement_RamEntry.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_RISCV.o : ../../../../RISC-V/Escapement_RISCV.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_RISCV_a.o : ../../../../RISC-V/Escapement_RISCV_a.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Atomic_rv.o : ../../../../RISC-V/Escapement_Atomic.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Xh3edf_a.o : ../../../../RISC-V/Escapement_Xh3edf_a.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Xh3edf.o : ../../../../RISC-V/Escapement_Xh3edf.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Xh3edf_Timer.o : ../../../../RISC-V/RP2350/Escapement_Xh3edf_Timer.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/EscapementHardXh3edf.o : ../../../../EscapementHardXh3edf.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<

$(B)/Escapement_RamEntry.o : ../../Escapement_RamEntry.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_ImageDef.o : ../../Escapement_ImageDef.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_CortexMx.o : ../../../Escapement_CortexMx.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Port.o : ../../../../Escapement_Port.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_CortexMx_a.o : ../../../Escapement_CortexMx_a.S
	$(CC) $(AFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Atomic.o : ../../../Escapement_Atomic.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Interrupts.o : ../../Escapement_Interrupts.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Timer.o : ../../Escapement_Timer.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Processor.o : ../../Escapement_Processor.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_UART.o : ../../Escapement_UART.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_TimerEvent.o : ../../Escapement_TimerEvent.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_Core1.o : ../../Escapement_Core1.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_CoreQueue.o : ../../Escapement_CoreQueue.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/EscapementHard.o : ../../../../EscapementHard.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/EscapementSoft.o : ../../../../EscapementSoft.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/EscapementHardPA.o : ../../../../EscapementHardPA.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/TaskLEDPico2.o : TaskLEDPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/StackGuardPico2.o : StackGuardPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/LiveTasksPico2.o : LiveTasksPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/LposcPico2.o : LposcPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/DormantPico2.o : DormantPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/DormantCalAsleepPico2.o : DormantPico2.c
	$(CC) $(CFLAGS) -DCAL_ASLEEP_CLOCKS $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/AwakeCalAsleepPico2.o : DormantPico2.c
	$(CC) $(CFLAGS) -DCAL_ASLEEP_CLOCKS -DSTAY_AWAKE $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/RoscCalAsleepPico2.o : DormantPico2.c
	$(CC) $(CFLAGS) -DCAL_ASLEEP_CLOCKS -DSLEEP_ON_ROSC $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/UserPico2.o : UserPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/WindowsPico2.o : WindowsPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/LatencyPico2.o : LatencyPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/LatencyTickPico2.o : LatencyTickPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/BudgetPico2.o : BudgetPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SuspendPico2.o : SuspendPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/UARTEchoPico2.o : UARTEchoPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/UARTSendersPico2.o : UARTSendersPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/TestTimerEventPico2.o : TestTimerEventPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/FourSlotCoresPico2.o : FourSlotCoresPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/ThreeSlotCoresPico2.o : ThreeSlotCoresPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/FIFOCoresPico2.o : FIFOCoresPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/TaskWrapPico2.o : TaskWrapPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/IPCPico2.o : IPCPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SoakPico2.o : SoakPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SoakFirmPico2.o : SoakPico2.c
	$(CC) $(CFLAGS) -DSOAK_FIRM $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/LitmusPico2.o : LitmusPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/SleepPico2.o : SleepPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/BenchDVFSPico2.o : BenchDVFSPico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/IdlePico2.o : IdlePico2.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/BusyPico2.o : IdlePico2.c
	$(CC) $(CFLAGS) -DIDLE_BUSY $(INCLUDE_ESCAPEMENT) -o $@ $<
$(B)/Escapement_SleepGate.o : ../../Escapement_SleepGate.c
	$(CC) $(CFLAGS) $(INCLUDE_ESCAPEMENT) -o $@ $<

$(B)/TaskLEDPico2.elf : $(COMMON) $(B)/TaskLEDPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/TaskLEDPico2.o -T$(LINKERFILE) -lgcc
$(B)/StackGuardPico2.elf : $(COMMON) $(B)/StackGuardPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/StackGuardPico2.o -T$(LINKERFILE) -lgcc
$(B)/LiveTasksPico2.elf : $(COMMON) $(B)/LiveTasksPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/LiveTasksPico2.o -T$(LINKERFILE) -lgcc
$(B)/LposcPico2.elf : $(COMMON) $(B)/LposcPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/LposcPico2.o -T$(LINKERFILE) -lgcc
$(B)/DormantPico2.elf : $(COMMON) $(B)/DormantPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/DormantPico2.o -T$(LINKERFILE) -lgcc
$(B)/DormantCalAsleepPico2.elf : $(COMMON) $(B)/DormantCalAsleepPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/DormantCalAsleepPico2.o -T$(LINKERFILE) -lgcc
$(B)/AwakeCalAsleepPico2.elf : $(COMMON) $(B)/AwakeCalAsleepPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/AwakeCalAsleepPico2.o -T$(LINKERFILE) -lgcc
$(B)/RoscCalAsleepPico2.elf : $(COMMON) $(B)/RoscCalAsleepPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/RoscCalAsleepPico2.o -T$(LINKERFILE) -lgcc
$(B)/UserPico2.elf : $(COMMON) $(B)/UserPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/UserPico2.o -T$(LINKERFILE) -lgcc
$(B)/WindowsPico2.elf : $(COMMON) $(B)/WindowsPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/WindowsPico2.o -T$(LINKERFILE) -lgcc
$(B)/LatencyPico2.elf : $(COMMON) $(B)/LatencyPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/LatencyPico2.o -T$(LINKERFILE) -lgcc
$(B)/LatencyTickPico2.elf : $(COMMON) $(B)/LatencyTickPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/LatencyTickPico2.o -T$(LINKERFILE) -lgcc
$(B)/BudgetPico2.elf : $(COMMON) $(B)/BudgetPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/BudgetPico2.o -T$(LINKERFILE) -lgcc
$(B)/SuspendPico2.elf : $(COMMON) $(B)/SuspendPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/SuspendPico2.o -T$(LINKERFILE) -lgcc
$(B)/UARTEchoPico2.elf : $(COMMON) $(B)/Escapement_UART.o $(B)/UARTEchoPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_UART.o $(B)/UARTEchoPico2.o -T$(LINKERFILE) -lgcc
$(B)/UARTSendersPico2.elf : $(COMMON) $(B)/Escapement_UART.o $(B)/UARTSendersPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_UART.o $(B)/UARTSendersPico2.o -T$(LINKERFILE) -lgcc
$(B)/TestTimerEventPico2.elf : $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/TestTimerEventPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/TestTimerEventPico2.o -T$(LINKERFILE) -lgcc
$(B)/FourSlotCoresPico2.elf : $(COMMON) $(B)/Escapement_Core1.o $(B)/FourSlotCoresPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_Core1.o $(B)/FourSlotCoresPico2.o -T$(LINKERFILE) -lgcc
$(B)/ThreeSlotCoresPico2.elf : $(COMMON) $(B)/Escapement_Core1.o $(B)/ThreeSlotCoresPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_Core1.o $(B)/ThreeSlotCoresPico2.o -T$(LINKERFILE) -lgcc
$(B)/FIFOCoresPico2.elf : $(COMMON) $(B)/Escapement_Core1.o $(B)/Escapement_CoreQueue.o $(B)/FIFOCoresPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_Core1.o $(B)/Escapement_CoreQueue.o $(B)/FIFOCoresPico2.o -T$(LINKERFILE) -lgcc
$(B)/TaskWrapPico2.elf : $(COMMON) $(B)/TaskWrapPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/TaskWrapPico2.o -T$(LINKERFILE) -lgcc
$(B)/IPCPico2.elf : $(COMMON) $(B)/IPCPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/IPCPico2.o -T$(LINKERFILE) -lgcc
$(B)/SoakPico2.elf : $(COMMON) $(B)/Escapement_Core1.o $(B)/Escapement_TimerEvent.o $(B)/SoakPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_Core1.o $(B)/Escapement_TimerEvent.o $(B)/SoakPico2.o -T$(LINKERFILE) -lgcc
$(B)/SoakFirmPico2.elf : $(COMMON) $(B)/Escapement_Core1.o $(B)/Escapement_TimerEvent.o $(B)/SoakFirmPico2.o
	$(CC) $(LDFLAGS) -o $@ $^ -T$(LINKERFILE) -lgcc
$(B)/LitmusPico2.elf : $(COMMON) $(B)/Escapement_Core1.o $(B)/LitmusPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_Core1.o $(B)/LitmusPico2.o -T$(LINKERFILE) -lgcc
# SleepPico2: no kernel, the three sleeps of the chip for the PPK2 (SleepPico2.c).
$(B)/SleepPico2.elf : $(COMMON) $(B)/SleepPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/SleepPico2.o -T$(LINKERFILE) -lgcc
$(B)/IdlePico2.elf : $(COMMON) $(SLEEPGATE) $(B)/Escapement_TimerEvent.o $(B)/IdlePico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(SLEEPGATE) $(B)/Escapement_TimerEvent.o $(B)/IdlePico2.o -T$(LINKERFILE) -lgcc
# BusyPico2: IdlePico2, its idle task computing rather than sleeping (IdlePico2.c).
$(B)/BusyPico2.elf : $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/BusyPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/Escapement_TimerEvent.o $(B)/BusyPico2.o -T$(LINKERFILE) -lgcc

# BenchDVFSPico2: the changes of operating point of the DVFS driver, timed, which only the
# power-aware kernel builds (BenchDVFSPico2.c).
$(B)/BenchDVFSPico2.elf : $(COMMON) $(B)/BenchDVFSPico2.o
	$(CC) $(LDFLAGS) -o $@ $(COMMON) $(B)/BenchDVFSPico2.o -T$(LINKERFILE) -lgcc

# The .d files produced by -MMD list the headers of each object: without them, a change
# to Escapement_Config.h triggers no rebuild at all and the next test runs against a
# stale binary.
-include $(wildcard $(B)/*.d)
