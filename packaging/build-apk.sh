#!/usr/bin/env bash
# Builds the APK of one ABI, a release one, with the Gradle that is installed.
#
#   packaging/build-apk.sh ABI [OUTDIR]        ABI: arm64-v8a or armeabi-v7a; OUTDIR: dist
#
# PKG_VERSION              the version (required)
# VERSION_CODE             the number that Android compares to install it over another (default: the time, in seconds)
# RS_KEYSTORE...           what it is signed with (see docs/ci.md); without them it is not signed
# SCREENSCRAPER_DEV_LOGIN  as in build.sh: it is compiled into libmain.so
#
# Maven Central answers "429 Too Many Requests" now and then to the shared addresses of the runners. That (and the other
# failures of the network) is tried again, up to three times; any other failure ends it.
set -euo pipefail

abi="${1:?usage: build-apk.sh ABI [OUTDIR]}"
outdir="${2:-dist}"
case "${abi}" in
    arm64-v8a) name=arm64 ;;
    armeabi-v7a) name=armhf ;;
    *) echo "build-apk.sh: unknown ABI: ${abi}" >&2; exit 1 ;;
esac

log="$(mktemp)"
trap 'rm -f "${log}"' EXIT
for attempt in 1 2 3; do
    if gradle --console=plain -p android :app:assembleRelease -Prs.abis="${abi}" \
        -Prs.versionName="${PKG_VERSION:?}" -Prs.versionCode="${VERSION_CODE:-$(date -u +%s)}" 2>&1 | tee "${log}"; then
        break
    fi
    if ((attempt == 3)) || ! grep -qE 'status code (429|5[0-9][0-9])|Could not (GET|HEAD|resolve)|Read timed out|Connection (reset|timed out)|Premature end of' "${log}"; then
        exit 1
    fi
    echo "::warning title=Gradle::The build failed on the network (attempt ${attempt} of 3): trying again in $((attempt * 30)) s"
    sleep $((attempt * 30))
done

outputs=android/app/build/outputs/apk/release
apk="${outputs}/app-release.apk"
[[ -f "${apk}" ]] || apk="${outputs}/app-release-unsigned.apk"
[[ -f "${apk}" ]] || { echo "build-apk.sh: no release APK was made" >&2; ls -R "${outputs}" >&2 || true; exit 1; }
mkdir -p "${outdir}"
cp -v "${apk}" "${outdir}/retrostation_${PKG_VERSION}_android_${name}.apk"
