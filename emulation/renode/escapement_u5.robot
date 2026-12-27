# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The STM32U5 port on a platform of our own (escapement_u5.repl), the checks of
# escapement_pico2.robot that its examples allow. The platform acknowledges every clock
# switch without checking it: these tests say that the kernel runs and schedules on a
# Cortex-M33 with the timers, the USART and the GPIO of the STM32U585, not that the clocks
# are programmed right, which only the board can say.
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
Library                       link_frame.py

*** Variables ***
${EXAMPLE}                    ${CURDIR}/../../Escapement/CORTEX-Mx/STM32U5/Examples/uno-q
${NUCLEO}                     ${CURDIR}/../../Escapement/CORTEX-Mx/STM32U5/Examples/nucleo-u575

*** Keywords ***
Load Escapement
    [Documentation]           Loads a firmware into SRAM, as tools/unoq_load.sh does on the board,
    ...                       and starts it at its reset handler with the stack pointer of its
    ...                       vector table, which is what the entry code at the head of the
    ...                       image does there (Escapement_RamEntry.S).
    [Arguments]               ${binary}  ${platform}=escapement_u5.repl  ${example}=${EXAMPLE}
    Execute Command           mach create "uno_q"
    Execute Command           path add @${CURDIR}
    Execute Command           include @${CURDIR}/Escapement_STM32_Timer.cs
    Execute Command           include @${CURDIR}/Escapement_STM32L0_LpTimer.cs
    Execute Command           machine LoadPlatformDescription @${CURDIR}/${platform}
    Execute Command           sysbus LoadELF @${example}/build/${binary}.elf
    ${table}=                 Execute Command  sysbus GetSymbolAddress "CortexMxVectorTable"
    Execute Command           sysbus.cpu VectorTableOffset ${table.strip()}

Send On LPUART1
    [Documentation]           Bytes into LPUART1 as Linux sends them, all at once.
    [Arguments]               @{bytes}
    FOR  ${byte}  IN  @{bytes}
        Execute Command       sysbus.lpuart1 WriteChar ${byte}
    END

Read Word
    [Documentation]           One 32-bit word of the emulated memory, as an integer.
    [Arguments]               ${address}
    ${value}=                 Execute Command  sysbus ReadDoubleWord ${address}
    ${value}=                 Convert To Integer  ${value.strip()}
    RETURN                    ${value}

*** Test Cases ***
The probe task runs every millisecond
    [Documentation]           TaskLEDU5 toggles D12, PB14, from a task of period 1000 ticks of the
    ...                       1 us timer: a 500 Hz square wave, 1 ms high, 1 ms low.
    Load Escapement           TaskLEDU5

    ${probe}=                 Create LED Tester  sysbus.gpioPortB.probe

    # A virtual time run, not Start Emulation: the tester then starts at a set instant
    # of the pattern, not at one the host's speed decides (escapement_pico2.robot).
    Execute Command           emulation RunFor "0.005"

    Assert LED Is Blinking    testDuration=0.1  onDuration=0.001  offDuration=0.001  tolerance=0.02  testerId=${probe}  pauseEmulation=true

The three periodic tasks are scheduled
    [Documentation]           The three other tasks, of periods 10, 20 and 60 ms, each raise
    ...                       their output on LED3, LED4 and D13, and put it out
    ...                       before ending.
    Load Escapement           TaskLEDU5

    ${flag1}=                 Create LED Tester  sysbus.gpioPortH.flag1  defaultTimeout=0.25
    ${flag2}=                 Create LED Tester  sysbus.gpioPortH.flag2  defaultTimeout=0.25
    ${flag3}=                 Create LED Tester  sysbus.gpioPortB.flag3  defaultTimeout=0.25

    # No Start Emulation: the first check does it. Were it running, a LED turning on as
    # that check begins could leave a pause pending, and the next check would never end.
    # Flags 1 and 2 are active low, lit from the reset to their setup: off first.
    Assert LED State          false  testerId=${flag1}  pauseEmulation=true
    Assert LED State          false  testerId=${flag2}  pauseEmulation=true
    Assert LED State          true   testerId=${flag1}  pauseEmulation=true
    Assert LED State          false  testerId=${flag1}  pauseEmulation=true
    Assert LED State          true   testerId=${flag2}  pauseEmulation=true
    Assert LED State          false  testerId=${flag2}  pauseEmulation=true
    Assert LED State          true   testerId=${flag3}  pauseEmulation=true
    Assert LED State          false  testerId=${flag3}  pauseEmulation=true

The UART echo answers
    [Documentation]           UARTEchoU5 sends every byte received on USART1 back from its
    ...                       interrupt handler, interrupt 61, in the second word of the
    ...                       NVIC's registers.
    Load Escapement           UARTEchoU5

    ${uart}=                  Create Terminal Tester  sysbus.usart1  defaultPauseEmulation=true

    Start Emulation

    Write Line To Uart        escapement  waitForEcho=false
    Wait For Prompt On Uart   escapement  testerId=${uart}

Timer events wake the event-driven tasks
    [Documentation]           TestTimerEventU5: LED3 on 1 ms every 5 ms and LED4 on 2 ms every
    ...                       10 ms, the kernel's TIM2 timing the periods, the event manager on
    ...                       TIM5 the high times.
    Load Escapement           TestTimerEventU5

    ${flag1}=                 Create LED Tester  sysbus.gpioPortH.flag1
    ${flag2}=                 Create LED Tester  sysbus.gpioPortH.flag2

    Execute Command           emulation RunFor "0.02"

    Assert LED Is Blinking    testDuration=0.1  onDuration=0.001  offDuration=0.004  tolerance=0.02  testerId=${flag1}  pauseEmulation=true
    Assert LED Is Blinking    testDuration=0.1  onDuration=0.002  offDuration=0.008  tolerance=0.02  testerId=${flag2}  pauseEmulation=true

