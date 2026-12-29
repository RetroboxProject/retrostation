#!/usr/bin/env bash
# The files of the consoles and of the emulators (config/systems.xml, config/emulators.xml and the drop-ins
# of their .d folders) are read as the frontend reads them, and the files that ship with the app have
# nothing wrong: no console without an emulator that can be started, no emulator that names something that
# is not there.
#
#   tests/systems-config.sh
set -euo pipefail

cd "$(dirname "$0")/.."

out="$(mktemp -d)"
trap 'rm -rf "${out}"' EXIT

# pugixml: the one of the repository (external/pugixml, a submodule) when it was cloned, and the one of the
# machine otherwise (the APK and the AppImage are built against it: it is the same library, and the CI checks
# out the repository without the submodules)
pugixml=()
if [[ -f external/pugixml/src/pugixml.cpp ]]; then
    pugixml=(-I external/pugixml/src external/pugixml/src/pugixml.cpp)
elif pkg-config --exists pugixml; then
    read -r -a pugixml <<< "$(pkg-config --cflags --libs pugixml)"
else
    pugixml=(-lpugixml)
fi

"${CXX:-g++}" -std=c++17 -Wall -o "${out}/systems_config" \
    tests/systems_config.cpp es-app/src/systems/SystemsConfig.cpp "${pugixml[@]}"

"${out}/systems_config" config

# What the app does with those files: the drop-ins are read over the ones of stock, an entry with
# <deleted> it is taken out, and what the screen of the consoles and of the emulators writes is read back.
# The files of stock are compiled in by CMake (the same step than es-app/CMakeLists.txt does), so that is
# done here first.
if command -v cmake > /dev/null 2>&1; then
    mkdir -p "${out}/stock"
    cat > "${out}/stock/CMakeLists.txt" <<CMAKE
cmake_minimum_required(VERSION 3.10)
project(stock CXX)
file(READ "${PWD}/config/systems.xml" RS_STOCK_SYSTEMS)
file(READ "${PWD}/config/emulators.xml" RS_STOCK_EMULATORS)
configure_file("${PWD}/es-app/src/systems/StockConfig.h.in"
    "\${CMAKE_CURRENT_BINARY_DIR}/StockConfig.h" @ONLY)
CMAKE

    cmake -S "${out}/stock" -B "${out}/stock/build" > /dev/null \
        || { echo "the consoles of stock cannot be compiled in (cmake)" >&2; exit 1; }

    "${CXX:-g++}" -std=c++17 -o "${out}/systems_config_files" \
        -I "${out}/stock/build" -I es-app/src -I es-core/src \
        tests/systems_config_files.cpp es-app/src/systems/SystemsConfigFiles.cpp \
        es-app/src/systems/SystemsConfig.cpp "${pugixml[@]}"

    RS_TEST_HOME="${out}/home" "${out}/systems_config_files"
else
    echo "(cmake is not here: the test of the files of stock is skipped)" >&2
fi
