#!/usr/bin/env bash
# Build the AppImage of an already built checkout: retrostation-<x86_64|aarch64>.AppImage.
#
#   packaging/build-appimage.sh SRC OUTDIR
#
# Environment: PKG_VERSION  the version: digits and dots
#
# It runs by itself, but it is a component of retrobox-core: component.ini is at its root,
# and `retrobox --install-component` (which install.sh of retrobox-core uses) unpacks it in
# components/emulationstation, so that it needs no FUSE. It has the program, its libraries
# and the plugins of VLC. It runs with the glibc it was built with or a later one: build it
# on an old distribution.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)"
SRC="${1:?usage: build-appimage.sh SRC OUTDIR}"
OUTDIR="${2:?usage: build-appimage.sh SRC OUTDIR}"
SRC="$(cd "${SRC}" >/dev/null 2>&1 && pwd -P)"
mkdir -p "${OUTDIR}"
OUTDIR="$(cd "${OUTDIR}" >/dev/null 2>&1 && pwd -P)"

die() { echo "build-appimage.sh: $*" >&2; exit 1; }

[[ "${PKG_VERSION:-}" =~ ^[0-9]+(\.[0-9]+)*$ ]] || die "bad version '${PKG_VERSION:-}'"
LINUXDEPLOY="https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1"
RUNTIME="https://github.com/AppImage/type2-runtime/releases/download/20251108"
MACHINE="$(uname -m)"
case "${MACHINE}" in
    x86_64) arch=amd64 ;;
    aarch64) arch=arm64 ;;
    *) die "there is no AppImage for ${MACHINE}" ;;
esac
LIBS="/usr/lib/${MACHINE}-linux-gnu"
OUT="${OUTDIR}/retrostation-${MACHINE}.AppImage"

# The plugins of VLC to play the videos and the music of the frontend: files,
# in memory (vmem, amem), to the sound server or ALSA
VLC_PLUGINS=(
    access/libfilesystem_plugin.so audio_filter audio_mixer audio_output codec demux misc
    packetizer stream_filter video_chroma video_output/libvmem_plugin.so
)

WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
APPDIR="${WORK}/AppDir"
ROOT="${APPDIR}/usr/bin"
DOC="${APPDIR}/usr/share/doc/retrostation"
mkdir -p "${ROOT}" "${APPDIR}/bin" "${DOC}/licenses"

# --- the program, which looks for its files next to it ------------------------
install -m 755 "${SRC}/emulationstation" "${ROOT}/"
strip --strip-unneeded "${ROOT}/emulationstation"

cp -a "${SRC}/resources" "${SRC}/locale" "${ROOT}/"
find "${ROOT}/resources" -type f \( -name '*.py' -o -name '*.sh' \) -delete
# The fonts come from retrobox-core and the system; only the last fallback (Noto Sans Condensed)
# and Font Awesome, for the icons of the themes, are the frontend's.
find "${ROOT}/resources" -maxdepth 1 -type f -name '*.ttf' ! -name 'NotoSans-Condensed.ttf' ! -name 'fontawesome-webfont.ttf' -delete
find "${ROOT}/locale" -type f ! -name '*.po' ! -name '*.tsv' -delete
find "${ROOT}/locale" -type d -empty -delete
sed -e "s/@VERSION@/${PKG_VERSION}/" -e "s/@ARCH@/${arch}/" "${HERE}/component.ini" > "${ROOT}/component.ini"
chmod -R u=rwX,go=rX "${ROOT}"

# retrobox-core looks for them at the root of the component
for file in "${ROOT}"/*; do ln -s "usr/bin/${file##*/}" "${APPDIR}/"; done
for name in retrostation retrobox-emulationstation; do ln -s ../usr/bin/emulationstation "${APPDIR}/bin/${name}"; done

# --- the licences: they travel with the binary --------------------------------
install -m 644 "${HERE}/copyright" "${DOC}/"
install -m 644 "${SRC}/LICENSE.md"                           "${DOC}/licenses/batocera-emulationstation.LICENSE.md"
install -m 644 "${SRC}/notosans_licence.txt"                 "${DOC}/licenses/"
install -m 644 "${SRC}/external/id3v2lib/LICENSE"            "${DOC}/licenses/id3v2lib.LICENSE"
install -m 644 "${SRC}/external/libcheevos/rcheevos/LICENSE" "${DOC}/licenses/rcheevos.LICENSE"
# nanosvg keeps its licence in the header: copy the first comment block.
awk 'NR==1 && !/^\/\*/ {exit} {print} /\*\// {exit}' "${SRC}/external/nanosvg/nanosvg.h" > "${DOC}/licenses/nanosvg.NOTICE"
[[ -s "${DOC}/licenses/nanosvg.NOTICE" ]] || die "could not extract the nanosvg notice"

# The scraper only exists in the binary when the ScreenScraper login was compiled in.
screenscraper="no"
if grep -aq 'jeuInfos.php' "${ROOT}/emulationstation"; then screenscraper="yes"; fi
cat > "${DOC}/BUILDINFO" <<EOF2
source:   https://github.com/RetroboxProject/retrostation
commit:   ${GITHUB_SHA:-$(git -C "${SRC}" rev-parse HEAD 2>/dev/null || echo unknown)}
version:  ${PKG_VERSION}
screenscraper: ${screenscraper}
EOF2

# --- its libraries ------------------------------------------------------------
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
    APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1 LDAI_RUNTIME_FILE="${WORK}/runtime" LDAI_OUTPUT="${OUT}" \
        ./linuxdeploy --appdir "${APPDIR}" --executable "${ROOT}/emulationstation" "${deps[@]}" \
        --desktop-file retrostation.desktop --icon-file retrostation.svg --output appimage > linuxdeploy.log 2>&1
) || { tail -n 40 "${WORK}/linuxdeploy.log" >&2; exit 1; }
echo "build-appimage.sh: built ${OUT} (version ${PKG_VERSION})"