LPTIM1 counts the crystal of 32.768 kHz
    [Documentation]           TestLPTimerU5: LPTIM1 on the LSE against TIM2, every 250 ms for
    ...                       3 s, 32768 ticks for 1,000,000 us, and the compare it sets each
    ...                       time found reached at the next.
    Load Escapement           TestLPTimerU5
    Execute Command           emulation RunFor "3"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${instances}=             Read Word  ${results + 4}
    ${ticks}=                 Read Word  ${results + 8}
    ${micros}=                Read Word  ${results + 12}
    ${missed}=                Read Word  ${results + 16}
    ${nolse}=                 Read Word  ${results + 20}
    Log To Console            ${instances} instances, ${ticks} ticks for ${micros} us
    Should Be True            ${instances} >= 10
    Should Be Equal As Integers  ${nolse}  0
    Should Be Equal As Integers  ${missed}  0
    Should Be True            abs(${ticks} * 1000000 - ${micros} * 32768) <= ${micros} * 32768 / 1000

The idle task sleeps in Stop 2 on LPTIM1
    [Documentation]           SleepU5: the idle task arms LPTIM1 short of each 100 ms period,
    ...                       stops TIM2, sleeps, and moves TIM2 on by what LPTIM1 counted.
    ...                       The platform never reports Stop 2 entered (PWR_SR.STOPF), so the
    ...                       clock is not restarted here, which the board checks; the
    ...                       sleeps, the wake-up and the time carried over are the port's,
    ...                       TIM5 carried with TIM2 for a timer event 40 ms into each period.
    Load Escapement           SleepU5
    Execute Command           emulation RunFor "3"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${instances}=             Read Word  ${results + 4}
    ${ticks}=                 Read Word  ${results + 8}
    ${micros}=                Read Word  ${results + 12}
    ${jitter}=                Read Word  ${results + 16}
    ${late}=                  Read Word  ${results + 28}
    ${nolse}=                 Read Word  ${results + 32}
    ${events}=                Read Word  ${results + 36}
    ${eventoff}=              Read Word  ${results + 40}
    Log To Console            ${instances} instances, ${ticks} ticks for ${micros} us, gap off by ${jitter} us at most, ${events} events off by ${eventoff} us at most
    Should Be True            ${instances} >= 25
    Should Be Equal As Integers  ${nolse}  0
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${jitter} <= 5
    Should Be True            ${events} >= ${instances}
    Should Be True            ${eventoff} <= 20
    Should Be True            abs(${ticks} * 1000000 - ${micros} * 32768) <= ${micros} * 32768 / 10000

The wake-up from Stop 2 takes PLL1 back to the HSE
    [Documentation]           SleepU5 on a platform that enters Stop 2 (escapement_u5_stop2.repl),
    ...                       the HSE starting at the tenth read of RCC_CR after each wake-up,
    ...                       within the 64 ticks of LPTIM1 the port waits: every wake-up takes
    ...                       PLL1 back to the HSE, none missed it, none is late, and the MSIS
    ...                       stays in range 4. Each sleeps the margin on the MSIS once the HSE
    ...                       is up, but the 500 us kept to raise the clock (SlowSleep).
    Load Escapement           SleepU5  escapement_u5_stop2.repl
    Execute Command           sysbus WriteDoubleWord 0x46020FFC 10
    Execute Command           emulation RunFor "3"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${counts}=                Execute Command  sysbus GetSymbolAddress "Counts"
    ${counts}=                Convert To Integer  ${counts.strip()}
    ${slow}=                  Read Word  ${counts + 20}
    ${instances}=             Read Word  ${results + 4}
    ${jitter}=                Read Word  ${results + 16}
    ${entries}=               Read Word  ${results + 20}
    ${wake}=                  Read Word  ${results + 24}
    ${late}=                  Read Word  ${results + 28}
    ${missed}=                Read Word  ${results + 56}
    ${cfgr}=                  Read Word  0x46020C28
    ${icscr1}=                Read Word  0x46020C08
    Log To Console            ${instances} instances, ${entries} into Stop 2, longest wake-up ${wake} ticks, ${missed} the HSE missed, ${slow} slept on the MSIS
    Should Be True            ${instances} >= 25
    Should Be True            ${entries} >= ${instances}
    Should Be Equal As Integers  ${missed}  0
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${jitter} <= 5
    Should Be True            ${wake} < 64
    Should Be Equal As Integers  ${{ ${cfgr} & 3 }}  3
    Should Be Equal As Integers  ${{ (${icscr1} >> 28) & 0xF }}  0
    # Counts holds the idle task's counts at every instant, Results only at each report.
    Should Be True            ${slow} >= ${entries}

