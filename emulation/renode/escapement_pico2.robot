# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The RP2350 port on a platform of our own (escapement_pico2.repl), the checks of
# escapement_pico.robot that its examples allow, and checks of its own. The platform
# acknowledges every clock switch without checking it; its RESET_DONE follows what is
# written to RESET, and only TIMER0 starts in reset: these tests say that the kernel
# runs and schedules on a Cortex-M33 with the timer, the UART and the GPIO of the
# RP2350, not that the clocks are programmed right, which only the board can say.
*** Settings ***
Suite Setup                   Setup
Suite Teardown                Teardown
Test Setup                    Reset Emulation
Test Teardown                 Test Teardown
# The longest test takes under 30 s on the CI's runners (2026-09-26): an emulator that
# stops answering, as Renode once did there in a first test, fails in 2 minutes rather
# than holding the job until its own timeout.
Test Timeout                  2 minutes
Resource                      ${RENODEKEYWORDS}

*** Variables ***
${EXAMPLE}                    ${CURDIR}/../../Escapement/CORTEX-Mx/RP2350/Examples/pico2
${SLEEP_GATE}                 ${EMPTY}
${MONITOR}                    p = r'${CURDIR}'; import sys; p in sys.path or sys.path.insert(0, p); import rp2350_exclusive_monitor as m
${CHECK}                      p = r'${CURDIR}'; import sys; p in sys.path or sys.path.insert(0, p); import rp2350_dvfs_check as c
# How the examples were built, given by renode-test --variable: KERNEL:PA for make
# KERNEL=PA, and POWER:DRA for make KERNEL=PA POWER=DRA, likewise for the other policies.
${KERNEL}                     HARD
${POWER}                      OTE

*** Keywords ***
Load Escapement
    [Documentation]           Loads a firmware linked into SRAM as a debugger does on the
    ...                       board, and starts it at its first instruction, 0x20000000,
    ...                       which sets up its own stack (Escapement_RamEntry.S). Core 1
    ...                       waits, halted, until the firmware launches it through the SIO.
    [Arguments]               ${binary}
    Execute Command           mach create "raspberry_pico2"
    Execute Command           include @${CURDIR}/Escapement_RP2350_Timer.cs
    Execute Command           include @${CURDIR}/Escapement_RP2350_SIO.cs
    Execute Command           machine LoadPlatformDescription @${CURDIR}/escapement_pico2.repl
    Execute Command           sysbus LoadELF @${EXAMPLE}/build/${binary}.elf
    Execute Command           sysbus.cpu0 PC 0x20000000
    Execute Command           sysbus.cpu1 IsHalted true

Play The Exclusive Monitor Of The RP2350
    [Documentation]           Hooks the entry of the byte and word LL/SC functions the image
    ...                       holds on both cores, and the start of their exceptions, to
    ...                       rp2350_exclusive_monitor.py, which plays the global monitor of
    ...                       the chip with EXTEXCLALL set instead of Renode's.
    Execute Command           python "${MONITOR}; m.setup('global', 0)"
    FOR  ${size}  ${ll}  ${sc}  IN  1  OSUINT8_LL  OSUINT8_SC  4  OSUINT32_LL  OSUINT32_SC
        ${found}  ${lla}=     Run Keyword And Ignore Error  Execute Command  sysbus GetSymbolAddress "${ll}"
        IF  $found == "PASS"
            ${sca}=           Execute Command  sysbus GetSymbolAddress "${sc}"
            FOR  ${cpu}  IN  cpu0  cpu1
                Execute Command  sysbus.${cpu} AddHook ${lla.strip()} "${MONITOR}; m.ll(self, ${size})"
                Execute Command  sysbus.${cpu} AddHook ${sca.strip()} "${MONITOR}; m.sc(self, ${size})"
            END
        END
    END
    FOR  ${cpu}  IN  cpu0  cpu1
        Execute Command       sysbus.${cpu} AddHookAtInterruptBegin "${MONITOR}; m.exception(self)"
    END

Check The DVFS Driver
    [Documentation]           Hooks the writes to POWMAN's VREG and to CLK_SYS_CTRL to
    ...                       rp2350_dvfs_check.py.
    Execute Command           sysbus AddWatchpointHook 0x4010000C DoubleWord Write "${CHECK}; c.on_vreg(self, value)"
    Execute Command           sysbus AddWatchpointHook 0x4001003C DoubleWord Write "${CHECK}; c.on_clk_sys_ctrl(self, value)"

