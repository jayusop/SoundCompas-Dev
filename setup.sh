#!/bin/sh
# Fetches JUCE and generates build/SoundCompas.xcodeproj with one scheme per CPU:
#   "SoundCompas - Apple Silicon" (arm64), "SoundCompas - Intel" (x86_64),
#   "SoundCompas - Universal" (arm64 + x86_64), "SoundCompas - Debug" (this Mac)
# Extra arguments are passed to CMake, e.g. ./setup.sh -DSOUNDCOMPAS_SOURCE_URL=https://github.com/you/SoundCompas
set -e
cd "$(dirname "$0")"
if [ ! -f ThirdParty/JUCE/CMakeLists.txt ]; then
  git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git ThirdParty/JUCE
fi
command -v cmake >/dev/null || { echo "cmake required: brew install cmake"; exit 1; }
cmake -S . -B build -G Xcode "$@"
cmake -DXCODEPROJ=build/SoundCompas.xcodeproj -P Tools/xcode_schemes.cmake
echo "Open build/SoundCompas.xcodeproj and pick 'SoundCompas - Apple Silicon', 'SoundCompas - Intel' or 'SoundCompas - Universal'."
