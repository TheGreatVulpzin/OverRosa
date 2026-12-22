# The OverFuzz container: clang, the fuzzers and the green screen (docs/vps.md).
# Build it, run it, then attach to the tmux session with docker exec.
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive \
    LANG=C.UTF-8 \
    LC_ALL=C.UTF-8

RUN apt-get update \
    && apt-get install -y \
        clang \
        g++-multilib \
        python3 \
        tmux \
        ncurses-base \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . /app
RUN chmod +x /app/tools/docker-entrypoint.sh

ENTRYPOINT ["/app/tools/docker-entrypoint.sh"]
