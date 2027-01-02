#!/usr/bin/env bash
# The consoles and the emulators of Android are read as the frontend reads them, and nothing is wrong with the ones of
# resources/catalog.xml: no console without an emulator that can be started. It needs yaml-cpp (libyaml-cpp-dev).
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

includes=(-I es-app/src -I es-core/src)
"${CXX:-g++}" -std=c++17 -Wall -o "${out}/systems_config" "${includes[@]}" \
    tests/systems_config.cpp es-app/src/systems/SystemsConfig.cpp \
    es-app/src/systems/Definitions.cpp tests/file_system.cpp "${pugixml[@]}" -lyaml-cpp
"${out}/systems_config" resources/catalog.xml

"${CXX:-g++}" -std=c++17 -o "${out}/systems_config_files" "${includes[@]}" \
    tests/systems_config_files.cpp tests/file_system.cpp es-app/src/systems/SystemsConfigFiles.cpp \
    es-app/src/systems/SystemsConfig.cpp es-app/src/systems/Definitions.cpp "${pugixml[@]}" -lyaml-cpp
RS_TEST_HOME="${out}/home" "${out}/systems_config_files" resources/catalog.xml
