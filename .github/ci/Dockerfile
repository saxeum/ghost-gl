# CI image for zordak: compilers, libraries and Zig (needed by libghostty-vt).
# Published as ghcr.io/saxeum/zordak-ci:zig-0.17.0-ghostty-1.1.0 by
# .github/workflows/ci-image.yml.
FROM ubuntu:24.04

ARG ZIG_VERSION=0.17.0
ARG ZIG_SHA256=1cbe9df9f27e6b78d14ccbca43b6703a404ef79ef1c463de901d7f088d4e2026
ARG GHOSTTY_VERSION=1.1.0
ARG GHOSTTY_SHA256=e6bc7f1299b57c74c61fbf8d8a05cc102974d0a848731dae568bb7a362eee570

RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential \
      ca-certificates \
      clang \
      cmake \
      curl \
      git \
      libfreetype-dev \
      libgl1-mesa-dev \
      libpng-dev \
      libsdl2-dev \
      ninja-build \
      pkg-config \
      xz-utils \
    && rm -rf /var/lib/apt/lists/*

RUN curl -sSLo /tmp/zig.tar.xz \
      "https://ziglang.org/download/${ZIG_VERSION}/zig-x86_64-linux-${ZIG_VERSION}.tar.xz" \
    && echo "${ZIG_SHA256}  /tmp/zig.tar.xz" | sha256sum -c - \
    && tar -xJf /tmp/zig.tar.xz -C /opt \
    && rm /tmp/zig.tar.xz

ENV PATH="/opt/zig-x86_64-linux-${ZIG_VERSION}:${PATH}"
ENV ZIG_GLOBAL_CACHE_DIR=/opt/zig-cache

# Prebuild libghostty-vt. CI points FetchContent at this directory, so it
# skips the download, and the kept .zig-cache makes the remaining `zig build`
# invocation a no-op. The baseline CPU target keeps cache keys identical on
# any runner CPU. ci.yml fails if CMakeLists.txt pins a different SHA than
# the one recorded in /opt/ghostty.sha256.
RUN mkdir -p /opt/ghostty-src \
    && curl -sSLo /tmp/ghostty.tar.gz \
         "https://release.files.ghostty.org/libghostty-vt/${GHOSTTY_VERSION}/libghostty-vt-${GHOSTTY_VERSION}.tar.gz" \
    && echo "${GHOSTTY_SHA256}  /tmp/ghostty.tar.gz" | sha256sum -c - \
    && tar -xzf /tmp/ghostty.tar.gz -C /opt/ghostty-src --strip-components=1 \
    && rm /tmp/ghostty.tar.gz \
    && cd /opt/ghostty-src \
    && zig build -Demit-lib-vt -Dtarget=x86_64-linux-gnu -Dcpu=baseline \
    && zig build -Demit-lib-vt -Dtarget=x86_64-linux-gnu -Dcpu=baseline -Doptimize=ReleaseFast \
    && echo "${GHOSTTY_SHA256}" > /opt/ghostty.sha256
