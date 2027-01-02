## Copyright (c) 2026 Bertrand Hurst. All rights reserved.
## Escapement - Lightweight Power-Aware Real-Time OS.
## Distributed under the terms of LICENSE at the root of this repository.

# Builds the kernel for the machine it runs on, with a simulated target layer, and
# exercises the scheduler (test_scheduler) and the inter-task communication (test_ipc).
# Time is a variable here, so a task set of any size costs nothing and the clock can jump
# from one event to the next: three wraparounds of the kernel clock, an hour of real time
# on the board, take a fraction of a second.
#
# test_scheduler is built twenty-two times: the hard, the soft and the power-aware
# kernel, each under earliest deadline first (edf) and deadline-monotonic scheduling
# (dm), the power-aware kernel under EDF* (edfstar) and with its three other
# power-management policies, the six of the power-aware kernel again at the STM32U3's
# operating points (*_u3, #142), the hard and soft kernels again measuring execution
# times (*_wcet), and the hard kernel under EDF with a pool of tasks created as it runs,
# measuring or not (*_live*); test_ipc four times, once per kernel, the one on Xh3edf
# among them (test_ipc_xh3), whose queues and buffers are the hard kernel's.
#
# test_xh3edf links no kernel: it exercises the model of Xh3edf, the scheduling unit of
# escapement-core's Hazard3 (xh3edf_model.c), which the kernel on that unit runs on here
# (test_xh3kernel), and replays the scripts of xh3edf/ on it.
#
#   make -C test/host run
#   make -C test/host refused     a scheduler or a policy the kernels do not name, and
#                                 the power-aware kernel without a policy

CC ?= cc
# An integer division by zero traps on x86 but yields 0 on arm64, so a test could pass on
# one host and crash on the other: the sanitizer makes it an error on both. AddressSanitizer
# catches a read past a block: the idle task, allocated smaller than a task, was read so,
# and the result depended on whatever the heap held next to it.
# The CI also builds at -O2 under the whole of UndefinedBehaviorSanitizer, into its own
# directory: the optimiser takes more from undefined behaviour at -O2, the level of the
# firmware.
#   make -C test/host run OPT=-O2 SANITIZE=address,undefined BUILD=build-O2
OPT ?= -O1
SANITIZE ?= address,integer-divide-by-zero,signed-integer-overflow,shift
BUILD ?= build
# -fno-strict-aliasing as the firmware is built (the Makefiles of the examples).
# The kernels' compiler barriers call HostCompilerBarrier, where a test may take the
# timer interrupt (host_port.c).
CFLAGS = -I. -I../../Escapement -Wall $(OPT) -fno-strict-aliasing -g -fsanitize=$(SANITIZE) \
         -fno-sanitize-recover=all '-DCompilerBarrier()=HostCompilerBarrier()'
# What OSMalloc hands out is never freed, by design; Linux would report it as leaked.
export ASAN_OPTIONS = detect_leaks=0
HARD = ../../Escapement/EscapementHard.c
XH3EDF = ../../Escapement/EscapementHardXh3edf.c
SOFT = ../../Escapement/EscapementSoft.c
PA = ../../Escapement/EscapementHardPA.c
COREQUEUE = ../../Escapement/CORTEX-Mx/RP2350/Escapement_CoreQueue.c
HEADERS = Escapement.h Escapement_Config.h Escapement_Types.h Escapement_Processor.h \
          Escapement_Timer.h Escapement_Interrupts.h watchdog.h

BUILDS = hard_edf hard_dm soft_edf soft_dm pa_edf pa_dm pa_edfstar pa_dra pa_drote pa_dmslack \
         pa_edf_u3 pa_dm_u3 pa_edfstar_u3 pa_dra_u3 pa_drote_u3 pa_dmslack_u3 \
         hard_edf_wcet hard_dm_wcet soft_edf_wcet soft_dm_wcet hard_edf_live hard_edf_live_wcet
# The kernels test_ipc runs on; BUILDS and IPC narrowed, and UNIT and XH3 emptied, a run
# covers one kernel, as tools/mutants.py has it:
#   make run BUILDS="hard_edf hard_dm" IPC=hard UNIT= XH3=
IPC = hard soft pa xh3
# The models of hardware tested alone, no kernel linked: tools/mutants.py leaves them
# out (UNIT=), a mutant of a kernel changing nothing there.
UNIT = xh3edf
# The kernel on Xh3edf, on the model of the unit (test_xh3kernel.c), twice more, the
# unit given fewer slots than the kernel or more, where the start refuses, and once with
# a pool of four tasks created and deleted as it runs, there on a unit built without
# budgets, which the kernel must not touch, and once with that pool and the budgets,
# then with the tasks in user mode too, or released early, once under
# deadline-monotonic scheduling, and under each with (m,k)-firm tasks.
XH3 = xh3kernel xh3kernel_few xh3kernel_more xh3kernel_live xh3kernel_budget \
      xh3kernel_user xh3kernel_lead xh3kernel_dm xh3kernel_firm xh3kernel_firm_dm \
      xh3kernel_firm_margin
