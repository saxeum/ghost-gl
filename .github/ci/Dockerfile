# CI image for zordak: compilers, libraries and a prebuilt libghostty-vt.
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

# Build and install libghostty-vt once, then drop Zig and its sources. CI
# consumes it via find_package(), so no Zig build runs there. ci.yml fails
# if CMakeLists.txt pins a different SHA than /opt/ghostty.sha256.
RUN curl -sSLo /tmp/zig.tar.xz \
         "https://ziglang.org/download/${ZIG_VERSION}/zig-x86_64-linux-${ZIG_VERSION}.tar.xz" \
    && echo "${ZIG_SHA256}  /tmp/zig.tar.xz" | sha256sum -c - \
    && tar -xJf /tmp/zig.tar.xz -C /tmp \
    && mkdir -p /opt/ghostty-src \
    && curl -sSLo /tmp/ghostty.tar.gz \
         "https://release.files.ghostty.org/libghostty-vt/${GHOSTTY_VERSION}/libghostty-vt-${GHOSTTY_VERSION}.tar.gz" \
    && echo "${GHOSTTY_SHA256}  /tmp/ghostty.tar.gz" | sha256sum -c - \
    && tar -xzf /tmp/ghostty.tar.gz -C /opt/ghostty-src --strip-components=1 \
    && PATH="/tmp/zig-x86_64-linux-${ZIG_VERSION}:${PATH}" \
       cmake -S /opt/ghostty-src -B /tmp/ghostty-build \
         -DCMAKE_BUILD_TYPE=Release \
         -DCMAKE_INSTALL_PREFIX=/usr/local \
         "-DGHOSTTY_ZIG_BUILD_FLAGS=-Dtarget=x86_64-linux-gnu;-Dcpu=baseline" \
    && cmake --build /tmp/ghostty-build \
    && cmake --install /tmp/ghostty-build \
    && rm -rf /tmp/zig-x86_64-linux-* /tmp/zig.tar.xz /tmp/ghostty* /opt/ghostty-src /root/.cache/zig \
    && echo "${GHOSTTY_SHA256}" > /opt/ghostty.sha256
