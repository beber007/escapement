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
# Since the fifth tag (2026-12-11, #177), what the image is built from is pinned here:
# the base image by its digest; the apt packages by a snapshot of Ubuntu's archive, all
# but ca-certificates and what it pulls in, openssl and its library, which reaching the
# snapshot takes first; .NET, Renode's tarballs and the Python packages
# (ci/requirements.txt) by their hashes; Homebrew and its formulas, whose bottles they
# hash, and the RP2040 models by their commits. The models' build fetches
# NETStandard.Library.Ref 2.1.0 from nuget.org, by the version the SDK sets, which
# nuget.org does not let change, not by a hash. Changing a version is a commit, a new
# tag of the image in both workflows, a run of ci-image.yml by hand, which refuses a tag
# that exists, and the digest it prints written into build.yml, which takes the image by
# it (#173). Two toolchains since the third tag (2026-09-26): GCC 16.2 from Homebrew,
# the one the Mac and the board bench build with, first on the PATH, which every job
# uses unless it asks for the other; and Ubuntu's package, 15:14.2.rel1-1 when the first
# image was built on 2026-09-24, the toolchain of the stable distributions, which one
# job builds with to check the compiled order under a second compiler. Since the fourth
# tag (2026-11-06), Ubuntu's riscv64-unknown-elf-gcc, 14.2.0+19 when it was built, for
# the Pico 2's Hazard3 cores (issue #77): Homebrew publishes no bottle of its
# riscv64-elf-gcc for Linux, and building GCC here would take longer than the image's 30
# minutes. Its multilib has the rv32imac/ilp32 of the port.

# ubuntu:26.04, its index on Docker Hub on 2026-12-11.
FROM ubuntu:26.04@sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd

ARG RENODE_PORTABLE=1.17.0
ARG RENODE_RP2040=1.16.1
ARG RENODE_PORTABLE_SHA256=4ba7c68b59e2447f188ef4b4b112fcccd2802582c460beedceb63b84e5605a5f
ARG RENODE_RP2040_SHA256=62629caa331ed4bd4eb7abe13ee2e4834fbcaa70de492db3965fafa4edc5694f
ARG RP2040_MODELS_COMMIT=5aca847c9f57ed96603e55d28e8ceeefa09e55f6
# Ubuntu's archive as it was at that time (snapshot.ubuntu.com).
ARG UBUNTU_SNAPSHOT=20261211T000000Z
# The .NET 10 SDK of 2026-12-08, its SHA-512 from Microsoft's releases.json.
ARG DOTNET_SDK=10.0.405
ARG DOTNET_SDK_SHA512=04194d97c08e371b9a91fa0617ad23dc6b228d3f7c776201c01af1433d569f95f3f30c88c6617c3bbc70f54eb8b4c4333a8b02bdb3ec80fb684dce54e2a37da5
# Homebrew 7.0.20, and homebrew-core on 2026-12-11: GCC 16.2.0 and binutils 2.47.
ARG BREW_COMMIT=80d61bb6f2b3fcd63005e14c4bd5752ca7a81cf1
ARG HOMEBREW_CORE_COMMIT=3786c6b015dae7cbf4f7dbfa0d42ce49b9847178

ENV DEBIAN_FRONTEND=noninteractive \
    DOTNET_ROOT=/usr/share/dotnet \
    DOTNET_CLI_TELEMETRY_OPTOUT=1 \
    DOTNET_NOLOGO=1 \
    PATH=/opt/venv/bin:/usr/share/dotnet:$PATH