FLAGS_xh3_edf = -DHOST_KERNEL_XH3EDF
FLAGS_xh3kernel_few  = -DHOST_XH3EDF_SLOTS=4 -DHOST_KERNEL_SLOTS=8
FLAGS_xh3kernel_more = -DHOST_KERNEL_SLOTS=4
# Each on one line, as tools/mutants.py reads them.
FLAGS_xh3_pool = $(FLAGS_xh3_edf) -DESCAPEMENT_LIVE_TASKS=4
FLAGS_xh3kernel_live = $(FLAGS_xh3_pool) -DHOST_XH3EDF_BUDGET_BITS=0
FLAGS_xh3kernel_budget = $(FLAGS_xh3_pool) -DESCAPEMENT_BUDGET -DXH3EDF_TICK_CYCLES=150
# Bit 0 of a task's address marks one of user mode: each function on an even address,
# which GCC does not give them on x86-64 at -O1.
FLAGS_xh3kernel_user = $(FLAGS_xh3kernel_budget) -DESCAPEMENT_UMODE -falign-functions=16
# The periodic tasks released 2 ticks early.
FLAGS_xh3kernel_lead = $(FLAGS_xh3kernel_budget) -DESCAPEMENT_LEAD=2
FLAGS_xh3_dm = $(FLAGS_xh3_edf) -DHOST_SCHEDULER=2
FLAGS_xh3kernel_dm = $(FLAGS_xh3_dm)
# The (m,k)-firm tasks.
FLAGS_xh3_firm = $(FLAGS_xh3_edf) -DESCAPEMENT_FIRM -DFIRM_MARGIN=0
FLAGS_xh3_firm_dm = $(FLAGS_xh3_dm) -DESCAPEMENT_FIRM -DFIRM_MARGIN=0
FLAGS_xh3kernel_firm = $(FLAGS_xh3_firm)
FLAGS_xh3kernel_firm_dm = $(FLAGS_xh3_firm_dm)
# With the margin of the target.
FLAGS_xh3kernel_firm_margin = $(FLAGS_xh3_edf) -DESCAPEMENT_FIRM -DFIRM_MARGIN=2
FLAGS_hard_edf = -DHOST_SCHEDULER=1
FLAGS_hard_dm  = -DHOST_SCHEDULER=2
FLAGS_soft_edf = -DHOST_SCHEDULER=1 -DHOST_KERNEL_SOFT
FLAGS_soft_dm  = -DHOST_SCHEDULER=2 -DHOST_KERNEL_SOFT
FLAGS_pa_edf   = -DHOST_SCHEDULER=1 -DHOST_KERNEL_PA
FLAGS_pa_dm    = -DHOST_SCHEDULER=2 -DHOST_KERNEL_PA
# EDF*, which DRA and DR_OTE impose, also builds with OTE (Options.mk): its ties (#118).
FLAGS_pa_edfstar = -DHOST_SCHEDULER=3 -DHOST_KERNEL_PA
# The other power-management policies each impose their algorithm: EDF* for DRA and
# DR_OTE, deadline-monotonic scheduling for DM_SLACK.
FLAGS_pa_dra     = -DHOST_KERNEL_PA -DPOWER_MANAGEMENT=DRA
FLAGS_pa_drote   = -DHOST_KERNEL_PA -DPOWER_MANAGEMENT=DR_OTE
FLAGS_pa_dmslack = -DHOST_KERNEL_PA -DPOWER_MANAGEMENT=DM_SLACK
# Each policy at the STM32U3's operating points too: one slow point at half the fastest,
# where a slack of one tick slows a task of one tick left down (#142).
FLAGS_pa_edf_u3     = $(FLAGS_pa_edf) -DHOST_U3_SPEEDS
FLAGS_pa_dm_u3      = $(FLAGS_pa_dm) -DHOST_U3_SPEEDS
FLAGS_pa_edfstar_u3 = $(FLAGS_pa_edfstar) -DHOST_U3_SPEEDS
FLAGS_pa_dra_u3     = $(FLAGS_pa_dra) -DHOST_U3_SPEEDS
FLAGS_pa_drote_u3   = $(FLAGS_pa_drote) -DHOST_U3_SPEEDS
FLAGS_pa_dmslack_u3 = $(FLAGS_pa_dmslack) -DHOST_U3_SPEEDS
# The execution times (ESCAPEMENT_MEASURE_WCET) in builds of their own: the field they add
# to an event-driven task's block would hide the reads past its end that AddressSanitizer
# catches in the others (firmeventqueued).
FLAGS_hard_edf_wcet = $(FLAGS_hard_edf) -DESCAPEMENT_MEASURE_WCET
FLAGS_hard_dm_wcet  = $(FLAGS_hard_dm) -DESCAPEMENT_MEASURE_WCET
FLAGS_soft_edf_wcet = $(FLAGS_soft_edf) -DESCAPEMENT_MEASURE_WCET
FLAGS_soft_dm_wcet  = $(FLAGS_soft_dm) -DESCAPEMENT_MEASURE_WCET
# A pool of four tasks created and deleted as the kernel runs (ESCAPEMENT_LIVE_TASKS), hard
# kernel under EDF only, with and without the execution times, whose figures come with
# each block of the pool.
FLAGS_hard_edf_live = $(FLAGS_hard_edf) -DESCAPEMENT_LIVE_TASKS=4
FLAGS_hard_edf_live_wcet = $(FLAGS_hard_edf_live) -DESCAPEMENT_MEASURE_WCET
KERNEL_hard_edf_live = $(HARD)
KERNEL_hard_edf_live_wcet = $(HARD)
KERNEL_hard_edf_wcet = $(HARD)
KERNEL_hard_dm_wcet  = $(HARD)
KERNEL_soft_edf_wcet = $(SOFT)
KERNEL_soft_dm_wcet  = $(SOFT)
KERNEL_hard_edf = $(HARD)
KERNEL_hard_dm  = $(HARD)
KERNEL_soft_edf = $(SOFT)
KERNEL_soft_dm  = $(SOFT)
KERNEL_pa_edf   = $(PA)
KERNEL_pa_dm    = $(PA)
KERNEL_pa_edfstar = $(PA)
KERNEL_pa_dra     = $(PA)
KERNEL_pa_drote   = $(PA)
KERNEL_pa_dmslack = $(PA)
KERNEL_pa_edf_u3     = $(PA)
KERNEL_pa_dm_u3      = $(PA)
KERNEL_pa_edfstar_u3 = $(PA)
KERNEL_pa_dra_u3     = $(PA)
KERNEL_pa_drote_u3   = $(PA)
KERNEL_pa_dmslack_u3 = $(PA)

