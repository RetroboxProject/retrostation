#!/usr/bin/env bash
# The files of the consoles and of the emulators (config/systems.yml, config/emulators.yml and their .d
# folders) are read as the frontend reads them, and the files that ship with the app have nothing wrong:
# no console without an emulator that can be started, no emulator that names something that is not there.
#
#   tests/systems-config.sh
set -euo pipefail

cd "$(dirname "$0")/.."

out="$(mktemp -d)"
trap 'rm -rf "${out}"' EXIT

"${CXX:-g++}" -std=c++17 -o "${out}/systems_config" \
    tests/systems_config.cpp es-app/src/systems/Yaml.cpp es-app/src/systems/SystemsConfig.cpp

"${out}/systems_config" config
