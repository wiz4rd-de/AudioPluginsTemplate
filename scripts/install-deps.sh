#!/usr/bin/env bash
# Installs everything needed to build and test the plugins on Ubuntu 24.04 LTS.
#
# This is the ONLY list of build dependencies: docker/Dockerfile runs this script, CI uses that
# image, and on a native Ubuntu machine you run it directly. Idempotent and non-interactive.
#
#   scripts/install-deps.sh            (uses sudo when not running as root)
set -euo pipefail

if [[ -r /etc/os-release ]]; then
    # shellcheck source=/dev/null
    . /etc/os-release
    if [[ "${ID:-}" != "ubuntu" || "${VERSION_ID:-}" != "24.04" ]]; then
        echo "warning: written for Ubuntu 24.04, this is ${PRETTY_NAME:-unknown}; continuing anyway" >&2
    fi
fi

SUDO=""
if [[ "$(id -u)" -ne 0 ]]; then
    SUDO="sudo"
fi

packages=(
    # Toolchain (CMake 3.28 from Ubuntu 24.04 satisfies the required >= 3.25)
    build-essential
    g++
    cmake
    ninja-build
    git
    pkg-config
    ca-certificates
    curl
    file

    # JUCE on Linux (https://github.com/juce-framework/JUCE/blob/master/docs/Linux%20Dependencies.md)
    libasound2-dev
    libjack-jackd2-dev
    ladspa-sdk
    libcurl4-openssl-dev
    libfreetype-dev
    libfontconfig1-dev
    libx11-dev
    libxcomposite-dev
    libxcursor-dev
    libxext-dev
    libxinerama-dev
    libxrandr-dev
    libxrender-dev
    libxi-dev            # required since JUCE 9 (unless JUCE_USE_XINPUT=0)
    libwebkit2gtk-4.1-dev
    libegl-dev           # juce_opengl uses EGL instead of GLX since JUCE 9
    libglu1-mesa-dev
    mesa-common-dev

    # Headless plugin validation (pluginval opens editors)
    xvfb
    xauth
)

export DEBIAN_FRONTEND=noninteractive
$SUDO apt-get update
$SUDO apt-get install -y --no-install-recommends "${packages[@]}"

echo "All build dependencies are installed."
