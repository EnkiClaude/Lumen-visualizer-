#!/bin/bash
# Double-click this file in Finder (or run it in Terminal) to build Lumen on macOS.
set -e
cd "$(dirname "$0")"

echo "== Lumen build =="

# 1. Apple's compiler tools
if ! xcode-select -p >/dev/null 2>&1; then
    echo "Installing Apple's Command Line Tools. A window will pop up: click Install,"
    echo "wait for it to finish, then run this script again."
    xcode-select --install
    exit 0
fi

# 2. CMake (the build tool)
if ! command -v cmake >/dev/null 2>&1; then
    export PATH="$HOME/Library/Python/$(python3 -c 'import sys; print(f"{sys.version_info[0]}.{sys.version_info[1]}")')/bin:$PATH"
fi
if ! command -v cmake >/dev/null 2>&1; then
    echo "Installing CMake..."
    python3 -m pip install --user --quiet cmake
    export PATH="$HOME/Library/Python/$(python3 -c 'import sys; print(f"{sys.version_info[0]}.{sys.version_info[1]}")')/bin:$PATH"
fi

# 3. Build (the first time downloads JUCE and takes several minutes)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j "$(sysctl -n hw.ncpu)"

echo
echo "== Done =="
echo "Plug-ins installed to ~/Library/Audio/Plug-Ins (VST3 and Components)."
echo "Opening the standalone app..."
open build/Lumen_artefacts/Release/Standalone/Lumen.app