A wake-up the HSE misses goes on the MSIS, and the next tries the HSE again
    [Documentation]           The same, the HSE never starting after a wake-up: the port waits
    ...                       64 ticks of LPTIM1, 1.95 ms, then takes PLL1 onto the MSIS of range 2
    ...                       for that wake-up, its wait states for the SRAM set before each
    ...                       Stop 2 from then on, and tries the HSE again at the next, which
    ...                       takes it once it starts; no wake-up comes late of the 3 ms
    ...                       allowed. Until 2026-10-02 the wait
    ...                       had no bound but the 20 ms of reset, interrupts masked, after
    ...                       which the chip gave the HSE up for good.
    Load Escapement           SleepU5  escapement_u5_stop2.repl
    Execute Command           emulation RunFor "3"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${instances}=             Read Word  ${results + 4}
    ${jitter}=                Read Word  ${results + 16}
    ${entries}=               Read Word  ${results + 20}
    ${wake}=                  Read Word  ${results + 24}
    ${late}=                  Read Word  ${results + 28}
    ${missed}=                Read Word  ${results + 56}
    ${cr}=                    Read Word  0x46020C00
    ${cfgr}=                  Read Word  0x46020C28
    ${icscr1}=                Read Word  0x46020C08
    ${sram}=                  Read Word  0x40026000
    Log To Console            ${instances} instances, ${entries} into Stop 2, longest wake-up ${wake} ticks, ${missed} the HSE missed
    Should Be True            ${instances} >= 25
    Should Be True            ${entries} >= ${instances}
    # Every wake-up tried the HSE again, and missed it.
    Should Be Equal As Integers  ${missed}  ${entries}
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${jitter} <= 5
    Should Be True            64 <= ${wake} < 98
    # Running on PLL1 from the MSIS of range 2, M = 3, the HSE left off, the SRAM at 0
    # wait states in range 1.
    Should Be Equal As Integers  ${{ ${cfgr} & 3 }}  1
    Should Be Equal As Integers  ${{ (${cfgr} >> 8) & 0xF }}  2
    Should Be Equal As Integers  ${{ (${cr} >> 16) & 1 }}  0
    Should Be Equal As Integers  ${{ (${icscr1} >> 28) & 0xF }}  2
    Should Be Equal As Integers  ${{ (${sram} >> 16) & 7 }}  0
    # The HSE starting again, the next wake-up takes it: before 2026-10-02 the chip gave
    # it up for good after one miss. The MSIS stays in range 2, and the SRAM's wait state
    # is still set before each Stop 2, then taken off in range 1.
    Execute Command           sysbus WriteDoubleWord 0x46020FFC 10
    Execute Command           emulation RunFor "0.5"
    ${late}=                  Read Word  ${results + 28}
    ${cfgr}=                  Read Word  0x46020C28
    ${sram}=                  Read Word  0x40026000
    Should Be Equal As Integers  ${late}  0
    Should Be Equal As Integers  ${{ ${cfgr} & 3 }}  3
    Should Be Equal As Integers  ${{ (${sram} >> 16) & 7 }}  0

Without the HSE, every wake-up from Stop 2 takes PLL1 on the MSIS
    [Documentation]           SleepNoHSEU5, SleepU5 built with OS_NO_HSE, on a platform that
    ...                       enters Stop 2 (escapement_u5_stop2.repl): the path of a board
    ...                       without the HSE, which neither U5 board on the bench runs, both
    ...                       having theirs. The HSE is never turned on, PLL1 takes the MSIS of
    ...                       range 2 at start and at every wake-up without waiting for an HSE,
    ...                       and every period and event keeps its time.
    Load Escapement           SleepNoHSEU5  escapement_u5_stop2.repl
    Execute Command           emulation RunFor "3"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${instances}=             Read Word  ${results + 4}
    ${jitter}=                Read Word  ${results + 16}
    ${entries}=               Read Word  ${results + 20}
    ${wake}=                  Read Word  ${results + 24}
    ${late}=                  Read Word  ${results + 28}
    ${events}=                Read Word  ${results + 36}
    ${eventoff}=              Read Word  ${results + 40}
    ${missed}=                Read Word  ${results + 56}
    ${cr}=                    Read Word  0x46020C00
    ${cfgr}=                  Read Word  0x46020C28
    ${icscr1}=                Read Word  0x46020C08
    ${sram}=                  Read Word  0x40026000
    Log To Console            ${instances} instances, ${entries} into Stop 2, longest wake-up ${wake} ticks, ${missed} the HSE missed
    Should Be True            ${instances} >= 25
    Should Be True            ${entries} >= ${instances}
    Should Be Equal As Integers  ${missed}  0
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${jitter} <= 5
    Should Be True            ${events} >= ${instances}
    Should Be True            ${eventoff} <= 20
    # No wait for an HSE: the wake-up well under the 64 ticks the port allows it.
    Should Be True            ${wake} < 32
    # The HSE never on; PLL1 from the MSIS (1), M = 3, the MSIS in range 2, and the SRAM
    # at 0 wait states in range 1.
    Should Be Equal As Integers  ${{ (${cr} >> 16) & 1 }}  0
    Should Be Equal As Integers  ${{ ${cfgr} & 3 }}  1
    Should Be Equal As Integers  ${{ (${cfgr} >> 8) & 0xF }}  2
    Should Be Equal As Integers  ${{ (${icscr1} >> 28) & 0xF }}  2
    Should Be Equal As Integers  ${{ (${sram} >> 16) & 7 }}  0

