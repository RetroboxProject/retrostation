#!/usr/bin/env bash
# Clones SDL2 into android/third_party/SDL2 (once). The Gradle build runs this by itself
# when the folder is missing; run it by hand to pin another tag.
#
#   SDL_TAG=release-2.32.10 bash android/scripts/fetch-sdl.sh

set -euo pipefail

SDL_TAG="${SDL_TAG:-release-2.32.10}"
SDL_REPO="${SDL_REPO:-https://github.com/libsdl-org/SDL.git}"

ANDROID_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TARGET="${ANDROID_DIR}/third_party/SDL2"

if [ -f "${TARGET}/CMakeLists.txt" ]; then
    echo "SDL2 already present in ${TARGET}"
else
    mkdir -p "${ANDROID_DIR}/third_party"
    git clone --depth 1 --branch "${SDL_TAG}" "${SDL_REPO}" "${TARGET}"
fi

# The activity classes are compiled from the clone (see app/build.gradle.kts)
test -f "${TARGET}/android-project/app/src/main/java/org/libsdl/app/SDLActivity.java"
