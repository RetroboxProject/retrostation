#!/usr/bin/env bash
# Build the .deb from a built checkout.
#
#   packaging/build-deb.sh SRC OUTDIR
#
# Environment: PKG_VERSION  the version (workflow: continuous-version.sh, or the
#                           release tag without its "v"; default: continuous-style)
#
# Version: <PKG_VERSION>-1<distro>, e.g. 0.3.0.20261126093012-1ubuntu24.04
# Digits, dots and letters only (and the one hyphen): GitHub rewrites "~" and "+"
# in the name of an asset, which would no longer match SHA256SUMS. The distro in
# the revision keeps the files of the distributions apart in one release.
#
# File name: retrostation_<version>_<amd64|arm64>.deb
#
# Runtime dependencies on shared libraries are computed with dpkg-shlibdeps, so
# they match the library package names of the distro the package was built on
# (they differ between Debian and Ubuntu releases).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)"
# shellcheck source=packaging/common.sh
. "${HERE}/common.sh"

SRC="${1:?usage: build-deb.sh SRC OUTDIR}"
OUTDIR="${2:?usage: build-deb.sh SRC OUTDIR}"
SRC="$(cd "${SRC}" >/dev/null 2>&1 && pwd -P)"
mkdir -p "${OUTDIR}"
OUTDIR="$(cd "${OUTDIR}" >/dev/null 2>&1 && pwd -P)"

# shellcheck disable=SC1091
. /etc/os-release
case "${ID}" in
    debian) TAG="deb${VERSION_ID:-${VERSION_CODENAME}}" ;; # (testing has no number yet: debforky)
    ubuntu) TAG="ubuntu${VERSION_ID}" ;;
    *)      TAG="${ID}${VERSION_ID}" ;;
esac
ARCH="$(dpkg --print-architecture)"
PKG_VERSION="$(pkg_version)"
export PKG_VERSION
VERSION="${PKG_VERSION}-1${TAG}"

WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
PKGDIR="${WORK}/${PKG_NAME}_${VERSION}_${ARCH}"
"${HERE}/stage.sh" "${SRC}" "${PKGDIR}"

# --- shared-library dependencies --------------------------------------------
mkdir -p "${WORK}/debian"
printf 'Source: %s\n\nPackage: %s\nArchitecture: any\n' "${PKG_NAME}" "${PKG_NAME}" \
    > "${WORK}/debian/control"
SHLIBS="$(cd "${WORK}" && dpkg-shlibdeps -O -e"${PKGDIR}${INSTALL_ROOT}/emulationstation" \
    | sed -n 's/^shlibs:Depends=//p')"
[[ -n "${SHLIBS}" ]] || { echo "build-deb.sh: dpkg-shlibdeps found no dependencies" >&2; exit 1; }

# retrobox-core: the `retrobox` launcher this frontend belongs to.
# vlc-plugin-base: libvlc loads its codecs/demuxers as plugins at run time,
# which no library dependency expresses.
# fonts-noto-core: Noto Sans, the fallback of the fonts of retrobox-core and of their missing glyphs.
DEPENDS="retrobox-core, vlc-plugin-base, fonts-noto-core, ${SHLIBS}"

mkdir -p "${PKGDIR}/DEBIAN"
cat > "${PKGDIR}/DEBIAN/control" <<EOF2
Package: ${PKG_NAME}
Version: ${VERSION}
Section: games
Priority: optional
Architecture: ${ARCH}
Maintainer: Retrobox Project <noreply@users.noreply.github.com>
Depends: ${DEPENDS}
Recommends: bluez, network-manager, pulseaudio-utils
Provides: ${REPLACES_PKG}
Conflicts: ${REPLACES_PKG}
Replaces: ${REPLACES_PKG}
Homepage: ${HOMEPAGE}
Description: Retrostation, the EmulationStation frontend of Retrobox
 EmulationStation (a fork of batocera-emulationstation) built for a regular
 Linux desktop (desktop OpenGL, no CEC). The program lives in
 /opt/retrobox/frontend and is exposed as /usr/bin/retrostation (and as
 /usr/bin/retrobox-emulationstation, which this package replaces).
 .
 Started on its own it keeps its data in ~/.emulationstation; run retrobox
 (package retrobox-core) to get the full environment.
EOF2

OUT="${OUTDIR}/${PKG_NAME}_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group -Zxz --build "${PKGDIR}" "${OUT}"
echo "build-deb.sh: built ${OUT}"
echo "build-deb.sh: Depends: ${DEPENDS}"
