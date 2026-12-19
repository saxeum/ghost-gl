# CI image for zordak: compilers, libraries and Zig (needed by libghostty-vt).
# Published to ghcr.io/saxeum/zordak-ci by .github/workflows/ci-image.yml.
FROM ubuntu:24.04

ARG ZIG_VERSION=0.17.0
ARG ZIG_SHA256=1cbe9df9f27e6b78d14ccbca43b6703a404ef79ef1c463de901d7f088d4e2026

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
