#!/usr/bin/env bash
# Install the build dependencies for the distro family we are running on.
#
#   packaging/install-build-deps.sh        (as root)
#
# Debian/Ubuntu: apt. Fedora: dnf, after enabling RPM Fusion (free), which is
# where libvlc lives.
set -euo pipefail

if command -v apt-get >/dev/null 2>&1; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    apt-get install -y --no-install-recommends \
        ca-certificates curl git cmake ninja-build build-essential binutils \
        pkg-config python3 file \
        libsdl2-dev libsdl2-mixer-dev libfreeimage-dev libfreetype-dev \
        libcurl4-openssl-dev libgl1-mesa-dev \
        libpugixml-dev rapidjson-dev libvlc-dev libvlccore-dev vlc-plugin-base libasound2-dev \
        libssl-dev libfribidi-dev libudev-dev libsystemd-dev libvterm-dev libyaml-cpp-dev
elif command -v dnf >/dev/null 2>&1; then
    if ! rpm -q rpmfusion-free-release >/dev/null 2>&1; then
        dnf install -y \
            "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
    fi
    dnf install -y \
        git cmake ninja-build gcc-c++ binutils pkgconf-pkg-config python3 \
        SDL2-devel SDL2_mixer-devel freeimage-devel freetype-devel libcurl-devel \
        mesa-libGL-devel pugixml-devel rapidjson-devel vlc-devel \
        alsa-lib-devel openssl-devel fribidi-devel systemd-devel libvterm-devel yaml-cpp-devel
else
    echo "install-build-deps.sh: neither apt-get nor dnf found" >&2
    exit 1
fi
