#!/usr/bin/env bash
# Lay out the installation tree of a built checkout into DESTDIR.
#
#   scripts/stage.sh SRC DESTDIR
#
# Layout (relative to DESTDIR):
#   /opt/retrobox/frontend/emulationstation   the binary
#   /opt/retrobox/frontend/resources/         fonts, images, default data
#   /opt/retrobox/frontend/locale/            translations (.mo)
#   /usr/bin/retrostation                     symlink to the binary
#   /usr/bin/retrobox-emulationstation        symlink too (the name retrobox-core knows)
#   /usr/share/doc/retrostation/copyright, licenses/, BUILDINFO
#
# Format-agnostic: build-deb.sh and build-rpm.sh both use it. No .desktop
# entry and no icon on purpose: the frontend is launched through `retrobox`.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)"
# shellcheck source=scripts/common.sh
. "${HERE}/common.sh"

SRC="${1:?usage: stage.sh SRC DESTDIR}"
DESTDIR="${2:?usage: stage.sh SRC DESTDIR}"
SRC="$(cd "${SRC}" >/dev/null 2>&1 && pwd -P)"

if [[ -e "${DESTDIR}" ]] && [[ -n "$(ls -A "${DESTDIR}" 2>/dev/null)" ]]; then
    echo "stage.sh: ${DESTDIR} exists and is not empty" >&2
    exit 1
fi

ROOT="${DESTDIR}${INSTALL_ROOT}"
mkdir -p "${ROOT}"

install -m 755 "${SRC}/emulationstation" "${ROOT}/emulationstation"
strip --strip-unneeded "${ROOT}/emulationstation"

cp -a "${SRC}/resources" "${ROOT}/resources"
find "${ROOT}/resources" -type f \( -name '*.py' -o -name '*.sh' \) -delete
# Desktop fonts come from retrobox-core and the system; only the condensed face (used by the UI)
# and the icon glyph font are frontend assets.
find "${ROOT}/resources" -maxdepth 1 -type f -name '*.ttf' \\
    ! -name 'NotoSans-Condensed.ttf' ! -name 'fontawesome-webfont.ttf' -delete

cp -a "${SRC}/locale" "${ROOT}/locale"
find "${ROOT}/locale" -type f \( -name '*.po' -o -name '*.pot' \
    -o -name 'CMakeLists.txt' -o -name '*.sh' \) -delete
find "${ROOT}/locale" -type d -empty -delete

# Modes: directories 755, everything else 644 (the binary stays 755).
find "${ROOT}" -type d -exec chmod 755 {} +
find "${ROOT}" -type f ! -path "${ROOT}/emulationstation" -exec chmod 644 {} +

for link in "${BIN_LINKS[@]}"; do
    mkdir -p "${DESTDIR}$(dirname "${link}")"
    ln -s "${INSTALL_ROOT}/emulationstation" "${DESTDIR}${link}"
done

# --- licences ----------------------------------------------------------------
# The notices of upstream and of its bundled components travel with the binary:
# `copyright` summarises, licenses/ carries the texts that the tree has.
DOC="${DESTDIR}/usr/share/doc/${PKG_NAME}"
LIC="${DOC}/licenses"
mkdir -p "${LIC}"

install -m 644 "${REPO_ROOT}/packaging/copyright" "${DOC}/copyright"
install -m 644 "${SRC}/LICENSE.md"                           "${LIC}/batocera-emulationstation.LICENSE.md"
install -m 644 "${SRC}/opensans_license.txt"                 "${LIC}/opensans_license.txt"
install -m 644 "${SRC}/notosans_licence.txt"                 "${LIC}/notosans_licence.txt"
install -m 644 "${SRC}/external/id3v2lib/LICENSE"            "${LIC}/id3v2lib.LICENSE"
install -m 644 "${SRC}/external/libcheevos/rcheevos/LICENSE" "${LIC}/rcheevos.LICENSE"
# nanosvg keeps its licence in the header: copy the first comment block.
awk 'NR==1 && !/^\/\*/ {exit} {print} /\*\// {exit}' "${SRC}/external/nanosvg/nanosvg.h" \
    > "${LIC}/nanosvg.NOTICE"
[[ -s "${LIC}/nanosvg.NOTICE" ]] || { echo "stage.sh: could not extract the nanosvg notice" >&2; exit 1; }
chmod 644 "${LIC}/nanosvg.NOTICE"

# --- build information -------------------------------------------------------
# The scraper only exists in the binary when the ScreenScraper login was compiled in.
screenscraper="no"
if grep -aq 'jeuInfos.php' "${ROOT}/emulationstation"; then screenscraper="yes"; fi
commit="${GITHUB_SHA:-$(git -C "${SRC}" rev-parse HEAD 2>/dev/null || echo unknown)}"
cat > "${DOC}/BUILDINFO" <<EOF2
source:   https://github.com/RetroboxProject/retrostation
commit:   ${commit}
version:  $(pkg_version)
screenscraper: ${screenscraper}
EOF2
chmod 644 "${DOC}/BUILDINFO"

echo "stage.sh: staged ${INSTALL_ROOT} into ${DESTDIR}"
