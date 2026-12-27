#!/usr/bin/env bash
# Build the .rpm from a built checkout.
#
#   packaging/build-rpm.sh SRC OUTDIR
#
# Environment: PKG_VERSION  the version (see build-deb.sh)
#
# Version <PKG_VERSION>, release 1.fcNN (the dist tag keeps the files of the
# distributions apart in one release). The package is moved to OUTDIR itself,
# with no architecture subdirectory:
# retrostation-<version>-1.fcNN.<x86_64|aarch64>.rpm
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)"
# shellcheck source=packaging/common.sh
. "${HERE}/common.sh"

SRC="${1:?usage: build-rpm.sh SRC OUTDIR}"
OUTDIR="${2:?usage: build-rpm.sh SRC OUTDIR}"
SRC="$(cd "${SRC}" >/dev/null 2>&1 && pwd -P)"
mkdir -p "${OUTDIR}"
OUTDIR="$(cd "${OUTDIR}" >/dev/null 2>&1 && pwd -P)"
PKG_VERSION="$(pkg_version)"
export PKG_VERSION

WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
"${HERE}/stage.sh" "${SRC}" "${WORK}/stage"

# Binary-only spec: the tree is built and staged beforehand (build.sh and
# stage.sh) and handed in through %{stage}. The shared-library Requires are
# generated automatically from the ELF binary.
cat > "${WORK}/${PKG_NAME}.spec" <<'EOF2'
%global debug_package %{nil}
%global __strip /bin/true
%global _build_id_links none

Name:           retrostation
Version:        %{pkg_version}
Release:        1%{?dist}
Summary:        Retrostation, the EmulationStation frontend of Retrobox
# MIT (upstream, rcheevos, httplib, miniz-cpp), BSD-2-Clause (id3v2lib), Zlib
# (nanosvg), Unlicense (miniz), RSA-MD (md5) and the
# fonts: Apache-2.0, OFL-1.1. See /usr/share/doc/retrostation.
License:        MIT AND BSD-2-Clause AND Zlib AND Unlicense AND RSA-MD AND Apache-2.0 AND OFL-1.1
URL:            https://github.com/RetroboxProject/retrostation
ExclusiveArch:  x86_64 aarch64
Requires:       retrobox-core >= %{core_min}
Requires:       font(notosans)
Recommends:     bluez
Recommends:     NetworkManager
Recommends:     NetworkManager-wifi
Recommends:     pulseaudio-utils
Provides:       retrobox-emulationstation = %{version}-%{release}
Obsoletes:      retrobox-emulationstation

%description
EmulationStation (a fork of batocera-emulationstation) built for a regular
Linux desktop (desktop OpenGL, no CEC). The program lives in
/opt/retrobox/frontend and is exposed as /usr/bin/retrostation (and as
/usr/bin/retrobox-emulationstation, which this package replaces).

Started on its own it keeps its data in ~/.emulationstation; run retrobox
(package retrobox-core) to get the full environment. libvlc comes from RPM
Fusion (free), which must be enabled on the system.

%install
mkdir -p %{buildroot}
cp -a %{stage}/. %{buildroot}/

%files
/opt/retrobox/frontend
/usr/bin/retrostation
/usr/bin/retrobox-emulationstation
/usr/share/retrobox/components/emulationstation
%license /usr/share/doc/retrostation/copyright
%license /usr/share/doc/retrostation/licenses
/usr/share/doc/retrostation/BUILDINFO
EOF2

rpmbuild -bb "${WORK}/${PKG_NAME}.spec" \
    --define "_topdir ${WORK}/rpmbuild" \
    --define "_rpmdir ${WORK}/rpms" \
    --define "pkg_version ${PKG_VERSION}" \
    --define "core_min ${CORE_MIN}" \
    --define "stage ${WORK}/stage"

find "${WORK}/rpms" -name '*.rpm' -exec mv -t "${OUTDIR}" {} +
ls -1 "${OUTDIR}"/*.rpm
