#!/usr/bin/env python3
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
"""Run the two UART examples of the Pico 2 on the board, through the UART of its Debug
Probe, and hold them to the criteria of emulation/renode/escapement_pico2.robot, and to
one the suite lacks: the count of overruns, checked on the board only.

    tools/pico2_uart.py [--flash] [BUILD_DIR] [--tty TTY] [--only echo|senders ...]

BUILD_DIR holds the images of Examples/pico2 (its build/ by default). The probe's UART
must be wired to GP0 and GP1 (115200 8N1); TTY is found from the probe's serial in the
bench's table (tools/probe.sh) unless given. Each image is loaded as tools/pico2_check.py
loads it, whose functions this uses, or with --flash written into the flash and booted
from it (BUILD_DIR then build-flash/ by default):
- UARTEchoPico2 must send back the suite's line, every byte value, and 64 lines sent one
  on the heels of the other, each byte once and in order; then, its core halted while
  64 bytes come, count one overrun (images from 2026-11-21 on, which have Results);
- UARTSendersPico2 runs 20 s, the port read throughout: every line on it must be whole,
  and the lines its two tasks had queued when their counts were read must lie between
  those on the port just before and just after, but the 4 buffers still queued.

The Debug Probe keeps what the board sent while the port was closed, and hands it over
once it is opened, which flushing the tty does not clear: on 2026-09-30, 3,968 bytes of a
UARTSendersPico2 left running before. The port is therefore drained once opened.
"""

import argparse
import glob
import os
import subprocess
import sys
import tempfile
import termios
import threading
import time

import pico2_check as p


class Port:
    """The probe's UART, read by a thread: at 11.5 kB/s the kernel's buffer would fill
    while the tool waits on OpenOCD."""

    def __init__(self, tty):
        self.fd = os.open(tty, os.O_RDWR | os.O_NOCTTY)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = attrs[1] = attrs[3] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[4] = attrs[5] = termios.B115200
        attrs[6][termios.VMIN], attrs[6][termios.VTIME] = 0, 1
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
        self.data, self.lock, self.stop = bytearray(), threading.Lock(), False
        self.thread = threading.Thread(target=self.reader, daemon=True)
        self.thread.start()
        time.sleep(0.5)
        self.clear()

    def reader(self):
        while not self.stop:
            chunk = os.read(self.fd, 4096)
            if chunk:
                with self.lock:
                    self.data += chunk

    def take(self):
        with self.lock:
            return bytes(self.data)

    def clear(self):
        with self.lock:
            self.data.clear()

    def close(self):
        self.stop = True
        self.thread.join()
        os.close(self.fd)


def probe_tty():
    """The UART of the probe tools/probe.sh picks, by its serial under /dev/serial/by-id."""
    line = subprocess.run(["sh", os.path.join(p.TOOLS, "probe.sh")], stdout=subprocess.PIPE,
                          text=True, check=True).stdout
    serial = line.split("adapter serial ", 1)[1].split(";")[0] if "adapter serial" in line \
        else ""
    ttys = glob.glob(f"/dev/serial/by-id/usb-Raspberry_Pi_Debug_Probe*{serial}*-if01")
    if len(ttys) != 1:
        sys.exit(f"no single UART for the probe {serial or '(any)'}: {ttys}; give --tty")
    return ttys[0]


def results(elf, words):
    out = p.openocd([f"mdw {p.symbol(elf, 'Results'):#x} {words}"], p.core_of(elf))
    values = []
    for line in out.splitlines():
        if line.startswith("0x") and ":" in line:
            values += [int(w, 16) for w in line.split(":", 1)[1].split()]
    return values[:words]


def echo(build, port, seed):
    p.load(os.path.join(build, "UARTEchoPico2.elf"), seed)
    time.sleep(1)
    checks = []
    for message in [b"escapement\n", bytes(range(256)),
                    b"".join(b"line %04d of the echo\n" % i for i in range(64))]:
        port.clear()
        os.write(port.fd, message)
        deadline = time.time() + 2 + len(message) / 5000
        while time.time() < deadline and len(port.take()) < len(message):
            time.sleep(0.05)
        back = port.take()
        checks.append((back == message, f"{len(message)} bytes sent, {len(back)} back"
                       + ("" if back == message else f", differing: {back[:40]!r}")))
    checks.append(overrun(os.path.join(build, "UARTEchoPico2.elf"), port))
    return checks


