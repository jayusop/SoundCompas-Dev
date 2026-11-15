#!/bin/sh
# Builds SoundCompas (Standalone app, VST3, AU) for macOS from the command line.
#
#   ./build.sh applesilicon    Apple Silicon (arm64)            -> build/SoundCompas_artefacts/AppleSilicon/
#   ./build.sh intel           Intel (x86_64)                   -> build/SoundCompas_artefacts/Intel/
#   ./build.sh universal       Apple Silicon + Intel, 1 binary  -> build/SoundCompas_artefacts/Universal/
#   ./build.sh all             all three of the above
#   ./build.sh dist            all three, zipped into dist/
#
# Extra CMake options can follow, e.g. ./build.sh universal -DSOUNDCOMPAS_SOURCE_URL=https://github.com/you/SoundCompas
set -e
cd "$(dirname "$0")"

TARGET="${1:-}"
[ $# -gt 0 ] && shift

case "$TARGET" in
  all)  "$0" applesilicon "$@"; "$0" intel "$@"; "$0" universal "$@"; exit 0 ;;
  dist)
    "$0" all "$@"
    mkdir -p dist
    for c in AppleSilicon Intel Universal; do
      out="$PWD/dist/SoundCompas-1.0.0-macOS-$c.zip"
      rm -f "$out"
      (cd "build/SoundCompas_artefacts/$c" && zip -qry "$out" Standalone VST3 AU)
      zip -qj "$out" LICENSE THIRD_PARTY_NOTICES.md README.md
      echo "  $out"
    done
    exit 0 ;;
  applesilicon|apple|arm64|as) CONFIG=AppleSilicon; SCHEME="SoundCompas - Apple Silicon" ;;
  intel|x86_64|x64)            CONFIG=Intel;        SCHEME="SoundCompas - Intel" ;;
  universal|uni)               CONFIG=Universal;    SCHEME="SoundCompas - Universal" ;;
  *) echo "usage: $0 applesilicon|intel|universal|all|dist [cmake options...]"; exit 1 ;;
esac

./setup.sh "$@" >/dev/null

echo "==> Building $CONFIG"
xcodebuild -project build/SoundCompas.xcodeproj -scheme "$SCHEME" -destination 'generic/platform=macOS' -quiet build

OUT="build/SoundCompas_artefacts/$CONFIG"
echo "==> $CONFIG results ($OUT):"
for b in Standalone/SoundCompas.app VST3/SoundCompas.vst3 AU/SoundCompas.component; do
  printf '  %-28s %s\n' "$b" "$(lipo -archs "$OUT/$b/Contents/MacOS/SoundCompas")"
done
