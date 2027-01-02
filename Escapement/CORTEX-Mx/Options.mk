# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.

# The options of the examples' Makefiles, refused where they are not taken (#86). A
# Makefile that drops an option builds another image than the one asked for. In #84,
# nucleo-u575's dropped SCHEDULER and built EDF: a mutant of the DM code passed for
# missed.
#
# Before it includes this file, a Makefile names in OPTIONS the options it takes, in
# KERNELS the values of KERNEL it builds besides the hard kernel's (KERNEL unset), in
# ARCHS those of ARCH besides the Arm cores', and in SWITCHES the switches of its own,
# or none. An option not taken, and the names of ARCH, SCHEDULER and POWER, are checked
# on the command line only: a shell may set ARCH, say, for something else. The name of
# KERNEL, the counts and what an option needs (#257), the pair of SCHEDULER and POWER
# (#96) and the switches (#255), all below, are checked wherever they come from, since a
# value of the environment would go into the images too, or build the hard kernel; so
# are the Makefiles' own checks of the options they take, such as LIVE's (#91). An
# option given empty is not set, as ifdef has it. A name outside ALL_OPTIONS, such as a
# misspelt one, is not checked.
ALL_OPTIONS = ARCH BUDGET DEEP DVFS_PHASE_S FAST FIRM FLASH KERNEL LEAD LIVE MHZ \
              NOHSE PHASES PHASE_PERIODS POWER RUN RUN_VSEL SCHEDULER SLEEP_GATE SLEEP_SPEED \
              SMPS TRACE UMODE UNDERVOLT WAKE WCET WINDOWS
comma := ,

NOT_TAKEN = $(filter-out $(OPTIONS),$(ALL_OPTIONS))
GIVEN = $(and $(filter command line,$(origin $(1))),$($(1)))
$(foreach o,$(NOT_TAKEN),$(if $(call GIVEN,$(o)),$(error \
   $(o)=$($(o)) is not an option of this Makefile, which takes: $(OPTIONS))))

# A switch is 1, or not given. The Makefiles test it with ifdef, which takes any value,
# from the environment too: KERNEL=PA UNDERVOLT=0 built an image below the specified
# voltage, and FLASH=0 one for the flash (#255). RUN is a switch on the Pico and the
# Pico 2 alone, whose Makefiles name it in SWITCHES; the STM32s' take a time.
SWITCHES += BUDGET DEEP FAST FIRM FLASH NOHSE SLEEP_GATE SMPS TRACE UMODE UNDERVOLT \
            WCET WINDOWS
IS_ONE = $(if $(word 2,$(1)),,$(filter 1,$(1)))
$(foreach o,$(filter $(OPTIONS),$(SWITCHES)),$(if $($(o)), \
   $(if $(call IS_ONE,$($(o))),,$(error $(o)=$($(o)), from the $(origin $(o)), is not a \
   value of this switch: give $(o)=1, or nothing))))

# An option given without the one it depends on, or with one that leaves it unread, is
# refused too, rather than dropped (#257): after the include, a Makefile calls NEEDS
# with the option, what is empty where nothing reads it, and what to give for it to be
# read. make clean alone, which builds nothing, is not asked for it. An option that a
# given target alone does not read is still taken: PHASES=30 with SoakU3's image. Those
# of COUNTS are whole numbers from 1: PHASES=0 divided by zero in the image,
# PHASE_PERIODS=0 never ended its second phase, and DVFS_PHASE_S=0 ended each at once. C
# reads a number that begins with 0 in octal.
CLEAN_ALONE = $(and $(MAKECMDGOALS),$(if $(filter-out clean,$(MAKECMDGOALS)),,1))
NEEDS = $(if $(CLEAN_ALONE),,$(if $($(1)),$(if $(strip $(2)),, \
        $(error $(1)=$($(1)) is not read by any image of this build: $(3)))))
# RUN and WAKE, times on the STM32s, are counts too (#272, #274), and MOST_ gives the
# largest taken. OSSetStop2Wake brought WAKE from 5000 on (OS_STOP2_MIN_US) back to
# 4,999 us without a word. DVFS_PHASE_S from 131072 on overflowed in LPTIM1's ticks, and
# PHASES from 2148 on, in microseconds, an int. LEAD's is that of the unit's register,
# 16 bits. The other bounds are chosen, short of where the images fail: 90,000 us of RUN
# in the period of 100,000, and 100,000 s of a phase for DVFS_PHASE_S and PHASE_PERIODS,
# over a day.
COUNTS = DVFS_PHASE_S LEAD PHASE_PERIODS PHASES WAKE $(filter-out $(SWITCHES),RUN)
MOST_DVFS_PHASE_S = 100000
MOST_LEAD = 65535
MOST_PHASE_PERIODS = 1000000
MOST_PHASES = 2147
MOST_RUN = 90000
MOST_WAKE = 4999
NO_ZERO = $(subst 1,,$(subst 2,,$(subst 3,,$(subst 4,,$(subst 5,,$(subst 6,,$(subst \
          7,,$(subst 8,,$(subst 9,,$(1))))))))))
IS_COUNT = $(if $(word 2,$(1))$(subst 0,,$(call NO_ZERO,$(1)))$(filter 0%,$(1)),,$(1))
$(foreach o,$(filter $(OPTIONS),$(COUNTS)),$(if $(strip $($(o))), \
   $(if $(call IS_COUNT,$(strip $($(o)))),,$(error $(o)=$($(o)) is not a value of this \
   option: give a whole number, from 1$(if $(MOST_$(o)), to $(MOST_$(o)))))))