# The snapshot is reached over HTTPS: ca-certificates comes first, of the day, with what
# it pulls in, openssl and its library, which the snapshot then leaves as they are.
# Every apt command after it reads the snapshot (APT::Snapshot).
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates \
 && echo "APT::Snapshot \"$UBUNTU_SNAPSHOT\";" > /etc/apt/apt.conf.d/50snapshot \
 && rm -rf /var/lib/apt/lists/*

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
RUN curl -fsSL -o /tmp/dotnet.tar.gz \
        "https://builds.dotnet.microsoft.com/dotnet/Sdk/$DOTNET_SDK/dotnet-sdk-$DOTNET_SDK-linux-x64.tar.gz" \
 && echo "$DOTNET_SDK_SHA512  /tmp/dotnet.tar.gz" | sha512sum -c - \
 && mkdir -p /usr/share/dotnet \
 && tar -xzf /tmp/dotnet.tar.gz -C /usr/share/dotnet \
 && rm /tmp/dotnet.tar.gz

# Renode twice: the portable package for the RP2350 and STM32U5 suites, the linux-dotnet
# one for the RP2040 models, which are built against its assemblies (emulation/renode/RP2040.md).
RUN set -e; \
    for v in "$RENODE_PORTABLE linux-portable $RENODE_PORTABLE_SHA256" \
             "$RENODE_RP2040 linux-dotnet $RENODE_RP2040_SHA256"; do \
        set -- $v; \
        mkdir -p /opt/renode-$1; \
        curl -fsSL -o /tmp/renode.tar.gz \
            "https://github.com/renode/renode/releases/download/v$1/renode-$1.$2.tar.gz"; \
        echo "$3  /tmp/renode.tar.gz" | sha256sum -c -; \
        tar -xzf /tmp/renode.tar.gz -C /opt/renode-$1 --strip-components=1; \
        rm /tmp/renode.tar.gz; \
    done

# The RP2040 models, built once; a job links them where the suite looks for them.
RUN git clone --quiet https://github.com/matgla/Renode_RP2040.git /opt/rp2040 \
 && git -C /opt/rp2040 checkout --quiet "$RP2040_MODELS_COMMIT" \
 && dotnet build /opt/rp2040/emulation/Peripherals.csproj -c Release \
        -p:RenodePath=/opt/renode-$RENODE_RP2040/bin

# GCC 16.2 as the Mac and the bench have it: no standalone build of GCC 16 exists for
# Linux (Arm's and xPack's stop at 15.2), and Homebrew publishes this one for x86_64
# Linux. Homebrew wants a user of its own and its default prefix, where its bottles need
# no relocation. brew and homebrew-core are fetched at their commits, and brew installs
# from that tap, not from its API of the day; ci-image.yml still checks GCC's version.
RUN apt-get update \
 && apt-get install -y --no-install-recommends build-essential file procps sudo \
 && rm -rf /var/lib/apt/lists/* \
 && useradd -m -s /bin/bash linuxbrew \
 && mkdir -p /home/linuxbrew/.linuxbrew \
 && git init --quiet /home/linuxbrew/.linuxbrew/Homebrew \
 && git -C /home/linuxbrew/.linuxbrew/Homebrew remote add origin https://github.com/Homebrew/brew \
 && git -C /home/linuxbrew/.linuxbrew/Homebrew fetch --quiet --depth 1 origin "$BREW_COMMIT" \
 && git -C /home/linuxbrew/.linuxbrew/Homebrew checkout --quiet FETCH_HEAD \
 && core=/home/linuxbrew/.linuxbrew/Homebrew/Library/Taps/homebrew/homebrew-core \
 && git init --quiet "$core" \
 && git -C "$core" remote add origin https://github.com/Homebrew/homebrew-core \
 && git -C "$core" fetch --quiet --depth 1 origin "$HOMEBREW_CORE_COMMIT" \
 && git -C "$core" checkout --quiet FETCH_HEAD \
 && mkdir -p /home/linuxbrew/.linuxbrew/bin \
 && ln -s ../Homebrew/bin/brew /home/linuxbrew/.linuxbrew/bin/brew \
 && chown -R linuxbrew: /home/linuxbrew/.linuxbrew \
 && su linuxbrew -c 'HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_FROM_API=1 \
        /home/linuxbrew/.linuxbrew/bin/brew install --quiet arm-none-eabi-gcc arm-none-eabi-binutils' \
 && su linuxbrew -c 'HOMEBREW_NO_ANALYTICS=1 HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_FROM_API=1 \
        /home/linuxbrew/.linuxbrew/bin/brew cleanup --prune=all' \
 && rm -rf /home/linuxbrew/.cache "$core"
ENV PATH=/home/linuxbrew/.linuxbrew/bin:$PATH

# What renode-test needs, apart from the system's Python, by its hashes.
COPY requirements.txt /tmp/requirements.txt
RUN python3 -m venv /opt/venv \
 && pip install --quiet --require-hashes --only-binary=:all: -r /tmp/requirements.txt \
 && rm /tmp/requirements.txt

LABEL org.opencontainers.image.source=https://github.com/beber007/escapement
