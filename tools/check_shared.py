#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""Check that the code the kernels and the ports share has not drifted apart (#161).

The four kernels share their FIFO queues and slot-buffer code, the RP2040 and RP2350
ports the logic of their timer, its trace and its measure of the cost, of their timer
events, UART and sleep gate, the STM32U5 that of the RP2350's timer events and UART, and
the STM32U3 much of the STM32U5's port. A fix to one goes to the others (CLAUDE.md,
"Before a commit"). Until this check, only the reviews saw that it had. Core 1's launch
and the examples are not compared.

    kernels   from "WAITFREE FIFO QUEUE IMPLEMENTATION THAT IS USED INTERNALLY" to the
              file's last #endif, and the FIFO of the event-driven tasks, from its
              heading to the next, byte for byte, comments included
    ports     each function of SHARED, its signature and its body, comments out, every
              run of blanks outside a string made one, in both files; one defined twice
              in a file fails, and so does one with an #else or #elif, whose braces the
              check does not follow

A function that differs for a reason, an address, a clock, a counter, is not listed.
One that comes to be shared is added; one renamed or removed fails until SHARED follows.
The macros the listed functions use and the #if around them are not compared.

    python3 tools/check_shared.py               the check, from the root of the repository
    python3 tools/check_shared.py --self-test   each rule fails on a copy changed in its code
"""
import re
import sys

KERNELS = ('Escapement/EscapementHard.c', 'Escapement/EscapementSoft.c',
           'Escapement/EscapementHardPA.c', 'Escapement/EscapementHardXh3edf.c')
KERNEL_START = '/* WAITFREE FIFO QUEUE IMPLEMENTATION THAT IS USED INTERNALLY */'
EVENT_FIFO = ('/* ARRAY-BASED DEFINITION OF A WAITFREE FIFO QUEUE USED TO STORE EVENT-DRIVEN '
              'TASKS */', '/* FUNCTIONS FOR EVENT-DRIVEN TASKS */')

C = 'Escapement/CORTEX-Mx/'
SHARED = [
    (C + 'RP2040/Escapement_Timer.c', C + 'RP2350/Escapement_Timer.c',
     'Alarm1Handler ArmOverflowAlarm _OSGetActualTime _OSStartTimer _OSTimerIsOverflow'
     ' _OSTraceEvent CloseCostRound _OSSetTimer Alarm0Handler'),
    (C + 'RP2040/Escapement_TimerEvent.c', C + 'RP2350/Escapement_TimerEvent.c',
     'EnterCritical LeaveCritical OSInitTimerEvent OSScheduleTimerEvent'
     ' OSUnScheduleTimerEvent TimerIntHandler ArmAlarm'),
    (C + 'RP2040/Escapement_UART.c', C + 'RP2350/Escapement_UART.c',
     'InterruptHandler Transmit TakeNextBuffer OSGetFreeNodeUART OSReleaseNodeUART'
     ' OSGetUARTOverruns'),
    (C + 'RP2040/Escapement_SleepGate.c', C + 'RP2350/Escapement_SleepGate.c',
     'Core1Sleep GatedSleep'),
    (C + 'RP2350/Escapement_TimerEvent.c', C + 'STM32U5/Escapement_TimerEvent.c',
     'EnterCritical LeaveCritical OSUnScheduleTimerEvent'),
    (C + 'RP2350/Escapement_UART.c', C + 'STM32U5/Escapement_UART.c',
     'TakeNextBuffer OSGetFreeNodeUART OSReleaseNodeUART OSGetUARTOverruns'),
    (C + 'STM32U5/Escapement_Timer.c', C + 'STM32U3/Escapement_Timer.c',
     'TimerHandler _OSGetActualTime _OSSetTimer _OSStartTimer _OSTimerIsOverflow'
     ' _OSTraceEvent'),
    (C + 'STM32U5/Escapement_TimerEvent.c', C + 'STM32U3/Escapement_TimerEvent.c',
     'EnterCritical LeaveCritical ArmComparator OSScheduleTimerEvent'
     ' OSUnScheduleTimerEvent TimerIntHandler'),
    (C + 'STM32U5/Escapement_UART.c', C + 'STM32U3/Escapement_UART.c',
     'InterruptHandler Transmit TakeNextBuffer OSEnqueueUART OSGetFreeNodeUART'
     ' OSReleaseNodeUART OSGetUARTOverruns _OSUARTIdle _OSUARTReceived'),
    (C + 'STM32U5/Escapement_Stop2.c', C + 'STM32U3/Escapement_Stop2.c',
     'NextTick OSAllowStop2 OSGetStop2Counts OSSetStop2Wake OpenWindow SlowSleep'
     ' WindowHolds WindowSleep _OSTimerEventHalt _OSTimerEventNext _OSTimerEventResume'
     ' _OSUARTIdle _OSUARTReceived'),
    (C + 'STM32U5/Escapement_Processor.c', C + 'STM32U3/Escapement_Processor.c',
     'OSGetMSIRelocks'),
]


def kernel_part(text):
    """The shared end of a kernel, without the #endif that names it."""
    start = text.find(KERNEL_START)
    end = text.rfind('\n#endif')
    if start < 0 or end < start:
        return None
    return text[start:end]


