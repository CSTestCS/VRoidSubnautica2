#!/bin/sh
# tests/play.sh <work dir> <mode> <avatar.vrm|-> [seconds]   One scripted session in its own folder, so several can run at once.
D="$1/$2-$(basename "$3" .vrm)"; M="$D/ue4ss/Mods"; rm -rf "$D"; mkdir -p "$M"; cp -r "${PKG:-$(dirname "$0")/../package/VRoidAvatar}" "$M/VRoidAvatar"; cp "$1"/bin/harness.exe "$1"/bin/UE4SS.dll "$D/"
[ "$3" = - ] || cp "$3" "$M/VRoidAvatar/Avatars/"
A=$(basename "$3"); [ "$3" = - ] && A=""; cd "$D"; WINEDEBUG=-all timeout 240 ${RUN:-xvfb-run -a} wine harness.exe "$2" "$A" $4 2>/dev/null; cat "$M/VRoidAvatar/VRoidAvatar.log" | tail -25
