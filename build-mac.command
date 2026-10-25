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

# 3. Build (the first time downloads JUCE and Syphon and takes several minutes).
# The full output goes to build.log. Warnings are normal and can be ignored.
set -o pipefail
: > build.log

build_lumen()   # $1 = ON or OFF: include Syphon video output
{
    cmake -B build -DCMAKE_BUILD_TYPE=Release -DLUMEN_SYPHON="$1" 2>&1 | tee -a build.log \
        && cmake --build build --config Release -j "$(sysctl -n hw.ncpu)" 2>&1 | tee -a build.log
}

show_errors()   # $1 = log file
{
    grep -E "error:|Error [0-9]|ld: |undefined symbol|CMake Error" "$1" | grep -v "^make" | head -20
}

syphon_note=""

if ! build_lumen ON; then
    # Syphon is the part most likely to trip up on a new macOS or Xcode version, so try
    # once more without it: everything else still gets built.
    cp build.log build-syphon.log
    echo
    echo "== Build failed; trying again without Syphon video output =="
    echo
    : > build.log

    if ! build_lumen OFF; then
        echo
        echo "== Build failed =="
        echo "These are the errors (the full output is in build.log in the Lumen folder):"
        echo
        show_errors build.log
        exit 1
    fi

    syphon_note="yes"
fi

echo
echo "== Done =="
echo "Plug-ins installed to ~/Library/Audio/Plug-Ins (VST3 and Components)."

if [ -n "$syphon_note" ]; then
    echo
    echo "Note: Lumen was built WITHOUT Syphon video output, because that part failed."
    echo "Everything else works. Please send these errors so it can be fixed"
    echo "(the full output is in build-syphon.log in the Lumen folder):"
    echo
    show_errors build-syphon.log
    echo
fi

echo "Opening the standalone app..."
open build/Lumen_artefacts/Release/Standalone/Lumen.app