TOKENS = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
HEADER = re.compile(r'(\w+)\s*\((?:[^()]|\([^()]*\))*\)[^;{}()]*$')
BRANCH = re.compile(r'#\s*(else|elif\w*)\b')
KEYWORDS = {'if', 'while', 'for', 'switch', 'return', 'sizeof'}


def code_only(text):
    """The text with its comments made blanks, newlines kept, and the text with the inside
    of its strings and characters made 'x' too, in which to count the braces."""
    code, masked, last = [], [], 0
    for m in TOKENS.finditer(text):
        code.append(text[last:m.start()])
        masked.append(text[last:m.start()])
        t = m.group()
        if t.startswith('/'):
            blank = re.sub(r'[^\n]', ' ', t)
            code.append(blank)
            masked.append(blank)
        else:
            code.append(t)
            masked.append(t[0] + 'x' * (len(t) - 2) + t[-1])
        last = m.end()
    code.append(text[last:])
    masked.append(text[last:])
    return ''.join(code), ''.join(masked)


def functions(text):
    """Each function defined, by name: a list of its definitions, each its signature and
    its body to the closing brace, comments out and every run of blanks made one. A
    function starts with a brace alone on its line, after the lines of its signature: in
    column 0, or indented under an #if."""
    code, masked = code_only(text)
    lines, mlines = code.split('\n'), masked.split('\n')
    found = {}
    i = 0
    while i < len(lines):
        brace = re.match(r'(\s*)\{\s*$', mlines[i])
        if brace and i > 0:
            k = i
            while k > 0:
                prev = mlines[k - 1].strip()
                if not prev or prev.startswith('#') or prev[-1] in ';}{':
                    break
                k -= 1
            header = ' '.join(mlines[k:i])
            m = HEADER.search(header)
            if m and m.group(1) not in KEYWORDS:
                depth = 0
                for j in range(i, len(mlines)):
                    depth += mlines[j].count('{') - mlines[j].count('}')
                    if depth <= 0:
                        break
                whole = '\n'.join(lines[k:j + 1])
                parts = re.split(r'("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')', whole)
                whole = ''.join(t if n % 2 else re.sub(r'\s+', ' ', t)
                                for n, t in enumerate(parts))
                found.setdefault(m.group(1), []).append(whole.strip())
                i = j + 1
                continue
        i += 1
    return found


def event_fifo(text):
    """The FIFO of the event-driven tasks, from its heading to the next one."""
    start, end = text.find(EVENT_FIFO[0]), text.find(EVENT_FIFO[1])
    return text[start:end] if 0 <= start < end else None