A byte on LPUART1 keeps the idle task out of Stop 2 for the window
    [Documentation]           SleepU5 on a platform that enters Stop 2: a wake-up byte sent 50 ms
    ...                       into a period, the chip in Stop 2 since the event at 40 ms, wakes
    ...                       it, and the idle task stays in Sleep for the window after it,
    ...                       20 ms, TIM2 running, for the bytes of a message to come on a
    ...                       running clock (docs/roadmap.md, item 6); LPTIM1 ends the window
    ...                       and the idle task enters Stop 2 again before the next period,
    ...                       TIM2 standing still. Without the window it went back into Stop 2
    ...                       as soon as the byte was read.
    Load Escapement           SleepU5  escapement_u5_stop2.repl
    Execute Command           sysbus WriteDoubleWord 0x46020FFC 10
    ${counts}=                Execute Command  sysbus GetSymbolAddress "Counts"
    ${counts}=                Convert To Integer  ${counts.strip()}
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    Execute Command           emulation RunFor "1.05"
    ${entries}=               Read Word  ${counts}
    Execute Command           sysbus.lpuart1 WriteChar 0
    # Within the window: TIM2 runs.
    Execute Command           emulation RunFor "0.014"
    ${a}=                     Read Word  0x40000024
    Execute Command           emulation RunFor "0.001"
    ${b}=                     Read Word  0x40000024
    Should Be True            ${b} - ${a} > 900
    # Past it: Stop 2 again, TIM2 standing still, the sleep held once.
    Execute Command           emulation RunFor "0.010"
    ${a}=                     Read Word  0x40000024
    Execute Command           emulation RunFor "0.001"
    ${b}=                     Read Word  0x40000024
    Should Be Equal As Integers  ${a}  ${b}
    ${held}=                  Read Word  ${counts + 16}
    Should Be True            ${held} >= 1
    # The entry into Stop 2 is counted on waking, before the next period.
    Execute Command           emulation RunFor "0.030"
    ${after}=                 Read Word  ${counts}
    ${late}=                  Read Word  ${counts + 8}
    Should Be Equal As Integers  ${after}  ${entries + 2}
    Should Be Equal As Integers  ${late}  0

Bytes on LPUART1 every 10 ms keep the idle task out of Stop 2
    [Documentation]           SleepU5 on a platform that enters Stop 2, sent a wake-up byte then a
    ...                       frame of 47 bytes, a byte every 10 ms, half a second, less than
    ...                       the window apart: the idle task never enters Stop 2 meanwhile and
    ...                       every byte is received in order, none dropped; once they stop,
    ...                       it enters Stop 2 again, and no period was late.
    Load Escapement           SleepU5  escapement_u5_stop2.repl
    Execute Command           sysbus WriteDoubleWord 0x46020FFC 10
    ${counts}=                Execute Command  sysbus GetSymbolAddress "Counts"
    ${counts}=                Convert To Integer  ${counts.strip()}
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${frame}=                 Link Frame  0  47
    Execute Command           emulation RunFor "1.003"
    Execute Command           sysbus.lpuart1 WriteChar 0
    Execute Command           emulation RunFor "0.001"
    ${entries}=               Read Word  ${counts}
    FOR  ${byte}  IN  @{frame}
        Execute Command       emulation RunFor "0.010"
        Execute Command       sysbus.lpuart1 WriteChar ${byte}
    END
    Execute Command           emulation RunFor "0.001"
    ${during}=                Read Word  ${counts}
    ${held}=                  Read Word  ${counts + 16}
    ${received}=              Read Word  ${results + 44}
    ${errors}=                Read Word  ${results + 48}
    ${dropped}=               Read Word  ${results + 64}
    Log To Console            ${during} - ${entries} entries into Stop 2 during the bytes, ${held} sleeps held, ${received} bytes received
    Should Be Equal As Integers  ${during}  ${entries}
    Should Be True            ${held} >= 10
    Should Be Equal As Integers  ${received}  47
    Should Be Equal As Integers  ${errors}  0
    Should Be Equal As Integers  ${dropped}  0
    Execute Command           emulation RunFor "0.5"
    ${after}=                 Read Word  ${counts}
    ${late}=                  Read Word  ${counts + 8}
    Should Be True            ${after} >= ${entries} + 8
    Should Be Equal As Integers  ${late}  0

A wake-up byte that comes out wrong is dropped with the frames it spoils
    [Documentation]           SleepU5's link at 115,200 baud: the byte that wakes the chip from
    ...                       Stop 2 is sampled while HSI16 starts and may come out as anything
    ...                       (Escapement_UART.c). Sent as 0x5A instead of 0x00, 50 ms into a
    ...                       period, it ends as a frame of its own at the 0x00 that opens the
    ...                       next, too short, and is dropped; the frame after it 5 ms later is
    ...                       received whole, one with its CRC wrong is dropped, and the count
    ...                       goes on in the frame after, none out of it.
    Load Escapement           SleepU5  escapement_u5_stop2.repl
    Execute Command           sysbus WriteDoubleWord 0x46020FFC 10
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${first}=                 Link Frame  0  10
    ${bad}=                   Link Frame  10  10  bad_crc=True
    ${second}=                Link Frame  10  20
    Execute Command           emulation RunFor "1.05"
    Execute Command           sysbus.lpuart1 WriteChar 0x5A
    Execute Command           emulation RunFor "0.005"
    Send On LPUART1           @{first}
    Execute Command           emulation RunFor "0.005"
    Send On LPUART1           @{bad}
    Execute Command           emulation RunFor "0.005"
    Send On LPUART1           @{second}
    Execute Command           emulation RunFor "0.005"
    ${received}=              Read Word  ${results + 44}
    ${errors}=                Read Word  ${results + 48}
    ${overruns}=              Read Word  ${results + 52}
    ${dropped}=               Read Word  ${results + 64}
    Log To Console            ${received} bytes received, ${errors} out of the count, ${dropped} frames dropped
    Should Be Equal As Integers  ${received}  30
    Should Be Equal As Integers  ${errors}  0
    Should Be Equal As Integers  ${overruns}  0
    Should Be Equal As Integers  ${dropped}  2

