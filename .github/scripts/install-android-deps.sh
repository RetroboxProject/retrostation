#!/usr/bin/env bash
# Installs what the APKs are built with, in the versions that android/app/build.gradle.kts asks for. The runner has the rest
# of the SDK; the licenses are accepted so that Gradle can fetch what it wants. As the servers of Google fail now and
# then, it is tried three times.
set -euo pipefail

gradle_file=android/app/build.gradle.kts
packages=(
    "ndk;$(sed -nE 's/^ *ndkVersion = "(.+)"/\1/p' "${gradle_file}")"
    "cmake;$(sed -nE 's/^ *version = "(.+)"/\1/p' "${gradle_file}")"
    "platforms;android-$(sed -nE 's/^ *compileSdk = ([0-9]+)/\1/p' "${gradle_file}")"
)
for package in "${packages[@]}"; do
    [[ "${package}" =~ ^[a-z]+\;(android-)?[0-9][0-9.]*$ ]] || { echo "No version in ${gradle_file}: ${package}" >&2; exit 1; }
done

sdkmanager="${ANDROID_HOME}/cmdline-tools/latest/bin/sdkmanager"
"${sdkmanager}" --licenses < <(yes) > /dev/null

echo "Installing ${packages[*]}"
for attempt in 1 2 3; do
    if "${sdkmanager}" --install "${packages[@]}" > /dev/null; then exit 0; fi
    ((attempt == 3)) || sleep $((attempt * 15))
done
exit 1
