#!/usr/bin/env bash
# The APK is what was asked for: a release build, signed, with the libraries of its ABI alone.
#
#   tests/smoke-apk.sh FILE ABI
#
# EXPECT_SCREENSCRAPER=1 requires the ScreenScraper scraper in it, as in smoke-appimage.sh. It needs the build tools of the SDK
# (ANDROID_HOME).
set -euo pipefail

apk="${1:?usage: smoke-apk.sh FILE ABI}"
abi="${2:?usage: smoke-apk.sh FILE ABI}"
[[ -f "${apk}" ]] || { echo "smoke-apk.sh: no such file: ${apk}" >&2; exit 1; }

tools="$(find "${ANDROID_HOME}/build-tools" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -n 1)"
"${tools}/apksigner" verify --print-certs "${apk}"

badging="$("${tools}/aapt2" dump badging "${apk}")"
grep -m1 '^package:' <<<"${badging}"
if grep -q 'application-debuggable' <<<"${badging}"; then
    echo "The APK is debuggable: it is not a release build" >&2
    exit 1
fi

listing="$(unzip -Z1 "${apk}")"
grep -qx "lib/${abi}/libmain.so" <<<"${listing}" || { echo "lib/${abi}/libmain.so is not in the APK" >&2; exit 1; }
grep -qx "lib/${abi}/libSDL2.so" <<<"${listing}" || { echo "lib/${abi}/libSDL2.so is not in the APK" >&2; exit 1; }
others="$(grep '^lib/' <<<"${listing}" | grep -v "^lib/${abi}/" || true)"
[[ -z "${others}" ]] || { echo "Libraries of another ABI are in the APK:" >&2; echo "${others}" >&2; exit 1; }

# The consoles and the emulators travel inside libmain.so: they are compiled in from config/ (see
# es-app/CMakeLists.txt), not copied to assets/. They are what the app writes in the folder of its
# configuration when they are not there, so without them a deleted file would never come back
in_library() { unzip -p "${apk}" "lib/${abi}/libmain.so" | grep -aq "$1"; }
in_library "Super Nintendo Entertainment System" \
    || { echo "lib/${abi}/libmain.so has no consoles of stock (config/systems.yml)" >&2; exit 1; }
in_library "com.retroarch.browser.retroactivity" \
    || { echo "lib/${abi}/libmain.so has no emulators of stock (config/emulators.yml)" >&2; exit 1; }
if grep -qx "assets/resources/config/systems.yml" <<<"${listing}"; then
    echo "assets/resources/config/ is not used any more: the consoles are compiled into libmain.so" >&2
    exit 1
fi

# ScreenScraper: the scraper only exists in libmain.so when the login was compiled in (the
# repository secret SCREENSCRAPER_DEV_LOGIN): the same proof that tests/smoke-appimage.sh asks for
if [[ "${EXPECT_SCREENSCRAPER:-0}" == 1 ]]; then
    unzip -p "${apk}" "lib/${abi}/libmain.so" | grep -ac 'jeuInfos.php' > /dev/null \
        || { echo "The ScreenScraper login was configured but libmain.so has no ScreenScraper support" >&2; exit 1; }
    echo "ScreenScraper support in lib/${abi}/libmain.so: yes"
fi

echo "smoke-apk.sh: OK ($(basename "${apk}"))"
