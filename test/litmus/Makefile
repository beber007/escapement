# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The litmus bench, on an Armv8-A host: the queue between the cores (litmus.c) and the
# kernel's 3- and 4-slot buffers (slots.c, -4 for the latter). `make run` builds each with
# its barriers and once without each, and runs them all; SKIP=<line> builds one mutant.

CC     ?= cc
QUEUE  := ../../Escapement/CORTEX-Mx/RP2350
CFLAGS := -O2 -std=c11 -Wall -Wextra -pthread -iquote . -I $(QUEUE)
BUILD  ?= build
SKIP   ?= 0
ARGS   ?=

# As in test/host/Makefile: a binary is made again when the command that made it, kept
# beside it, changes (#256).
LAST_COMMAND = $(shell cat $@.flags 2>/dev/null)
MAKE_AGAIN = $(if $(subst x$(1)x,,x$(LAST_COMMAND)x),FORCE)
define COMPILE
@rm -f $@.flags
$(1) -o $@
@printf '%s\n' '$(subst ','\'',$(1))' > $@.flags
endef
LITMUS = $(CC) $(CFLAGS) -DSKIP_BARRIER=$(SKIP) litmus.c \
         -x c $(QUEUE)/Escapement_CoreQueue.c
SLOTS  = $(CC) $(SLOTS_CFLAGS) -DSKIP_BARRIER=$(SKIP) slots.c \
         ../host/host_port.c $(HARD)

.SECONDEXPANSION:
$(BUILD)/litmus-$(SKIP): litmus.c Escapement.h $(QUEUE)/Escapement_CoreQueue.c \
                         $$(call MAKE_AGAIN,$$(LITMUS)) | $(BUILD)
	$(call COMPILE,$(LITMUS))

# The slot buffers: the kernel as it stands, with the host port of test/host built for
# the bench (HOST_LITMUS), not the queue's Escapement.h of this directory.
HARD   := ../../Escapement/EscapementHard.c
SLOTS_CFLAGS := -O2 -std=c11 -Wall -pthread -fno-strict-aliasing -I ../host -I ../../Escapement \
                -DHOST_LITMUS

$(BUILD)/slots-$(SKIP): slots.c $(HARD) ../host/host_port.c \
                        ../host/Escapement_Processor.h \
                        $$(call MAKE_AGAIN,$$(SLOTS)) | $(BUILD)
	$(call COMPILE,$(SLOTS))

slots: $(BUILD)/slots-$(SKIP)

FORCE:

$(BUILD):
	mkdir -p $@

run:
	sh ./run.sh $(ARGS)

clean:
	rm -rf $(BUILD)

.PHONY: run clean slots FORCE
