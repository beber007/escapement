# Concurrency without locks

## A kernel that takes no lock

The three kernels update their queues with load-linked/store-conditional pairs rather
than by masking interrupts: `LDREX`/`STREX` on the Cortex-M33. No task ever waits for
another, so priority inversion cannot happen inside the kernel.

Under these three, a task suspends itself on an event without masking interrupts. It
only asks, and the timer's handler suspends it (#102). From 2026-09-25 until then, the
task did it itself, with interrupts masked: the endurance test had found a race there on
2026-09-25 ([`method.md`](method.md),
[`architecture.md`](architecture.md#synchronisation)).

The Cortex-M0+ has no such instructions. There the reservation is a flag, which every
context switch and every interrupt clears on the way out. Only the store-conditional
itself runs with interrupts masked, for a few instructions. This emulated reservation
works on one core only, so on the RP2040 the kernel runs on core 0 alone. The RP2040
port also masks interrupts in a few short places: a change of speed, the list of
pending timer events, the trace, and the idle task's sleep. The idle task masks them
around its WFI when it sleeps at a lower speed, or in SLEEP with PLL_SYS stopped. In the
latter, it also waits with interrupts masked for the PLL to lock again
(`make SLEEP_GATE=1`).

## FIFO queues shared with interrupt handlers

`OSInitFIFOQueue` creates a queue for any number of producers and consumers, interrupt
handlers included. Its buffers are allocated once, when the queue is created. It is an
array-based queue built on Evéquoz's load-linked/store-conditional algorithm [1]. The
kernel announces one operation at a time. A caller that preempts an announced operation
finishes that operation before its own, so on a single core every operation completes
in a bounded number of steps. The same queue holds the tasks waiting for an event. A
signal that finds no task waiting leaves a marker in it, so the wake-up is not lost.

## A reader and a writer that never wait for each other

`OSInitBuffer` passes the latest complete data from one writer, typically a sensor
interrupt, to one reader. Neither ever blocks the other. There are two versions: four
slots after Simpson [2], with no atomic instruction at all, and three slots after Chen
and Burns [3], which use less memory and one load-linked/store-conditional pair. The
four-slot version also works between the two cores of the Pico, as Simpson intended. A
task on core 0 read 320,000 records written by bare code on core 1 and found none torn,
where a plain array tore about one in twenty ([`rp2040.md`](rp2040.md)).
Those runs predate the memory barriers the weak-memory models called for, added on
2026-09-25.

## A queue between the cores of the Pico 2

The kernel's queue relies on preemptions being nested, which two cores do not provide.
For the RP2350, `OSInitCoreQueue` provides the queue from Evéquoz's paper [1] as
published: lock-free, for any number of producers and consumers on either core. The
paper assumes an ideal LL/SC, where an SC only fails if another thread got there first,
and warns that real hardware gives less. On a chip whose SC can also fail for no
reason, the project's model showed an index left behind. The queue therefore retries
the SC that advances the index, as long as the index has not moved
([`method.md`](method.md)).

## Checked over every interleaving

Each of the three has a model in [`test/model`](../test/model), explored exhaustively in
CI. The models cover the reader and writer of the slot buffers, the queue operations
preempting each other at every access, and the load-linked/store-conditional pair as
the Cortex-M0+ emulates it. They found six bugs, all fixed:

- a 3-slot reader that could read past its array;
- a signal that could wake two tasks;
- between two cores, a 3-slot writer that could hand the reader the slot it was still
  writing;
- both slot buffers without the memory barriers that keep each core's accesses in order;
- in the queue between the cores, an index left behind by a store-conditional that fails
  for no reason;
- and an item lost to a store-conditional seen before the stores after it.

None was in the published algorithms. They came from turning a compare-and-swap into a
single store-conditional attempt, from what ZottaOS added to Evéquoz's queue, and from
code written for one core ([`method.md`](method.md)).

[`results.md`](results.md#in-four-figures) says on which version of the code the boards
were measured.

**References**

1. C. Evéquoz, [*Non-Blocking Concurrent FIFO Queues with Single Word
   Synchronization Primitives*](https://doi.org/10.1109/ICPP.2008.82), 37th
   International Conference on Parallel Processing (ICPP), 2008, pp. 397–405.
   The author worked at the HEIG-VD, where the kernel that Escapement continues was
   developed.
2. H. R. Simpson, [*Four-slot fully asynchronous communication
   mechanism*](https://doi.org/10.1049/ip-e.1990.0002), IEE Proceedings E, 137(1),
   1990, pp. 17–30. J. Rushby [model-checked
   it](http://www.cs.ox.ac.uk/ucs/rushbysimpson.pdf) (SRI, 2002): correct
   provided its control variables are atomic, which single bytes are on a
   Cortex-M.
3. J. Chen and A. Burns, [*A three-slot asynchronous reader/writer mechanism for
   multiprocessor real-time
   systems*](https://www.semanticscholar.org/paper/9329db8087ba6a3eb87ac9dc2ba75ff74ddb3076),
   Technical Report YCS-286, University of York, 1997.
