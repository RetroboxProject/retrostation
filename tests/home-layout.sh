#!/usr/bin/env bash
# The tiles of Home are saved, read and placed as they have to (es-app/src/views/HomeLayout.cpp).
#
#   tests/home-layout.sh
set -euo pipefail

cd "$(dirname "$0")/.."

out="$(mktemp -d)"
trap 'rm -rf "${out}"' EXIT

"${CXX:-g++}" -std=c++17 -o "${out}/home_layout" -I es-app/src -I es-core/src \
    tests/home_layout.cpp tests/file_system.cpp es-app/src/views/HomeLayout.cpp

RS_TEST_HOME="${out}" "${out}/home_layout"
