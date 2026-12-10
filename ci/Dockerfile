# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The environment the CI builds and emulates in (.github/workflows/build.yml): everything
# a job used to install, so that a job installs nothing. On 2026-09-24 the apt mirrors of
# the runners slowed down so far that installing the ARM toolchain took 13 and 19 minutes
# in two jobs, and more than ten again in one after a first fix, which retried; sixteen
# jobs then each installed it on every run. The image is built by
# .github/workflows/ci-image.yml and pulled from ghcr.io, which the mirrors do not serve.
#
# Renode, the RP2040 models and robotframework are pinned here; the base image, the apt
# and Homebrew packages, .NET and the other Python packages take the versions of the day
# the image is built (#177). Changing a version is a commit, a new tag of the image in
# both workflows, a run of ci-image.yml by hand, which refuses a tag that exists, and
# the digest it prints written into build.yml, which takes the image by it (#173). Two
# toolchains since the third tag (2026-09-26): GCC 16.2 from Homebrew, the one the Mac
# and the board bench build with, first on the PATH, which every job uses unless it asks
# for the other; and Ubuntu's package, 15:14.2.rel1-1 when the first image was built on
# 2026-09-24, the toolchain of the stable distributions, which one job builds with to
# check the compiled order under a second compiler. Since the fourth tag (2026-11-06),
# Ubuntu's riscv64-unknown-elf-gcc, 14.2.0+19 when it was built, for the Pico 2's
# Hazard3 cores (issue #77): Homebrew publishes no bottle of its riscv64-elf-gcc for
# Linux, and building GCC here would take longer than the image's 30 minutes. Its
# multilib has the rv32imac/ilp32 of the port.

FROM ubuntu:26.04

ARG RENODE_PORTABLE=1.17.0
ARG RENODE_RP2040=1.16.1
ARG RP2040_MODELS_COMMIT=5aca847c9f57ed96603e55d28e8ceeefa09e55f6

ENV DEBIAN_FRONTEND=noninteractive \
    DOTNET_ROOT=/usr/share/dotnet \
    DOTNET_CLI_TELEMETRY_OPTOUT=1 \
    DOTNET_NOLOGO=1 \
    PATH=/opt/venv/bin:/usr/share/dotnet:$PATH

# The toolchain as the runners had it (Ubuntu's gcc-arm-none-eabi, 14.2.rel1), the tools of
# the jobs — cppcheck for tools/cppcheck.sh since the image's second tag, 2.19.0 when it
# was built on 2026-09-25 —, and what .NET needs.
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        gcc-arm-none-eabi gcc-riscv64-unknown-elf make git curl ca-certificates \
        xz-utils cppcheck \
        python3 python3-venv libicu-dev \
 && rm -rf /var/lib/apt/lists/*

# .NET 10: the linux-dotnet package of Renode runs on it, and the RP2040 models build
# against it.
RUN curl -fsSL https://dot.net/v1/dotnet-install.sh -o /tmp/dotnet-install.sh \
 && bash /tmp/dotnet-install.sh --channel 10.0 --install-dir /usr/share/dotnet \
 && rm /tmp/dotnet-install.sh

# Renode twice: the portable package for the RP2350 and STM32U5 suites, the linux-dotnet
# one for the RP2040 models, which are built against its assemblies (emulation/renode/RP2040.md).
RUN for v in "$RENODE_PORTABLE linux-portable" "$RENODE_RP2040 linux-dotnet"; do \
        set -- $v; \
        mkdir -p /opt/renode-$1; \
        curl -fsSL "https://github.com/renode/renode/releases/download/v$1/renode-$1.$2.tar.gz" \
            | tar -xz -C /opt/renode-$1 --strip-components=1; \
    done

# The RP2040 models, built once; a job links them where the suite looks for them.
RUN git clone --quiet https://github.com/matgla/Renode_RP2040.git /opt/rp2040 \
 && git -C /opt/rp2040 checkout --quiet "$RP2040_MODELS_COMMIT" \
 && dotnet build /opt/rp2040/emulation/Peripherals.csproj -c Release \
        -p:RenodePath=/opt/renode-$RENODE_RP2040/bin

# GCC 16.2 as the Mac and the bench have it: no standalone build of GCC 16 exists for
# Linux (Arm's and xPack's stop at 15.2), and Homebrew publishes this one for x86_64
# Linux. Homebrew wants a user of its own and its default prefix, where its bottles need
# no relocation. Its version is checked by ci-image.yml, as Homebrew takes the current one.
RUN apt-get update \
 && apt-get install -y --no-install-recommends build-essential file procps sudo \
 && rm -rf /var/lib/apt/lists/* \
 && useradd -m -s /bin/bash linuxbrew \
 && mkdir -p /home/linuxbrew/.linuxbrew \
 && git clone --quiet --depth 1 https://github.com/Homebrew/brew /home/linuxbrew/.linuxbrew/Homebrew \
 && mkdir -p /home/linuxbrew/.linuxbrew/bin \
 && ln -s ../Homebrew/bin/brew /home/linuxbrew/.linuxbrew/bin/brew \
 && chown -R linuxbrew: /home/linuxbrew/.linuxbrew \
 && su linuxbrew -c 'HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 \
        /home/linuxbrew/.linuxbrew/bin/brew install --quiet arm-none-eabi-gcc arm-none-eabi-binutils' \
 && su linuxbrew -c '/home/linuxbrew/.linuxbrew/bin/brew cleanup --prune=all' \
 && rm -rf /home/linuxbrew/.cache
ENV PATH=/home/linuxbrew/.linuxbrew/bin:$PATH

# What renode-test needs, apart from the system's Python.
RUN python3 -m venv /opt/venv \
 && pip install --quiet robotframework==6.1 robotframework-retryfailed psutil pyyaml

LABEL org.opencontainers.image.source=https://github.com/beber007/escapement
