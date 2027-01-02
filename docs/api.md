# Writing an application

This guide goes from an empty `main` to tasks that talk to each other and to
interrupts. It covers what the three kernels share and where they differ; the hard
kernel on escapement-core's Hazard3 has a section of its own. The headers
`Escapement/EscapementHard.h`, `EscapementSoft.h` and `EscapementHardPA.h` remain the
reference for every parameter, and the examples under `Escapement/CORTEX-Mx/*/Examples`
show each call at work.

The API is not yet stable: until 1.0 a release may change a call, as semantic
versioning allows for 0.x. `Escapement.h` gives the release an application is built
against: `ESCAPEMENT_RELEASE`, "0.3.1", and its numbers `ESCAPEMENT_RELEASE_MAJOR`,
`_MINOR` and `_PATCH`.

## Choosing a kernel

| Kernel | Header | Build on the Pico | For |
|---|---|---|---|
| Hard | `EscapementHard.h` | `make` | every deadline met |
| Soft | `EscapementSoft.h` | `make KERNEL=SOFT` | (m,k)-firm tasks: m deadlines met in any k instances |
| Power-aware | `EscapementHardPA.h` | `make KERNEL=PA` (also on the NUCLEO-U385RG-Q and the Pico 2's Arm cores) | hard deadlines, the speed lowered whenever they allow |

Each of the three kernels, and the one on Xh3edf, schedules by earliest deadline first
(EDF) or by deadline-monotonic priorities (DM). The choice is made by
`SCHEDULER_REAL_TIME_MODE` in the example's `Escapement_Config.h`, or by `make
SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING`.

The power-aware kernel adds a policy, `POWER_MANAGEMENT`. OTE is the default and works
under either algorithm. DRA and DR_OTE impose EDF*, and DM_SLACK imposes DM; they are
selected with `make KERNEL=PA POWER=DRA` and so on. `power-aware.md` explains the
policies, and `rp2040.md` measures them on the Pico.

An application includes `Escapement.h` alone, which picks the kernel's header from the
configuration.

## The shape of `main`

`main` initialises the processor and the application, creates the tasks, and hands the
processor to the kernel, which never gives it back. On the Pico:

```c
#include "Escapement.h"

static void Blink(void *argument);

int main(void)
{
  extern void (* const CortexMxVectorTable[])(void);
  VTOR = (UINT32)CortexMxVectorTable;   /* the image runs from SRAM */
  OSInitializeSystemClocks();           /* crystal, PLL, 125 MHz */
  /* application initialisation: pins, peripherals, queues, buffers */
  OSCreateTask(Blink,0,500000,500000,NULL);   /* hard kernel: every 0.5 s */
  return OSStartMultitasking(NULL,NULL);
}

static void Blink(void *argument)
{
  SIO_GPIO_OUT_XOR = 1u << 25;          /* the LED of the Pico */
  OSEndTask();
}
```

`VTOR` and `SIO_GPIO_OUT_XOR` are register definitions of the application's own
(`*(volatile UINT32 *)0xE000ED08` and `0xD000001C`). Each example defines those it uses.
With the power-aware kernel, `main` also calls `OSInitProcessorSpeed()` after the
clocks.

`OSStartMultitasking(f, argument)` calls `f(argument)` just before scheduling starts.
That is the place to enable the application's interrupts or to signal a first event.
The locals of `main` do not survive the call.

## Time

Times are counted in ticks of the kernel's timer, which are microseconds on every port
but the kernel on Xh3edf's ("On escapement-core's Hazard3" below). The timers of the
RP2040 and the RP2350 run at 1 MHz; TIM2 of the STM32U5 gets there through a prescaler
set for its 160 MHz clock, and the STM32U3's for its 96 MHz, or, under the power-aware
kernel, from the MSIK's 12 MHz, which the changes of speed leave alone.

A period is given in two parts: `periodCycles` full turns of 2^30 ticks, and a remainder
`periodOffset` below 2^30. This lets a period reach years. `periodCycles` is 0 for any
period shorter than 2^30 ticks, some eighteen minutes at 1 MHz, and must stay below
65535. A deadline is at least one tick and at most the period. It must also stay below
2^30 ticks however long the period is, because the kernel adds it to an arrival time in
32 bits.

## Periodic tasks

A task is a function that runs to the end and calls `OSEndTask()` last. The kernel calls
it again at every period. A task must not wait. All tasks run on one stack, and a
preempted task keeps its context beneath the task that preempted it, so a task that
looped waiting for another would wait for ever. A task that needs something from another
reads what is there and returns. It calls `OSEndTask()`, or `OSSuspendSynchronousTask()`
for an event-driven task, with interrupts unmasked. Masked, the context switch they ask
for does not come. `OSEndTask()` then returns, which faults. `OSSuspendSynchronousTask()`
waits for ever.

| Kernel | Creation |
|---|---|
| Hard | `OSCreateTask(task, periodCycles, periodOffset, deadline, argument)` |
| Soft | `OSCreateTask(task, wcet, periodCycles, periodOffset, deadline, m, k, startInstance, argument)` |
| Power-aware | `OSCreateTask(task, wcet, periodCycles, periodOffset, deadline, argument)` |

Every creation returns `FALSE` when memory runs out, for a period or a deadline outside
those limits, or, under DM, past the number of tasks the kernel can count: 255 in all,
or 127 with the soft kernel, whose optional instances add the number of tasks to their
priority. The soft and power-aware kernels also refuse a negative `wcet` or one past the
deadline, a task that could never meet it, and the soft kernel a first arrival,
`startInstance` periods after the start, of 65,535 turns of 2^30 ticks or more. The
first instance of every task arrives when the kernel starts, but for the soft kernel's
`startInstance`.

### Soft kernel

Out of any `k` consecutive instances, `m` must meet their deadline. The others are
optional. An optional instance runs only if the kernel can still meet every mandatory
deadline, and that test reads the declared `wcet`, not the time a task actually takes.
The kernel tests an optional instance once, when nothing else is ready, and a drop is
final. The test counts every mandatory instance released before the optional one's
deadline, and under deadline-monotonic scheduling every event-driven task, which is safe
and drops more than an exact test would. There an event-driven task counts as released at
once even if it is never signalled: when its `wcet` and the optional instance's reach the
deadline together, that instance never runs.
`m = k` makes a task hard. `m` is at least 1 and at most `k`. `startInstance` staggers
the pattern of mandatory instances between tasks, and `OSGetTaskInstance()` tells a
task where in its pattern it stands. `wcet` may be 0 when every task has `m = k`.

### Power-aware kernel

`wcet` is the worst-case execution time in ticks at the fastest speed. The kernel slows
the processor so that the work left fits before the deadline, and it trusts that
figure. An understated `wcet` lets the kernel pick a speed too low for the task, which
then misses its deadline. `FourSlotCoresPico` declares 400 µs for a reader measured at
314 µs at most (`rp2040.md`): measure first, then add a margin.

Whether slowing down saves energy depends on the chip (`power-aware.md`). On the STM32U5
it does not: racing to Stop 2 wins at every load. On the RP2350, with a tenth of the
processor busy and the idle task in SLEEP, PLL_SYS running, 75 MHz would save some 5 %,
computed from the currents measured on 2026-10-03; it is the one point of the driver
between the crystal's 12 MHz and 150. On the RP2040 it saves up to some 5 % with the
idle task in WFI, and nothing once the idle task sleeps in SLEEP. On the STM32U3, a
cycle costs 14 % less at 48 MHz than at 96.

`OSSetMinimalProcessorSpeed(speed)`, called before `OSStartMultitasking`, keeps the
processor at or above an operating point (`OS_12MHZ_SPEED`, `OS_50MHZ_SPEED`,
`OS_125MHZ_SPEED` on the Pico; `OS_12MHZ_SPEED`, `OS_75MHZ_SPEED`, `OS_150MHZ_SPEED` on
the Pico 2; `OS_48MHZ_SPEED`, `OS_96MHZ_SPEED` on the NUCLEO-U385RG-Q). The idle task's
sleep does not follow it: built with `SLEEP_SPEED=0`, it sleeps at the slowest point all
the same. On the STM32U3, once `OSInitStop2` is called, `SLEEP_SPEED` no longer counts:
the idle task enters Stop 2 where it may ("An idle task in Stop 2", below), stays in
Sleep elsewhere, and leaves the speed as it finds it. That is the last task's, or the
fastest if the timer's handler has run since, as it does when an event-driven task ends.

### When an instance overruns

Every kernel assumes that each mandatory instance ends before its task's next release.
Two things make that true. First, the algorithm can schedule the task set: under EDF,
with deadlines equal to periods, a load of 100 % at most; under DM, in general less.
Second, each task stays within its time. Under the soft and power-aware kernels, that
is its declared `wcet`. Under the hard kernel, it is the time the designer's analysis
gave it.

A periodic instance overruns when it is still unfinished at its task's next release.
Under every kernel, that is an instance that started. Under the soft kernel, it is also
a mandatory instance that never started. An optional instance that never started is
dropped instead: that is what it is for. An event-driven task cannot overrun. It is
released again only once it has ended.

At an overrun the kernel counts it and calls the hook the application gave:

```c
static UINT8 OnOverrun(void *argument)   /* the argument the task was created with */
{
   SetOutputsSafe();                     /* short, from the kernel's timer interrupt */
   OSScheduleSuspendedTask(ReportEvent); /* an event-driven task may report it */
   return OS_OVERRUN_CONTINUE;           /* or OS_OVERRUN_STOP */
}
/* in main, before OSStartMultitasking() */
OSSetOverrunHook(OnOverrun);
```

Without a hook, the kernel stops. It does the same when the hook returns
`OS_OVERRUN_STOP`. It disables interrupts and loops for ever, and the whole system
halts, as in ZottaOS. That is the default. The contract is broken, and a hard real-time
system holds no guarantee past it. The hook can first set the outputs safe, or arm a
watchdog that resets the chip.

With `OS_OVERRUN_CONTINUE`, the instance under way goes on, and its deadline does not
change. The release that found it is skipped: the task is next released one period
later. Under the soft kernel, the skipped release still counts in the task's (m,k)
pattern, as a mandatory instance missed. `OSGetOverruns()` gives the overruns of all
tasks. A task that calls `OSGetTaskOverruns()` gets its own.

Going on has limits, because all tasks share one stack. The kernel cannot drop an
instance that started, nor give it a later deadline. Its frames lie above those of the
instances it preempted, and those cannot run before it ends. Under EDF, the late
instance keeps the earliest deadline until it ends, and the others wait for it. So one
overrun makes others: EDF's domino effect. Under DM, only the tasks of lower priority
wait. The system lives through a bounded overrun, such as a burst of interrupts. An
instance that loops for ever still holds the processor, with interrupts running.

The kernel notices an overrun only at the next release. Take a deadline shorter than
the period. An instance that misses its deadline but ends before its next release is
late, and nothing reports it. To notice an instance as it passes its `wcet`, the kernel
would need a budget timer for each instance (issue #17). The kernel on escapement-core's
Xh3edf has one, the unit's, with `BUDGET=1` ("On escapement-core's Hazard3").

### Measuring execution times

Nothing above checks a declared `wcet`. Under the hard and soft kernels, a build with
`make WCET=1` (`ESCAPEMENT_MEASURE_WCET`) measures the execution times. For each
instance of each task, the kernel adds up the ticks the instance holds the processor. It
keeps the largest total among the instances that ended:

```sh
make WCET=1                                  # then load the image and let it run
tools/wcet.py build/SoakPico.elf --margin 20 # read over SWD, the cores left running
```

For each task, `tools/wcet.py` prints the name of its code and its argument, the
instances ended and the largest time seen. With `--margin`, it also prints that time
plus the margin, in percent. A task reads its own figure with `OSGetTaskMaxTime()`.
Another program, a debugger or the other core, walks the list `_OSTaskTimes`. The list
holds one `OSTASKTIME` per task, and does not change once the kernel runs. Each figure
is one word. Only the context switch and the soft timer interrupt write it, and it can
be read whole at any time. A task's figures read one after the other may straddle the
end of an instance.

The count runs from the context switch that gives an instance the processor to the next
switch. The soft timer interrupt is left out. A preempted instance is not charged for
the tasks that preempt it, nor for the soft timer interrupt that elects them. It is
charged for the peripheral interrupts it meets, among them the timer's own, which raises
the soft one. It is also charged for the few instructions of the switch around it.

Under the soft kernel, an instance that ends by `OSEndTask` is also charged for what that
call does before it switches. It chooses the next instance. When that one is optional, it
runs the admission test on each optional instance in line, until one is admitted. On the
Pico's bench, a test took 13.9 µs in the mean and 31.7 µs at most, with interrupts
unmasked as in that call (`docs/method.md`). An event-driven instance that ends by
`OSSuspendSynchronousTask` is not charged for that work: since #102 the soft timer
interrupt does it.

The figure is an upper estimate of what the instance itself took, on the run that was
made.

On the Pico W, on 2026-10-23, SoakFirmPico ran twice, for three and two minutes. Its
(2,5)-firm task is a busy wait of 1500 µs on the clock. It took 1503 and 1499 µs at
most, over the 27,304 and 19,570 instances that ran. Dropped optional instances are not
counted. At the time, SoakPico's heartbeat scanned core 0's stack whole. It took 4.4 ms,
against the 50 µs it declared. Since #41, it scans a slice of the stack each second.
With the option, the switch runs some 70 more instructions on its longest path, with
interrupts masked. That is under a microsecond at 125 MHz, counted from the disassembly.

The figure is the worst case seen, not a bound. It holds only for a load that took the
instance's worst path. A bound needs static analysis. aiT lists the Cortex-M0, M3 and
M4, but not the M0+ or the M33. OTAWA (LGPL) runs on 32-bit ARM. Bound-T's Cortex-M port
is unfinished. The RP2040, running from SRAM without a cache, is the likeliest case for
a bound.

The power-aware kernel refuses the option. There, an instance takes longer at a lower
speed. Its ticks would need scaling by the speed of each stretch, and the speed changes
inside the timer handler. Without the option, every image is the same, byte for byte,
as before the option existed.

### Tasks created while the kernel runs

`OSCreateTask` works only before `OSStartMultitasking`, and takes its blocks from
`OSMalloc`. Under the hard kernel and EDF, a build with `ESCAPEMENT_LIVE_TASKS` defined
to N keeps a pool of N periodic tasks. The examples of the Pico and the Pico 2 build the
pool of four with `make LIVE=4`, and refuse another number (#91); on the Pico 2's
Hazard3 cores too, with `make ARCH=riscv LIVE=4` (`riscv.md`). The kernel on
escapement-core's Hazard3 has its pool too, served by its unit ("On escapement-core's
Hazard3" below). A task, an interrupt handler or the overrun hook can create and delete
them while the kernel runs (#45):

```c
void *task = OSCreateTaskLive(Worker, 0, 1000, 1000, argument);   /* NULL: pool empty */
...
OSDeleteTaskLive(task);
```

`OSCreateTaskLive` takes the same timing as `OSCreateTask`, and checks it the same way.
Its first instance is released at once. The call masks interrupts for a few
instructions, and leaves them as it found them. It puts its request on a list and raises
the soft timer interrupt. The handler first shifts the other tasks at the 2^30
wraparound, then serves the request at the time it reads. That happens before a task
goes on, once an interrupt handler or the overrun hook has returned, or once code that
masked interrupts unmasks them. If the new task's deadline is earlier than the calling
task's, or the same, it preempts the calling task as soon as the request is served.

The counter may pass 2^30 between the handler's test of the overflow and its reading of
the time. The request then waits for the shift. The handler cannot tell one case, where
three things meet. It reads at the very tick of the wrap. Every read since the wrap
before was at the tick of the wrap before (since the start, for the first wrap). And it
tested the overflow flag before the overflow interrupt had time to raise it.

Called before `OSStartMultitasking`, the request waits for the handler's first pass. The
task is then released at the time that pass reads, a few µs after the tasks of
`OSCreateTask`.

`OSDeleteTaskLive` stops the releases. A task between two instances goes back to the
pool at once. An instance under way runs to its end, whether it started or was only
released: on the one stack, an instance that started can only end. Its block goes back
at the next release, which is not made. Until then, the pool is one block short for a
period, or longer if that instance overruns. A task may delete itself. An instance that
overruns is counted, and goes through the hook as any other.

The call refuses a task not from the pool, a task whose first release is still to come,
and a task already deleted. Once the block is back, though, the handle may name the task
that took the block next. A second call would delete that task. So delete a task once
only.

The kernel tests no schedulability. The caller decides whether the processor can take
one more task. Deadline-monotonic scheduling fixes the priorities before the start. The
soft and power-aware kernels also compute on the whole set at the start. So the hard
kernel under DM and these two kernels refuse the option. With the option, the timer runs
from the start even with no task, so a task of the pool can be the first. Under
`make WCET=1`, each block of the pool has its figures in `_OSTaskTimes` from the start.
The entry of a block never handed out shows no code. `OSCreateTaskLive` clears the
figures for the task it starts.

In `LiveTasksPico` and `LiveTasksPico2`, a manager of 2 ms goes round four slots. It
creates and deletes workers of 500 to 1300 µs, and one worker deletes itself. Whenever
the four slots are full, the manager asks for a fifth worker. Each worker counts its
instances that started late, and those due after its deletion. On the Pico W, on
2026-10-24, the example ran for two minutes. It made 37,564 creations, 37,561 deletions
and 345,582 instances, and 7,513 fifth workers were refused. No instance started late,
none was due after its deletion, every call answered as expected, and four blocks were
handed out. Under Renode, on the Pico 2, it ran for 2 s: 626 creations, 624 deletions,
5,874 instances, 125 fifth workers refused, and the same zeros. Without the option,
every image is the same, byte for byte, as before the option existed.

## Event-driven tasks

A task that runs when something happens, rather than at fixed times, waits on an event
descriptor. It ends with `OSSuspendSynchronousTask()` instead of `OSEndTask()`, and runs
again once the event is signalled:

```c
static void *Ready;

static void Producer(void *argument)
{
  /* ... */
  OSScheduleSuspendedTask(Ready);       /* wake the consumer */
  OSEndTask();
}

static void Consumer(void *argument)
{
  /* ... */
  OSSuspendSynchronousTask();
}

int main(void)
{
  /* ... */
  Ready = OSCreateEventDescriptor();
  OSCreateTask(Producer,0,10000,10000,NULL);
  OSCreateSynchronousTask(Consumer,2000,Ready,NULL);   /* hard kernel */
  return OSStartMultitasking(NULL,NULL);
}
```

A signal is remembered. If it arrives while the task still runs, the task restarts as
soon as it ends, so a task can signal itself to run again.

Several tasks may wait on the same event. Each signal wakes one of them: the one that
has waited longest, whatever its priority or its deadline. The waiting tasks form a
FIFO queue in every kernel (`DequeueEventTask`), as in ZottaOS (User Manual,
May 2012, p. 116). A task that must answer before the others needs an event of its
own. Signals come from tasks,
interrupt handlers, or the function given to `OSStartMultitasking`, never from `main`
itself.

| Kernel | Creation |
|---|---|
| Hard | `OSCreateSynchronousTask(task, workload, event, argument)` |
| Soft, power-aware | `OSCreateSynchronousTask(task, wcet, workload, aperiodicUtilization, event, argument)` |

The `workload` of an event-driven task is its worst-case execution time divided by the
share of the processor set aside for it. It is also the task's deadline and its minimum
interarrival time. In the example above, 2000 suits a task that must be done within 2 ms
of its signal. A workload is at least one tick and below 2^30 (given 0 or less under
EDF, the soft kernel computes one, below), and at most 255 tasks wait on one event.
`OSCreateSynchronousTask` returns `FALSE` outside those limits, for a `NULL` event,
which is what `OSCreateEventDescriptor` returns when memory runs out, and for the
reasons `OSCreateTask` fails.

The soft and power-aware kernels add a `wcet` before the workload and an
`aperiodicUtilization` after it: the share of the processor left to all event-driven
tasks, in 256ths. The soft kernel reads that share under EDF only; in the power-aware
kernel, only DRA and DR_OTE read it. Given a workload of 0 or less under EDF, the soft
kernel computes it from `wcet` and the largest share it has kept from the calls so far,
this one's included.

Under EDF the soft kernel reserves for the event-driven tasks at least the largest
`wcet / workload` among them, rounded up to a 256th, whatever share was declared. It
refuses a `wcet` above 255/256 of the workload. Both kernels refuse a negative
`wcet` or one above the workload, under either algorithm. A
`wcet` of 0 leaves the task out of that share.

### Timer events

`Escapement_TimerEvent` signals an event after a delay. `main` calls
`OSInitTimerEvent(nodes, priority, OS_IO_TIMER_2)`, which returns `FALSE` for no node or
short memory; a task then calls
`OSScheduleTimerEvent(event, delay, OS_IO_TIMER_2)`, and `OSUnScheduleTimerEvent` takes a
pending one back. `TestTimerEventPico` raises a pin every 5 ms and has an event-driven
task lower it 1 ms later.

## Passing data between tasks

Nothing locks in Escapement, so nothing can be kept waiting by a preempted task. Three
mechanisms pass data without a lock, each for one kind of exchange. They allocate their
memory when created, in `main`.

### A queue, when every item counts

`OSInitFIFOQueue(nodes, nodeSize)` creates a queue and a pool of `nodes` buffers of
`nodeSize` bytes. The producer takes a buffer, fills it and enqueues it. The consumer
dequeues it, uses it and gives it back:

```c
void *node = OSGetFreeNodeFIFO(queue);        /* NULL when all are in use */
if (node != NULL) {
   /* fill it */
   OSEnqueueFIFO(queue, node, size);
}
/* ... elsewhere ... */
UINT16 size;
void *item = OSDequeueFIFO(queue, &size);     /* NULL when the queue is empty */
if (item != NULL) {
   /* use it */
   OSReleaseNodeFIFO(queue, item);
}
```

Any number of tasks and interrupt handlers may enqueue and dequeue. A buffer goes back
to the queue it came from.

### Slot buffers, when only the latest value counts

A sensor read by an interrupt and consumed by a task wants the newest reading, not a
backlog. `OSInitBuffer(size, type, event)` creates a buffer for one writer and one
reader. The type is `OS_BUFFER_TYPE_4_SLOT` (Simpson's four slots, no atomic
instruction) or `OS_BUFFER_TYPE_3_SLOT` (less memory, an LL/SC pair).

The writer calls `OSWriteBuffer(buffer, data, n)`. Once `size` bytes are in, the slot is
published and the next write starts a new one. The reader takes a copy with
`OSGetCopyBuffer(buffer, mode, copy)` or a pointer with
`OSGetReferenceBuffer(buffer, mode, &pointer)`. With `OS_READ_ONLY_ONCE` each slot is
returned once, and 0 after that; `OS_READ_MULTIPLE` returns the latest slot every time.
Given an event, the buffer signals it at every published slot, which wakes an
event-driven reader.

### LL/SC, for lock-free code of the application's own

`OSUINT8_LL` … `OSINT32_SC` load a word and store it back only if nothing intervened. A
store-conditional also fails when an interrupt merely came in between and the value did
not change. Always retry it in a loop, and never read a failure as a conflict.

### Between the two cores

All three mechanisms assume one core. Slot buffers are the exception. The models and the
boards check them between the cores with `OS_READ_MULTIPLE`; `OS_READ_ONLY_ONCE` only
compares the number of the slot read with that of the last one read in this mode, and no
model nor board checks that mode between two cores. The LL/SC pair that the 3-slot
buffer and the queue take is emulated on the Cortex-M0+ for one core only: it relies on
a reservation bit that only interrupts clear. And the queue's announced operation
assumes preemptions that nest: a caller completes, through `PendingOp`, an operation it
preempted, whose descriptor on that operation's stack is then still alive.
`test/model/fifo.py` checks it access by access; nothing checks it at run time.

The 4-slot buffer works between the two cores of the Pico, as `FourSlotCoresPico` shows
on the board (`rp2040.md`). Both slot buffers work between those of the Pico 2, since
the port makes `LDREX`/`STREX` see both cores: their models say so, and so did a Pico 2
on 2026-09-28, 30 runs of `ThreeSlotCoresPico2` none torn (`architecture.md`). Between
the cores the buffer takes no event: signalled from core 1, it would pend the kernel's
interrupt on core 1, where no kernel runs.

### A queue between the cores, on the Pico 2

`Escapement_CoreQueue.h` gives the RP2350 a FIFO queue of pointers. Any code on either
core may use it: a task, a handler, or a bare loop on core 1.

```c
void *queue = OSInitCoreQueue(16);        /* in main; the length a power of 2 */
OSEnqueueCoreQueue(queue, node);          /* FALSE when full; node never NULL */
void *node = OSDequeueCoreQueue(queue);   /* NULL when empty */
```

The queue carries pointers and owns nothing. Nodes go round through a second such
queue, as in `FIFOCoresPico2`. It signals no event, so a task on core 0 polls it. It is
lock-free, not wait-free: an operation retries while the other core keeps winning.

What the node points to is ordered with the queue: the enqueuer's stores before it,
seen by the dequeuer after it. The caller's other accesses are not. An enqueue is no
barrier for what follows it, nor a dequeue for what comes before it. A caller telling
the other core "enqueued" through a flag of its own puts `_OSMemoryBarrier()` before
storing the flag, and the other core one after reading it and before its dequeue.
Otherwise the flag may be seen before the item, and the queue found empty (an audit of
the models, 2026-09-30).

## Interrupts

The kernel owns the vector table and routes every peripheral interrupt through a
descriptor, a structure whose first field is the handler. The handler receives the
descriptor, so it can keep its state there rather than in globals:

```c
typedef struct ButtonDescriptor {
   void (*Handler)(struct ButtonDescriptor *);
   void *Pressed;                            /* the event to signal */
} ButtonDescriptor;

static void ButtonHandler(ButtonDescriptor *descriptor)
{
   /* clear the interrupt in the peripheral, or it fires again */
   OSScheduleSuspendedTask(descriptor->Pressed);
}

static ButtonDescriptor Button = {ButtonHandler, NULL};

/* in main: */
Button.Pressed = OSCreateEventDescriptor();
OSSetISRDescriptor(OS_IO_BANK0, &Button);    /* entries in Escapement_Interrupts.h */
```

The application then enables the interrupt in the peripheral and in the NVIC, at a
priority the kernel leaves free. On the Cortex-M0+ of the Pico these are levels 0 and 1,
one of which the kernel's timer takes (`TIMER_PRIORITY`); SysTick and PendSV hold the
two lowest. A handler should be short. It clears its source, moves data through a queue
or a slot buffer, and signals the task that does the rest.

## Memory

`OSMalloc(size)` allocates for good, and only before `OSStartMultitasking`. It draws
from `OSMALLOC_INTERNAL_HEAP_SIZE` bytes set in `Escapement_Config.h`, and the queues,
buffers, events and tasks take their memory from it. The stack takes all the RAM left.
Core 0's stack, if it reaches the globals, faults: MSPLIM on the Cortex-M33, a region of
the MPU over the 1 KB kept below the stack on the Cortex-M0+. On the Hazard3 cores a
region of the PMP covers the 1 KB their own linker script keeps, and a store into it
faulted (on the Pico 2, 2026-11-05), but no stack had been run past its end there by
2026-12-10. On 2026-12-17 `StackGuardPico2` ran one past it, in simulation and on a
Pico 2, and the region stopped it (`riscv.md`, "The stack's guard"). A region catches
only the accesses that land in it: a frame of about 1 KB or more, an interrupt's
stacking below it included, may write below it unseen. On the RP2040 and the RP2350,
the stack given to core 1 has no guard. There is no `free` and no C library: the code
is built freestanding.

## On the Pico

- The image runs from SRAM, loaded over SWD. There is no second-stage bootloader, and
  nothing is written to the flash (`rp2040.md`):

  ```sh
  openocd -f interface/cmsis-dap.cfg -c 'adapter speed 5000' -f target/rp2040.cfg \
      -c init -c 'reset halt' -c 'load_image build/TaskLEDPico.elf' \
      -c 'resume 0x20000000' -c exit
  ```

  A program that runs core 1 must add `-c 'set USE_CORE 0'` before the target file
  (`tools/fourslot_cores.sh`).
- The UART is set up with `OSInitUART(nodes, size, receiveHandler, OS_IO_UART0)`.
  `OSGetFreeNodeUART` and `OSEnqueueUART` then send. `UARTEchoPico` echoes what it
  receives. `OSGetUARTOverruns` counts the times the PL011 flagged an overrun: a byte
  came with the receive FIFO full. Until the driver clears the flag, the bytes lost are
  not counted again, so they may be more than the count. No check on the Pico reads it;
  the Pico 2's does.
- Core 1 runs bare code beside the kernel, started by `OSLaunchCore1(entry, stackTop)`
  from `main` (`Escapement_Core1.h`). It shares memory with the tasks through a slot
  buffer and calls nothing else of the kernel.
- To watch it run, `make TRACE=1` records the scheduling in RAM, and
  `tools/read_trace.py` reads it without stopping the processor. Halting a core stops
  the kernel's timer with it (`rp2040.md`).

## On the Pico 2

The Pico 2 takes the same calls, under `RP2350/Examples/pico2`, with its core at
150 MHz. The power-aware kernel runs on its Arm cores since 2026-12-14 (`make
KERNEL=PA`, #23), not yet on its Hazard3 cores. A Pico 2 on the bench runs the six
examples that count in memory. It has run them on each new head of `main` since
2026-09-28, and on each pull request from a branch of this repository since 2026-10-13.
The periods of the two that toggle outputs were read on a frequency counter on
2026-09-29. The UART echo and two tasks sending at once have been checked there too
since 2026-09-30 (`tools/board_ci.md`). Since 2026-11-21 the check also halts the core
while 64 bytes come, twice the receive FIFO: the echo's count of overruns must go from 0
to 1.

## On escapement-core's Hazard3

escapement-core's Hazard3 has a unit, Xh3edf, that schedules by earliest deadline first
in hardware. `EscapementHardXh3edf.c` is a hard kernel on it, under
`ESCAPEMENT_VERSION_HARD_XH3EDF`: the unit releases the tasks, picks the one that runs,
and counts the overruns, and the kernel keeps `EscapementHard.h`'s calls (#207). The
Pico 2's Makefile builds it for that core, `make ARCH=riscv KERNEL=XH3EDF`, its images
running on escapement-core's SoC (`docs/riscv.md`, "The kernel on Xh3edf"), and the host
tests run it on a model of the unit (`test/host/README.md`, "The kernel on Xh3edf"). It
is experimental: until a ULX3S, the FPGA board that carries that SoC, joins the bench, a
release does not hold it to the 8 hours of endurance, and ships none of its images
(`CLAUDE.md`, "Before a release", item 3). So far it takes:

- Periodic and event-driven tasks, one a slot of the unit, `XH3EDF_SLOTS` at most
  (eight on escapement-core's Hazard3). `OSCreateTask` refuses one more, a period of
  2^31 ticks or more (`periodCycles` above 1), and any creation once the kernel runs.
  `OSCreateSynchronousTask` refuses one more too, and any creation once the start has
  found the unit's slots to be the kernel's, from `f` as after it.
- The event-driven tasks' queues, the FIFO queues and the slot buffers of the hard
  kernel, the same code (`tools/check_shared.py`).
- A pool of tasks created and deleted as the kernel runs ("Tasks created while the
  kernel runs" above): `ESCAPEMENT_LIVE_TASKS` slots, the unit's last, `make ARCH=riscv
  KERNEL=XH3EDF LIVE=4`. `OSCreateTask` and `OSCreateSynchronousTask` take the others,
  and refuse a task more. The Pico 2's Makefile then builds `LiveTasksPico2` alone.
- Budgets of cycles, `make ARCH=riscv KERNEL=XH3EDF BUDGET=1` (`ESCAPEMENT_BUDGET`),
  below.
- The core's windows of registers, `make ARCH=riscv KERNEL=XH3EDF WINDOWS=1`
  (`ESCAPEMENT_WINDOWS`), below.
- The early release of the periodic tasks, `make ARCH=riscv KERNEL=XH3EDF LEAD=1`
  (`ESCAPEMENT_LEAD`), below.
- Tasks in user mode, `make ARCH=riscv KERNEL=XH3EDF BUDGET=1 UMODE=1`
  (`ESCAPEMENT_UMODE`), below.
- (m,k)-firm tasks, `make ARCH=riscv KERNEL=XH3EDF FIRM=1` (`ESCAPEMENT_FIRM`), below.
- EDF, or DM on a unit built with `EDF_DM` 1, which escapement-core's SoC is not yet:
  `make ARCH=riscv KERNEL=XH3EDF SCHEDULER=DEADLINE_MONOTONIC_SCHEDULING`. The pool is
  for EDF, as the hard kernel's.

The execution times and the trace stop its compilation.

Its times are in ticks of the unit, 150 cycles each: a microsecond at 150 MHz, 8 us on
escapement-core's SoC, at 18.75 MHz. The timer events (`OSScheduleTimerEvent`) count in
TIMER0's microseconds there, not in those ticks (`docs/riscv.md`).

`OSStartMultitasking` returns `FALSE` on a unit of another size than `XH3EDF_SLOTS`,
and under DM on a unit without those priorities, which would schedule by EDF. The tasks
run at the lowest levels of the interrupt controller, those of the unit's lines, so a
device's handler preempts any task. To leave the lines room, levels 7 to 14 of a device
are one there, 4 to 14 with `WINDOWS=1` (`Escapement_RISCV.h`).

**Budgets.** A budget tells a task that runs too long from one its period finds
unfinished. `OSSetBudget(slot, ticks)` gives one to a task, from its next instance on.
The slot is 0 for the task created first, 1 for the next, or `OS_THIS_TASK` for the
caller. An instance that runs past it is counted (`OSGetBudgetOverruns`) and told to the
hook of `OSSetBudgetHook`, once. The task goes on, unless the hook returns
`OS_OVERRUN_STOP`; a user task's instance ends (below). `OSGetMaxCycles` and
`OSGetTaskCycles` read the cycles of a task's longest instance ended, and of its
instance under way or last, with a budget or without. What to know:

- A budget warns; it does not end the instance of a machine-mode task, whose frames are
  on the stack all tasks share.
- The unit counts the cycles of the task, and with them those of the handler that starts
  it, up to some 50 on escapement-core's simulated SoC (`docs/riscv.md`): a budget of
  one tick, 150 cycles, leaves the task some 100. A user task's count holds its way into
  user mode and back too, up to 92 cycles for one that does nothing, 76 with the windows
  (2026-12-24): one tick leaves it some 60. The cycles of the tasks that preempt it and
  of the devices' handlers are left out, where the hard kernel's `make WCET=1` counts
  the peripheral interrupts.
- Before a task's first instance, `OSGetTaskCycles` reads what its slot counted last,
  in an image or a task before it: the unit clears that count when the task starts.
- `OSSetBudget`, `OSGetMaxCycles` and `OSGetTaskCycles` are core 0's, whose unit runs
  the tasks. Under `DEBUG_MODE`, a call made on core 1 loops there.
- The counts hold 2^24 cycles by default, 112 ms at 150 MHz, 0.9 s at the 18.75 MHz of
  escapement-core's SoC. `OSSetBudget` returns `FALSE` for a longer budget, and the task
  has none.
- A task of the pool has no slot number to give: it sets its own budget, and its first
  instance has none.
- With the interrupts masked, the hook waits until they are unmasked. Like the overrun
  hook, it leaves them masked while it runs (below).
- Both told at once, the budget's hook is called before the overrun's.
- A unit built without budgets (`EDF_BUDGET_BITS` 0) takes each creation of a task, and
  those three calls, for illegal instructions. Without `BUDGET=1`, the kernel touches
  none of these registers.

**Windows of registers.** The core can give each trap a set of registers of its own, all
but `sp`, `gp` and `tp`. Under `WINDOWS=1`, the handlers leave the registers of what
they interrupt there, where the start of a task pushes 32 words otherwise:
`LatencyPico2` goes from 68.0 cycles to 40.0 (`riscv.md`), and a task that preempts
another takes 16 bytes of stack for it rather than 144, 32 with `UMODE=1`. What to know:

- The core has 16 windows, and one trap too many overwrites the first without a word.
  The idle task, the unit's 8 tasks, the overruns' interrupt and a fault take 11, which
  leaves 5 to the peripherals: their priority levels 4 to 14 are one, where they are 7
  to 14 without the option. Under `DEBUG_MODE`, a peripheral's interrupt stops there
  once the core says that it ran out of windows.
- `OSStartMultitasking` returns `FALSE` on a core without windows. Core 1, whose faults
  go through the same handlers, turns its own on as `OSLaunchCore1` starts it, and stops
  there if it has none. A core built with fewer than 16 is not told apart.

**Early release.** Under `LEAD=1`, the unit releases a periodic task one tick before its
arrival. The handler starts then, claims the task, and waits for the arrival with the
interrupts on: the task starts on its tick, the cost of its entry already paid. `LEAD`
takes from 1 to 65535 ticks; one is enough where the entry is shorter than a tick. The
work does not shrink, the start is steadier. What to know:

- The processor waits, up to `LEAD` ticks a release, 8 us each on escapement-core's SoC.
  A task of a later deadline loses them: count them in the execution time of each
  periodic task.
- A task of an earlier deadline, or a device's handler, preempts the wait. If it lasts
  past the arrival, the task starts late, as it would without the option.
- The deadline and the overruns still count from the arrival, and the wait is not in the
  task's budget.
- `OSCreateTask` and `OSCreateTaskLive` refuse a period of `LEAD` ticks or less: the
  task would be released again as it ends, and hold the processor until its next
  arrival.
- A task of the pool deleted up to `LEAD` ticks before an arrival may still run that
  instance. An instance released when its task is deleted may start up to `LEAD` ticks
  before its arrival.
- The event-driven tasks do not wait: their releases have no arrival known in advance.

**(m,k)-firm tasks.** Under `FIRM=1`, the kernel takes the soft kernel's calls
(`EscapementSoft.h`) in place of the hard kernel's. Of any *k* consecutive instances of
a task, *m* are mandatory. An optional one waits until no other task is ready or
running. The kernel then tests it, and runs it or drops it. What to know:

- The unit must be built with `EDF_MK`. On another, the start takes an illegal
  instruction.
- `BUDGET`, `LEAD`, `LIVE` and `UMODE` do not go with `FIRM=1`.
- The test trusts the execution time each task declares. An optional instance admitted
  runs at its task's normal priority: one that runs longer may delay a mandatory one.
- That time must hold what the kernel takes to preempt another task and to go back to it,
  which the unit does not count: some 160 cycles without `WINDOWS=1` (2027-01-01,
  escapement-core's simulator). Without it, an instance admitted may end late.
- A mandatory task that arrives during the test preempts it.
- The test counts the mandatory instances exactly, where the soft kernel rounds up, and
  keeps a margin, two ticks at 150 cycles a tick: the two kernels do not always admit the
  same instances.
- An arrival that finds an admitted instance not started yet is an overrun. The soft
  kernel replaces that instance without a word.
- Under deadline-monotonic scheduling, the test counts every event-driven task, its
  instances whole, from the time of the test. The soft kernel leaves out those of a longer
  deadline than the instance, cuts the last one at the deadline, and starts from the
  task's last deadline if it is still ahead: it admits more.
- `OSGetTaskInstance` is for the task's own code, not for an interrupt's handler nor a
  hook: called there, it may count the instance twice.
- `OSCreateTask` refuses a first arrival, `startInstance` periods after the start, of
  2^31 ticks or more.
- The devices' levels 6 to 14 are one, 3 to 14 with `WINDOWS=1`.

**User mode.** Under `BUDGET=1 UMODE=1` (`ESCAPEMENT_UMODE`), a task can run in the
core's user mode, where the core's memory protection lets it write one region alone,
that of `OSSetUserMemory`: a write outside it ends its instance, and leaves the kernel
and the machine-mode tasks as they were.

```c
static struct __attribute__((aligned(4096))) {
  UINT8 Stack[2048];
  UINT32 Data[512];
} User;
...
OSSetUserMemory(&User, sizeof(User), sizeof(User.Stack));
OSCreateTask(OS_USER_TASK(Worker), 0, 1000, 1000, User.Data);
OSSetBudget(0, 200);
```

A user task is periodic, and ends by returning, not by `OSEndTask`. It calls nothing of
the kernel but `OSUserTime`, `OSUserMask`, `OSUserUnmask`, `OSUserReadPins` and
`OSUserWritePins`: `OSEndTask`, and any call that writes the kernel's memory or masks
the interrupts, fault. `OSSetUserIdle` runs a function in user mode in place of the idle
loop. What to know:

- A fault ends the instance, and is recorded in `OSUserFault` and told to the hook of
  `OSSetUserFaultHook`; the next instance runs as usual. The function of `OSSetUserIdle`
  starts again instead, with the argument 1. A fault in machine mode still stops the
  core.
- A budget spent ends the instance too, whatever its hook returns. Give one to each user
  task: one without that loops holds the tasks of later deadlines, and its own next
  arrival is an overrun, which stops the kernel without an overrun hook. A budget spent
  in the few cycles the kernel takes to end an instance that returned is neither counted
  nor told.
- `OSUserMask` holds the releases and the peripherals' interrupts, not the budgets: an
  instance that masks and loops past its budget is cut, and the interrupts are on again.
  A task without a budget, and the function of `OSSetUserIdle`, which has none, would
  hold every task. A mask as long as a period is an overrun of the tasks it holds up,
  which stops the kernel too without an overrun hook.
- All the user tasks share the region and one stack in it. They are kept off the kernel,
  not off one another, and they can read the whole SRAM but the 1 KB of the stack's
  guard, where a read faults too.
- The pins 0 to 31 are open to every user task, whatever `OSSetUserDevices` opens:
  `OSUserWritePins` drives any of them, those of a machine-mode task included. The
  application cannot limit them. On escapement-core's SoC, no other peripheral is open
  without `OSSetUserDevices`, which opens one range; the SRAM within it stays closed to
  writes. The RP2350's own Hazard3, which has no Xh3edf, has three regions fixed that
  open its ROM, its peripherals and SIO to user mode. A range that holds the watchdog
  lets a user task stop it.
- `OSCreateTask` refuses a user task before `OSSetUserMemory`. A stack pointer that a
  user task makes odd, which the calling convention excludes, comes back even from an
  interrupt.
- The event-driven tasks, the queues, the buffers and the pool stay in machine mode:
  `OSCreateSynchronousTask` and `OSCreateTaskLive` refuse a user task.

Under DM it schedules as `EscapementHard.c`: of two tasks of one deadline, the one
created first goes first and preempts the other, and an event-driven task is due a
workload after its release, without a server. On 2026-12-31, the two gave the same
traces on the host for 388 task sets drawn at random, 151 of which held equal deadlines.

Where it schedules otherwise than `EscapementHard.c`:

- Under EDF, of two tasks of one deadline released at one instant, the hard kernel runs
  the one created first, the unit the one of the higher slot: with ties on, as the start
  sets them, each slot of that deadline preempts the one claimed before it before it
  runs. `OSCreateTask` and `OSCreateSynchronousTask` give the slots in the order of
  creation, so that is the one created last: two tasks of two ticks, a period and
  deadline of ten, showed it on the host on 2026-12-18, the hard kernel's trace against
  `test_xh3kernel`'s. A task of the pool, in the unit's last slots, runs before their
  tasks of its deadline, whenever it was created. That follows from the unit's rule,
  which `test/host/xh3edf/ties.txt` checks on its model and the replay of the scripts on
  its RTL (`test/host/README.md`); no test runs it on the kernel with its pool. A task
  arriving with the deadline of the one running preempts it, on both.
- The unit counts an overrun as the hard kernel does, at the release that finds the
  instance unfinished, and skips that release. It keeps a bit a slot: two overruns of
  one task before the kernel reads them count as one.
- The overrun hook runs in the core's timer interrupt, which the unit raises. That
  interrupt is outside the levels of the interrupt controller, and the port keeps it
  above the devices' handlers too (`Escapement_Xh3edf_a.S`): a long hook delays the
  devices' handlers as well as the tasks. The hook leaves the interrupts masked: the
  handler does not save what a nested trap would overwrite.
- Under EDF, an event-driven task released is given its deadline by the unit's server,
  as the hard kernel gives it: the later of the time and the last deadline given, plus
  the workload. Of tasks signalled at one instant, the hard kernel gives the deadlines
  in the order of its list of signalled tasks, the last signalled first. The unit gives
  each at its signal, the first signalled first, and of those that waited for their
  slot's last deadline, the lowest slot first (escapement-core's `hazard3_edf.v`). Their
  deadlines then differ, not only in order: of two tasks of workloads 100 and 20
  signalled at 10, the hard kernel gives 110 and 130, the unit 30 and 130 when the
  second is signalled first (`tools/differential.py`). The last one given is the same.
- The unit's registers are each core's. A signal from core 1 would release the task
  on core 1's unit, where no kernel runs, and the task would be lost; under
  `DEBUG_MODE` `OSScheduleSuspendedTask` stops there. The events are core 0's on every
  kernel ("Between the two cores" above).
- No handler serves the pool. `OSCreateTaskLive` arms the slot itself, its first
  arrival the unit's time it reads, interrupts masked; the unit releases it within two
  cycles of that write, before the call returns, and a task of an earlier deadline, or
  the same, preempts the caller once the unit has raised its line: the caller may go
  on for a few instructions after the call (read in `hazard3_edf.v` at
  escapement-core's c187de2, not measured). A deletion right after the creation then
  finds the task released: it is taken, where the hard kernel refuses a task whose
  first release is still to come, and that instance runs. Created before the start or
  in `f`, a task is armed by the start with the others, at 0, and refused a deletion
  until then.
- `OSDeleteTaskLive` clears the slot's periodic bit. No arrival comes after it, and the
  instance under way, released or started, runs to its end. The slot goes back to the
  pool once that instance has ended and an overrun the handler read for the slot is
  counted, which the next `OSCreateTaskLive` reads, not at the next release. Since the
  unit counts an overrun at an arrival, an instance that overruns after the deletion is
  not counted. Nor are its cycles, until what would have been the slot's next arrival: a
  budget run past before then is not told (#292). One run past before the deletion is,
  before the slot goes back. Like the signals, the calls are core 0's: under
  `DEBUG_MODE` a call made on core 1, once its arguments are checked, loops there before
  it changes anything.

## On the Arduino UNO Q

The STM32U585 of the UNO Q takes the same calls too, under `STM32U5/Examples/uno-q`,
with its core at 160 MHz. `tools/unoq_load.sh` loads the images into SRAM over the
board's own SWD. The power-aware kernel is not ported to it (`stm32u5.md`).

- Two UARTs are available: `OS_IO_USART1`, on D1 and D0 of the connector at 115,200
  baud, and `OS_IO_LPUART1`, to the board's Linux (`/dev/ttyHS1`) at 57,600 baud by
  default, `OS_LPUART1_BAUD_RATE` otherwise (115,200 for `SleepU5` and `SoakU5`).
- Timer events take `OS_IO_TIM5`, since TIM2 is the kernel's.

### An idle task in Stop 2

`Escapement_Stop2.h` lets the idle task sleep in Stop 2. `main` calls `OSInitStop2()`
after `OSInitializeSystemClocks` and before `OSStartMultitasking`. It returns FALSE, and
leaves the idle task in Sleep, if the 32.768 kHz crystal does not run.

From then on, whenever the next arrival or timer event is 5 ms away or more
(`OS_STOP2_MIN_US`), the idle task sleeps in Stop 2 and has LPTIM1 wake the chip 3 ms
before it (`OS_STOP2_WAKE_US`). `OSSetStop2Wake` changes these 3 ms: the event must also
be 245 µs further off than them. The kernel's time is then advanced by what LPTIM1
counted. This asks the following of an application:

- In Stop 2 every clock stops except the 32.768 kHz crystal's, LPTIM1's and, when
  LPUART1 asks for it, HSI16's. The kernel moves TIM2 and TIM5 on afterwards. Any other
  timer the application drives, TIM3 for one, loses the time slept.
- The independent watchdog keeps running in Stop 2 unless an option byte freezes it
  (FLASH_OPTR.IWDG_STOP, not read on the UNO Q). The task that refreshes it keeps its
  period, asleep or not.
- There is no Stop 2 while a UART sends, nor while USART1 has a receive handler.
  LPUART1 receives through Stop 2. Its first byte is sampled while its clock starts,
  hence its 57,600 baud by default; at 115,200 the client sends a wake-up byte first
  and the bytes after it, within `OS_STOP2_LINK_WINDOW_US`, come on a running clock
  (`SleepU5.c`, `stm32u5.md`, "The wake-up byte").
- An interrupt that comes during Stop 2 is taken once the clock is raised again, up to
  some 1 ms later.
- The debug port sleeps with the chip, so an image is loaded with the reset held, as
  `tools/unoq_load.sh` does.
- LPTIM1 belongs to the idle task. An application may call `OSInitLPTimer` and the rest
  of `Escapement_LPTimer.h` only if it does not call `OSInitStop2`.

`OSAllowStop2(FALSE)` keeps the idle task in Sleep until `OSAllowStop2(TRUE)`.
`OSGetStop2Counts` gives the number of entries into Stop 2, the longest wake-up in ticks
of LPTIM1, and the number of wake-ups that came past their event. `SleepU5` uses all of
it.

The STM32U3 port has the same interface (`stm32u3.md`, "The idle task in Stop 2"), with
TIM4 in place of TIM5, LPUART1 on D1 and D0, and USART1 disabled across each Stop 2. Its
counts give, in place of the HSE's misses, the wake-ups whose MSI did not lock again
within `OS_STOP2_LOCK_TICKS`.
