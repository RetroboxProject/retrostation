#!/usr/bin/env bash
# Installs Android Studio on Debian from Google's tarball: /opt/android-studio, a menu entry and
# the packages it needs. Run it as your normal user (it asks for sudo when it needs it):
#
#   bash install-android-studio.sh
#
# To install another version, give its URL and checksum (from https://developer.android.com/studio):
#
#   AS_URL=https://edgedl.me.gvt1.com/android/studio/ide-zips/<ver>/android-studio-<name>-linux.tar.gz \
#   AS_SHA256=<sha256> bash install-android-studio.sh

set -euo pipefail

# Android Studio Rabbit 3 | 2026.2.3 Patch 1 (the one the download page showed on 2026-12-19)
AS_URL="${AS_URL:-https://edgedl.me.gvt1.com/android/studio/ide-zips/2026.2.3.7/android-studio-rabbit3-patch1-linux.tar.gz}"
AS_SHA256="${AS_SHA256:-f2f7667e61226e0550d41f3382cd3da68774464b99146d5daa2e744bfda9cad9}"
AS_DIR="${AS_DIR:-/opt/android-studio}"
DOWNLOAD_DIR="${DOWNLOAD_DIR:-${HOME}/Descargas}"

# No "exit" in here: with set -e the failing return stops the script, and a shell that
# sourced it by mistake is not closed.
die() {
    echo "error: $*" >&2
    return 1
}

[ "$(id -u)" -ne 0 ] || die "run it as your normal user, not as root"
[ "$(uname -m)" = "x86_64" ] || die "Google only ships Android Studio for x86_64 Linux"

# The sound library changed its name in Debian 13 (64-bit time_t transition)
ASOUND="libasound2t64"
apt-cache show "${ASOUND}" >/dev/null 2>&1 || ASOUND="libasound2"

echo "==> Packages (the IDE bundles its own JDK)"
sudo apt-get update
# git: the RetroStation project clones SDL2 with it. The rest: IDE window and Android emulator.
sudo apt-get install -y --no-install-recommends \
    ca-certificates curl git unzip \
    libc6 libncurses6 libstdc++6 zlib1g libbz2-1.0 "${ASOUND}" \
    libpulse0 libgl1 libnss3 libgbm1 libxkbcommon0 libxkbfile1 \
    libxcomposite1 libxcursor1 libxi6 libxrandr2 libxss1 libxtst6

mkdir -p "${DOWNLOAD_DIR}"
TARBALL="${DOWNLOAD_DIR}/$(basename "${AS_URL}")"

echo "==> Download (about 1.6 GB)"
if [ -f "${TARBALL}" ] && echo "${AS_SHA256}  ${TARBALL}" | sha256sum -c --status -; then
    echo "    ${TARBALL} is already here and its checksum is right"
else
    curl -fL --retry 3 -o "${TARBALL}" "${AS_URL}"
fi

echo "==> Checksum"
echo "${AS_SHA256}  ${TARBALL}" | sha256sum -c -

echo "==> Install in ${AS_DIR}"
if [ -d "${AS_DIR}" ]; then
    BACKUP="${AS_DIR}.old-$(date +%Y%m%d%H%M%S)"
    echo "    ${AS_DIR} exists, moving it to ${BACKUP}"
    sudo mv "${AS_DIR}" "${BACKUP}"
fi

# Extracted next to the destination (same filesystem, so the final move is instant)
STAGING="$(sudo mktemp -d "$(dirname "${AS_DIR}")/.android-studio-extract.XXXXXX")"
sudo tar -xzf "${TARBALL}" -C "${STAGING}"
TOP="$(find "${STAGING}" -mindepth 1 -maxdepth 1 -type d | head -n 1)"
[ -n "${TOP}" ] || die "the tarball has no folder inside"
sudo mv "${TOP}" "${AS_DIR}"
sudo rmdir "${STAGING}"
[ -x "${AS_DIR}/bin/studio.sh" ] || die "${AS_DIR}/bin/studio.sh not found after extracting"

echo "==> Command and menu entry"
sudo ln -sf "${AS_DIR}/bin/studio.sh" /usr/local/bin/android-studio

sudo tee /usr/share/applications/android-studio.desktop >/dev/null <<EOF
[Desktop Entry]
Type=Application
Name=Android Studio
Comment=Android IDE
Exec=${AS_DIR}/bin/studio.sh %f
Icon=${AS_DIR}/bin/studio.svg
Terminal=false
Categories=Development;IDE;
StartupWMClass=jetbrains-studio
EOF

echo "==> Emulator access to KVM"
if [ -e /dev/kvm ]; then
    sudo usermod -aG kvm "${USER}"
    echo "    ${USER} added to the kvm group (log out and in for it to apply)"
else
    echo "    /dev/kvm not found: enable virtualization (SVM) in the BIOS if you want the emulator"
fi

cat <<EOF

Done. Start it with: android-studio
First run: choose "Standard" in the setup wizard. It downloads the SDK into ~/Android/Sdk.
The RetroStation project also needs (Studio offers them on the first sync):
  SDK Platform 35, NDK (Side by side), CMake 3.22.1
EOF
