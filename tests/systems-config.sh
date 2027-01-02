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

# pugixml, the XML library that reads those files: the one of the repository (external/pugixml, a submodule)
# if it was cloned; else the one of the machine (it is what the app of the AppImage and of the APKs is built
# with); and if it is nowhere, it is brought here, because the CI checks out the repository without the
# submodules and the machines where the tests run have no pugixml (the container of the build has it)
source_dir=
pugixml=()
if [[ -f external/pugixml/src/pugixml.cpp ]]; then
    source_dir=external/pugixml/src
elif command -v pkg-config > /dev/null 2>&1 && pkg-config --exists pugixml 2> /dev/null; then
    read -r -a pugixml <<< "$(pkg-config --cflags --libs pugixml)"
elif echo '#include <pugixml.hpp>' | "${CXX:-g++}" -x c++ -E - > /dev/null 2>&1; then
    pugixml=(-lpugixml)
else
    echo "pugixml is not installed here: bringing the one of the repository" >&2
    git submodule update --init --depth 1 external/pugixml > /dev/null 2>&1 || true
    if [[ -f external/pugixml/src/pugixml.cpp ]]; then
        source_dir=external/pugixml/src
    else
        git clone --quiet --depth 1 https://github.com/zeux/pugixml.git "${out}/pugixml" \
            || { echo "pugixml cannot be brought (no network, and this machine has none)" >&2; exit 1; }
        source_dir="${out}/pugixml/src"
    fi
fi
if [[ -n "${source_dir}" ]]; then
    pugixml=(-I "${source_dir}" "${source_dir}/pugixml.cpp")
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
file(READ "${PWD}/resources/systems_db.xml" RS_STOCK_BASE)
file(READ "${PWD}/config/systems.xml" RS_STOCK_SYSTEMS)
file(READ "${PWD}/config/emulators.xml" RS_STOCK_EMULATORS)
configure_file("${PWD}/es-app/src/systems/StockConfig.h.in"
    "\${CMAKE_CURRENT_BINARY_DIR}/StockConfig.h" @ONLY)
CMAKE

    cmake -S "${out}/stock" -B "${out}/stock/build" > /dev/null \
        || { echo "the consoles of stock cannot be compiled in (cmake)" >&2; exit 1; }

    "${CXX:-g++}" -std=c++17 -o "${out}/systems_config_files" \
        -I "${out}/stock/build" -I es-app/src -I es-core/src \
        tests/systems_config_files.cpp tests/file_system.cpp es-app/src/systems/SystemsConfigFiles.cpp \
        es-app/src/systems/SystemsConfig.cpp "${pugixml[@]}"

    RS_TEST_HOME="${out}/home" "${out}/systems_config_files"
else
    echo "(cmake is not here: the test of the files of stock is skipped)" >&2
fi
