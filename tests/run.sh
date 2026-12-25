#!/bin/sh
# tests/run.sh <lua-5.4 src dir> <work dir> <avatar.vrm>...   Runs the packaged mod against the mock game under Wine.
set -e; cd "$(dirname "$0")/.."; LUA=$1; W=$2; shift 2; mkdir -p "$W/bin"; CXX="x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -static -Ithird_party"
$CXX -shared -o "$W/bin/UE4SS.dll" tests/mock_game.cpp src/core/*.cpp tests/mock.def & a=$!
( cd "$W/bin"; for f in "$LUA"/*.c; do case $f in */lua.c|*/luac.c) ;; *) x86_64-w64-mingw32-gcc-posix -O2 -c "$f" &;; esac; done; wait ) ; $CXX -I"$LUA" -o "$W/bin/harness.exe" tests/harness.cpp "$W"/bin/l*.o; wait $a
