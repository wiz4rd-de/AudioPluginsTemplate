# Build environment for the Linux plugins: Ubuntu 24.04 + scripts/install-deps.sh.
# Build context is the repository root (see .dockerignore); scripts/docker-build.sh uses it.
FROM ubuntu:24.04

COPY scripts/install-deps.sh /tmp/install-deps.sh
RUN /tmp/install-deps.sh \
    && rm -rf /var/lib/apt/lists/* /tmp/install-deps.sh

# Containers run as the host user (docker run --user), who has no home directory in the image.
ENV HOME=/tmp