The idle task sleeps across the 2^30 wrap of the kernel clock
    [Documentation]           SleepWrapU5, SleepU5 with its times a thousand times longer, on
    ...                       TIM2, TIM5 and LPTIM1 a thousand times faster: 2.5 s cross the
    ...                       wrap at 2^30 twice while the idle task sleeps on LPTIM1 and
    ...                       moves TIM2 and TIM5 on, in ticks of a nanosecond, its margins
    ...                       scaled with them. Every start one period after the last within
    ...                       5 us, none late, and every timer event within 20 us of its
    ...                       time, as tools/unoq_sleep.py asks of the board: the core is not
    ...                       faster, and the event task's start takes as long as there.
    Load Escapement           SleepWrapU5  escapement_u5_wrap.repl
    Execute Command           emulation RunFor "2.5"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${instances}=             Read Word  ${results + 4}
    ${ticks}=                 Read Word  ${results + 8}
    ${micros}=                Read Word  ${results + 12}
    ${jitter}=                Read Word  ${results + 16}
    ${late}=                  Read Word  ${results + 28}
    ${nolse}=                 Read Word  ${results + 32}
    ${events}=                Read Word  ${results + 36}
    ${eventoff}=              Read Word  ${results + 40}
    ${entries}=               Read Word  ${results + 20}
    Log To Console            ${instances} instances, ${entries} into Stop 2, ${late} late, gap off by ${jitter} ns at most, ${events} events off by ${eventoff} ns at most
    Should Be True            ${instances} >= 20
    Should Be Equal As Integers  ${nolse}  0
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${jitter} <= 5000
    Should Be True            ${events} >= ${instances}
    Should Be True            ${eventoff} <= 20000

