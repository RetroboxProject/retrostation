#!/usr/bin/env bash
# Builds Retrostation in a container of Debian 12, with Docker, and leaves it in dist/.
#
#   ./build.sh [amd64|arm64]                       the AppImage (default: for this machine)
#   ./build.sh android [arm64-v8a|armeabi-v7a]     the APK (default: arm64-v8a)
#
# The variables of packaging/build.sh and packaging/build-apk.sh work here too: PKG_VERSION, VERSION_CODE,
# SCREENSCRAPER_DEV_LOGIN, RS_KEYSTORE... The logins and passwords go in as a secret of Docker, which is not kept in
# the image.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
# shellcheck source=packaging/common.sh
. packaging/common.sh

target="${1:-$(docker version --format '{{.Server.Arch}}')}"
case "${target}" in
    amd64 | arm64)
        options=(--platform "linux/${target}" --build-arg "GITHUB_SHA=$(git rev-parse HEAD)") ;;
    android)
        git submodule update --init
        # (the tools of Android are only for amd64)
        options=(--platform linux/amd64 --file android/Dockerfile --build-arg "ABI=${2:-arm64-v8a}" --build-arg VERSION_CODE) ;;
    *) sed -n '4,5s/^# *//p' "$0" >&2; exit 1 ;;
esac

SECRETS="$(for name in SCREENSCRAPER_DEV_LOGIN SCREENSCRAPER_SOFTNAME RS_KEYSTORE_PASSWORD RS_KEY_ALIAS RS_KEY_PASSWORD; do
    [[ -z "${!name:-}" ]] || printf 'export %s=%q\n' "${name}" "${!name}"
done)"
if [[ -n "${RS_KEYSTORE:-}" ]]; then
    SECRETS+=$'\nexport RS_KEYSTORE=/run/secrets/keystore'
    options+=(--secret "id=keystore,src=${RS_KEYSTORE}")
fi
export SECRETS

version="$(pkg_version)"
docker buildx build "${options[@]}" --build-arg "PKG_VERSION=${version}" --secret id=env,env=SECRETS --output dist .
echo "build.sh: version ${version} in dist/"
