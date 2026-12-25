#!/bin/sh
# package.sh <extracted UE4SS v4.0.0 folder> : builds the two downloads in release/.
set -e; cd "$(dirname "$0")"; UE=$1; ./build.sh; rm -rf build/zip; W=build/zip/full/Subnautica2/Binaries/Win64; O=build/zip/mod/Subnautica2/Binaries/Win64; mkdir -p "$W" "$O/ue4ss/Mods" release
cp "$UE/dwmapi.dll" "$W/"; cp -r "$UE/ue4ss" "$W/"
# Only the mod loader itself is needed, so UE4SS's developer extras start switched off.
sed -i -E 's/^(CheatManagerEnablerMod|ConsoleCommandsMod|ConsoleEnablerMod) : 1/\1 : 0/' "$W/ue4ss/Mods/mods.txt"
for d in "$W" "$O"; do cp -r package/VRoidAvatar "$d/ue4ss/Mods/"; done
for z in full mod; do for f in "package/READ ME.txt"; do sed 's/$/\r/' "$f" > "build/zip/$z/VRoid Avatar - READ ME.txt"; done; done
rm -f release/*.zip; (cd build/zip/full && zip -qr9 ../../../release/VRoidAvatar-1.0.0.zip .); (cd build/zip/mod && zip -qr9 "../../../release/VRoidAvatar-1.0.0-mod-only-if-you-already-have-UE4SS.zip" .)
