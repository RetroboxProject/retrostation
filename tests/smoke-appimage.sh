#!/usr/bin/env bash
# Check the AppImage in a CLEAN container.
#
#   tests/smoke-appimage.sh APPIMAGE
#
# The only libraries that are installed are the ones that any desktop has, which the
# AppImage leaves out: the rest must be in it.
#
# EXPECT_SCREENSCRAPER=1 (set by the workflow when the login secret exists) makes a
# binary without ScreenScraper support a failure.
set -euo pipefail

APPIMAGE="$(realpath "${1:?usage: smoke-appimage.sh APPIMAGE}")"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() { echo "smoke-appimage.sh: FAIL: $*" >&2; exit 1; }

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
    libgl1 libgbm1 libdrm2 libx11-6 libx11-xcb1 libxcb-dri3-0 libwayland-client0 \
    libasound2t64 libfontconfig1 libfreetype6 libharfbuzz0b libfribidi0 \
    libcom-err2 libgpg-error0

chmod +x "${APPIMAGE}" # (an artifact of the workflow loses it)
# (a container has no FUSE)
( cd / && APPIMAGE_EXTRACT_AND_RUN=1 "${APPIMAGE}" --help ) >/dev/null || fail "--help failed"

# Unpacked, as retrobox-core has it
( cd "${WORK}" && "${APPIMAGE}" --appimage-extract >/dev/null )
ROOT="${WORK}/squashfs-root"
grep -qx "version = [0-9.]*" "${ROOT}/component.ini" || fail "component.ini has no version"
for f in resources/logo.png locale/calendar.tsv locale/lang/es/LC_MESSAGES/emulationstation2.po \
         usr/share/doc/retrostation/copyright usr/share/doc/retrostation/BUILDINFO \
         usr/share/doc/retrostation/licenses/nanosvg.NOTICE; do
    [[ -s "${ROOT}/${f}" ]] || fail "${f} is missing"
done
( cd / && "${ROOT}/bin/retrostation" --help ) >/dev/null || fail "--help failed once unpacked"
unresolved="$(find "${ROOT}/usr" -type f \( -name '*.so*' -o -name emulationstation \) -exec ldd {} + | grep 'not found' || true)"
[[ -z "${unresolved}" ]] || { sort -u <<<"${unresolved}" >&2; fail "unresolved shared libraries"; }
for plugin in video_output/libvmem codec/libavcodec demux/libmp4 access/libfilesystem; do
    [[ -s "${ROOT}/usr/lib/vlc/plugins/${plugin}_plugin.so" ]] || fail "the plugin ${plugin} of VLC is missing"
done

if [[ "${EXPECT_SCREENSCRAPER:-0}" == 1 ]] && ! grep -aq 'jeuInfos.php' "${ROOT}/usr/bin/emulationstation"; then
    fail "the ScreenScraper login was configured but the binary has no ScreenScraper support"
fi

echo "smoke-appimage.sh: OK (${APPIMAGE##*/})"