Monitor Count
    [Documentation]           One of the counts rp2350_exclusive_monitor.py keeps.
    [Arguments]               ${key}
    ${value}=                 Execute Command  python "${MONITOR}; print(m.get('${key}', 0))"
    ${value}=                 Convert To Integer  ${value.strip()}
    RETURN                    ${value}

Read Word
    [Documentation]           One 32-bit word of the emulated memory, as an integer.
    [Arguments]               ${address}
    ${value}=                 Execute Command  sysbus ReadDoubleWord ${address}
    ${value}=                 Convert To Integer  ${value.strip()}
    RETURN                    ${value}

*** Test Cases ***
The sleep gate releases the timer the bootrom left in reset
    [Documentation]           IdlePico2 built with make SLEEP_GATE=1, its idle task in SLEEP.
    ...                       The platform's RESET_DONE reads TIMER0 in reset until it is
    ...                       released through RESETS (the timer model itself counts
    ...                       regardless): OSInitSleepGate, run first, must write that
    ...                       release where the RP2350 has RESETS before it waits on it
    ...                       (#165). Its task of period 100 ms and its timer event 40 ms on
    ...                       must then run. Skipped on an image built without the gate,
    ...                       but failed when run with --variable SLEEP_GATE:1, as the CI's
    ...                       variant built for it does. Not built under KERNEL=PA.
    Skip If                   '${KERNEL}' == 'PA'  not built under KERNEL=PA
    Load Escapement           IdlePico2
    ${found}  ${_}=           Run Keyword And Ignore Error  Execute Command  sysbus GetSymbolAddress "OSInitSleepGate"
    IF  $found != "PASS" and '${SLEEP_GATE}' == '1'
        Fail                  IdlePico2 built without SLEEP_GATE=1, though SLEEP_GATE:1 was given
    END
    Skip If                   $found != "PASS"  IdlePico2 built without SLEEP_GATE=1
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    # The gate launches core 1 first, which under Renode takes a part of the run that
    # varies with the host: the run goes on by half seconds until five instances and four
    # events are counted, 6 s at most.
    FOR  ${step}  IN RANGE  12
        Execute Command       emulation RunFor "0.5"
        ${instances}=         Read Word  ${results + 4}
        ${events}=            Read Word  ${results + 12}
        IF  ${instances} >= 5 and ${events} >= 4  BREAK
    END
    Should Be True            ${instances} >= 5  ${instances} instances in 6 s, not 5
    Should Be True            ${events} >= 4  ${events} events in 6 s, not 4

The probe task runs every millisecond
    [Documentation]           TaskLEDPico2 toggles GPIO 4 from a task of period 1000 ticks of
    ...                       the 1 us timer: a 500 Hz square wave, 1 ms high, 1 ms low.
    Load Escapement           TaskLEDPico2

    ${probe}=                 Create LED Tester  sysbus.sio.probe

    # A virtual time run, not Start Emulation: the tester then starts at a set instant
    # of the pattern, not at one the host's speed decides; on the GitHub runners, the
    # first test of a suite once began mid-state and failed (2026-09-25).
    Execute Command           emulation RunFor "0.005"

    Assert LED Is Blinking    testDuration=0.1  onDuration=0.001  offDuration=0.001  tolerance=0.02  testerId=${probe}  pauseEmulation=true

The three periodic tasks are scheduled
    [Documentation]           The three other tasks, of periods 10, 20 and 60 ms, each raise
    ...                       their output on GPIO 25, 2 and 3 and lower it before ending.
    Load Escapement           TaskLEDPico2

    ${flag1}=                 Create LED Tester  sysbus.sio.led  defaultTimeout=0.25
    ${flag2}=                 Create LED Tester  sysbus.sio.flag2  defaultTimeout=0.25
    ${flag3}=                 Create LED Tester  sysbus.sio.flag3  defaultTimeout=0.25

    # No Start Emulation: the first check does it. Were it running, a LED turning on as
    # that check begins could leave a pause pending, and the next check would never end.
    Assert LED State          true   testerId=${flag1}  pauseEmulation=true
    Assert LED State          false  testerId=${flag1}  pauseEmulation=true
    Assert LED State          true   testerId=${flag2}  pauseEmulation=true
    Assert LED State          false  testerId=${flag2}  pauseEmulation=true
    Assert LED State          true   testerId=${flag3}  pauseEmulation=true
    Assert LED State          false  testerId=${flag3}  pauseEmulation=true

The UART echo answers
    [Documentation]           UARTEchoPico2 sends every byte received on UART0 back from its
    ...                       interrupt handler, interrupt 33, in the second word of the
    ...                       NVIC's registers.
    Load Escapement           UARTEchoPico2

    ${uart}=                  Create Terminal Tester  sysbus.uart0  defaultPauseEmulation=true

    Start Emulation

    Write Line To Uart        escapement  waitForEcho=false
    Wait For Prompt On Uart   escapement  testerId=${uart}

Two tasks send on the UART at once
    [Documentation]           UARTSendersPico2: a task of 10 ms sends lines of 15 "a" for 6 ms
    ...                       of each period, as fast as buffers come free, and a task of
    ...                       500 us a line of 7 "b" at each instance, preempting it. Over
    ...                       0.3 s every line on UART0 must be whole, and every line queued
    ...                       come out, but those still queued at the end. Priming the
    ...                       transmission at task level, a preempting task emptied the
    ...                       buffer the other was emptying (2026-09-29).
    Load Escapement           UARTSendersPico2
    ${out}=                   Evaluate  __import__('tempfile').mktemp(suffix='.txt')
    Execute Command           sysbus.uart0 CreateFileBackend @${out} true
    Execute Command           emulation RunFor "0.3"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${a}=                     Read Word  ${results + 4}
    ${b}=                     Read Word  ${results + 8}
    ${lines}=                 Evaluate  open(r'${out}', 'rb').read().split(b'\\n')[:-1]
    ${bad}=                   Evaluate  [l for l in $lines if l not in (b'a' * 15, b'b' * 7)]
    ${na}=                    Evaluate  $lines.count(b'a' * 15)
    ${nb}=                    Evaluate  $lines.count(b'b' * 7)
    Log To Console            ${a} lines of a and ${b} of b queued, ${na} and ${nb} whole on the port, ${bad.__len__()} not: ${bad[:3]}
    Should Be True            ${a} > 100 and ${b} > 100
    Should Be Empty           ${bad}
    Should Be True            0 <= ${a} + ${b} - ${na} - ${nb} <= 4

Timer events wake the event-driven tasks
    [Documentation]           TestTimerEventPico2: GPIO 2 high 1 ms every 5 ms and GPIO 3 high
    ...                       2 ms every 10 ms, the kernel's alarms timing the periods, the
    ...                       event manager on alarm 2 the high times.
    Load Escapement           TestTimerEventPico2

    ${flag1}=                 Create LED Tester  sysbus.sio.flag2
    ${flag2}=                 Create LED Tester  sysbus.sio.flag3

    # A virtual time run, not Start Emulation: the tester then starts at a set instant
    # of the pattern, not at one the host's speed decides; on the GitHub runners, the
    # first test of a suite once began mid-state and failed (2026-09-25).
    Execute Command           emulation RunFor "0.02"

    Assert LED Is Blinking    testDuration=0.1  onDuration=0.001  offDuration=0.004  tolerance=0.02  testerId=${flag1}  pauseEmulation=true
    Assert LED Is Blinking    testDuration=0.1  onDuration=0.002  offDuration=0.008  tolerance=0.02  testerId=${flag2}  pauseEmulation=true

Scheduling survives the 2^30 wrap of the kernel clock
    [Documentation]           The kernel counts time modulo 2^30 and shifts every temporal
    ...                       variable back when its counter wraps; the port rebuilds that
    ...                       wrap with ALARM1 of TIMER0, whose 64-bit counter never wraps.
    ...                       As in escapement_pico.robot, the timer runs at 1 GHz and
    ...                       TaskWrapPico2 scales its periods to match, which puts the
    ...                       boundary at 1.07 s of emulated time for an unchanged load.
    ...                       Every task must still run afterwards, and the probe, toggled
    ...                       every 50 ms, must keep its period within 2 %.
    Load Escapement           TaskWrapPico2
    Execute Command           sysbus.timer0 Frequency 1000000000

    ${flag1}=                 Create LED Tester  sysbus.sio.led  defaultTimeout=1
    ${flag2}=                 Create LED Tester  sysbus.sio.flag2  defaultTimeout=1
    ${flag3}=                 Create LED Tester  sysbus.sio.flag3  defaultTimeout=1
    ${probe}=                 Create LED Tester  sysbus.sio.probe

    # No Start Emulation: the first check does it. Were it running, a LED turning on as
    # that check begins could leave a pause pending, and the next check would never end.

    # Before the boundary: the three tasks are running normally.
    Assert LED State          true   testerId=${flag1}  pauseEmulation=true
    Assert LED State          true   testerId=${flag2}  pauseEmulation=true
    Assert LED State          true   testerId=${flag3}  pauseEmulation=true

    # Cross it, and check that the counter did (TIMERAWL of TIMER0).
    Execute Command           emulation RunFor "1.2"
    ${raw}=                   Execute Command  sysbus ReadDoubleWord 0x400B0028
    Should Be True            ${raw.strip()} > 0x40000000

    # After the boundary: every task must still be scheduled, the probe on time.
    Assert LED Is Blinking    testDuration=0.5  onDuration=0.05  offDuration=0.05  tolerance=0.02  testerId=${probe}  pauseEmulation=true
    Assert LED State          true   testerId=${flag1}  pauseEmulation=true
    Assert LED State          false  testerId=${flag1}  pauseEmulation=true
    Assert LED State          true   testerId=${flag2}  pauseEmulation=true
    Assert LED State          false  testerId=${flag2}  pauseEmulation=true
    Assert LED State          true   testerId=${flag3}  pauseEmulation=true
    Assert LED State          false  testerId=${flag3}  pauseEmulation=true

The 4-slot buffer crosses between the two cores
    [Documentation]           FourSlotCoresPico2 launches core 1 through the handshake of the
    ...                       bootrom, which the SIO model plays: bare code on core 1 writes
    ...                       records of eight equal words, rising, into a 4-slot buffer and a
    ...                       plain array, and a task on core 0 reads both 32 times a
    ...                       millisecond. Renode runs the two cores by turns, finely enough
    ...                       for the plain array to tear: in 200 ms of emulated time no read
    ...                       of the buffer may mix two records or go backwards, and the plain
    ...                       array, the negative control, must tear at least once. Under
    ...                       KERNEL=PA the reader runs every 2 ms, so half as many reads.
    Load Escapement           FourSlotCoresPico2

    Execute Command           emulation RunFor "0.2"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${written}=               Read Word  ${results}
    ${reads}=                 Read Word  ${results + 4}
    ${torn}=                  Read Word  ${results + 8}
    ${backwards}=             Read Word  ${results + 12}
    ${plain_torn}=            Read Word  ${results + 24}
    Should Be True            ${written} > 1000
    ${least}=                 Set Variable If  '${KERNEL}' == 'PA'  2500  5000
    Should Be True            ${reads} > ${least}
    Should Be Equal As Integers  ${torn}  0
    Should Be Equal As Integers  ${backwards}  0
    Should Be True            ${plain_torn} > 0

The 3-slot buffer crosses between the two cores
    [Documentation]           ThreeSlotCoresPico2 is FourSlotCoresPico2 with the 3-slot buffer,
    ...                       whose writer and reader hand a slot over with an LL/SC pair.
    ...                       Renode's own exclusives compare values and stall when both cores
    ...                       touch a reserved location, so the test plays the monitor of the
    ...                       RP2350 instead. No read may mix two records or go backwards, the
    ...                       plain array must tear, and the reader's SC must have failed
    ...                       through the writer's stores, which only that monitor does. A
    ...                       writer that may take the slot being read fails the test, and a
    ...                       reader that tries its SC once stalls it; the races that need the
    ...                       other core between an LL and its SC are the model's
    ...                       (test/model/threeslot.py): Renode seldom switches cores there.
    [Timeout]                 3 minutes
    Skip If                   '${KERNEL}' == 'PA'  not built under KERNEL=PA
    Load Escapement           ThreeSlotCoresPico2
    Play The Exclusive Monitor Of The RP2350

    Execute Command           emulation RunFor "0.2"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${written}=               Read Word  ${results}
    ${reads}=                 Read Word  ${results + 4}
    ${torn}=                  Read Word  ${results + 8}
    ${backwards}=             Read Word  ${results + 12}
    ${plain_torn}=            Read Word  ${results + 24}
    ${reader_failed}=         Monitor Count  sc0.failed
    ${cleared}=               Monitor Count  cleared.write0
    Should Be True            ${written} > 1000
    Should Be True            ${reads} > 5000
    Should Be Equal As Integers  ${torn}  0
    Should Be Equal As Integers  ${backwards}  0
    Should Be True            ${plain_torn} > 0
    Should Be True            ${reader_failed} > 0 and ${cleared} > 0

Tasks preempt one another inside the FIFO queue and a slot buffer
    [Documentation]           IPCPico2: a long task fills a FIFO queue and writes a 3-slot
    ...                       buffer, a short one of higher priority preempts it wherever it
    ...                       stands to put its own records and read the buffer once each
    ...                       time, and an event-driven task empties the queue. Every record
    ...                       must come out once and in order, the buffer never give a
    ...                       record twice, and no task find R8-R11 changed by a task that
    ...                       preempted it and ended. An operation preempted in the queue is
    ...                       completed by the task that preempts it: the hooks count the
    ...                       helpers of the queue entered for a descriptor far from the stack
    ...                       pointer, that is, on the stack of the preempted task, and some
    ...                       must be.
    Load Escapement           IPCPico2
    Execute Command           python "import System; System.AppDomain.CurrentDomain.SetData('helped', 0)"
    FOR  ${helper}  ${reg}  IN  FIFOEnqueueHelper  1  FIFODequeueHelper  2
        ${address}=           Execute Command  sysbus GetSymbolAddress "${helper}"
        Execute Command       sysbus.cpu0 AddHook ${address.strip()} "import System; d = System.AppDomain.CurrentDomain; des = int(str(self.GetRegisterUnsafe(${reg})), 0); sp = int(str(self.GetRegisterUnsafe(13)), 0); d.SetData('helped', (d.GetData('helped') or 0) + (1 if des - sp > 64 else 0))"
    END

    Execute Command           emulation RunFor "0.05"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${put0}=                  Read Word  ${results}
    ${put1}=                  Read Word  ${results + 4}
    ${taken0}=                Read Word  ${results + 8}
    ${taken1}=                Read Word  ${results + 12}
    ${out_of_order}=          Read Word  ${results + 16}
    ${slot_reads}=            Read Word  ${results + 24}
    ${slot_repeats}=          Read Word  ${results + 28}
    ${slot_torn}=             Read Word  ${results + 32}
    ${registers}=             Read Word  ${results + 36}
    ${helped}=                Execute Command  python "import System; print(System.AppDomain.CurrentDomain.GetData('helped') or 0)"
    ${helped}=                Convert To Integer  ${helped.strip()}
    Log To Console            put ${put0}+${put1}, taken ${taken0}+${taken1}, slot reads ${slot_reads}, helped ${helped}
    Should Be True            ${taken0} > 200 and ${taken1} > 10
    Should Be True            ${put0} - ${taken0} <= 8 and ${put1} - ${taken1} <= 8
    Should Be Equal As Integers  ${out_of_order}  0
    Should Be True            ${slot_reads} > 10
    Should Be Equal As Integers  ${slot_repeats}  0
    Should Be Equal As Integers  ${slot_torn}  0
    Should Be Equal As Integers  ${registers}  0
    Should Be True            ${helped} > 0

Every part of the endurance test runs without error
    [Documentation]           SoakPico2, the firmware of the endurance test (tools/soak.py),
    ...                       until its heartbeat is past two seconds: its marker set, every
    ...                       part active and none in error — the pulse on time, the queue
    ...                       in order, the buffers never torn nor repeated, the timer events
    ...                       on time, the heartbeat seeing every part move each second, the
    ...                       interrupt of alarm 3 putting records, and the stacks and the
    ...                       guard words intact.
    [Timeout]                 10 minutes
    Load Escapement           SoakPico2

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    # The kernel starts once core 1 has answered its launch, which under Renode takes a
    # part of the run that varies with the host (from 0 to over 1.5 s seen): the run goes
    # on by half seconds until the firmware has counted two, and the pulse is held to the
    # seconds it counted, one per heartbeat from its start.
    FOR  ${step}  IN RANGE  12
        Execute Command       emulation RunFor "0.5"
        ${seconds}=           Read Word  ${results + 4}
        IF  ${seconds} >= 2  BREAK
    END
    ${marker}=                Read Word  ${results}
    ${pulses}=                Read Word  ${results + 12}
    Should Be Equal As Integers  ${marker}  0x534F414B
    Should Be True            ${seconds} >= 2 and ${pulses} >= (${seconds} - 1) * 1000
    FOR  ${part}  IN RANGE  8
        ${activity}=          Read Word  ${results + 12 + 4 * ${part}}
        ${errors}=            Read Word  ${results + 44 + 4 * ${part}}
        Log To Console        part ${part}: ${activity} done, ${errors} errors
        Should Be True        ${activity} > 0
        Should Be Equal As Integers  ${errors}  0
    END

The endurance test drops optional instances, never a mandatory one
    [Documentation]           SoakFirmPico2, SoakPico2 with a (2,5)-firm task (SoakPico2.c), until its heartbeat
    ...                       is past two seconds:
    ...                       every part active and none in error, as SoakPico2's; the firm
    ...                       task's mandatory instances, two of each five, all run, some
    ...                       optional ones run and others are dropped, and no instance ends
    ...                       past its deadline nor bears a number other than the kernel's.
    ...                       The soft kernel only builds it.
    [Timeout]                 10 minutes
    ${built}=                 Evaluate  os.path.exists(r"${EXAMPLE}/build/SoakFirmPico2.elf")  modules=os
    Skip If                   not ${built}  built for the soft kernel only
    Load Escapement           SoakFirmPico2
    # A seed of its own: the phase of load it draws, 5,227 us of each 10 ms, is long
    # enough for the kernel to drop optional instances. Drawn from the clock, it came
    # with the time the image takes to start, low enough at times that it drops none.
    ${seed}=                  Execute Command  sysbus GetSymbolAddress "SoakSeed"
    Execute Command           sysbus WriteDoubleWord ${seed.strip()} 0

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    # The kernel starts once core 1 has answered its launch, as for SoakPico2 above.
    FOR  ${step}  IN RANGE  12
        Execute Command       emulation RunFor "0.5"
        ${seconds}=           Read Word  ${results + 4}
        IF  ${seconds} >= 2  BREAK
    END
    Should Be True            ${seconds} >= 2
    FOR  ${part}  IN RANGE  8
        ${activity}=          Read Word  ${results + 12 + 4 * ${part}}
        ${errors}=            Read Word  ${results + 44 + 4 * ${part}}
        Should Be True        ${activity} > 0
        Should Be Equal As Integers  ${errors}  0
    END
    ${firm}=                  Execute Command  sysbus GetSymbolAddress "Firm"
    ${firm}=                  Convert To Integer  ${firm.strip()}
    ${mandatory}=             Read Word  ${firm}
    ${optional}=              Read Word  ${firm + 4}
    ${dropped}=               Read Word  ${firm + 8}
    ${errors}=                Read Word  ${firm + 12}
    ${late}=                  Read Word  ${firm + 16}
    Log To Console            firm: ${mandatory} mandatory, ${optional} optional run, ${dropped} dropped, ${errors} errors, late max ${late} us
    # Two instances of each five mandatory, among all those seen, within the last few.
    ${total}=                 Evaluate  ${mandatory} + ${optional} + ${dropped}
    Should Be True            ${mandatory} > 0 and abs(5 * ${mandatory} - 2 * ${total}) <= 10
    Should Be True            ${optional} > 0 and ${dropped} > 0
    Should Be Equal As Integers  ${errors}  0
    Should Be True            ${late} <= 5000

The queue of Evéquoz crosses between the two cores
    [Documentation]           FIFOCoresPico2 runs the queue between the cores
    ...                       (Escapement_CoreQueue.c) with each core a producer and a
    ...                       consumer of the same two queues, as its model has them
    ...                       (test/model/fifo_mp.py), with the exclusive monitor of the
    ...                       RP2350 played. Each producer writes 500 records; once they are
    ...                       all taken, the two consumers must have taken each record of
    ...                       each producer once, whole, and in its producer's order, and
    ...                       each consumer records of both producers. Renode runs each core
    ...                       for a slice of 1 us here, and some SCs of each core must have
    ...                       failed through the other's stores: at its usual slice the two
    ...                       cores never overlap in the queue.
    [Timeout]                 3 minutes
    Skip If                   '${KERNEL}' == 'PA'  not built under KERNEL=PA
    Load Escapement           FIFOCoresPico2
    Play The Exclusive Monitor Of The RP2350
    Execute Command           emulation SetGlobalQuantum "0.000001"

    Execute Command           emulation RunFor "0.05"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    FOR  ${producer}  IN RANGE  2
        ${address}=           Evaluate  ${results} + 4 * ${producer}
        ${written}=           Read Word  ${address}
        Should Be Equal As Integers  ${written}  500
        ${taken}=             Set Variable  ${0}
        ${sum}=               Set Variable  ${0}
        ${squares}=           Set Variable  ${0}
        FOR  ${consumer}  IN RANGE  2
            ${base}=          Evaluate  ${results} + 8 + 32 * ${consumer}
            ${at}=            Evaluate  ${base} + 4 * ${producer}
            ${t}=             Read Word  ${at}
            ${s}=             Read Word  ${at + 8}
            ${q}=             Read Word  ${at + 16}
            Should Be True    ${t} > 0
            ${taken}=         Evaluate  ${taken} + ${t}
            ${sum}=           Evaluate  ${sum} + ${s}
            ${squares}=       Evaluate  ${squares} + ${q}
        END
        Log To Console        producer ${producer}: ${written} written, ${taken} taken
        Should Be Equal As Integers  ${taken}  500
        Should Be Equal As Integers  ${sum}  125250
        Should Be Equal As Integers  ${squares}  41791750
    END
    FOR  ${consumer}  IN RANGE  2
        ${base}=              Evaluate  ${results} + 8 + 32 * ${consumer}
        ${torn}=              Read Word  ${base + 24}
        ${out_of_order}=      Read Word  ${base + 28}
        Should Be Equal As Integers  ${torn}  0
        Should Be Equal As Integers  ${out_of_order}  0
    END
    ${cleared0}=              Monitor Count  cleared.write0
    ${cleared1}=              Monitor Count  cleared.write1
    Should Be True            ${cleared0} > 0 and ${cleared1} > 0

The litmus tests keep program order between the cores
    [Documentation]           LitmusPico2 runs store buffering, message passing and load
    ...                       buffering between the two cores, each with and without a DMB
    ...                       between its accesses. Renode runs each core in program order,
    ...                       so no test may end in its weak outcome: this checks the
    ...                       harness, whose results on the board say what the chip does
    ...                       (tools/pico2_check.py). Each core running for a slice of 1 us,
    ...                       both orders of the two cores must show in every test, or the
    ...                       rounds proved nothing.
    [Timeout]                 3 minutes
    Skip If                   '${KERNEL}' == 'PA'  not built under KERNEL=PA
    Load Escapement           LitmusPico2
    Execute Command           emulation SetGlobalQuantum "0.000001"

    Execute Command           emulation RunFor "0.05"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${marker}=                Read Word  ${results}
    Should Be Equal As Integers  ${marker}  0x4C544D53
    # SB, SB+DMB, MP, MP+DMB, LB, LB+DMB: the index of each one's weak outcome, and those
    # of the two outcomes of core 0 first and core 1 first.
    FOR  ${test}  ${weak}  ${a}  ${b}  IN  0  0  1  2  1  0  1  2  2  2  3  0  3  2  3  0
    ...                       4  3  1  2  5  3  1  2
        ${base}=              Evaluate  ${results} + 4 + 20 * ${test}
        ${rounds}=            Read Word  ${base}
        ${weak_seen}=         Read Word  ${base + 4 + 4 * ${weak}}
        ${first}=             Read Word  ${base + 4 + 4 * ${a}}
        ${second}=            Read Word  ${base + 4 + 4 * ${b}}
        Log To Console        test ${test}: ${rounds} rounds, weak ${weak_seen}, orders ${first} ${second}
        Should Be True        ${rounds} > 100
        Should Be Equal As Integers  ${weak_seen}  0
        Should Be True        ${first} > 0 and ${second} > 0
    END

Tasks are created and deleted while the kernel runs
    [Documentation]           LiveTasksPico2, built by make LIVE=4 only: a manager of 2 ms
    ...                       creates and deletes four workers of the pool in turn, one of them
    ...                       deleting itself, for 2 s. Every instance of a worker must start
    ...                       within 200 us of its due time, none be due after its deletion,
    ...                       the kernel answer each call as expected, a fifth worker be
    ...                       refused with the four slots full, and the four blocks of the
    ...                       pool be the only ones handed out.
    ${built}=                 Evaluate  os.path.exists(r"${EXAMPLE}/build/LiveTasksPico2.elf")  modules=os
    Skip If                   not ${built}  built by make LIVE=4 only
    Load Escapement           LiveTasksPico2

    Execute Command           emulation RunFor "2"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${cycles}=                Execute Command  sysbus ReadDoubleWord ${results}
    ${cycles}=                Convert To Integer  ${cycles.strip()}
    ${created}=               Execute Command  sysbus ReadDoubleWord ${results + 4}
    ${created}=               Convert To Integer  ${created.strip()}
    ${deleted}=               Execute Command  sysbus ReadDoubleWord ${results + 8}
    ${deleted}=               Convert To Integer  ${deleted.strip()}
    ${releases}=              Execute Command  sysbus ReadDoubleWord ${results + 12}
    ${releases}=              Convert To Integer  ${releases.strip()}
    ${refused}=               Execute Command  sysbus ReadDoubleWord ${results + 16}
    ${refused}=               Convert To Integer  ${refused.strip()}
    ${late}=                  Execute Command  sysbus ReadDoubleWord ${results + 20}
    ${late}=                  Convert To Integer  ${late.strip()}
    ${ghosts}=                Execute Command  sysbus ReadDoubleWord ${results + 24}
    ${ghosts}=                Convert To Integer  ${ghosts.strip()}
    ${errors}=                Execute Command  sysbus ReadDoubleWord ${results + 28}
    ${errors}=                Convert To Integer  ${errors.strip()}
    ${blocks}=                Execute Command  sysbus ReadDoubleWord ${results + 32}
    ${blocks}=                Convert To Integer  ${blocks.strip()}
    ${fifths}=                Execute Command  sysbus ReadDoubleWord ${results + 36}
    ${fifths}=                Convert To Integer  ${fifths.strip()}
    Log To Console            ${cycles} cycles, created ${created}, deleted ${deleted}, ${releases} releases, refused ${refused}, late ${late}, ghosts ${ghosts}, errors ${errors}, ${blocks} blocks, ${fifths} fifths
    # 2 s of the manager's 2 ms; a slot visited every 8 ms, deleted or created in turn.
    Should Be True            ${cycles} >= 990
    Should Be True            ${created} >= 300 and ${deleted} >= 300
    Should Be True            ${releases} >= 2000
    Should Be True            ${fifths} > 0
    Should Be Equal As Integers  ${refused}  0
    Should Be Equal As Integers  ${late}  0
    Should Be Equal As Integers  ${ghosts}  0
    Should Be Equal As Integers  ${errors}  0
    Should Be Equal As Integers  ${blocks}  4

The power-aware kernel scales the frequency
    [Documentation]           Under the power-aware kernel the tasks of TaskLEDPico2, which
    ...                       declare their execution times, leave the core idle most of the
    ...                       time, and the kernel lowers the frequency whenever the deadlines
    ...                       allow. Write hooks (rp2350_dvfs_check.py) count the switches of
    ...                       clk_sys and the operating points of the PLL it takes, and check
    ...                       that the core voltage stays at 1.10 V, the only one the
    ...                       datasheet guarantees. The emulated core does not slow down with
    ...                       clk_sys: this proves the registers are driven, not that any
    ...                       energy is saved.
    Skip If                   '${KERNEL}' != 'PA'  built without the power-aware kernel
    Load Escapement           TaskLEDPico2
    Check The DVFS Driver
    Create Log Tester         0

    Execute Command           emulation RunFor "0.1"

    Should Not Be In Log      non existing peripheral at 0x40100
    ${others}=                Read Word  0x40100104
    Should Be Equal As Integers  ${others}  0
    ${switches}=              Read Word  0x40100100
    # DRA gives a task only the time left by instances of earlier deadline that have
    # ended, and in TaskLEDPico2 nothing is left to it: it keeps the fastest speed, as on
    # the Pico.
    IF  '${POWER}' == 'DRA'
        Should Be Equal As Integers  ${switches}  0
        Pass Execution        DRA had nothing to reclaim and kept the fastest speed
    END
    Should Be True            ${switches} >= 100
    # Both operating points on the PLL, 75 and 150 MHz, are taken.
    ${speeds}=                Read Word  0x40100108
    Should Be Equal As Integers  ${speeds}  6
