# Security policy

## Reporting a vulnerability

Report a vulnerability privately, through GitHub's private vulnerability reporting:
the "Report a vulnerability" button under the repository's Security tab
(https://github.com/beber007/escapement/security/advisories/new). Do not open a public
issue for it.

Say which kernel (hard, soft or power-aware), which port and which version or commit
it touches, and how to reproduce it: on the host (`test/host`), under Renode, or on a
board.

The project has one maintainer. A fix is made public with its advisory once it is
released.

## Supported versions

Each release keeps a stable branch, `release/X.Y`, that takes its fixes, tagged
`vX.Y.Z`. A fix goes to the branch of the latest release, then to `main`.

| Version | Fixes |
| ------- | ----- |
| 0.1.x (`release/0.1`) | yes |
| `main` | yes |

## Scope

Escapement is a real-time kernel for microcontrollers, without memory protection between
its tasks: they run privileged, as the kernel does, and one stack is guarded, core 0's,
where it meets the globals: by MSPLIM on the Cortex-M33, and by a region of 1 KB below
the stack, of the MPU on the RP2040 and of the PMP on the Hazard3 cores; on the Hazard3
cores, no stack had yet been run past its end by 2026-12-10. A region catches only the
accesses that land in it: a frame of about 1 KB or more, an interrupt's stacking below
it included, may write below it unseen (`docs/api.md`, "Memory"). The stack given to
core 1 is not guarded. A task that misbehaves on purpose is therefore not a
vulnerability. A fault of the kernel that lets the timing, the order of the tasks or the
data passed between them (the FIFO queues, the slot buffers, the queue between the
cores) go wrong under a valid use of its API is one, as is a fault of the tools that
build or check it.
