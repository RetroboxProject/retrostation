#!/usr/bin/env bash
# Install the built package in a CLEAN container and check it.
#
#   tests/smoke.sh PACKAGE_FILE
#
# retrobox-core is not in the distro repositories, so a stub package with that
# name satisfies the dependency; everything else (library packages,
# vlc-plugin-base, ...) must resolve from the distro's real repositories, which
# is what this test is for.
#
# EXPECT_SCREENSCRAPER=1 (set by the workflow when the login secret exists)
# makes a binary without ScreenScraper support a failure.
set -euo pipefail

PKG="$(realpath "${1:?usage: smoke.sh PACKAGE_FILE}")"
STUB_DIR="$(mktemp -d)"
trap 'rm -rf "${STUB_DIR}"' EXIT

fail() { echo "smoke.sh: FAIL: $*" >&2; exit 1; }

case "${PKG}" in
    *.deb)
        host="$(dpkg --print-architecture)"
        [[ "${PKG}" == *_"${host}".deb ]] || fail "the file name does not end in _${host}.deb"
        [[ "$(dpkg-deb -f "${PKG}" Architecture)" == "${host}" ]] || fail "Architecture is not ${host}"
        export DEBIAN_FRONTEND=noninteractive
        mkdir -p "${STUB_DIR}/stub/DEBIAN"
        printf 'Package: retrobox-core\nVersion: 99\nArchitecture: all\nMaintainer: stub\nDescription: stub\n' \
            > "${STUB_DIR}/stub/DEBIAN/control"
        dpkg-deb --build "${STUB_DIR}/stub" "${STUB_DIR}/retrobox-core.deb" >/dev/null
        apt-get update
        apt-get install -y "${STUB_DIR}/retrobox-core.deb" "${PKG}"
        # Listed from the package file: container images exclude /usr/share/doc on install.
        FILES="$(dpkg-deb -c "${PKG}" | awk '{print $6}' | sed 's|^\./|/|; s|/$||')"
        ;;
    *.rpm)
        host="$(uname -m)"
        [[ "${PKG}" == *."${host}".rpm ]] || fail "the file name does not end in .${host}.rpm"
        [[ "$(rpm -qp --qf '%{ARCH}' "${PKG}")" == "${host}" ]] || fail "the rpm architecture is not ${host}"
        # libvlc is not in the Fedora repositories: RPM Fusion (free).
        dnf install -y rpm-build \
            "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
        cat > "${STUB_DIR}/stub.spec" <<'SPEC'
Name: retrobox-core
Version: 99
Release: 1
Summary: stub
License: MIT
BuildArch: noarch
%description
stub
%files
SPEC
        rpmbuild -bb "${STUB_DIR}/stub.spec" --define "_topdir ${STUB_DIR}/rpmbuild" >/dev/null
        dnf install -y "${STUB_DIR}"/rpmbuild/RPMS/noarch/retrobox-core-*.rpm "${PKG}"
        FILES="$(rpm -qpl "${PKG}")"
        ;;
    *) fail "unsupported package type: ${PKG}" ;;
esac

BIN=/opt/retrobox/frontend/emulationstation

[[ -x "${BIN}" ]] || fail "${BIN} missing or not executable"
for link in /usr/bin/retrostation /usr/bin/retrobox-emulationstation; do
    [[ -L "${link}" ]] || fail "${link} is not a symlink"
    [[ "$(readlink "${link}")" == "${BIN}" ]] || fail "${link} does not point to ${BIN}"
done
[[ -n "$(ls -A /opt/retrobox/frontend/resources 2>/dev/null)" ]] || fail "resources/ is empty"
# Where retrobox-core looks for its components
grep -qx "version = [0-9.]*" /usr/share/retrobox/components/emulationstation/component.ini \
    || fail "it is not a component of retrobox-core"
# The translations are read as they are (es-core/src/LocaleES.cpp): the texts, and the names of the days and months.
for f in lang/es/LC_MESSAGES/emulationstation2.po calendar.tsv; do
    [[ -s "/opt/retrobox/frontend/locale/${f}" ]] || fail "locale/${f} is missing"
done

# Licence notices must travel with the binary (checked in the package itself).
DOC=/usr/share/doc/retrostation
for f in copyright BUILDINFO licenses/batocera-emulationstation.LICENSE.md \
         licenses/nanosvg.NOTICE; do
    grep -qxF "${DOC}/${f}" <<<"${FILES}" || fail "${DOC}/${f} is not in the package"
done

# Nothing may be exposed to the desktop menu.
if grep -qE '\.desktop$|/usr/share/icons/' <<<"${FILES}"; then
    fail "the package must not ship a .desktop entry or icons"
fi

# Every shared library must resolve in a clean system.
if ldd "${BIN}" | grep -q 'not found'; then
    ldd "${BIN}" | grep 'not found' >&2
    fail "unresolved shared libraries"
fi

# It must start through $PATH (this exercises the /proc/self/exe lookup of the
# resources: with a bare argv[0] it would look in the wrong place).
( cd / && retrostation --help ) >/dev/null || fail "--help failed"

# ScreenScraper: its scraper is only in the binary when the developer login was
# compiled in.
if grep -aq 'jeuInfos.php' "${BIN}"; then ss=yes; else ss=no; fi
echo "smoke.sh: ScreenScraper support in the binary: ${ss}"
if [[ "${EXPECT_SCREENSCRAPER:-0}" == 1 && "${ss}" != yes ]]; then
    fail "the ScreenScraper login was configured but the binary has no ScreenScraper support"
fi

echo "smoke.sh: OK (${PKG##*/})"
