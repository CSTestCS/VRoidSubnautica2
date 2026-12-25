#!/bin/sh
# Developer build (Linux + mingw-w64). Players never need this.
set -e; cd "$(dirname "$0")"; mkdir -p build; x86_64-w64-mingw32-windres src/win/res.rc -o build/res.o
for f in src/core/*.cpp src/win/*.cpp; do x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -Wall -Wno-cast-function-type -D__USE_MINGW_ANSI_STDIO=1 -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -Ithird_party -c "$f" -o "build/$(basename "$f" .cpp).o" & P="$P $!"; done
for p in $P; do wait $p; done
x86_64-w64-mingw32-g++-posix -shared -static -s -o package/VRoidAvatar/VRoidAvatar.dll $(for n in vrm fabric avatar ue worker game ui dll res; do echo build/$n.o; done) -lcomctl32 -lcomdlg32 -lgdi32 -lole32 -lshell32 -luser32
