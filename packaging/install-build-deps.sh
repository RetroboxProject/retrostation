#!/usr/bin/env bash
# Install the build dependencies for the distro family we are running on.
#
#   packaging/install-build-deps.sh        (as root, inside a build container)
#
# Debian/Ubuntu: apt. Fedora: dnf, after enabling RPM Fusion (free), which is
# where libvlc lives.
set -euo pipefail

if command -v apt-get >/dev/null 2>&1; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    apt-get install -y --no-install-recommends \
        ca-certificates git cmake ninja-build build-essential binutils dpkg-dev \
        pkg-config python3 gettext \
        libsdl2-dev libsdl2-mixer-dev libfreeimage-dev libfreetype-dev \
        libcurl4-openssl-dev libgl1-mesa-dev \
        libboost-system-dev libboost-filesystem-dev libboost-date-time-dev libboost-locale-dev \
        libpugixml-dev rapidjson-dev libvlc-dev libvlccore-dev libasound2-dev \
        libssl-dev libfribidi-dev libudev-dev libsystemd-dev
elif command -v dnf >/dev/null 2>&1; then
    if ! rpm -q rpmfusion-free-release >/dev/null 2>&1; then
        dnf install -y \
            "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
    fi
    dnf install -y \
        git cmake ninja-build gcc-c++ binutils rpm-build pkgconf-pkg-config python3 gettext \
        SDL2-devel SDL2_mixer-devel freeimage-devel freetype-devel libcurl-devel \
        mesa-libGL-devel boost-devel pugixml-devel rapidjson-devel vlc-devel \
        alsa-lib-devel openssl-devel fribidi-devel systemd-devel
else
    echo "install-build-deps.sh: neither apt-get nor dnf found" >&2
    exit 1
fi
