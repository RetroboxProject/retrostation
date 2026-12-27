#!/usr/bin/env bash
# Install what the APKs are built with: the SDK of Android (in ANDROID_HOME) and Gradle, in the versions that the project
# asks for.
#
#   packaging/install-android-deps.sh        (as root, inside a build container)
#
# As the servers of Google fail now and then, the SDK is tried three times.
set -euo pipefail

CMDLINE_TOOLS="https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip"

export DEBIAN_FRONTEND=noninteractive
apt-get update
# (this Java starts Gradle and the SDK; the build has its own, which Gradle downloads: gradle-daemon-jvm.properties)
apt-get install -y --no-install-recommends ca-certificates curl git openjdk-17-jdk-headless unzip

work="$(mktemp -d)"
trap 'rm -rf "${work}"' EXIT

# The wrapper (gradlew, its jar) is not in the repository, but its properties are
gradle="$(sed -n 's/^distributionUrl=//p' android/gradle/wrapper/gradle-wrapper.properties | tr -d '\\')"
curl -fsSL --retry 3 -o "${work}/gradle.zip" "${gradle}"
unzip -q "${work}/gradle.zip" -d /opt
ln -s /opt/gradle-*/bin/gradle /usr/local/bin/gradle

curl -fsSL --retry 3 -o "${work}/tools.zip" "${CMDLINE_TOOLS}"
unzip -q "${work}/tools.zip" -d "${work}"
mkdir -p "${ANDROID_HOME}/cmdline-tools"
mv "${work}/cmdline-tools" "${ANDROID_HOME}/cmdline-tools/latest"

gradle_file=android/app/build.gradle.kts
packages=(
    "ndk;$(sed -nE 's/^ *ndkVersion = "(.+)"/\1/p' "${gradle_file}")"
    "cmake;$(sed -nE 's/^ *version = "(.+)"/\1/p' "${gradle_file}")"
    "platforms;android-$(sed -nE 's/^ *compileSdk = ([0-9]+)/\1/p' "${gradle_file}")"
)
for package in "${packages[@]}"; do
    [[ "${package}" =~ ^[a-z]+\;(android-)?[0-9][0-9.]*$ ]] || { echo "No version in ${gradle_file}: ${package}" >&2; exit 1; }
done

# The licenses are accepted so that Gradle can fetch the rest
sdkmanager="${ANDROID_HOME}/cmdline-tools/latest/bin/sdkmanager"
"${sdkmanager}" --licenses < <(yes) > /dev/null

echo "Installing ${packages[*]}"
for attempt in 1 2 3; do
    if "${sdkmanager}" --install "${packages[@]}" > /dev/null; then exit 0; fi
    ((attempt == 3)) || sleep $((attempt * 15))
done
exit 1
