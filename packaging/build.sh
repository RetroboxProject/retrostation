#!/usr/bin/env bash
# Configure and build EmulationStation (retrostation) from this checkout.
#
#   packaging/build.sh [SRC]        (default: the repository root)
#
# Desktop-Linux build: desktop OpenGL (no GLES), no CEC, system pugixml.
# The binary ends up in SRC/emulationstation (the in-source layout of the tree).
#
# SCREENSCRAPER_DEV_LOGIN  "devid=<ID>&devpassword=<PASSWORD>", the developer
#                          login of ScreenScraper. EmulationStation only
#                          includes the ScreenScraper scraper when it is
#                          compiled in; without it the scraper is not in the
#                          menu at all. In CI it is the repository secret of
#                          the same name.
# SCREENSCRAPER_SOFTNAME   software name sent to ScreenScraper (default:
#                          Retrobox-Emulationstation); use the one the login
#                          was registered for.
# The login ends up in plain text inside the binary.
# PKG_VERSION              the version that the program shows (default: the last
#                          tag of git and what there is over it).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)"
SRC="${1:-${HERE}/..}"
SRC="$(cd "${SRC}" >/dev/null 2>&1 && pwd -P)"
BUILD="${SRC}/build"

ss_args=()
if [[ -n "${SCREENSCRAPER_DEV_LOGIN:-}" ]]; then
    # A value pasted into a web form often carries a trailing newline or
    # spaces, which would end up inside the compiled string: trim them.
    login="${SCREENSCRAPER_DEV_LOGIN}"
    login="${login#"${login%%[![:space:]]*}"}"
    login="${login%"${login##*[![:space:]]}"}"
    # Validate the shape without ever printing the value: the diagnostics only
    # say what is wrong with its structure.
    if [[ ! "${login}" =~ ^devid=[^\&[:space:]]+\&devpassword=[^\&[:space:]]+$ ]]; then
        echo "build.sh: SCREENSCRAPER_DEV_LOGIN must look like devid=<ID>&devpassword=<PASSWORD> (nothing else, no spaces)" >&2
        [[ "${login}" == devid=* ]] || echo "build.sh: it does not start with 'devid='" >&2
        [[ "${login}" == *'&devpassword='* ]] || echo "build.sh: it has no '&devpassword=' part" >&2
        separators="${login//[^&]/}"
        echo "build.sh: it has ${#separators} '&' separator(s); exactly 1 is expected" >&2
        exit 1
    fi
    ss_args=(
        "-DSCREENSCRAPER_DEV_LOGIN=${login}"
        "-DSCREENSCRAPER_SOFTNAME=${SCREENSCRAPER_SOFTNAME:-Retrobox-Emulationstation}"
    )
    echo "build.sh: ScreenScraper support: ON (softname ${SCREENSCRAPER_SOFTNAME:-Retrobox-Emulationstation})"
else
    echo "build.sh: ScreenScraper support: OFF (SCREENSCRAPER_DEV_LOGIN is not set, so the scraper will not exist)" >&2
fi

version_args=()
[[ -z "${PKG_VERSION:-}" ]] || version_args=("-DRETROSTATION_VERSION=${PKG_VERSION}")

cmake -S "${SRC}" -B "${BUILD}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DBATOCERA=OFF -DCEC=OFF \
    -DGL=ON -DGLES=OFF -DGLES2=OFF -DGLES3=OFF \
    -DUSE_SYSTEM_PUGIXML=ON \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    "${ss_args[@]}" "${version_args[@]}"
cmake --build "${BUILD}" -j"$(nproc)"

[[ -x "${SRC}/emulationstation" ]] || { echo "build.sh: no emulationstation binary produced" >&2; exit 1; }
echo "build.sh: built ${SRC}/emulationstation"
