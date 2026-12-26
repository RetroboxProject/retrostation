#!/usr/bin/env bash
# Build the tarball from a built checkout, for the distributions without a
# package: retrostation-<version>-<amd64|arm64>.tar.gz.
#
#   packaging/build-tarball.sh SRC OUTDIR
#
# Environment: PKG_VERSION  the version (see build-deb.sh)
#
# It is a component of Retrobox (retrobox --install-component), so it holds one
# folder, emulationstation/: the same files as the packages, but the program is
# an AppImage with its libraries and the plugins of VLC (the resources are next
# to it, where retrobox-core and the overlay read them too). It runs with the
# glibc it was built with or a later one: build it on an old distribution.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)"
# shellcheck source=packaging/common.sh
. "${HERE}/common.sh"

SRC="${1:?usage: build-tarball.sh SRC OUTDIR}"
OUTDIR="${2:?usage: build-tarball.sh SRC OUTDIR}"
SRC="$(cd "${SRC}" >/dev/null 2>&1 && pwd -P)"
mkdir -p "${OUTDIR}"
OUTDIR="$(cd "${OUTDIR}" >/dev/null 2>&1 && pwd -P)"
PKG_VERSION="$(pkg_version)"
export PKG_VERSION

LINUXDEPLOY="https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1"
RUNTIME="https://github.com/AppImage/type2-runtime/releases/download/20251108"
MACHINE="$(uname -m)"
ARCH="$(dpkg --print-architecture)"
LIBS="/usr/lib/${MACHINE}-linux-gnu"

# The plugins of VLC to play the videos and the music of the frontend: files,
# in memory (vmem, amem), to the sound server or ALSA
VLC_PLUGINS=(
    access/libfilesystem_plugin.so audio_filter audio_mixer audio_output codec demux misc
    packetizer stream_filter video_chroma video_output/libvmem_plugin.so
)

WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
"${HERE}/stage.sh" "${SRC}" "${WORK}/stage"
mv "${WORK}/stage${INSTALL_ROOT}" "${WORK}/emulationstation"
ROOT="${WORK}/emulationstation"
mv "${WORK}/stage/usr/share/doc/${PKG_NAME}" "${ROOT}/doc"
mkdir "${ROOT}/bin"
for link in "${BIN_LINKS[@]}"; do ln -s ../emulationstation "${ROOT}/bin/${link##*/}"; done
sed -e "s/@VERSION@/${PKG_VERSION}/" -e "s/@ARCH@/${ARCH}/" "${HERE}/component.ini" > "${ROOT}/component.ini"

# --- the AppImage ------------------------------------------------------------
APPDIR="${WORK}/AppDir"
install -D "${ROOT}/emulationstation" "${APPDIR}/usr/bin/emulationstation"
# linuxdeploy leaves out what the system has to have (OpenGL, X11, Wayland, fonts, ALSA...). These two are on its
# list, but a system can lack them, and SDL_mixer needs them to load (through FluidSynth), not to work
deps=()
for library in libjack.so.0 libpipewire-0.3.so.0; do
    [[ ! -e "${LIBS}/${library}" ]] || deps+=(--library "${LIBS}/${library}")
done
for plugin in "${VLC_PLUGINS[@]}"; do
    mkdir -p "${APPDIR}/usr/lib/vlc/plugins/$(dirname "${plugin}")"
    cp -r "${LIBS}/vlc/plugins/${plugin}" "${APPDIR}/usr/lib/vlc/plugins/${plugin}"
done
while IFS= read -r plugin; do deps+=(--deploy-deps-only "${plugin}"); done \
    < <(find "${APPDIR}/usr/lib/vlc/plugins" -name '*.so')

# (an AppImage must have both, though nothing shows them)
printf '[Desktop Entry]\nType=Application\nName=retrostation\nExec=emulationstation\nIcon=retrostation\nCategories=Game;\n' \
    > "${WORK}/retrostation.desktop"
printf '<svg xmlns="http://www.w3.org/2000/svg" width="1" height="1"/>\n' > "${WORK}/retrostation.svg"

curl -fsSL -o "${WORK}/linuxdeploy" "${LINUXDEPLOY}/linuxdeploy-${MACHINE}.AppImage"
curl -fsSL -o "${WORK}/runtime" "${RUNTIME}/runtime-${MACHINE}"
chmod +x "${WORK}/linuxdeploy"
# NO_STRIP: its strip is older than the libraries of a new distribution
(
    cd "${WORK}"
    APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1 LDAI_RUNTIME_FILE="${WORK}/runtime" LDAI_OUTPUT=program \
        ./linuxdeploy --appdir "${APPDIR}" --executable "${APPDIR}/usr/bin/emulationstation" "${deps[@]}" \
        --desktop-file retrostation.desktop --icon-file retrostation.svg --output appimage > linuxdeploy.log 2>&1
) || { tail -n 40 "${WORK}/linuxdeploy.log" >&2; exit 1; }
install -m 755 "${WORK}/program" "${ROOT}/emulationstation"

# --- the tarball --------------------------------------------------------------
OUT="${OUTDIR}/${PKG_NAME}-${PKG_VERSION}-${ARCH}.tar.gz"
tar --sort=name --owner=0 --group=0 --numeric-owner -C "${WORK}" -czf "${OUT}" emulationstation
echo "build-tarball.sh: built ${OUT} ($(du -h "${OUT}" | cut -f1))"