$(foreach o,$(filter $(OPTIONS),$(COUNTS)),$(if $(and $(MOST_$(o)),$(strip $($(o)))), \
   $(if $(shell [ $(strip $($(o))) -le $(MOST_$(o)) ] 2>/dev/null && echo 1),,$(error \
   $(o)=$($(o)) is not a value of this option: give a whole number, from 1 to \
   $(MOST_$(o))))))

ifneq ($(origin KERNEL),undefined)
   # With a space after it, a name passes for one of KERNELS and builds the hard kernel.
   ifneq ($(filter-out $(KERNELS),$(KERNEL))$(word 2,$(KERNEL))$(if $(KERNEL),$(subst \
          x$(strip $(KERNEL))x,,x$(KERNEL)x)),)
      $(error KERNEL=$(KERNEL) is not a kernel of this Makefile: give none for the \
              hard kernel, or one of: $(KERNELS))
   endif
endif
ifeq ($(origin ARCH),command line)
   # With a space after it, riscv passed the check and built the Arm images (#274).
   ifneq ($(filter-out $(ARCHS),$(ARCH))$(word 2,$(ARCH))$(if $(ARCH),$(subst \
          x$(strip $(ARCH))x,,x$(ARCH)x)),)
      $(error ARCH=$(ARCH) is not an architecture of this Makefile: give none for \
              the Arm cores$(if $(ARCHS),$(comma) or one of: $(ARCHS)))
   endif
endif

# SCHEDULER and POWER take the names of Escapement_Modes.h and EscapementHardPA.h. The
# compiler would read another word as 0 in each #if, and build a kernel nobody asked
# for: SCHEDULER=DM mixed parts of EDF and DM, POWER=DRAA built no power management
# (#92). EDF* and POWER belong to the power-aware kernel. As above, only the command
# line is checked here; the kernels' headers refuse such a name whatever its source,
# when it is compiled. This check gives the reason before anything is built.
SCHEDULER_NAMES = EARLIEST_DEADLINE_FIRST DEADLINE_MONOTONIC_SCHEDULING \
                  $(if $(filter PA,$(KERNEL)),EARLIEST_DEADLINE_FIRST_STAR)
POWER_NAMES = NONE DRA OTE DR_OTE DM_SLACK
EDF_STAR_HINT = $(if $(filter PA,$(KERNELS)),$(if $(filter PA,$(KERNEL)),, (and \
                EARLIEST_DEADLINE_FIRST_STAR with KERNEL=PA)))
ifneq ($(call GIVEN,SCHEDULER),)
   ifneq ($(filter-out $(SCHEDULER_NAMES),$(SCHEDULER))$(word 2,$(SCHEDULER)),)
      $(error SCHEDULER=$(SCHEDULER) is not a scheduler of this kernel: give one of: \
              $(strip $(SCHEDULER_NAMES))$(EDF_STAR_HINT))
   endif
endif
ifneq ($(call GIVEN,POWER),)
   ifneq ($(KERNEL),PA)
      $(error POWER=$(POWER) is not an option of $(if $(KERNEL),KERNEL=$(KERNEL),the \
              hard kernel): give KERNEL=PA$(if $(KERNEL), in its place))
   endif
   ifneq ($(filter-out $(POWER_NAMES),$(POWER))$(word 2,$(POWER)),)
      $(error POWER=$(POWER) is not a policy of the power-aware kernel: give one of: \
              $(POWER_NAMES))
   endif
endif
# Under KERNEL=PA, DRA and DR_OTE build EDF*, DM_SLACK deadline-monotonic scheduling:
# EscapementHardPA.h replaces the scheduler, and cannot tell one given from the
# examples' default. Another SCHEDULER given with one of these policies is refused
# (#96). The Makefiles pass both to the compiler from the environment too, so this
# check reads them wherever they come from.
# KERNEL is compared as the Makefiles do, with ifeq. A POWER of several words is left to
# the name check above and to the header.
ifeq ($(KERNEL),PA)
   POWER_SCHEDULER := $(strip $(if $(word 2,$(POWER)),, \
                      $(if $(filter DRA DR_OTE,$(POWER)),EARLIEST_DEADLINE_FIRST_STAR, \
                      $(if $(filter DM_SLACK,$(POWER)),DEADLINE_MONOTONIC_SCHEDULING))))
endif
ifneq ($(and $(POWER_SCHEDULER),$(filter-out $(POWER_SCHEDULER),$(SCHEDULER))),)
   $(error SCHEDULER=$(SCHEDULER), from the $(origin SCHEDULER), is not the scheduler \
           of POWER=$(POWER), from the $(origin POWER), which builds \
           $(POWER_SCHEDULER): give that one, or no SCHEDULER)
endif

# DRY_RUN is empty but under make -n, where a Makefile must not remove the images of
# another build. The short options without a value are the first word of MAKEFLAGS,
# empty when there is none. macOS's make 3.81 mixes them with the long ones, as in
# " --warn-undefined-variables - --no-print-directory -n" (#267): there, DRY_RUN looks
# in each word that begins with one dash, before the "--" that ends the options.
# override: DRY_RUN=1 on the command line would pass for make -n, and another space
# would hide it.
override DRY_RUN := $(findstring n,$(firstword -$(MAKEFLAGS)))
ifneq (,$(filter 3.%,$(MAKE_VERSION)))
   override empty :=
   override space := $(empty) $(empty)
   override DRY_RUN := $(firstword $(subst |--|, ,-$(subst $(space),|,$(MAKEFLAGS))))
   override DRY_RUN := $(filter-out --%,$(filter -%,$(subst |, ,$(DRY_RUN))))
   override DRY_RUN := $(findstring n,$(DRY_RUN))
endif
