#!/bin/bash
# Builds Vocal2MIDI.vst3 on this Mac and installs it for Ableton Live.
# Run from Terminal:   bash build.sh
set -euo pipefail
cd "$(dirname "$0")"

echo "== 1/4  Checking Apple's command line tools (compiler)"
if ! xcode-select -p >/dev/null 2>&1; then
    echo "They are not installed yet. A macOS window will open: click Install."
    xcode-select --install || true
    echo "When that install has finished, run:  bash build.sh  again."
    exit 1
fi

echo "== 2/4  Checking CMake"
if ! command -v cmake >/dev/null 2>&1; then
    if command -v brew >/dev/null 2>&1; then
        brew install cmake
    else
        python3 -m pip install --user --quiet cmake
        export PATH="$(python3 -m site --user-base)/bin:$PATH"
    fi
fi
cmake --version | head -1

echo "== 3/4  Getting JUCE 8 (first run only, about 100 MB)"
if [ ! -d ext/JUCE ]; then
    git clone --depth 1 --branch 8.0.12 https://github.com/juce-framework/JUCE.git ext/JUCE
fi

echo "== 4/4  Building (first build takes a few minutes)"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$(uname -m)"
cmake --build build --config Release --target Vocal2MIDI_VST3 -j "$(sysctl -n hw.ncpu)"

built="build/Vocal2MIDI_artefacts/Release/VST3/Vocal2MIDI.vst3"
codesign --force --deep --sign - "$built"          # local signature, enough for your own Mac

dest="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$dest"
rm -rf "$dest/Vocal2MIDI.vst3"
cp -R "$built" "$dest/"
rm -rf ./Vocal2MIDI.vst3
cp -R "$built" ./Vocal2MIDI.vst3

echo
echo "Done. Installed: $dest/Vocal2MIDI.vst3"
echo "A copy is also here: $(pwd)/Vocal2MIDI.vst3"
echo "In Live: Settings > Plug-ins > turn on 'Use VST3 Plug-in System Folders', then Rescan."
