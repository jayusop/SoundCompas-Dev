#!/bin/sh
# Builds every icon file from DrawIcon.swift:
#   icon_1024.png     (JUCE ICON_BIG: standalone app icon on macOS and Windows)
#   SoundCompas.icns  (macOS bundles: app, VST3, AU)
#   SoundCompas.ico   (Windows: VST3 bundle folder icon, installer)
set -e
cd "$(dirname "$0")"
swift DrawIcon.swift icon_1024.png 1024
rm -rf SoundCompas.iconset && mkdir SoundCompas.iconset
for s in 16 32 128 256 512; do
  sips -z $s $s icon_1024.png --out SoundCompas.iconset/icon_${s}x${s}.png >/dev/null
  d=$((s * 2))
  sips -z $d $d icon_1024.png --out SoundCompas.iconset/icon_${s}x${s}@2x.png >/dev/null
done
iconutil -c icns SoundCompas.iconset -o SoundCompas.icns
python3 make_ico.py icon_1024.png SoundCompas.ico
rm -rf SoundCompas.iconset
echo "icons written"