def check(read):
    """The failures, given read(path) -> text."""
    try:
        texts = {p: read(p) for p in set(KERNELS) | {f for a, b, _ in SHARED for f in (a, b)}}
    except OSError as e:
        return [f'{e.filename}: cannot be read, from the root of the repository']
    read = texts.__getitem__
    failures = []
    fifos = {k: event_fifo(read(k)) for k in KERNELS}
    for k in KERNELS:
        if fifos[k] is None:
            failures.append(f'{k}: no "{EVENT_FIFO[0]}" before "{EVENT_FIFO[1]}"')
        elif fifos[KERNELS[0]] is not None and fifos[k] != fifos[KERNELS[0]]:
            failures.append(f'{k}: the FIFO of the event-driven tasks differs from '
                            f'{KERNELS[0]}')
    parts = {k: kernel_part(read(k)) for k in KERNELS}
    for k, part in parts.items():
        if part is None:
            failures.append(f'{k}: no "{KERNEL_START}" before its last #endif')
    first = parts[KERNELS[0]]
    for k in KERNELS[1:]:
        if first is not None and parts[k] is not None and parts[k] != first:
            a, b = first.split('\n'), parts[k].split('\n')
            n = next((n for n, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
            failures.append(f'{k}: the shared FIFO and slot-buffer code differs from '
                            f'{KERNELS[0]}, line {n + 1} of the part')
    for a, b, names in SHARED:
        if a == b:
            failures.append(f'{a}: paired with itself')
            continue
        fa, fb = functions(read(a)), functions(read(b))
        for name in names.split():
            if name not in fa or name not in fb:
                failures += [f'{name}: not in {f}' for f, fn in ((a, fa), (b, fb))
                             if name not in fn]
            elif len(fa[name]) > 1 or len(fb[name]) > 1:
                failures.append(f'{name}: defined more than once in '
                                f'{a if len(fa[name]) > 1 else b}')
            elif BRANCH.search(fa[name][0]) or BRANCH.search(fb[name][0]):
                failures.append(f'{name}: has an #else or #elif, whose braces the check '
                                f'cannot follow, in {a if BRANCH.search(fa[name][0]) else b}')
            elif fa[name] != fb[name]:
                failures.append(f'{name}: differs between {a} and {b}')
    return failures


def fail(message):
    """Ends the self-test: under python3 -O too, where an assert would be dropped."""
    print(f'self-test: {message}')
    sys.exit(1)


def self_test():
    """Each rule must fail once a copy changes in its code, and pass a change of comment."""
    global SHARED
    try:
        files = {p: open(p, encoding='utf-8').read()
                 for p in set(KERNELS) | {f for a, b, _ in SHARED for f in (a, b)}}
    except OSError as e:
        fail(f'{e.filename}: cannot be read, from the root of the repository')
    if check(files.__getitem__):
        fail('the tree itself fails the check: run it without --self-test')
    caught = 0
    # The kernels: the first return statement of each shared part, in each of the last three.
    for k in KERNELS[1:]:
        t = files[k]
        for start, what in ((KERNEL_START, 'the shared end'),
                            (EVENT_FIFO[0], 'the FIFO of the event-driven tasks')):
            m = re.compile(r'^\s*return ', re.M).search(t, t.find(start))
            if m is None:
                fail(f'no return after {what} in {k}')
            i = m.end()
            if not check(dict(files, **{k: t[:i] + '1 + ' + t[i:]}).__getitem__):
                fail(f'a change in {what} of {k} went unseen')
            caught += 1
        if f'{k}: no "{EVENT_FIFO[0]}" before "{EVENT_FIFO[1]}"' not in \
                check(dict(files, **{k: t.replace(EVENT_FIFO[0], '')}).__getitem__):
            fail(f'the heading of the FIFO of the event-driven tasks gone from {k} went unseen')
        caught += 1
    def unreadable(p):
        if p == KERNELS[0]:
            raise FileNotFoundError(2, 'No such file', p)
        return files[p]
    if f'{KERNELS[0]}: cannot be read, from the root of the repository' not in check(unreadable):
        fail('a file that cannot be read went unseen')
    caught += 1
    # The ports: a statement added to each function of each pair, and a word of its
    # signature, on one side then the other.
    for a, b, names in SHARED:
        for side in (a, b):
            for name in names.split():
                t = files[side]
                m = re.search(r'\b' + name + r'\s*\((?:[^()]|\([^()]*\))*\)\s*\n\s*\{', t)
                if not m:
                    fail(f'{name} not found in {side}')
                for changed in (t[:m.end()] + '\n  (void)0;' + t[m.end():],
                                t[:m.start()] + 'volatile ' + t[m.start():]):
                    if f'{name}: differs between {a} and {b}' not in \
                            check(dict(files, **{side: changed}).__getitem__):
                        fail(f'{name} changed in {side} went unseen')
                    caught += 1
            # A comment changed or added inside a function is not a difference, even with
            # a brace or the start of another comment in it.
            name = names.split()[0]
            t = files[side]
            i = re.search(r'\b' + name + r'\s*\((?:[^()]|\([^()]*\))*\)\s*\n\s*\{', t).end()
            for comment in ('\n  /* a comment } */', '\n  // a comment /* {'):
                if check(dict(files, **{side: t[:i] + comment + t[i:]}).__getitem__):
                    fail(f'a comment in {name} of {side} counted')
    # The other rules: a function renamed, one defined twice, a branch in one, a pair of one
    # file, and the kernels' marker gone.
    a, b, names = SHARED[0]
    name = names.split()[0]
    t = files[a]
    m = re.search(r'\b' + name + r'\s*\((?:[^()]|\([^()]*\))*\)\s*\n\s*\{', t)
    body_end = t.index('\n}', m.end()) + 2
    cases = (
        ({a: t[:m.start()] + 'X' + t[m.start():]}, f'{name}: not in {a}'),
        ({a: t + '\n' + t[t.rfind('\n', 0, m.start()) + 1:body_end] + '\n'},
         f'{name}: defined more than once in {a}'),
        ({a: t[:m.end()] + '\n#if 1\n#else\n#endif' + t[m.end():]},
         f'{name}: has an #else or #elif, whose braces the check cannot follow, in {a}'),
        ({k: files[k].replace(KERNEL_START, '') for k in KERNELS[:1]},
         f'{KERNELS[0]}: no "{KERNEL_START}" before its last #endif'),
    )
    for change, message in cases:
        if message not in check(dict(files, **change).__getitem__):
            fail(f'not caught: {message}')
        caught += 1
    saved, SHARED = SHARED, SHARED + [(a, a, name)]
    if f'{a}: paired with itself' not in check(files.__getitem__):
        fail('a file paired with itself went unseen')
    SHARED = saved
    caught += 1
    print(f'self-test: {caught} changes caught, comments left alone')


def main():
    if sys.argv[1:] == ['--self-test']:
        self_test()
        return 0
    if sys.argv[1:]:
        print('usage: python3 tools/check_shared.py [--self-test]')
        return 2
    failures = check(lambda p: open(p, encoding='utf-8').read())
    for f in failures:
        print(f)
    if failures:
        return 1
    n = sum(len(names.split()) for _, _, names in SHARED)
    print(f'the kernels share their FIFO and slot-buffer code; the ports, {n} functions')
    return 0


if __name__ == '__main__':
    sys.exit(main())