def overrun(elf, port, line=b"escapement\n"):
    """The core halted while 64 bytes come, twice the receive FIFO: OSGetUARTOverruns must
    go from 0 to 1, as the receive handler sees it on the next line. The halt and the
    resume are one session of OpenOCD: a second one finds the core in an unknown state,
    and its resume fails, the core left halted (2026-11-21). An image from before the
    count has no Results, and is not checked for it."""
    nm = subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True,
                        check=True).stdout
    if not any(l.split()[-1:] == ["Results"] for l in nm.splitlines()):
        return (True, "no count of overruns in this image, not checked")
    port.clear()
    os.write(port.fd, line)
    time.sleep(0.5)
    before = results(elf, 1)
    args = [os.environ.get("OPENOCD", "openocd"), "-f", "interface/cmsis-dap.cfg",
            "-c", p.adapter(), "-c", "adapter speed 5000",
            "-c", f"set USE_CORE {p.core_of(elf)}", "-f", "target/rp2350.cfg",
            "-c", "init", "-c", "halt", "-c", "echo halted-for-overrun",
            "-c", "sleep 1000", "-c", "resume", "-c", "exit"]
    run = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True)
    timer = threading.Timer(60, run.kill)
    timer.start()
    out = []
    for text in run.stdout:
        out.append(text)
        if "halted-for-overrun" in text:
            os.write(port.fd, b"x" * 64)
    run.wait()
    timer.cancel()
    time.sleep(0.5)
    port.clear()
    os.write(port.fd, line)
    time.sleep(0.5)
    after = results(elf, 1)
    tail = ''.join(out)[-200:]
    if len(before) < 1 or len(after) < 1:
        return (False, f"Results not read back; OpenOCD: {tail!r}")
    before, after = before[0], after[0]
    return (before == 0 and after == 1,
            f"overruns {before} before the core was halted, {after} after 64 bytes came"
            + ("" if after == 1 else f"; OpenOCD (exit {run.returncode}): {tail!r}"))


def senders(build, port, seed, seconds=20):
    elf = os.path.join(build, "UARTSendersPico2.elf")
    # The image before is stopped before the port is cleared: written into the flash, the
    # new one is booted after a rescue, which cut the previous UARTSendersPico2 within a
    # line, its TX dropping low, and the probe read a 0 that came before the new image's
    # first line (2026-10-09).
    p.openocd(["rescue_reset"])
    time.sleep(0.2)
    port.clear()
    p.load(elf, seed)
    time.sleep(seconds)
    before = port.take().count(b"\n")
    r = results(elf, 4)
    after = port.take().count(b"\n")
    time.sleep(0.5)
    lines = port.take().split(b"\n")[:-1]
    if len(r) < 4:
        return [(False, "Results not read back")]
    bad = [line for line in lines if line not in (b"a" * 15, b"b" * 7)]
    queued = r[1] + r[2]
    return [(r[1] > 100 and r[2] > 100,
             f"{r[1]} lines of a and {r[2]} of b queued in {seconds} s, "
             f"{r[3]} instances without a buffer"),
            (not bad, f"{lines.count(b'a' * 15)} lines of a and {lines.count(b'b' * 7)} of b "
                      f"whole on the port, {len(bad)} not: {bad[:3]}"),
            (before <= queued <= after + 4,
             f"{before} lines on the port before the counts were read, {queued} queued, "
             f"{after} on the port once read")]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("build", nargs="?", default=None)
    parser.add_argument("--flash", action="store_true")
    parser.add_argument("--tty", default=None)
    parser.add_argument("--only", nargs="*", default=None)
    args = parser.parse_args()

    failed = 0
    build = args.build or (p.EXAMPLES + "-flash" if args.flash else p.EXAMPLES)
    tests = [(name, test) for name, test in [("UARTEchoPico2", echo),
                                             ("UARTSendersPico2", senders)]
             if not args.only or test.__name__ in args.only]
    for name, _ in tests:
        p.refuse_xh3edf(os.path.join(build, name + ".elf"))
    p.openocd(["rescue_reset"])
    port = Port(args.tty or probe_tty())
    with tempfile.TemporaryDirectory() as directory:
        seed = None if args.flash else p.build_seed(directory)
        for name, test in tests:
            checks = test(build, port, seed)
            ok = all(passed for passed, _ in checks)
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {name}")
            for passed, text in checks:
                print(f"     {'' if passed else '!! '}{text}")
    port.close()
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
