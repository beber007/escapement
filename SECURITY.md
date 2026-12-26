# Security policy

## Reporting a vulnerability

Report a vulnerability privately, through GitHub's private vulnerability reporting:
the "Report a vulnerability" button under the repository's Security tab
(https://github.com/beber007/escapement/security/advisories/new). Do not open a public
issue for it.

Say which kernel (hard, soft, power-aware or on Xh3edf), which port and which version or
commit it touches, and how to reproduce it: on the host (`test/host`), under Renode, or
on a board.

The project has one maintainer. A fix is made public with its advisory once it is
released.

## Supported versions

Each release keeps a stable branch, `release/X.Y`: until the next release, it takes
the release's fixes, each tagged `vX.Y.Z`. A fix goes to the branch of the latest
release, then to `main`.

| Version | Fixes |
| ------- | ----- |
| 0.3.x (`release/0.3`) | yes |
| 0.2.x (`release/0.2`) | no, since 0.3.0 |
| 0.1.x (`release/0.1`) | no, since 0.2.0 |
| `main` | yes |

`release/0.1` never took a fix: the faults fixed on `main` after 0.1.0 ship with
0.2.0 instead (#175).

## Verifying a release

From 0.2 on, a workflow builds the files of each release from its tag
(`.github/workflows/release.yml`, #185) and signs them, without a key, through Sigstore
with the workflow's identity:

- `escapement-<version>-source.tar.gz`, the tree of the tag;
- `escapement-<version>-images.tar.gz`, what `tools/board_images.sh` builds: the images
  the board checks run, and a few beside them for the PPK2 and the NUCLEO-U575ZI-Q, with
  the versions of their compilers (`compiler`); and, copied beside them by the workflow,
  `LICENSE` and `NOTICE`;
- `SHA256SUMS`, the sums of those two;
- `escapement-<version>.sigstore.json`, a SLSA build provenance of the three.

With the GitHub CLI, a file is checked against the provenance GitHub keeps, or against
the one attached:

```sh
gh attestation verify escapement-0.3.0-source.tar.gz --repo beber007/escapement
gh attestation verify escapement-0.3.0-source.tar.gz --repo beber007/escapement \
    --bundle escapement-0.3.0.sigstore.json
sha256sum -c SHA256SUMS
```

The check of the provenance says which workflow, on which tag, built the file; with
`--format json`, on which commit too (`sourceRepositoryDigest`). `v0.1.0` has no file
attached and no signature: it was tagged before the workflow.

`SHA256SUMS` lists both archives: with one alone, `sha256sum` fails, the other not
found; the one there is good if its line says `OK`.

## Scope

Escapement is a real-time kernel for microcontrollers, without memory protection between
its tasks: they run privileged, as the kernel does, and one stack is guarded, core 0's,
where it meets the globals: by MSPLIM on the Cortex-M33, and by a region of 1 KB below
the stack, of the MPU on the RP2040 and of the PMP on the Hazard3 cores; on the Hazard3
cores, a stack run past its end faulted there (`StackGuardPico2`, 2026-12-17). A region
catches only the accesses that land in it: a frame of about 1 KB or more, an interrupt's
stacking below it included, may write below it unseen (`docs/api.md`, "Memory"). The
stack given to core 1 is not guarded. A task that misbehaves on purpose is therefore not
a vulnerability. One option differs, on escapement-core's Hazard3 alone and still
experimental: under `make ARCH=riscv KERNEL=XH3EDF BUDGET=1 UMODE=1`, a user task runs
in the core's user mode, where the PMP lets it write one region (`docs/api.md`, "User
mode"). There, a way for it to write outside what the application opened to it, or to
run in machine mode, is a vulnerability. That it reads the SRAM, disturbs the other user
tasks, or drives any of the pins 0 to 31, which the kernel's calls open to every user
task, is not. A fault of the kernel that lets the timing, the order of the tasks or the
data passed between them (the FIFO queues, the slot buffers, the queue between the
cores) go wrong under a valid use of its API is one, as is a fault of the tools that
build or check it.
