#!/usr/bin/env bash
# Unpack the tarball in a CLEAN container and check it.
#
#   tests/smoke-tarball.sh TARBALL
#
# The only libraries that are installed are the ones that any desktop has, which the
# AppImage leaves out: the rest must be in it.
#
# EXPECT_SCREENSCRAPER=1: as in smoke.sh.
set -euo pipefail

TARBALL="$(realpath "${1:?usage: smoke-tarball.sh TARBALL}")"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() { echo "smoke-tarball.sh: FAIL: $*" >&2; exit 1; }

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
    libgl1 libgbm1 libdrm2 libx11-6 libx11-xcb1 libxcb-dri3-0 libwayland-client0 \
    libasound2 libfontconfig1 libfreetype6 libharfbuzz0b libfribidi0

tar -xzf "${TARBALL}" -C "${WORK}"
ROOT="${WORK}/emulationstation"
[[ "$(ls "${WORK}")" == emulationstation ]] || fail "it must hold one folder, emulationstation/"
grep -qx "version = [0-9.]*" "${ROOT}/component.ini" || fail "component.ini has no version"
for f in resources/logo.png locale/calendar.tsv locale/lang/es/LC_MESSAGES/emulationstation2.po \
         doc/copyright doc/BUILDINFO doc/licenses/nanosvg.NOTICE; do
    [[ -s "${ROOT}/${f}" ]] || fail "${f} is missing"
done

# The program, with no FUSE (a container has none)
export APPIMAGE_EXTRACT_AND_RUN=1
( cd / && "${ROOT}/bin/retrostation" --help ) >/dev/null || fail "--help failed"

( cd "${WORK}" && "${ROOT}/emulationstation" --appimage-extract >/dev/null )
APPDIR="${WORK}/squashfs-root"
unresolved="$(find "${APPDIR}" -type f \( -name '*.so*' -o -name emulationstation \) -exec ldd {} + | grep 'not found' || true)"
[[ -z "${unresolved}" ]] || { sort -u <<<"${unresolved}" >&2; fail "unresolved shared libraries"; }
for plugin in video_output/libvmem codec/libavcodec demux/libmp4 access/libfilesystem; do
    [[ -s "${APPDIR}/usr/lib/vlc/plugins/${plugin}_plugin.so" ]] || fail "the plugin ${plugin} of VLC is missing"
done

if [[ "${EXPECT_SCREENSCRAPER:-0}" == 1 ]] && ! grep -aq 'jeuInfos.php' "${APPDIR}/usr/bin/emulationstation"; then
    fail "the ScreenScraper login was configured but the binary has no ScreenScraper support"
fi

echo "smoke-tarball.sh: OK (${TARBALL##*/})"
