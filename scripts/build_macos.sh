#!/bin/bash
# Configure, build and test Thermion (thermion-dsp).
#   ./scripts/build_macos.sh              build into ./build and run the tests
#   ./scripts/build_macos.sh --install    also copy the plug-ins to ~/Library/Audio/Plug-Ins
#   ./scripts/build_macos.sh --tests-only DSP tests only, no JUCE download
#   JOBS=4 ./scripts/build_macos.sh       limit the number of compiler processes
set -euo pipefail
cd "$(dirname "$0")/.."

install=OFF
plugin=ON

for argument in "$@"; do
    case "$argument" in
        --install)    install=ON ;;
        --tests-only) plugin=OFF ;;
        *) echo "Unknown option: $argument" >&2; exit 2 ;;
    esac
done

if ! command -v cmake >/dev/null; then
    echo "cmake (3.22 or newer) was not found. Install it with: brew install cmake" >&2
    exit 1
fi

jobs="${JOBS:-$(sysctl -n hw.ncpu)}"

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTHERMION_BUILD_PLUGIN="$plugin" -DTHERMION_INSTALL_PLUGIN="$install"
cmake --build build --config Release --parallel "$jobs"

# JUCE adds files to the bundles after signing them, which invalidates the signature. Seal the
# finished bundles again (ad-hoc: valid on this machine only, not for distribution).
sign_bundle() {
    codesign --force --deep --sign - "$1"
    codesign --verify --deep --strict "$1"
}

if [ "$plugin" = ON ]; then
    artefacts=build/Thermion_artefacts/Release
    sign_bundle "$artefacts/VST3/Thermion.vst3"
    sign_bundle "$artefacts/AU/Thermion.component"
    sign_bundle "$artefacts/Standalone/Thermion.app"
fi

if [ "$plugin" = ON ] && [ "$install" = ON ]; then
    sign_bundle "$HOME/Library/Audio/Plug-Ins/VST3/Thermion.vst3"
    sign_bundle "$HOME/Library/Audio/Plug-Ins/Components/Thermion.component"
fi

ctest --test-dir build --build-config Release --output-on-failure