The largest margin does not sleep past an event just past the shortest wait
    [Documentation]           Stop2MarginU5: the idle task's margin in Stop 2 at the largest
    ...                       OSSetStop2Wake takes, and a timer event 4,950 to 5,350 us off, by
    ...                       steps of 5 us: every event within 50 us of its time, none counted
    ...                       late, and Stop 2 entered more often than there are events: up to
    ...                       the next period each time, and before the event when it is far
    ...                       enough past the margin. LPTIM1's alarm a tick away was met before
    ...                       the sleep and cleared: the chip slept 2 s, which the kernel's
    ...                       clock lost, and 11 events came in place of 174 (#283).
    Load Escapement           Stop2MarginU5  escapement_u5_stop2.repl
    Execute Command           emulation RunFor "3.5"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${marker}=                Read Word  ${results}
    ${events}=                Read Word  ${results + 4}
    ${off}=                   Read Word  ${results + 8}
    ${entries}=               Read Word  ${results + 12}
    ${late}=                  Read Word  ${results + 16}
    ${nolse}=                 Read Word  ${results + 20}
    Log To Console            ${events} events, off by ${off} us at most, ${entries} into Stop 2, ${late} past their event
    Should Be Equal As Integers  ${marker}  0x534D5247
    Should Be Equal As Integers  ${nolse}  0
    Should Be True            ${events} >= 160
    Should Be True            ${entries} > ${events}
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${off} <= 50

The idle task sleeps up to the wrap when an arrival lies beyond it
    [Documentation]           Stop2EventWrapU5: an event-driven task of 300 ms, signalled 10 ms
    ...                       after each start, waits for the rest of its period in the arrival
    ...                       queue, its time beyond the 2^30 wrap for the period that crosses
    ...                       it, which the kernel arms TIM2's compare with. The idle task, in
    ...                       Stop 2 on LPTIM1, must sleep no further than the wrap: TIM2, the
    ...                       kernel's time, and TIM5, both moved on by what LPTIM1 counted,
    ...                       must drift apart by as much over the period across the wrap as
    ...                       over the others, within 5 us, and every start come one period
    ...                       after the last. Scaled as SleepWrapU5, in ns. Slept past the wrap,
    ...                       TIM2 lost 1.5 ms of that period (2026-09-29).
    Load Escapement           Stop2EventWrapU5  escapement_u5_wrap.repl
    Execute Command           emulation RunFor "2.5"
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${marker}=                Read Word  ${results}
    ${instances}=             Read Word  ${results + 4}
    ${gapoff}=                Read Word  ${results + 8}
    ${skewmin}=               Read Word  ${results + 12}
    ${skewmax}=               Read Word  ${results + 16}
    ${spread}=                Evaluate  ((${skewmax} - ${skewmin}) & 0xFFFFFFFF)
    ${entries}=               Read Word  ${results + 20}
    ${late}=                  Read Word  ${results + 24}
    ${nolse}=                 Read Word  ${results + 28}
    Log To Console            ${instances} instances, ${late} late, gap off by ${gapoff} ns at most, TIM5 less TIM2 over a period spread over ${spread} ns
    Should Be Equal As Integers  ${marker}  0x53574556
    Should Be True            ${instances} >= 6
    Should Be Equal As Integers  ${nolse}  0
    Should Be True            ${gapoff} <= 5000
    Should Be True            ${spread} <= 5000

Scheduling survives the 2^30 wrap of the kernel clock
    [Documentation]           The kernel counts time modulo 2^30 and shifts every temporal
    ...                       variable back when its counter wraps, which TIM2 does at 2^30.
    ...                       As in escapement_pico2.robot, the timer runs 1000 times faster
    ...                       (escapement_u5_wrap.repl) and TaskWrapU5 scales its periods to
    ...                       match, which puts the boundary at 1.07 s of emulated time for
    ...                       an unchanged load.
    ...                       Every task must still run afterwards, and the probe, toggled
    ...                       every 50 ms, must keep its period within 2 %.
    Load Escapement           TaskWrapU5  escapement_u5_wrap.repl

    ${flag1}=                 Create LED Tester  sysbus.gpioPortH.flag1  defaultTimeout=1
    ${flag2}=                 Create LED Tester  sysbus.gpioPortH.flag2  defaultTimeout=1
    ${flag3}=                 Create LED Tester  sysbus.gpioPortB.flag3  defaultTimeout=1
    ${probe}=                 Create LED Tester  sysbus.gpioPortB.probe

    # No Start Emulation: the first check does it. Were it running, a LED turning on as
    # that check begins could leave a pause pending, and the next check would never end.
    # Flags 1 and 2 are active low, lit from the reset to their setup: off first.
    Assert LED State          false  testerId=${flag1}  pauseEmulation=true
    Assert LED State          false  testerId=${flag2}  pauseEmulation=true

    # Before the boundary: the three tasks are running normally.
    Assert LED State          true   testerId=${flag1}  pauseEmulation=true
    Assert LED State          true   testerId=${flag2}  pauseEmulation=true
    Assert LED State          true   testerId=${flag3}  pauseEmulation=true

    # Cross it: 1.2 s at the 1 ns tick is past 2^30, so a counter below 2^30 now has
    # wrapped, which one ignoring its limit would not have (TIM2_CNT).
    Execute Command           emulation RunFor "1.2"
    ${count}=                 Read Word  0x40000024
    Should Be True            ${count} < 0x40000000

    # After the boundary: every task must still be scheduled, the probe on time.
    Assert LED Is Blinking    testDuration=0.5  onDuration=0.05  offDuration=0.05  tolerance=0.02  testerId=${probe}  pauseEmulation=true
    Assert LED State          true   testerId=${flag1}  pauseEmulation=true
    Assert LED State          false  testerId=${flag1}  pauseEmulation=true
    Assert LED State          true   testerId=${flag2}  pauseEmulation=true
    Assert LED State          false  testerId=${flag2}  pauseEmulation=true
    Assert LED State          true   testerId=${flag3}  pauseEmulation=true
    Assert LED State          false  testerId=${flag3}  pauseEmulation=true

Tasks preempt one another inside the FIFO queue and a slot buffer
    [Documentation]           IPCU5: a long task fills a FIFO queue and writes a 3-slot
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
    Load Escapement           IPCU5
    Execute Command           python "import System; System.AppDomain.CurrentDomain.SetData('helped', 0)"
    FOR  ${helper}  ${reg}  IN  FIFOEnqueueHelper  1  FIFODequeueHelper  2
        ${address}=           Execute Command  sysbus GetSymbolAddress "${helper}"
        Execute Command       sysbus.cpu AddHook ${address.strip()} "import System; d = System.AppDomain.CurrentDomain; des = int(str(self.GetRegisterUnsafe(${reg})), 0); sp = int(str(self.GetRegisterUnsafe(13)), 0); d.SetData('helped', (d.GetData('helped') or 0) + (1 if des - sp > 64 else 0))"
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
    [Documentation]           SoakU5, the firmware of the endurance test, for 3.5 s: its marker
    ...                       set, its heartbeat past three seconds, every part active and none
    ...                       in error — the pulse on time, the queue in order, the buffers
    ...                       never torn nor repeated, the one the interrupt of TIM3 writes
    ...                       among them, the timer events on time, the heartbeat seeing every
    ...                       part move each second, and the stack and the guard words intact.
    ...                       The watchdog, started by the first heartbeat and reloaded by the
    ...                       others, must not have restarted the board: the counts, cleared
    ...                       at each start, would then be those of less than 3 s.
    ...                       PG6, the CTS of the Linux side's UART, must be an output held
    ...                       low (Escapement_UART.c).
    [Timeout]                 10 minutes
    Load Escapement           SoakU5

    Execute Command           emulation RunFor "3.5"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${marker}=                Read Word  ${results}
    ${seconds}=               Read Word  ${results + 4}
    ${pulses}=                Read Word  ${results + 12}
    Should Be Equal As Integers  ${marker}  0x534F414B
    Should Be True            ${seconds} >= 3 and ${pulses} >= 3400
    FOR  ${part}  IN RANGE  8
        ${activity}=          Read Word  ${results + 12 + 4 * ${part}}
        ${errors}=            Read Word  ${results + 44 + 4 * ${part}}
        Log To Console        part ${part}: ${activity} done, ${errors} errors
        Should Be True        ${activity} > 0
        Should Be Equal As Integers  ${errors}  0
    END
    # GPIOG: MODER, then ODR.
    ${moder}=                 Read Word  0x42021800
    ${odr}=                   Read Word  0x42021814
    Should Be Equal As Integers  ${{ (${moder} >> 12) & 3 }}  1
    Should Be Equal As Integers  ${{ (${odr} >> 6) & 1 }}  0

The endurance test counts the bursts of the link
    [Documentation]           SoakU5 handed three bytes of the link at once, the emulation
    ...                       paused: read one after the other, they are a burst of three, which
    ...                       word 94 of the results keeps in its top byte, and the bytes come
    ...                       in order. Each report ends with that word: 28 numbers after SOAK,
    ...                       which tools/soak.py reads.
    [Timeout]                 10 minutes
    Load Escapement           SoakU5

    ${lpuart1}=               Create Terminal Tester  sysbus.lpuart1  defaultPauseEmulation=true
    Wait For Line On Uart     SOAK  timeout=1.5  testerId=${lpuart1}
    Execute Command           sysbus.lpuart1 WriteChar 0
    Execute Command           sysbus.lpuart1 WriteChar 1
    Execute Command           sysbus.lpuart1 WriteChar 2
    ${line}=                  Wait For Line On Uart  SOAK  timeout=1.5  testerId=${lpuart1}

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${bytes}=                 Read Word  ${results + 88 * 4}
    ${errors}=                Read Word  ${results + 89 * 4}
    ${burst}=                 Read Word  ${results + 94 * 4}
    Should Be Equal As Integers  ${bytes}  3
    Should Be Equal As Integers  ${errors}  0
    Should Be Equal As Integers  ${{ ${burst} >> 24 }}  3
    Should Be Equal As Integers  ${{ len($line.Line.split()) }}  29

The endurance test drops optional instances, never a mandatory one
    [Documentation]           SoakFirmU5, SoakU5 with a (2,5)-firm task (SoakU5.c), for 3.5 s:
    ...                       every part active and none in error, as SoakU5's; the firm
    ...                       task's mandatory instances, two of each five, all run, some
    ...                       optional ones run and others are dropped, and no instance ends
    ...                       past its deadline nor bears a number other than the kernel's.
    ...                       The soft kernel only builds it.
    [Timeout]                 10 minutes
    ${built}=                 Evaluate  os.path.exists(r"${EXAMPLE}/build/SoakFirmU5.elf")  modules=os
    Skip If                   not ${built}  built for the soft kernel only
    Load Escapement           SoakFirmU5
    # A seed of its own: the phase of load it draws, 5,227 us of each 10 ms, is long
    # enough for the kernel to drop optional instances. Drawn from the clock, it came
    # with the time the image takes to start, low enough at times that it drops none.
    ${seed}=                  Execute Command  sysbus GetSymbolAddress "SoakSeed"
    Execute Command           sysbus WriteDoubleWord ${seed.strip()} 0

    Execute Command           emulation RunFor "3.5"

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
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

SleepU5 of the NUCLEO-U575ZI-Q reports on USART1 and still sleeps in Stop 2
    [Documentation]           SleepU5 of Examples/nucleo-u575 (escapement_u5_nucleo.repl): its
    ...                       reports go on USART1, the ST-LINK's virtual COM port, which
    ...                       tools/unoq_sleep.py nucleo reads, none on LPUART1. USART1 only
    ...                       sends: receiving, it would keep the idle task out of Stop 2
    ...                       (_OSUARTIdle), which then never arms the compare of LPTIM1. The
    ...                       instances keep their period and their events.
    Load Escapement           SleepU5  escapement_u5_nucleo.repl  ${NUCLEO}
    ${usart1}=                Create Terminal Tester  sysbus.usart1  defaultPauseEmulation=true
    ${lpuart1}=               Create Terminal Tester  sysbus.lpuart1  defaultPauseEmulation=true
    Wait For Line On Uart     SLEEP  timeout=2.5  testerId=${usart1}
    Should Not Be On Uart     SLEEP  timeout=0.1  testerId=${lpuart1}
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${instances}=             Read Word  ${results + 4}
    ${jitter}=                Read Word  ${results + 16}
    ${late}=                  Read Word  ${results + 28}
    ${nolse}=                 Read Word  ${results + 32}
    ${events}=                Read Word  ${results + 36}
    ${compare}=               Read Word  0x46004414
    # The compare of one sleep may be 0 by chance, one in 65,536: that of the next too
    # would not be.
    Wait For Line On Uart     SLEEP  timeout=2.5  testerId=${usart1}
    ${next}=                  Read Word  0x46004414
    Log To Console            ${instances} instances, gap off by ${jitter} us at most, compares of LPTIM1 ${compare} and ${next}
    Should Be True            ${instances} >= 10
    Should Be Equal As Integers  ${nolse}  0
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${jitter} <= 5
    Should Be True            ${events} >= ${instances}
    Should Be True            ${compare} != 0 or ${next} != 0

SleepU5 runs from the flash of the NUCLEO-U575ZI-Q
    [Documentation]           SleepU5Flash, SleepU5 linked into the flash (STM32U5_FLASH.ld), on
    ...                       the NUCLEO's platform: it starts from the vector table at 0x08000000,
    ...                       its .data copied into SRAM by _OSResetHandler, runs from the flash,
    ...                       reports on USART1 and keeps its period and events, as the image in
    ...                       SRAM does.
    Load Escapement           SleepU5Flash  escapement_u5_nucleo.repl  ${NUCLEO}
    ${usart1}=                Create Terminal Tester  sysbus.usart1  defaultPauseEmulation=true
    Wait For Line On Uart     SLEEP  timeout=2.5  testerId=${usart1}
    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${marker}=                Read Word  ${results}
    ${instances}=             Read Word  ${results + 4}
    ${jitter}=                Read Word  ${results + 16}
    ${late}=                  Read Word  ${results + 28}
    ${events}=                Read Word  ${results + 36}
    ${vtor}=                  Read Word  0xE000ED08
    ${pc}=                    Execute Command  sysbus.cpu PC
    Log To Console            ${instances} instances, VTOR ${vtor}, PC ${pc.strip()}
    Should Be Equal As Integers  ${marker}  0x534C5050
    Should Be True            ${instances} >= 10
    Should Be Equal As Integers  ${late}  0
    Should Be True            ${jitter} <= 5
    Should Be True            ${events} >= ${instances}
    Should Be Equal As Integers  ${vtor}  0x08000000
    Should Be True            0x08000000 <= ${pc.strip()} < 0x08200000

The MSI PLL unlock interrupt is left alone on revision X
    [Documentation]           Line 23 of the EXTI and interrupt 125, which the port takes for the
    ...                       MSI PLL unlock (erratum 2.2.27), are reserved on revision X of the
    ...                       STM32U575/585 (RM0456, tables 118 and 186), the NUCLEO-U575ZI-Q's.
    ...                       DBGMCU_IDCODE reading revision X (escapement_u5_nucleo_revx.repl), SoakU5 runs and interrupt 125 stays
    ...                       disabled; reading anything else, here the platform's 0, it is
    ...                       enabled, as on the UNO Q's revision U.
    Load Escapement           SoakU5  escapement_u5_nucleo_revx.repl  ${NUCLEO}
    Execute Command           emulation RunFor "1.5"
    ${seconds}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${seconds}=               Read Word  ${{ int(${seconds.strip()}) + 4 }}
    ${iser3}=                 Read Word  0xE000E10C
    Should Be True            ${seconds} >= 1
    Should Be Equal As Integers  ${{ (${iser3} >> 29) & 1 }}  0
    Reset Emulation
    Load Escapement           SoakU5  escapement_u5_nucleo.repl  ${NUCLEO}
    Execute Command           emulation RunFor "0.2"
    ${iser3}=                 Read Word  0xE000E10C
    Should Be Equal As Integers  ${{ (${iser3} >> 29) & 1 }}  1

The endurance test of the NUCLEO-U575ZI-Q reports on USART1
    [Documentation]           SoakU5 of Examples/nucleo-u575 (escapement_u5_nucleo.repl), whose
    ...                       reports go on USART1, the ST-LINK's virtual COM port, which
    ...                       tools/soak.py nucleo reads, rather than on LPUART1: a line
    ...                       starting SOAK each second, none on LPUART1, and every part of the
    ...                       test active and without error, as for the UNO Q.
    [Timeout]                 10 minutes
    Load Escapement           SoakU5  escapement_u5_nucleo.repl  ${NUCLEO}

    ${usart1}=                Create Terminal Tester  sysbus.usart1  defaultPauseEmulation=true
    ${lpuart1}=               Create Terminal Tester  sysbus.lpuart1  defaultPauseEmulation=true
    Wait For Line On Uart     SOAK  timeout=2.5  testerId=${usart1}
    Wait For Line On Uart     SOAK  timeout=1.5  testerId=${usart1}
    Should Not Be On Uart     SOAK  timeout=0.1  testerId=${lpuart1}

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    ${seconds}=               Read Word  ${results + 4}
    Should Be True            ${seconds} >= 2
    FOR  ${part}  IN RANGE  8
        ${activity}=          Read Word  ${results + 12 + 4 * ${part}}
        ${errors}=            Read Word  ${results + 44 + 4 * ${part}}
        Log To Console        part ${part}: ${activity} done, ${errors} errors
        Should Be True        ${activity} > 0
        Should Be Equal As Integers  ${errors}  0
    END

Without the HSE, PLL1 takes the MSIS within its input ranges
    [Documentation]           SoakU5 of Examples/nucleo-u575 on a platform whose HSE never starts
    ...                       (escapement_u5_nohse.repl), as on a board that has none: PLL1
    ...                       takes the MSIS in range 2, 16.0017 MHz locked on the LSE, its
    ...                       booster through a prescaler of 2 and its VCO through M = 3, both
    ...                       within their ranges, x 60 / 2; the wait states of the flash and
    ...                       of the SRAM raised before the MSIS, the SRAM's taken off again
    ...                       once in range 1; the HSE left off; and the test runs as with it. Until
    ...                       2026-09-30 PLL1 took the MSIS of range 4, 3.998 MHz, under the
    ...                       4 MHz of both. The platform does not check the clocks: this says
    ...                       what the port writes, the board what the chip does.
    [Timeout]                 10 minutes
    Load Escapement           SoakU5  escapement_u5_nohse.repl  ${NUCLEO}

    ${usart1}=                Create Terminal Tester  sysbus.usart1  defaultPauseEmulation=true
    # The second report: the first leaves at the start, before a part may have run (#41).
    Wait For Line On Uart     SOAK  timeout=2.5  testerId=${usart1}
    Wait For Line On Uart     SOAK  timeout=1.5  testerId=${usart1}

    # RCC: CR, ICSCR1, PLL1CFGR, PLL1DIVR, and the wait states the platform saw as the
    # MSIS's range was set.
    ${cr}=                    Read Word  0x46020C00
    ${icscr1}=                Read Word  0x46020C08
    ${cfgr}=                  Read Word  0x46020C28
    ${divr}=                  Read Word  0x46020C34
    ${latency}=               Read Word  0x46020FF0
    ${sram_then}=             Read Word  0x46020FF4
    ${sram_now}=              Read Word  0x40026000
    Should Be Equal As Integers  ${{ (${cr} >> 16) & 1 }}  0
    Should Be Equal As Integers  ${{ (${icscr1} >> 28) & 0xF }}  2
    Should Be Equal As Integers  ${{ (${icscr1} >> 23) & 1 }}  1
    Should Be Equal As Integers  ${{ ${cfgr} & 3 }}  1
    Should Be Equal As Integers  ${{ (${cfgr} >> 2) & 3 }}  0
    Should Be Equal As Integers  ${{ (${cfgr} >> 8) & 0xF }}  2
    Should Be Equal As Integers  ${{ (${cfgr} >> 12) & 0xF }}  1
    Should Be Equal As Integers  ${{ (${divr} & 0x1FF) + 1 }}  60
    Should Be Equal As Integers  ${{ ((${divr} >> 24) & 0x7F) + 1 }}  2
    Should Be Equal As Integers  ${latency}  4
    Should Be Equal As Integers  ${sram_then}  1
    Should Be Equal As Integers  ${{ (${sram_now} >> 16) & 7 }}  0

    ${results}=               Execute Command  sysbus GetSymbolAddress "Results"
    ${results}=               Convert To Integer  ${results.strip()}
    FOR  ${part}  IN RANGE  8
        ${activity}=          Read Word  ${results + 12 + 4 * ${part}}
        ${errors}=            Read Word  ${results + 44 + 4 * ${part}}
        Should Be True        ${activity} > 0
        Should Be Equal As Integers  ${errors}  0
    END
