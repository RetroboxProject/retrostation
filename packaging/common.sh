#!/usr/bin/env bash
# shellcheck disable=SC2034  # variables are consumed by the scripts that source this file
# Shared settings of the packaging scripts. Meant to be sourced.

PKG_NAME="retrostation"
# Same place as retrobox-emulationstation: retrobox-core finds the frontend in
# <install dir>/frontend, and this package replaces that one.
INSTALL_ROOT="${INSTALL_ROOT:-/opt/retrobox/frontend}"
BIN_LINKS=(/usr/bin/retrostation /usr/bin/retrobox-emulationstation)
COMPONENT_LINK=/usr/share/retrobox/components/emulationstation
REPLACES_PKG="retrobox-emulationstation"
# The first retrobox-core that reads the options of the games in games.ini
CORE_MIN="0.12.0.20261227121800"
HOMEPAGE="https://github.com/RetroboxProject/retrostation"

# Absolute path of the repository root.
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." >/dev/null 2>&1 && pwd -P)"

# pkg_version: the version of the package. The workflow sets PKG_VERSION (digits
# and dots, see .github/scripts/continuous-version.sh); without it, a
# continuous-style one is made from the tags of this checkout.
pkg_version() {
    local version
    if [[ -n "${PKG_VERSION:-}" ]]; then
        version="${PKG_VERSION}"
    else
        version="$("${REPO_ROOT}/.github/scripts/continuous-version.sh" "${REPO_ROOT}")"
    fi
    [[ "${version}" =~ ^[0-9]+(\.[0-9]+)*$ ]] || { echo "common.sh: bad version '${version}'" >&2; return 1; }
    printf '%s\n' "${version}"
}
