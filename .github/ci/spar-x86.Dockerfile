FROM rust:1.96-slim-bookworm AS rust
FROM ubuntu:26.04

RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      build-essential ca-certificates git meson ninja-build python3-yaml qemu-system-x86 \
 && rm -rf /var/lib/apt/lists/*

# The Ubuntu 26.04 cargo package is too old for the current lockfile.
ENV RUSTUP_HOME=/usr/local/rustup \
    PATH=/usr/local/cargo/bin:$PATH
COPY --from=rust /usr/local/rustup /usr/local/rustup
COPY --from=rust /usr/local/cargo/bin /usr/local/cargo/bin