$(shell mkdir -p $(BUILD))

# The modes fuzz and fuzz dump run on one input of their own, as tools/fuzz.sh and
# tools/fuzz.py run them (#184): the CI does not fuzz, and a change of TestTrace or of
# the lines fuzz.py reads would break them without a word.
# endagain and suspendedagain are left out of the builds that measure times (_wcet),
# in run below, where the case of *_wcet runs wcet instead: the 3 ticks they add after
# an end count in the time of the instance ended until the switch, as on the target,
# and the check of the times read would see them.
run: $(BUILDS:%=$(BUILD)/test_scheduler_%) $(IPC:%=$(BUILD)/test_ipc_%) \
     $(UNIT:%=$(BUILD)/test_%) $(XH3:%=$(BUILD)/test_%)
	@for b in $(BUILDS); do \
	   echo; echo "=== $$b"; \
	   ./$(BUILD)/test_scheduler_$$b && ./$(BUILD)/test_scheduler_$$b create && \
	   ./$(BUILD)/test_scheduler_$$b priority && ./$(BUILD)/test_scheduler_$$b ties && \
	   ./$(BUILD)/test_scheduler_$$b wrap && ./$(BUILD)/test_scheduler_$$b wrapsim && \
	   ./$(BUILD)/test_scheduler_$$b wrapinside && \
	   ./$(BUILD)/test_scheduler_$$b wrapevents && \
	   ./$(BUILD)/test_scheduler_$$b events && ./$(BUILD)/test_scheduler_$$b eventturns && \
	   ./$(BUILD)/test_scheduler_$$b lull && \
	   ./$(BUILD)/test_scheduler_$$b suspend && ./$(BUILD)/test_scheduler_$$b suspendalone && \
	   ./$(BUILD)/test_scheduler_$$b suspendturn && ./$(BUILD)/test_scheduler_$$b suspendaloneturn && \
	   ./$(BUILD)/test_scheduler_$$b suspendagain && ./$(BUILD)/test_scheduler_$$b suspendaloneagain && \
	   ./$(BUILD)/test_scheduler_$$b signalinside && \
	   ./$(BUILD)/test_scheduler_$$b busy && ./$(BUILD)/test_scheduler_$$b busyagain && \
	   ./$(BUILD)/test_scheduler_$$b eventagain && \
	   ./$(BUILD)/test_scheduler_$$b early && ./$(BUILD)/test_scheduler_$$b slack && \
	   ./$(BUILD)/test_scheduler_$$b expiry && ./$(BUILD)/test_scheduler_$$b reclaim && \
	   ./$(BUILD)/test_scheduler_$$b reuse && ./$(BUILD)/test_scheduler_$$b overrun && \
	   ./$(BUILD)/test_scheduler_$$b overrunskip && ./$(BUILD)/test_scheduler_$$b overrunstop && \
	   ./$(BUILD)/test_scheduler_$$b overrunlate && \
	   ./$(BUILD)/test_scheduler_$$b minspeed && \
	   ./$(BUILD)/test_scheduler_$$b endinside && ./$(BUILD)/test_scheduler_$$b endinsidebusy && \
	   ./$(BUILD)/test_scheduler_$$b timewrap && ./$(BUILD)/test_scheduler_$$b timewrapbusy && \
	   ./$(BUILD)/test_scheduler_$$b timewrapidle && \
	   ./$(BUILD)/test_scheduler_$$b eventrelease && ./$(BUILD)/test_scheduler_$$b signalzero && \
	   ./$(BUILD)/test_scheduler_$$b windowalarm && \
	   ./$(BUILD)/test_scheduler_$$b spuriousturn && \
	   ./$(BUILD)/test_scheduler_$$b simstale && \
	   ./$(BUILD)/test_scheduler_$$b signals && ./$(BUILD)/test_scheduler_$$b notask && \
	   ./$(BUILD)/test_scheduler_$$b createbounds && ./$(BUILD)/test_scheduler_$$b longperiod && \
	   ./$(BUILD)/test_scheduler_$$b longidle && \
	   ./$(BUILD)/test_scheduler_$$b twosignals && ./$(BUILD)/test_scheduler_$$b eventspacing || exit 1; \
	   fuzz='\001\377\003\004\005\006\007\010\011\012\013\014\015\016\017\020' && \
	   printf "$$fuzz" | ./$(BUILD)/test_scheduler_$$b fuzz > /dev/null && \
	   printf "$$fuzz" | ./$(BUILD)/test_scheduler_$$b fuzz dump | grep -q '^# phase' || exit 1; \
	   case $$b in soft_*) ./$(BUILD)/test_scheduler_$$b firm && \
	                      ./$(BUILD)/test_scheduler_$$b createevents && \
	                      ./$(BUILD)/test_scheduler_$$b firminstance && \
	                      ./$(BUILD)/test_scheduler_$$b firmstart && \
	                      ./$(BUILD)/test_scheduler_$$b firmatwrap && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventsdm 0 && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventsdm 1 && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventsdm 2 && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventsdm 3 && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventslonger && \
	                      ./$(BUILD)/test_scheduler_$$b firmheavy 0 && \
	                      ./$(BUILD)/test_scheduler_$$b firmheavy 1 && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventsedf 0 && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventsedf 1 && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventsedf 2 && \
	                      ./$(BUILD)/test_scheduler_$$b firmzero && \
	                      ./$(BUILD)/test_scheduler_$$b firmwrap && \
	                      ./$(BUILD)/test_scheduler_$$b firmlong && \
	                      ./$(BUILD)/test_scheduler_$$b firmevents && \
	                      ./$(BUILD)/test_scheduler_$$b firmwait && \
	                      ./$(BUILD)/test_scheduler_$$b firmonce && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventwait && \
	                      ./$(BUILD)/test_scheduler_$$b firmeventqueued && \
	                      ./$(BUILD)/test_scheduler_$$b firmwrapmandatory && \
	                      ./$(BUILD)/test_scheduler_$$b firmoverload && \
	                      ./$(BUILD)/test_scheduler_$$b firmoverloadinstances || exit 1;; esac; \
	   case $$b in soft_dm|soft_dm_wcet) ./$(BUILD)/test_scheduler_$$b firmeventahead || exit 1;; esac; \
	   case $$b in *_wcet) ./$(BUILD)/test_scheduler_$$b wcet || exit 1;; \
	               *) ./$(BUILD)/test_scheduler_$$b endagain && \
	                  ./$(BUILD)/test_scheduler_$$b suspendedagain || exit 1;; esac; \
	   case $$b in *_live|*_live_wcet) ./$(BUILD)/test_scheduler_$$b live && \
	                      ./$(BUILD)/test_scheduler_$$b livewrap && \
	                      ./$(BUILD)/test_scheduler_$$b liveonly && \
	                      ./$(BUILD)/test_scheduler_$$b liveoverrun && \
	                      ./$(BUILD)/test_scheduler_$$b livehook && \
	                      ./$(BUILD)/test_scheduler_$$b livewraprace && \
	                      ./$(BUILD)/test_scheduler_$$b livewraplate && \
	                      ./$(BUILD)/test_scheduler_$$b livewrapfirst || exit 1;; esac; \
	   case $$b in pa_dmslack|pa_dmslack_u3) ./$(BUILD)/test_scheduler_$$b slackatwrap && \
	                         ./$(BUILD)/test_scheduler_$$b suspendslack && \
	                         ./$(BUILD)/test_scheduler_$$b suspendslack1 && \
	                         ./$(BUILD)/test_scheduler_$$b suspendslackturn && \
	                         ./$(BUILD)/test_scheduler_$$b suspendslackturns && \
	                         ./$(BUILD)/test_scheduler_$$b suspendslackgone && \
	                         ./$(BUILD)/test_scheduler_$$b slacktickstart && \
	                         ./$(BUILD)/test_scheduler_$$b slacktick1 && \
	                         ./$(BUILD)/test_scheduler_$$b slacktickover && \
	                         ./$(BUILD)/test_scheduler_$$b slacktickgone || exit 1;; esac; \
	   case $$b in pa_dra|pa_drote|pa_dra_u3|pa_drote_u3) ./$(BUILD)/test_scheduler_$$b suspendsim && \
	                              ./$(BUILD)/test_scheduler_$$b simorder && \
	                              ./$(BUILD)/test_scheduler_$$b simorderevent && \
	                              ./$(BUILD)/test_scheduler_$$b simbehind && \
	                              ./$(BUILD)/test_scheduler_$$b excessrelease && \
	                              ./$(BUILD)/test_scheduler_$$b simlate && \
	                              ./$(BUILD)/test_scheduler_$$b excesswrap && \
	                              ./$(BUILD)/test_scheduler_$$b wraptiezombie || exit 1;; esac; \
	   case $$b in pa_edfstar|pa_dra|pa_drote|pa_edfstar_u3|pa_dra_u3|pa_drote_u3) ./$(BUILD)/test_scheduler_$$b wraptie || exit 1;; esac; \
	   case $$b in soft_edf|soft_edf_wcet) ./$(BUILD)/test_scheduler_$$b firmoverloadshare && \
	                         ./$(BUILD)/test_scheduler_$$b firmwrapend && \
	                         ./$(BUILD)/test_scheduler_$$b firmoverloadsum && \
	                         ./$(BUILD)/test_scheduler_$$b firmdiscount && \
	                         ./$(BUILD)/test_scheduler_$$b firmdiscountnear && \
	                         ./$(BUILD)/test_scheduler_$$b overrunadmitted && \
	                         ./$(BUILD)/test_scheduler_$$b optionalbehind || exit 1;; esac; \
	done
	@for k in $(IPC); do echo; echo "=== $$k"; ./$(BUILD)/test_ipc_$$k || exit 1; done
	@for u in $(UNIT); do echo; echo "=== $$u"; \
	   ./$(BUILD)/test_$$u && ./$(BUILD)/test_$$u script $$u/*.txt || exit 1; \
	   printf 'P 2 10 10 2\nE 3 20\nS 4 1\n' | ./$(BUILD)/test_$$u trace 30 | \
	      grep -q '^T 30' || exit 1; \
	done
	@case " $(XH3) " in *" xh3kernel "*) echo; echo "=== xh3_edf"; \
	   for m in "" create start overrun overrunstop budget events signals turns suspend \
            createevents buffers fifo core; do \
	      ./$(BUILD)/test_xh3kernel $$m || exit 1; done; \
	   printf 'P 2 10 10 2\nE 3 20\nS 4 1\n' | ./$(BUILD)/test_xh3kernel trace 30 | \
	      grep -q '^T 30' || exit 1;; \
	esac
	@for k in $(filter xh3kernel_few xh3kernel_more,$(XH3)); do echo; echo "=== $$k"; \
	   ./$(BUILD)/test_$$k slots || exit 1; done
	@case " $(XH3) " in *" xh3kernel_live "*) echo; echo "=== xh3kernel_live"; \
	   for m in live livehook liveovr liveslots; do \
	      ./$(BUILD)/test_xh3kernel_live $$m || exit 1; done;; \
	esac
	@case " $(XH3) " in *" xh3kernel_budget "*) echo; echo "=== xh3kernel_budget"; \
	   for m in budgets budgetstop budgetcore budgetlive budgetboth budgetgone \
	            budgetgonelong overrun live livehook liveovr; do \
	      ./$(BUILD)/test_xh3kernel_budget $$m || exit 1; done;; \
	esac
	@case " $(XH3) " in *" xh3kernel_user "*) echo; echo "=== xh3kernel_user"; \
	   for m in user userover userquiet budgets budgetstop budgetcore budgetlive \
	            budgetboth budgetgone budgetgonelong overrun live; do \
	      ./$(BUILD)/test_xh3kernel_user $$m || exit 1; done;; \
	esac
	@case " $(XH3) " in *" xh3kernel_lead "*) echo; echo "=== xh3kernel_lead"; \
	   for m in lead leadshort leaddeleted leadwait; do \
	      ./$(BUILD)/test_xh3kernel_lead $$m || exit 1; done;; \
	esac
	@case " $(XH3) " in *" xh3kernel_dm "*) echo; echo "=== xh3_dm"; \
	   for m in "" create start overrun events turns suspend createevents buffers \
	            fifo dm dmties dmevents dmunit; do \
	      ./$(BUILD)/test_xh3kernel_dm $$m || exit 1; done;; \
	esac
	@case " $(XH3) " in *" xh3kernel_firm "*) echo; echo "=== xh3kernel_firm"; \
	   for m in "" create start overrun overrunstop events signals turns suspend \
	            createevents buffers fifo firm firmstart "firmevents 0" "firmevents 1" \
	            "firmevents 2" "firmevents 3" "firmduring 1" "firmduring 5" \
	            "firmduring 15" firmread firmtime "firmduring 100" "firmchoice 0" \
	            "firmchoice 1" "firmchoice 2" "firmheavy 0" \
	            "firmheavy 1" "firmheavy 2" "firmheavy 3" "firmheavy 4" "firmheavy 5" \
	            "firmheavy 6" firmlast firmwrap "firmsums 400"; do \
	      ./$(BUILD)/test_xh3kernel_firm $$m || exit 1; done;; \
	esac
	@case " $(XH3) " in *" xh3kernel_firm_dm "*) echo; echo "=== xh3kernel_firm_dm"; \
	   for m in "" create start overrun events turns suspend createevents dm dmties \
	            dmevents dmunit firm firmstart "firmevents 0" "firmevents 1" \
	            "firmevents 2" "firmevents 3" "firmevents 4" "firmevents 5" \
	            "firmevents 6" "firmevents 7" "firmduring 1" "firmduring 15" firmread \
	            firmtime "firmchoice 0" "firmchoice 1" \
	            "firmchoice 2" \
	            "firmduring 100" "firmheavy 0" "firmheavy 1" "firmheavy 2" \
	            "firmheavy 3" "firmheavy 4" "firmheavy 5" "firmheavy 6" firmlast firmwrap \
	            "firmsums 400"; do \
	      ./$(BUILD)/test_xh3kernel_firm_dm $$m || exit 1; done;; \
	esac
	@case " $(XH3) " in *" xh3kernel_firm_margin "*) echo; \
	   echo "=== xh3kernel_firm_margin"; \
	   ./$(BUILD)/test_xh3kernel_firm_margin firmsums 200;; \
	esac

# make refused: a scheduler or a policy that a kernel does not name is refused when it
# is compiled (#92). The preprocessor reads an unknown name as 0 in each #if:
# SCHEDULER=DM built parts of EDF and parts of DM, POWER=DRAA no power management,
# without a word. Each refused case must stop on the #error it names; EDF* (3) and NONE
# under the power-aware kernel must compile, and the kernel on Xh3edf refuses a pool of
# tasks created as it runs outside 1 to its slots, or an early release outside 1 to
# 65535 ticks. The other three refuse its own options. The host tests refuse NONE
# themselves: they need a policy under the power-aware kernel (#126). The CI runs this
# target as a step of its own: run, which tools/mutants.py runs on each mutant, does not
# include it.
refused:
	@of= && check() { want=$$1 what=$$2 k=$$3; shift 3; \
	   if $(CC) $(CFLAGS) -fsyntax-only "$$@" $$k 2>$(BUILD)/refused.txt; then got=taken; \
	   elif grep -q "is not an* $$what of$${of:+ $$of}" $(BUILD)/refused.txt; \
	   then got=refused; \
	   else got="failed ($$(grep -m1 error $(BUILD)/refused.txt))"; fi; \
	   [ "$$got" = "$$want" ] || { echo "$$k $$*: $$got, should be $$want"; exit 1; }; }; \
	check refused scheduler $(HARD) -DHOST_SCHEDULER=DM && \
	check refused scheduler $(HARD) -DHOST_SCHEDULER=0 && \
	check refused scheduler $(HARD) -DHOST_SCHEDULER=3 && \
	check refused scheduler $(SOFT) -DHOST_KERNEL_SOFT -DHOST_SCHEDULER=DM && \
	check refused scheduler $(SOFT) -DHOST_KERNEL_SOFT -DHOST_SCHEDULER=0 && \
	check refused scheduler $(SOFT) -DHOST_KERNEL_SOFT -DHOST_SCHEDULER=3 && \
	check refused scheduler $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=DM && \
	check refused scheduler $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=0 && \
	check refused policy $(PA) -DHOST_KERNEL_PA -DPOWER_MANAGEMENT=DRAA && \
	check refused policy $(PA) -DHOST_KERNEL_PA -DPOWER_MANAGEMENT=0 && \
	check taken - $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=3 && \
	check taken - $(PA) -DHOST_KERNEL_PA -DPOWER_MANAGEMENT=NONE && \
	check taken - $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=2 -DPOWER_MANAGEMENT=NONE && \
	check taken - $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=3 -DPOWER_MANAGEMENT=NONE && \
	check refused scheduler $(XH3EDF) -DHOST_KERNEL_XH3EDF -DHOST_SCHEDULER=0 && \
	check refused scheduler $(XH3EDF) -DHOST_KERNEL_XH3EDF -DHOST_SCHEDULER=DM && \
	check refused scheduler $(XH3EDF) -DHOST_KERNEL_XH3EDF -DHOST_SCHEDULER=3 && \
	check taken - $(XH3EDF) -DHOST_KERNEL_XH3EDF -DHOST_SCHEDULER=1 && \
	check taken - $(XH3EDF) -DHOST_KERNEL_XH3EDF -DHOST_SCHEDULER=2 && \
	check refused pool $(XH3EDF) $(FLAGS_xh3_edf) -DESCAPEMENT_LIVE_TASKS=0 && \
	check refused pool $(XH3EDF) $(FLAGS_xh3_edf) -DESCAPEMENT_LIVE_TASKS=9 && \
	check taken - $(XH3EDF) $(FLAGS_xh3kernel_live) && \
	check taken - $(XH3EDF) $(FLAGS_xh3_edf) -DESCAPEMENT_BUDGET && \
	check taken - $(XH3EDF) $(FLAGS_xh3_edf) -DESCAPEMENT_BUDGET -DESCAPEMENT_UMODE && \
	check refused option $(HARD) -DHOST_SCHEDULER=1 -DESCAPEMENT_BUDGET && \
	check refused option $(SOFT) -DHOST_KERNEL_SOFT -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_BUDGET && \
	check refused option $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_BUDGET && \
	check refused option $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_WINDOWS && \
	check refused option $(HARD) -DHOST_SCHEDULER=1 -DESCAPEMENT_WINDOWS && \
	check refused option $(SOFT) -DHOST_KERNEL_SOFT -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_WINDOWS && \
	check refused "early release" $(XH3EDF) $(FLAGS_xh3_edf) -DESCAPEMENT_LEAD=0 && \
	check refused "early release" $(XH3EDF) $(FLAGS_xh3_edf) \
	      -DESCAPEMENT_LEAD=65536 && \
	check taken - $(XH3EDF) $(FLAGS_xh3_edf) -DESCAPEMENT_LEAD=65535 && \
	check refused option $(HARD) -DHOST_SCHEDULER=1 -DESCAPEMENT_LEAD=1 && \
	check refused option $(SOFT) -DHOST_KERNEL_SOFT -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_LEAD=1 && \
	check refused option $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_LEAD=1 && \
	check refused option $(XH3EDF) $(FLAGS_xh3_edf) -DESCAPEMENT_UMODE && \
	check refused option $(HARD) -DHOST_SCHEDULER=1 -DESCAPEMENT_BUDGET \
	      -DESCAPEMENT_UMODE && \
	check refused option $(HARD) -DHOST_SCHEDULER=1 -DESCAPEMENT_UMODE && \
	check refused option $(SOFT) -DHOST_KERNEL_SOFT -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_UMODE && \
	check refused option $(PA) -DHOST_KERNEL_PA -DHOST_SCHEDULER=1 \
	      -DESCAPEMENT_UMODE && \
	of="the host tests" && \
	check refused policy test_scheduler.c -DHOST_KERNEL_PA -DHOST_SCHEDULER=1 \
	      -DPOWER_MANAGEMENT=NONE && \
	check refused policy test_scheduler.c -DHOST_KERNEL_PA -DHOST_SCHEDULER=2 \
	      -DPOWER_MANAGEMENT=NONE && \
	check refused policy test_scheduler.c -DHOST_KERNEL_PA -DHOST_SCHEDULER=3 \
	      -DPOWER_MANAGEMENT=NONE && \
	echo "every kernel refuses a scheduler or a policy it does not name," \
	     "the kernel on Xh3edf a pool it cannot hold, the others its budgets," \
	     "windows, early release and user mode, it user mode without budgets," \
	     "and the host tests refuse the power-aware kernel without a policy"

# Each binary keeps beside it, in <binary>.flags, the command that made it, and is made
# again when that changes: a run under another CC, OPT or SANITIZE in a directory
# already built, or under a HARD older than its binary, ran the binaries of the build
# before, without a word (#256). MAKE_AGAIN, among a binary's prerequisites, forces it,
# whatever the dates of the files: macOS's make 3.81 compares them by the second.
# The file goes before the compiler runs, for a build cut short to be made again.
# test/litmus/Makefile does the same.
LAST_COMMAND = $(shell cat $@.flags 2>/dev/null)
MAKE_AGAIN = $(if $(subst x$(1)x,,x$(LAST_COMMAND)x),FORCE)
define COMPILE
@rm -f $@.flags
$(1) -o $@
@printf '%s\n' '$(subst ','\'',$(1))' > $@.flags
endef
FORCE:

# The command of each binary, but for its -o.
IPC_CC   = $(CC) $(CFLAGS) $(FLAGS_ipc_$(1)) test_ipc.c host_port.c $(2) $(COREQUEUE)
FLAGS_ipc_soft = -DHOST_KERNEL_SOFT
FLAGS_ipc_pa   = -DHOST_KERNEL_PA
FLAGS_ipc_xh3  = $(FLAGS_xh3_edf)
IPC_HARD = $(call IPC_CC,hard,$(HARD))
IPC_SOFT = $(call IPC_CC,soft,$(SOFT))
IPC_PA   = $(call IPC_CC,pa,$(PA))
IPC_XH3  = $(call IPC_CC,xh3,xh3edf_model.c $(XH3EDF))
SCHED    = $(CC) $(CFLAGS) $(FLAGS_$*) test_scheduler.c host_port.c $(KERNEL_$*)
UNIT_CC  = $(CC) $(CFLAGS) test_xh3edf.c xh3edf_model.c
XH3_CC   = $(CC) $(CFLAGS) $(FLAGS_xh3_edf) $(FLAGS_$*) test_xh3kernel.c host_port.c \
           xh3edf_model.c $(XH3EDF)

.SECONDEXPANSION:
$(BUILD)/test_scheduler_%: test_scheduler.c host_port.c $$(KERNEL_$$*) $(HEADERS) \
                           $$(call MAKE_AGAIN,$$(SCHED))
	$(call COMPILE,$(SCHED))

$(BUILD)/test_ipc_hard: test_ipc.c host_port.c $(HARD) $(COREQUEUE) $(HEADERS) \
                        $$(call MAKE_AGAIN,$$(IPC_HARD))
	$(call COMPILE,$(IPC_HARD))

$(BUILD)/test_ipc_soft: test_ipc.c host_port.c $(SOFT) $(COREQUEUE) $(HEADERS) \
                        $$(call MAKE_AGAIN,$$(IPC_SOFT))
	$(call COMPILE,$(IPC_SOFT))

$(BUILD)/test_ipc_pa: test_ipc.c host_port.c $(PA) $(COREQUEUE) $(HEADERS) \
                      $$(call MAKE_AGAIN,$$(IPC_PA))
	$(call COMPILE,$(IPC_PA))

$(BUILD)/test_ipc_xh3: test_ipc.c host_port.c xh3edf_model.c xh3edf_model.h $(XH3EDF) \
                       ../../Escapement/EscapementXh3edf.h $(COREQUEUE) $(HEADERS) \
                       $$(call MAKE_AGAIN,$$(IPC_XH3))
	$(call COMPILE,$(IPC_XH3))

$(BUILD)/test_xh3edf: test_xh3edf.c xh3edf_model.c xh3edf_model.h Escapement_Types.h \
                       watchdog.h $$(call MAKE_AGAIN,$$(UNIT_CC))
	$(call COMPILE,$(UNIT_CC))

$(XH3:%=$(BUILD)/test_%): $(BUILD)/test_%: test_xh3kernel.c host_port.c xh3edf_model.c \
                          xh3edf_model.h $(XH3EDF) ../../Escapement/EscapementXh3edf.h \
                          $(HEADERS) $$(call MAKE_AGAIN,$$(XH3_CC))
	$(call COMPILE,$(XH3_CC))

clean:
	rm -rf $(BUILD)

.PHONY: run refused clean FORCE
