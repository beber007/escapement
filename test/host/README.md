# The scheduler on the host

The four kernels also build for the machine that runs the tests, the one on Xh3edf on a
model of its unit. This page lists what those tests check, the defects they have caught,
and what they cannot see. It ends with a model of hardware, [the model of
Xh3edf](#the-model-of-xh3edf), and [the kernel on it](#the-kernel-on-xh3edf).

```sh
make -C test/host run
make -C test/host run OPT=-O2 SANITIZE=address,undefined BUILD=build-O2
make -C test/host refused
```

`refused` compiles each kernel with a scheduler or a power policy it does not name, and
expects its `#error` (#92), and with budgets each kernel that has none. It also compiles
the host tests with the power-aware kernel and no policy, under each scheduler, and
expects their own `#error` (#126). The CI runs it as a step of its own, apart from
`run`, which `tools/mutants.py` runs on each mutant.

A binary is made again when the command that made it changes (`CC`, `OPT`, `SANITIZE`,
a kernel's path): that command is kept beside it, in `<binary>.flags` (#256). `BUILD`
gives another directory, where the binaries of two builds are kept apart.

The kernels are compiled as they ship. Only the target layer is simulated
(`host_port.c`), and time is a variable. That gives what no board gives:

- task sets larger than an example carries;
- the 2^30 wrap of the kernel clock, without waiting eighteen minutes;
- the parts of the kernel that no example runs.

AddressSanitizer reports a read past a block, whatever the heap holds next to it. Signed
overflow, a shift out of range of its type and division by zero are made errors too, so
that they fail on every host. Left alone, a division by zero traps on x86 and yields 0
on arm64. The CI runs the tests a second time at -O2, the level of the firmware, under
the whole of UndefinedBehaviorSanitizer, because the optimiser takes more from undefined
behaviour at that level.

There are twenty-two builds:

- the hard and the soft kernel under EDF and DM;
- the power-aware kernel under EDF, DM and EDF* with OTE (`pa_edfstar`: EDF* also builds
  without DRA, #118);
- the power-aware kernel under DRA, DR_OTE and DM_SLACK;
- the six builds of the power-aware kernel again, at the STM32U3's operating points
  (`*_u3`, `HOST_U3_SPEEDS`): one slow point that does half the work of the fastest,
  where the others have the RP2040's three (#142);
- the hard and soft kernels under EDF and DM again, measuring execution times (`*_wcet`,
  `ESCAPEMENT_MEASURE_WCET`);
- the hard kernel under EDF with a pool of four tasks created as it runs, measuring or
  not (`hard_edf_live`, `hard_edf_live_wcet`, `ESCAPEMENT_LIVE_TASKS`).

Each build runs `test_scheduler` in every mode below. The `firm` modes run with the soft
kernel only. `wcet` runs with the measuring builds only. The `live` modes run with the
pool only. `test_ipc` runs once per kernel, the one on Xh3edf included (`test_ipc_xh3`,
on the model of the unit). A watchdog reports a kernel that loops, after 20 s of its
own time on the processor, the user time, whatever the machine's load (`watchdog.h`). A
child process that loops fails the test the same way, but for those meant to stop there,
which end alone after 1 or 2 s.

The measuring builds stand apart because the field they add to an event-driven task's
block would hide the reads past its end. AddressSanitizer catches those reads in the
other builds (`firmeventqueued`). In the measuring builds, every instance of a timed run
reads the kernel's largest time for its task (`OSGetTaskMaxTime`). That time must be the
most ticks given to any instance of the task that has already ended: the test counts the
ticks it gives each task.

| Run | What it checks |
|---|---|
| `test_scheduler` | ten periodic tasks over 200,000 ticks: every task activated as often as its period calls for, no deadline missed, tasks released together run in priority order |
| `create` | what the kernel refuses to create: a period of 0 or of 65535 turns of 2^30, a remainder outside [0, 2^30), a deadline of 0, past the period or of 2^30, an event-driven task without its event or with a workload outside [1, 2^30), more tasks than a byte counts, and for the soft kernel m of 0 or above k |
| `priority` | an event-driven task created before periodic tasks of shorter deadline runs after them |
| `ties` | under DM, tasks of one deadline, periodic or event-driven, released together run in the order of their creation, the one created first of higher priority (#194); outside DM (EDF, and EDF* under which DRA and DR_OTE run), no check |
| `wrap` | the clock jumped from event to event over three wraps, an arrival served late just short of each, tasks left in the ready queue across it; deleting any one of the three time shifts of the arrival and ready queues makes it fail — one of them is reached only through that late arrival, and one makes the kernel loop forever, which the watchdog reports |
| `wrapsim` | the same, an instance ending just before a wrap: under DRA and DR_OTE its entry in the simulation queue crosses it, and its deadline must shift too |
| `wrapinside` | the same, the counter wrapping inside the timer handler once it has found no overflow and before it reads the time (`HostOverflowCheckHook`): the arrival due just before the wrap must still be served, within its deadline, at each of three wraps |
| `wrapevents` | the same, an event-driven task signalling itself and waiting in the arrival queue beyond each wrap, where periodic tasks count turns of 2^30 apart |
| `events` | event-driven tasks woken by periodic tasks, by themselves and by a buffer slot filling up |
| `suspend` | an event-driven task ends exactly at its deadline with a signal pending, the soft timer interrupt taken at once inside `OSSuspendSynchronousTask`, the tasks it elects running on top of it. Under EDF, in each mode of `suspend` and `suspendalone`, each instance the task signals itself counts its deadline from the previous one, or from the end of that instance if later (2026-12-06) |
| `suspendalone` | the same task, alone but for a signaler, signalling itself nine times in a row: each instance is released again at the head of the ready queue in the handler's pass that suspends the one before, and must be measured (`ESCAPEMENT_MEASURE_WCET`) and simulated (DRA, DR_OTE) apart |
| `suspendturn`, `suspendaloneturn` | the same two, the handler's first read of the time finding 3 ticks gone and the comparator's flag raised: its loop takes a second turn after releasing the task again, which under DM_SLACK must not take its time from the new instance; under DRA and DR_OTE the instance must be charged the 3 ticks of that turn, which the simulation is brought up to at the end of the pass (#108). Under EDF, the second turn must not move the deadline of a task released at its very deadline: see `suspend` (2026-12-06) |
| `suspendagain`, `suspendaloneagain` | `suspend` and `suspendalone`, an interrupt entering the timer's handler 3 ticks after each task ends or is suspended, before the context switch: the task to start next, at the head of the ready queue, has not run. Under DM_SLACK that entry took the 3 ticks from its work; under the power-aware kernel each periodic instance must start with its whole work, and under DM_SLACK each event-driven one too, a task that resumes not checked (#107) |
| `suspendsim` | under DRA and DR_OTE, an event-driven task preempted, then released again at its deadline in the handler's pass that suspends it: the new instance must enter the simulation with its whole WCET, not less the last slice of the one ended |
| `simorder`, `simorderevent` | under DRA and DR_OTE, a task past its WCET runs on while a task arrives behind it, or an event-driven one is signalled, a zombie behind both in the simulation: the time since the last update belongs to the instances ahead, and the new instance must enter the simulation whole (#108) |
| `excessrelease` | under DRA and DR_OTE, an event-driven task released at its signal, then served late from the arrival queue, a periodic instance pending in the simulation: the server's excess since the last update, past its deadline, must drain none of that instance; the handler set the server's new deadline first and lost it (#116) |
| `simlate` | under DRA and DR_OTE, a release the timer's handler serves 30 ticks late: the new instance enters the simulation whole at that instant, the time since the last update, the 30 ticks since its release among it, taken from the other task's instance, as the kernel really releases it; it ends at 350, as at the fastest speed (under DR_OTE, past 350 and by its deadline, OTE slowing it down further) (#117) |
| `excesswrap` | under DRA and DR_OTE, a wraparound whose interrupt is served 50 ticks late, a periodic instance running across it and an event-driven task never signalled: the shift floors the time of the server's excess at 0, and the update after the wrap counts only the 50 ticks after it, an excess of 5 (#162) |
| `wraptie`, `wraptiezombie` | under EDF* (`pa_edfstar`, DRA and DR_OTE), an event-driven task released before the wraparound waits behind two periodic tasks; a periodic instance released after it, due at the same time, must go first in the ready queue, and under DRA and DR_OTE in the simulation, as EDF* puts the instance released last: the handler did not shift the event-driven task's release, which read 2^30 ticks later. The second, under DRA and DR_OTE: the event-driven task ended before its WCET and is a zombie in the simulation across the wraparound (#118) |
| `suspendslack` | under DM_SLACK, an event-driven task leaves a slack, the handler taken 3 ticks after its end: those 3 ticks must run the slack out, which sets the speed of the task of lower priority it elects |
| `suspendslack1`, `suspendslackturn` | the same, the handler taken 1 tick after the end: 5 ticks of slack are left, which slow the task elected to 50 MHz, 48 at the STM32U3's operating points, where the slack never reduced of #102 gave 48 too: there, these modes no longer tell that fault apart; the second also turns the handler's loop once more at the same instant, which must take nothing more from the slack |
| `suspendslackturns` | the handler taken at the end; after the turn that installs the slack, its loop turns twice more, the time 1 tick on for both: the first of these takes that tick, the second nothing, 5 left, 50 MHz. Without the handler's time stored in the first, the second took the tick again, 4 left, the fastest speed (a mutant marked as equivalent until 2026-12-04). At the STM32U3's operating points, both give 48 MHz |
| `suspendslackgone` | the same, the handler taken 7 ticks after the end, past the slack of 6, the task of lower priority of WCET 1: the slack must be gone, the fastest speed. At the STM32U3's operating points, a slack of 1 left there slowed that task to 48 MHz (#142) |
| `slacktickstart`, `slacktick1`, `slacktickover`, `slacktickgone` | under DM_SLACK, a periodic task of WCET 1 starts with another ready behind it, so that its speed comes from the slack alone, which a task of higher priority may leave: none at the start, the handler's first pass at time 0; 1 tick, that task of WCET 2 ending after 1; none, that task ending after 3, past its WCET; none, that task, event-driven, signalled at 5 and ending after 1, the slack of 2 run out by the handler's passes when the two start again at 20. At the RP2040's operating points a slack of 1 never slows the task down; at the STM32U3's, it slows it to 48 MHz, and each mode tells it from none (#142) |
| `signalinside` | an interrupt at each of the LLs of the suspension in turn, made by the timer's handler since #102, signals the task suspending itself, or wakes a task of higher priority, which signals it once it runs |
| `lull` | a task of 400 s wakes an event-driven task, with nothing in between: the reclaiming policies account for the aperiodic bandwidth over the whole interval at once, which overflowed 32 bits until 2026-09-25 |
| `busy`, `early`, `slack` | tasks that take time, instances ending at or before their WCET or leaving time to others: the speed the power-aware kernel picks decides whether deadlines hold |
| `busyagain` | `busy`, an interrupt entering the timer's handler 3 ticks after each pass that elects an instance not yet started and that no timer event, signal or end of the run follows within those ticks, before the context switch; the run must stop at its end: the power-aware kernel took those ticks from the work of the instance, which had not run; each instance must start with its whole work (#121). Not after an end, which `suspendagain` and `endagain` cover |
| `eventagain` | the same for an event-driven task signalled while a periodic one runs, which preempts it: DM_SLACK took the 3 ticks from its work too, and is the one policy whose event-driven work the host checks (#121) |
| `endagain` | `busy`, an interrupt entering the timer's handler 3 ticks after each end that no timer event, signal or end of the run follows within those ticks, before the context switch, `_OSNoSaveContext` still set: under the power-aware kernel each instance must start with its whole work, and each task preempted before must resume with the work it had then, which only the handler's test of `_OSNoSaveContext` keeps (#124). Not under the builds that measure times, where those ticks count in the time of the instance ended |
| `suspendedagain` | `eventagain`, the interrupt entering the handler 3 ticks after each of the 3 suspensions of the event-driven task instead of after its election, and after the ends of the periodic task as in `endagain`: under the power-aware kernel the periodic task it preempted must resume with the work it had then, 3 times (#124). Not under the builds that measure times |
| `expiry` | the time a task left unused runs out while the processor idles; the task set was found by searching random ones for a deadline that a kernel whose slack never runs out misses |
| `reclaim` | that time slows down a task that is not the last of its busy period |
| `reuse` | a task slowed down on that time is preempted by one that may use it too, under DM_SLACK: what the first used is gone |
| `overrun` | a task takes six times its WCET: past it, the power-aware kernel runs it at the fastest speed |
| `firm` | (m,k)-firm tasks under a declared overload of 220 %, soft kernel only |
| `firmwrap`, `firmlong` | optional instances across the wrap, and one of 2^23 ticks, whose schedulability test left 32 bits |
| `firmevents` | (m,k)-firm tasks beside an event-driven task, whose workload the soft kernel computes under EDF; each task reads its place in its pattern (`OSGetTaskInstance`) |
| `firmwait` | tasks taking time, the mandatory instances keeping the processor busy across a whole period of an optional one, which is still in the ready queue, never started, when its task arrives again: the kernel takes it out before inserting the next, every mandatory instance runs, none twice, and the ready queue stays whole |
| `firmeventwait` | an optional instance started under EDF, then delayed by an event-driven task declaring its WCET and workload but no share of the processor, signalled as an interrupt handler would at chosen times: the schedulability test must count it, and no deadline is missed |
| `eventrelease` | an event-driven task signalled a workload after its previous signal, its first instance preempted by a periodic task of higher priority: each instance ends within its workload of its signal, the next release counted from the previous one, not from the last time the task was elected |
| `firmeventahead` | soft kernel under DM only: an optional instance tested while an event-driven task of higher priority cannot be released again yet; the test counts its interference from that release, and the last instance that does not fit whole by its WCET. The instance fits by 10 ticks, and ends at 1990 under the worst signals; counted from now, or the remainder whole, it would be dropped |
| `firmeventqueued` | soft kernel: an optional instance tested at its arrival while an event-driven task, signalled again too soon, waits in the arrival queue; the test steps over its smaller control block, which read as a periodic task's is read past its end (AddressSanitizer) |
| `firmwrapmandatory` | soft kernel: an optional instance tested just before the wrap, its deadline beyond it, while another task's next mandatory instance arrives beyond the wrap too; the instance fits by 499 ticks, and is dropped if that arrival is not brought back by 2^30 |
| `simstale` | a task ending early, then arriving behind a task that runs on: both keep their deadlines under every kernel, and under DRA and DR_OTE the simulation queue stays whole, checked after each timer event of the timed runs. Until #108 the previous instance was still in the simulation queue there, and the insertion took it out. Brought up to date before the insertion, the simulation has now used it up, and `simbehind` takes that path |
| `simbehind` | under DRA and DR_OTE, WCETs that overload the processor, which the kernel does not refuse: an instance is released while the one before still has 10 ticks in the simulation. The insertion must take that one out and link the task once, whole. A kernel that leaves it linked loops the simulation queue, which the test catches (#108) |
| `firmoverload`, `firmoverloadinstances`, `firmoverloadshare`, `firmoverloadsum` | soft kernel: optional instances tested while more than 2^30 ticks of work are declared before their deadline, by single instances, whole instances, or, under EDF, the share of the event-driven tasks at 200 and 128 / 256; each guard of the 32-bit sum is reached, and each taken out shows in UndefinedBehaviorSanitizer but one, which the check after it makes redundant |
| `signals` | three signals of an event before its task runs: it runs twice, the third finding the second kept; an event no task was created for is signalled without effect |
| `notask` | the kernel started with no task created sets itself up and elects the idle task |
| `trace <ticks>` | tasks read on the standard input, one a line: `P wcet period deadline takes` a periodic task, `E takes workload` an event-driven one, `S time task` a signal of its event, and, soft kernel only, `F wcet period deadline takes m k` an (m,k)-firm task; run for that long, prints who ran from when, for how long and at what speed, when each instance ended, and when the timer interrupted, for `tools/differential.py`, which draws schedulable task sets at random and checks every trace against EDF or deadline-monotonic scheduling |
| `createbounds` | tasks the kernel must accept at the edges of what it refuses: a period of one whole turn of 2^30, a deadline of one tick, a deadline past the remainder in a period of a turn or more, a workload of one tick |
| `longperiod` | a task of period 2^30 + 1000, which counts its turns apart, over three wraps: released four times, each on time |
| `twosignals` | two events signalled at the same instant before the timer handler runs: both tasks run, once each |
| `eventspacing` | an event-driven task of workload 300 signalled at 50, 150 and 400: released at once at its first signal, then from the arrival queue at 350 and 650, a workload after each release |
| `minspeed` | a light load with `OSSetMinimalProcessorSpeed`: the power-aware kernel never goes below it, which five of its six builds at the RP2040's operating points would otherwise do, all but DRA (2026-12-04). At the STM32U3's, the minimal speed is the fastest, and all six would go below it; two tasks released together with equal deadlines, which EDF* breaks by arrival and address |
| `endinside`, `endinsidebusy` | `early` and `busy` with the soft timer interrupt taken at one compiler barrier of the kernels in two, at random (`HostCompilerBarrierHook`), where a task ending leaves its stores in the order the handler relies on; the interrupt completes first, as on the target, what `FinalizeContextSwitchPreparation` completes. The time does not move there, so who ran when and how fast must be as in the run without those interrupts, which a child process makes first |
| `timewrap`, `timewrapbusy`, `timewrapidle` | `early`, `busy`, and two tasks arriving together after an idle time, started at the phase of the counter where one of the first sixteen instances ends at the last tick before the wrap; the interrupt of the wrap is taken at each of the first seven time reads and barriers of that end in turn (`HostTimeReadHook`, `HostCompilerBarrierHook`), where the kernel may hold a time from before the shift. Every check of the timed run must hold. Each run is a child process |
| `wcet` | measuring builds only: a task of 100 every 500 preempting one every 1000 whose instances take 600 to 800, those of 800 ending at the instant their task is released again; each task's largest time and its instances ended as the test gave them, the preemptions not charged, and a task whose figures find no memory refused. The kernel that closed an instance only at the next context switch missed those ends, the task started again and found running, and merged two instances (firmwait, 2026-10-23) |
| `live` | the pool's builds only: a controller made by `OSCreateTask` creates and deletes four tasks of the pool at chosen instances, each call's soft timer interrupt taken inside it as on the target; a task created before the start released at 0 and not deletable before; the pool full refusing a fifth; a zombie deleted, its block back at once and taken by the next; a task deleted while released, not started, running that instance and giving its block back at its next release; a task deleting itself; deletions refused twice, of a block back in the pool, of no block of the pool. Every release on time, each first one a deadline ahead, the arrival queue whole. The controller's block filled with the value of a deletion: `OSCreateTask` must clear it. Under `*_wcet`, the figures of a block taken again cleared |
| `livewrap` | a task created by a task just before the 2^30 wrap, which then runs past it: the handler serves the request after the shift, and the task is released then, its deadline a period ahead; a task created from inside the handler, as an interrupt handler would, just before it drops the soft timer interrupts raised: served in the same pass |
| `liveonly` | no task but the pool's, none at the start: the timer runs all the same. At 1000, interrupts masked as in an interrupt handler's section, A of 300 and K of 2^30 + 300 created, both released at 1000; K deleted at 1900, a zombie, a second deletion refused, A going on; L takes K's block at 2800 and is released, though K left its next arrival a whole period ahead; A and L deleted at 3700, after which the pool gives four distinct blocks and refuses a fifth. The calls leave the interrupts masked (they unmasked them, review of #45) |
| `liveoverrun` | a task deleting itself in an instance that overruns: the overrun counted, its block kept until the release after, not given back at the one the overrun skips; B, which takes the block then, starts from no overrun and, under `*_wcet`, no figure of the task before |
| `livehook` | the overrun hook deleting a task of the pool due in the same pass of the handler, a zombie: that task released as any, its block given back at its next release, the list of requests whole (it was freed while still on it, review of #45) |
| `livewraprace` | a task created as the counter passes 2^30 between the handler's test of the overflow and its reading of the time: the request waits for the shift, the task released at the time read after it, with no overrun (it was shifted a second time, 35,791 overruns, review of #45) |
| `livewraplate` | the same, the overflow interrupt taken after the handler has read the time: the time read, below the one before, holds the request back |
| `livewrapfirst` | the same at the first wraparound with no other task, the time read after the wrap, 0, not below the one before: the overflow's flag holds the request back, then the task is released at that 0 |
| `test_ipc` | Each operation of the FIFO queue and of the queue between the cores, interrupted at each of its LLs by another, which must complete it or move Tail or Head on for it. Every creation of a queue or buffer refused, not crashing, when memory runs out at each of its allocations. The FIFO queue past the wrap of its indices, started below it; refusing a node when full; a dequeue preempted while the operations preempting it bring its index back to the value it read, as 16 bits did after 65,000 of them. Both slot buffers through their states, and a reader coming in the middle of a write, at the writer's first barrier or at its last with the slot before left unread, over blocks filled with 0xA5 as SRAM is rather than zeros. A dequeue from no queue and a write to no buffer give nothing; an enqueue whose SC fails tries again. The queue between the cores of the RP2350 (`Escapement_CoreQueue.c`) in order, full, empty and round its array, its SCs, the one that advances Tail or Head among them, made to fail on purpose. |

Under the power-aware kernel, every run also checks the speeds asked for. They must
always be operating points of the RP2040, or of the STM32U3 in the `*_u3` builds. Where
slowing down is possible, some speeds must be below the fastest and some at it. With
event-driven tasks in the set, or under DRA when tasks take their WCET, only the fastest
is allowed, since a waiting event-driven task can be woken at any time. When the
power-aware kernel joined the test (2026-09-22), the speed changed over four thousand
times on the task set and the wrap. A kernel that never slows down fails. The runs that
check the speeds this way also check that each pass of the timer's handler ends at the
fastest speed (#162).

## What it has caught

`docs/method.md` describes several of the defects that the host test caught. The kernel
shipped scheduling deadline-monotonic while every page said EDF. The soft and
power-aware headers forced deadline-monotonic scheduling too. The idle task was read
past its block. DRA, DR_OTE and DM_SLACK did not compile, then showed four defects once
built.

Two more defects concern the soft kernel. Under EDF, the soft kernel computed the
workload of an event-driven task as `(wcet << 8) / aperiodicUtilization`, and ignored
the workload passed. The examples passed 0 for both the workload and
`aperiodicUtilization`. That is a division by zero, which gives 0 on a Cortex-M and a
crash on x86. Under DM, the soft kernel shifted at every wrap a deadline it never set,
until the value overflowed. A workload given is now taken as is, and a creation with
neither a workload nor a share is refused. The deadline is now set for every instance.
The sanitizer flags fail on the old code.

### How the host stands in for the target

The atomics of the host keep a reservation, as the target does. An LL sets the
reservation and its SC consumes it. Code that a test runs between them (`HostLLHook`),
as an interrupt would, makes the SC fail. `_OSDisableInterrupts` masks that code as it
masks an interrupt: a hook that finds interrupts masked holds its interrupt until they
are unmasked (`HostUnmaskHook`). A soft timer interrupt raised meanwhile is held the
same way. `OSMalloc` can be given a budget of allocations (`HostMallocBudget`).
`OSMalloc` can also fill its blocks with a byte instead of zeros (`HostMallocFill`), as
SRAM is.

### The audit of the inherited kernel

The audit of 2026-09-25 added the runs from `create` to `firmlong`, and the reader in
the middle of a write. Each of these runs failed on the kernel before its fix, with a
hang, a corrupted queue, a missed deadline or a sanitizer report. The findings are
listed in `docs/method.md`, "The line-by-line audit". Two of those fixes were wrong
("Two fixes that were wrong" there):

- the reader at the writer's last barrier fails on the first fix, under every kernel;
- `signalinside`, with a task of higher priority, fails on the second fix, with a
  segmentation fault under deadline-monotonic scheduling.

### Races closed after the audit

On 2026-09-25, each run below reached a race or a path that no run had taken. The story
of each is in `docs/method.md`, "Races and limits closed after the audit".

- `endinside`: the power-aware kernel left the next task at the speed of a task ending
  between two interrupts. The kernel before the fix fails in each of the five
  power-aware builds, at both loads, except DRA with tasks taking their WCET, where it
  has nothing to reclaim. The kernel after the fix fails once the handler ignores
  `_OSNoSaveContext`. So that tasks end here as on the target, the test clears
  `_OSNoSaveContext` where the context switch would, and it takes each soft timer
  interrupt through what `FinalizeContextSwitchPreparation` does.
- `firmwait`: an optional instance is still ready at its next arrival. Instances that
  run in no time never leave such an instance behind. The kernel takes the instance out
  correctly. With that removal taken out, the run hangs.
- `firmeventwait`: under EDF, with no share declared for the event-driven tasks, the
  soft kernel's test of an optional instance left those tasks out. Before the fix, the
  run hangs on the overload guard.
- `timewrap`: under DM_SLACK, a task ending read the time before its reservation, and
  the slack grew by 2^30 after the wrap. The kernel before the fix misses a deadline
  under `timewrapidle`. The other runs pass on it: their slack goes to no task that may
  use it.

`eventrelease` found a defect inherited from ZottaOS (2026-10-04). The run was written
for a branch that coverage showed untaken. The soft kernel set an event-driven task's
earliest next release each time it elected the task, not once where the task is
released. Under DM, an instance was signalled 300 ticks after the previous one; 300
ticks is its workload. The instance ended 419 ticks after its signal, where the analysis
bounds its response at 210. The kernel before the fix fails `eventrelease` and
`firmeventahead`.

### Faults planted, then mutants

When the test was written (5018fdb, 2026-09-21), 14 of 15 faults planted by hand in the
hard kernel failed a check. `expiry` and `reclaim` were added when a slack that never
ran out and a DM_SLACK that reclaimed nothing passed every other run. `tools/mutants.py`
now plants faults by the thousand (`docs/method.md`, "Mutants").

Three things of the harness changed on 2026-10-04, each after a mutant of the hard
kernel survived every run:

- `OSMalloc` fills its blocks with 0xA5, as the target's SRAM is not zeros: a field that
  a creation leaves unset no longer reads 0.
- `RunAcross` holds a task elected before the wrap over the wrap only when the task's
  deadline lies beyond the wrap, so that the deadline sits in the ready queue while the
  kernel shifts the times. Before, `RunAcross` held a task whenever the wrap was its
  next interrupt. A task of a period past 2^30, released on time, then ran a whole turn
  late (`longperiod`). The first correction held a task only within the last `LATENCY`
  ticks. With that correction, no task sat in the ready queue across the wrap, and the
  coverage check found that no test ran the shift of the ready queue's deadlines.
- Every task that ends, by `OSEndTask`, or by `OSSuspendSynchronousTask` through the
  timer's handler since #102, must leave its context unsaved (`_OSNoSaveContext`) and
  ask for a context switch, as the timer handler must. The host's port only counts these
  requests: a run that sees a task end without one fails.

## Coverage

Coverage is a check (`python3 tools/coverage.py`, in CI since 2026-10-04). Every line of
the four kernels and of the queue between the cores that some build compiles must run
in one of the builds. Otherwise the line must say, where it stands, why it cannot run,
with `COVERAGE-LINE` or `COVERAGE-OFF` ... `COVERAGE-ON` in a comment. An excluded line
that runs fails as well. Branches must not fall below `coverage-floor`. The test
binaries are read one by one: a view merged over the nine builds had left out lines of
DM_SLACK, two of them never run. On 2026-10-04, the check found 68 lines that no run
took, and 86.5 % of the branches taken. Tests were written for the logic among those
lines, and these tests found the defect of `eventrelease`. Dead code was removed:
`Initialize` could not fail, and OTE, DR_OTE and DM_SLACK had a branch for an empty
arrival queue, which the active periodic task never leaves empty. The soft and
power-aware kernels now refuse a WCET past the deadline. 37 lines remain excluded:

- the assertions of `DEBUG_MODE`;
- the helpers of the wait-free queue that find their work done;
- DRA's update interrupted by another.

On that day, 90.5 % of the branches ran. On 2026-10-05, 91.15 % ran, after the tests
that the mutants called for (`method.md`).

The earlier figures are by line only:

- 90 % of the hard kernel (2026-09-21, up from 24 % before the runs of events, queue and
  buffers);
- 87 % of the soft one, 90 % of the power-aware one (2026-09-22);
- over the nine builds merged, 96.9 %, 95.1 % and 96.2 % of the three kernels, and 100 %
  of the queue between the cores (2026-09-25).

## What it cannot see

What is left of the wait-free queue is an operation that finds its work done while
helping another. That case takes two nested interruptions. The host interrupts an
operation only at an LL, one thread at a time. Every interleaving is left to the models
of `test/model`.

Tasks run on no stack of their own, and the test calls the elected task itself, so the
context switch is not tested here. The defect of the Cortex-M0 context switch that lost
the idle task's type showed only once its assembler ran, under Renode. The kernel's own
code and each change of speed take no time here either: the test checks the policy, not
its cost on a processor.

## The model of Xh3edf

Xh3edf is the unit of escapement-core's Hazard3 that schedules tasks by earliest
deadline first: the core releases the tasks, selects one and preempts. A kernel built
for it has no ready queue, no arrival queue and no timer handler of its own to test
here. So the host needs the unit. `xh3edf_model.c` is a model of it in C, written from
the unit's Verilog, `hazard3/hdl/hazard3_edf.v` of escapement-core at commit c187de2,
and at 6cfb149 for its deadline-monotonic priorities.
`test_xh3edf` tests the model alone, and `test_xh3kernel` runs a kernel on it,
`EscapementHardXh3edf.c` ([below](#the-kernel-on-xh3edf)).

A kernel reaches the unit through two macros, a read and a write of one of its CSRs. On
the host they call `HostXh3edfRead` and `HostXh3edfWrite`. The test moves the time
with `HostXh3edfTick`, and reads the lines the unit raises with `HostXh3edfRequest` and
`HostXh3edfOverrun` (`xh3edf_model.h`).

The model holds:

- the slots, 8 as on escapement-core's bench and SoC, periodic or event-driven;
- the arrivals, deadlines and overruns of periodic slots, as the unit handles them: a
  bit of `EDFOVR`, the release skipped, the deadline kept;
- early release (`EDFLEAD`, `EDFSTART`);
- the total bandwidth server of event-driven slots: a release by `EDFREL`, one that
  waits for its slot's last deadline, one kept for the end of the instance, which is
  the unit's SIGNAL per slot, and the next one lost;
- the selection, the lowest slot among equal deadlines, and `EDFCTRL` bit 1;
- deadline-monotonic priorities, `EDFCTRL` bit 3, unless a test clears
  `HostXh3edfHasDM`, for a unit built without them;
- the (m,k)-firm slots, their optional instances waiting until `EDFOPT` admits or drops
  them, unless a test clears `HostXh3edfHasMK`, for a unit built without them;
- the stack of running tasks, the claim (`EDFNEXT`) and the end (`EDFDONE`).

The budgets (`EDFBUD`, `EDFUSED`, `EDFMAX`, `EDFRUN`) count cycles, which the model does
not see pass: a test says how many the task on top runs (`HostXh3edfCharge`). That the
unit leaves out the traps' cycles is thus not checked here. Built with
`HOST_XH3EDF_BUDGET_BITS=0`, the model is a unit without budgets.

It leaves out `EDFPHASE`; the register windows (`MWINDOWS`); the debugger's halt and
U-mode. An access to a register it does not have stops the test.

### The order within a tick

The unit works by cycles, the model by ticks. What the unit does in the cycles of one
tick happens in the model at one instant, in this order:

1. the time moves on by one;
2. every periodic slot whose arrival has come is released, or overruns;
3. the releases that waited for a deadline now passed are made, the lowest slot first,
   each taking the server in its turn, if there is one;
4. then the kernel's accesses, in the order of its calls.

On the unit, 2 takes the first cycle of the tick and 3 one cycle a slot from that same
cycle on. So 4 is what a kernel sees, unless it writes within those first cycles.

The model does not show three things, which only the unit does:

- In one cycle the unit makes one event-driven release: that of `EDFREL` or `EDFDONE`
  first, then the waiting slot of lowest number. An `EDFREL` written in the first
  cycles of a tick, while two slots wait, comes between them and takes the server
  before the second. In the model it always comes after both.
- The unit's selection is registered, one cycle old at a claim. The model's is that of
  the instant.
- A periodic slot whose arrival is several periods behind the time catches up one
  period a cycle on the unit. The model does it at once.

`tools/check_edf.py` of escapement-core checks the unit itself, to the cycle.

### The runs

| Run | What it checks |
|---|---|
| `test_xh3edf` | the unit's rules through the CSR accesses a kernel makes: the reset and the count of slots; periodic slots; equal deadlines; overruns; the server, a release waiting, kept and lost; the order within a tick; `EDFCFG` cleared on an instance released; `EDFLEAD`; the time across its 32 bits; what the unit drops; then six tasks, two of them event-driven, over 30,000 ticks across the wrap, every deadline kept and every instance run |
| `script xh3edf/*.txt` | eleven scripts of CSR accesses, each read held to the value the script expects (`xh3edf/README.md`). escapement-core's `tools/xh3edf_replay.sh` replays the same scripts on the unit |
| `trace <ticks> [phase]` | tasks read on the standard input, in the lines of `test_scheduler`'s `trace` less `F` and `B`, run by a loop that stands for the unit's handler; prints who ran when for `tools/differential.py`. A phase starts the unit's time short of the wrap of its 32 bits |

`tools/differential.py` draws its task sets for the model too, as `xh3_model`, and
checks each trace against EDF as it does `hard_edf`'s. Of the releases made at one
instant, it takes the unit's order: those that waited for a deadline first, then the
signals in the order written, where the kernels take the signals by task. In half of the
sets with two event-driven tasks or more, the first two are drawn to be first signalled
at one instant, kept so unless a signal would then come while its task's previous one
waits, and the signals of one instant are written in a drawn order. On 2026-12-17, 300
sets and 100 that overrun held, 1,069 releases skipped, 62 sets with signals at one
instant. In 29 of the 62 the order written was not the tasks', and each of those 29
traces failed when checked by the kernels' order instead. The checks that the timer
interrupts only at a release, and once at an instant, are off for it: the unit releases
the tasks, and its timer interrupt only tells overruns. Its sets that overrun take no
interrupt at a kernel's barriers either, the model having none.

### What was checked, and what was not

On 2026-12-17, 27 faults were planted by hand in the model, one at a time: a tie to
the highest slot, waiting slots taken highest first, a signal not kept, an overrun not
skipped, and so on. `test_xh3edf` caught all 27, the scripts 26, `differential.py` 13.

The model was written from the unit's Verilog, and so were the scripts' values: until
both are run on the unit, they share their author's reading of it. On 2026-12-17 the
eight scripts, and 300 random ones whose 1,582,501 reads the model had filled in, were
replayed on `hazard3_edf.v` at c187de2 under Verilator 5.054, the time held and the unit
left 600 cycles to settle after each step. Every read agreed. Left 16 cycles, the eight
scripts still agreed, and 88 of the 300 random ones did not: the first read to differ
was an arrival in 75 of them, a slot still catching up, the third limit above; an
overrun bit in 7 and a deadline in 6, which were not traced further. That harness was a
throwaway one. Its place is taken by escapement-core's `tools/xh3edf_replay.sh DIR`, on
its branch `integration`, under Icarus Verilog: on 2026-12-18 the eight scripts agreed
on the unit, every read, left 600 cycles and left 16. On 2026-12-19 so did the ten, at
2e4bab6, `early` and `early-cfg` among them: a release written before the unit is
enabled, and kept when its slot is disarmed after it.

The kernel that runs on the model adds its own code to check: its records, its event
queues in software when it has them, and the order of its accesses
([below](#the-kernel-on-xh3edf)).

## The kernel on Xh3edf

`EscapementHardXh3edf.c` keeps the hard kernel's calls and leaves the scheduling to the
unit (`docs/api.md`, "On escapement-core's Hazard3"). It holds the periodic and the
event-driven tasks, the pool of tasks created as it runs, their overruns, their budgets
with `BUDGET=1`, the FIFO queues and the slot buffers, the start and the idle loop
(#207). Its port to escapement-core's Hazard3 is `make ARCH=riscv KERNEL=XH3EDF`
(`docs/riscv.md`); here it runs on the model, with the host's layer
(`Escapement_Processor.h`), which turns its two macros into the model's calls.
`test_xh3kernel` stands for the port: its handler of the unit's lines claims while a
slot preempts, calls the task, and claims again once `OSEndTask`, or
`OSSuspendSynchronousTask` for an event-driven task, has ended it, by `longjmp`, as the
port's handler takes its stack back. The interrupts are taken at each
tick unless masked, the timer's, the overruns, first; the unit's lines also when the
kernel unmasks them, and as soon as a claim lets them in, where a slot of the same
deadline preempts the task before it runs.

| Run | What it checks |
|---|---|
| `test_xh3kernel` | six periodic tasks over 30,000 ticks: each instance released at its arrival, ended by its deadline, called with its argument; none overruns; tasks preempt one another; each ends masked |
| `create` | what `OSCreateTask` refuses: a period of 2^31 ticks or more, the bounds of the hard kernel, a task more than the kernel's slots, `XH3EDF_SLOTS` (the start checks that the unit has them, `slots`); what it takes at the edges |
| `start` | on a unit an image before left enabled, its time and three slots armed, their arrivals not come, and a fourth armed with its overrun set: `f` called masked, after the lines are set, the time stopped at 0, no slot armed, the one of a task `f` creates among them; then each task released at 0, the time running, ties on; a creation once the kernel runs refused; the overrun left cleared, not counted |
| `overrun` | a task two and a half times as long as its period: each release that finds it running counted, told to the hook masked, with its argument, and skipped; the counts of each task |
| `overrunstop` | the same without a hook, with one that stops, and with one that unmasks and stops, in a child process: the kernel stops, masked |
| `budget` | a budget of one tick an image before left, under instances of three: each overrun cleared by the handler's first pass, counted nowhere, the hook not called, the task run at each period (#217) |
| `budgets` | `test_xh3kernel_budget`, built with `ESCAPEMENT_BUDGET`, a tick of 150 cycles: a budget and a longest instance an image before left cleared by the creation; what `OSSetBudget` refuses; a task preempted by another, its instances within the budget and at it not told, those past it told once, at the first tick past it, with its argument, masked; a budget changed from the next instance on; the cycles of each, the preemptions left out |
| `budgetstop` | the same build: without a hook, each instance past its budget counted, the task going on; a hook that unmasks and answers `OS_OVERRUN_STOP`, in a child process: the kernel stops, masked |
| `budgetcore` | the same build: a budget given from core 1, in a child process: `DEBUG_MODE` stops there, the budget left as it was |
| `budgetlive` | the same build: a task of the pool that sets its own budget, runs masked past it and past its period, deletes itself and ends; the budget told first, the task its hook creates kept off the slot whose overrun is still to count; the slot then given to a task with no budget nor longest instance |
| `budgetboth` | the same build: two budgets run past before the handler reads either, one of a task of the pool deleted: each told with its own argument, the task the hook creates kept off the slot left to tell |
| `budgetgone`, `budgetgonelong` | the same build: a task of the pool that deletes itself, then runs past its budget: no cycle counted and no hook called, as on the unit (#292); in the second mode, the instance goes past its slot's next arrival, from which its cycles count again, and the hook is told |
| `user` | `test_xh3kernel_user`, built with `ESCAPEMENT_UMODE` too: a user task refused to an event and to the pool; one past its budget ended at the first tick past it, or, its budget told as another task or a device's handler runs, once back to it, whatever the hook answers; a fault recorded and told with its slot, -1 for none. The traps and the memory protection are `UserPico2`'s to check, on escapement-core's SoC |
| `userover` | the same, the task that runs as the budget is told in user mode too: it goes on to its end |
| `userquiet` | the user task past its budget without a hook: counted, and ended all the same |
| `lead` | `test_xh3kernel_lead`, built with the budgets and `ESCAPEMENT_LEAD` at 2: a period of the lead refused; three periodic tasks and an event-driven one over 20,000 ticks: none starts before its arrival, that of the earliest deadline starts at it, the event-driven one at its signal, no overrun, the wait in no task's budget. The test's handler waits as the port's does: that of the port is `LatencyTickPico2`'s to check, on escapement-core's SoC |
| `leadshort` | the same build: a period a tick longer than the lead taken, and one of 2^30 ticks |
| `leaddeleted`, `leadwait` | the same build: a task of the pool deleted once released, before its claim, and in the handler's wait: its last instance runs as soon as the task that deleted it ends, and does not wait for the next arrival, which `EDFSTART` gives from then on |
| `dm` | `test_xh3kernel_dm`, built for deadline-monotonic scheduling, which runs most of the modes without budgets too: a task of a shorter deadline preempts one due earlier |
| `dmties` | the same build: four tasks of one deadline, two of them event-driven: the one created first preempts, the others run in their order |
| `dmevents` | the same build: two events signalled by `f`, then by an interrupt: each instance due a workload after its release, which waits for the last deadline |
| `dmunit` | the same build, on a unit without these priorities: the start refuses, before `f` |
| `firm` | `test_xh3kernel_firm` and `_firm_dm`, built with `ESCAPEMENT_FIRM`, which run most of the modes above too, each task then mandatory: what the creations refuse and take at the bounds; the workload of an event-driven task from its share; a test with no instance left waiting |
| `firmstart` | the same builds: two first arrivals put off by `startInstance`; the number each instance reads, others dropped in between, and the same read while no task runs |
| `firmevents <n>` | the same builds: an optional instance that the event-driven task leaves just the time for, or a tick too little, signalled or not; under deadline-monotonic scheduling, one of an equal deadline and one of a longer one |
| `firmduring <ticks>` | the same builds: time passes in each test; a mandatory task that arrives meanwhile runs at once, and an instance replaced is not admitted; the test unmasks between two slots |
| `firmtime` | the same builds: the test's own time, and that of a task that preempts it, leave the instance too little |
| `firmchoice <n>` | the same builds: another instance comes to wait, or the one chosen is replaced, while a test chooses |
| `firmread` | the same builds: an arrival that comes between two reads of its slot by the test, which then reads it again |
| `firmheavy <n>` | the same builds: declared executions whose sum passes 2^30, or comes near |
| `firmlast` | the same builds: an instance left one tick, which the event-driven task takes |
| `firmwrap` | the same builds: instances dropped, or that do not read their number, over more than 2^32 ticks, each still counted |
| `firmsums <n>` | the same builds, and `test_xh3kernel_firm_margin`, which keeps the two ticks of the target: sets drawn at random, periodic and event-driven; the first test of each admits the longest execution that a sum made arrival by arrival allows, and drops one a tick longer |
| `slots` | `test_xh3kernel_few` and `_more`, the unit given 4 slots under a kernel of 8, and 8 under one of 4: the start refuses, and runs no task |
| `events` | event-driven tasks beside periodic ones over 30,000 ticks: one woken by a periodic task, one by the start's `f` then by itself, two that share an event, one by a slot buffer filling up; each deadline the server's, the later of the release and the last deadline given, plus the workload |
| `signals` | a few signals at chosen instants, from `f`, from a task and from an interrupt: each release and its deadline as the unit holds them (`EDFCFG`, `EDFABS`, `EDFSTART`); a signal no task waits for kept once in its event's queue, the next lost; the task that suspends on it releases itself, once; two tasks on one event in turn; what `f` may still create |
| `turns` | three tasks on one event take turns over 60 signals, memory filled with counts |
| `suspend` | a suspension with a signal pending, the next instance released at the last deadline, and one without, beside a periodic task that overruns: `OSGetTaskOverruns` 0 for the event-driven task |
| `createevents` | what `OSCreateSynchronousTask` refuses: no event, a workload of 0 or below or of 2^30, a 256th task on an event, a task more than the slots; a refused call changing nothing; the start refused when memory runs out |
| `buffers` | the 3- and 4-slot buffers between tasks, a writer waking its reader; the buffers alone are `test_ipc_xh3`'s |
| `fifo` | the FIFO queue between a producer task and its consumer, which preempts it between two nodes; the queue alone is `test_ipc_xh3`'s |
| `core` | a signal from core 1, in a child process: `DEBUG_MODE` stops the kernel, the task left on its event |
| `live` | `test_xh3kernel_live`, on a unit without budgets, a pool of four (`ESCAPEMENT_LIVE_TASKS`) in the unit's last slots, over 100 ticks: the timings `OSCreateTask` refuses refused; a task created before the start, and one in `f`, released at 0, the first not deleted before then; tasks created as it runs released at their creation, every period, each instance by its deadline; a fifth refused; a task deleted between two instances, and one deleted in its instance, which ends, neither released again; a second deletion, a handle not of the pool, `NULL` refused; a task that deletes itself; a slot given again only once its instance has ended, with its handle; each call leaving a task's interrupts unmasked |
| `livehook` | the same build: a task of the pool that overruns, deleted by the overrun hook, its instance ended and none after; its slot given by a device's interrupt to a task released at once, which reads no overrun of its own; the hook and the handler left masked; a task deleted as soon as created, released by then, its one instance run |
| `liveovr` | the same build: a task of the pool that runs masked past its next arrival and that of a lower slot, deletes itself and ends; both overruns counted, the hook told of each with its own argument, and the task the lower slot's hook creates kept off the slot whose overrun is still to count |
| `liveslots` | the same build: `OSCreateTask` takes the slots outside the pool, and it and `OSCreateSynchronousTask` refuse a task more |
| `trace <ticks>` | `test_xh3edf`'s mode trace through the kernel, its event-driven tasks each alone on its event and their signals sent by an interrupt of a device, in the order of their lines; the phase must be 0, the kernel starting its unit's time there |

For one set, `test_xh3kernel trace` and `test_xh3edf trace` print the same trace: the
second lays the slots out by hand under the same handler's loop. On 2026-12-18, five
sets gave the same lines, among them three run with the overruns going on, and one of
eight tasks, three of them of one deadline. `tools/differential.py xh3_edf` runs the
sets it draws for `xh3_edf`, by `hard_edf`'s law, from the phase 0: those that would
have crossed the wraparound keep the signals drawn about it, a second signal finding
its task running or waiting for its deadline. On 2026-12-19, without their
event-driven tasks, 300 sets and 100 that overrun held, 732 releases skipped; the same
day, with them, 300 sets held, 100 that overrun, 732 releases skipped, 56 with signals
at one instant. `xh3_dm` is the kernel under deadline-monotonic scheduling, checked by
`hard_dm`'s law. On 2026-12-31, 300 sets and 100 that overrun held, 238 releases
skipped, 64 with signals at one instant. `xh3_firm` and `xh3_firm_dm` draw (m,k)-firm
sets too, as for the soft kernel, each test checked against a sum of the tool's own. On
2027-01-01, 300 sets and 100 that overrun held for each. The same day, on 300 sets of
(m,k)-firm tasks alone, the mandatory instances run were those of the soft kernel. Of
some 6,700 optional ones it ran under EDF, 7 were not run here, and 14 others were; 5
and 12 of some 7,000 under deadline-monotonic scheduling.
`tools/mutants.py xh3` planted 87 mutants in the kernel on 2026-12-18, and the host test
or `differential.py` killed each. On 2026-12-19, the start disarming every slot of the
unit before `f` and clearing the overruns, 93: 92 killed, and one declared equivalent
(`equivalent-mutants.jsonl`), the loop that disarms them writing one slot past the
unit's, a write the unit and the model ignore. The start clears the overruns an image
before left, which `test_xh3kernel start` leaves set. It takes the rest of the unit as
its reset leaves it: an instance that image released and did not end, the stack of tasks
claimed, `EDFLEAD` without `ESCAPEMENT_LEAD`: no test leaves those set. As for the
budgets, `test_xh3kernel budget` leaves one, whose overrun the handler clears (#217),
and `budgets` and `budgetlive`, built with `ESCAPEMENT_BUDGET`, leave one and a longest
instance in each slot, which the creations clear. On 2026-12-19, with the event-driven
tasks, the queues and the buffers, 382: 344 killed, and 28 declared equivalent, the loop
above and 27 of the code copied from `EscapementHard.c`, each on the hard kernel's
reason where it holds on this build: its compiler barriers read again in the objects
built for the Hazard3. The other 10 survive on the hard kernel too, none declared there:
four memory barriers of the buffers' readers, which `tools/check_order_mutants.sh`
catches on the Hazard3 build, two entries of the 3-slot buffer's table, which the models
and the litmus tests catch, and four `des->Done = TRUE` of the queue's helpers, which
`test/model/fifo.py` explores (`docs/method.md`, "2026-12-19: the kernel on Xh3edf"). On
2026-12-20, the 82 mutants of the lines that the pool of tasks created as it runs
changed were each killed (`docs/method.md`, "2026-12-20: the kernel on Xh3edf, its
pool").
