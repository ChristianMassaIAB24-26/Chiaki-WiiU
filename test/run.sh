#!/bin/bash
# Runs the app's own code (menus, pairing, finding and waking consoles) on a Mac against simulated consoles and
# leaves a picture of every screen in build/test/shots. Nothing is sent to the real network.
#   usage: test/run.sh [font file]      needs ./build.sh run once (for the sources) and a Python with Pillow:
#          python3 -m venv .venv && .venv/bin/pip install -r test/requirements.txt
set -e
R="$(cd "$(dirname "$0")/.." && pwd)"; W="$R/build"
FONT="${1:-/System/Library/Fonts/ヒラギノ角ゴシック W4.ttc}"
T="$R/test"; A="$R/app"; L="$W/src/chiaki-ng/lib"; OUT="$W/test"
PY="$R/.venv/bin/python"; [ -x "$PY" ] || PY=python3
PORTLIBS="${DEVKITPRO:-/opt/devkitpro}/portlibs/ppc"
FT="$("$PY" -c 'import PIL, pathlib; print(next(pathlib.Path(PIL.__file__).parent.rglob("libfreetype*.dylib")))')"  # the one Pillow brings
mkdir -p "$OUT/shots"; rm -f "$OUT"/shots/*
rm -rf "$OUT/sd"; mkdir -p "$OUT/sd"
CF=(-arch "$(lipo -archs "$FT" | cut -d' ' -f1)" -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined
    -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
    -DAPP_DIR="\"$OUT/sd\"" -DCHIAKI_LIB_ENABLE_MBEDTLS -Dsendto=test_sendto -Drecvfrom=test_recvfrom
    -I"$T" -I"$T/shim" -I"$A" -I"$L/include" -I"$L/src" -I"$R/generated"
    -idirafter "$W/src/mbedtls/include" -idirafter "$PORTLIBS/include/freetype2"
    -idirafter "$PORTLIBS/include/opus")
clang "${CF[@]}" "$T"/*.c "$A"/{app,ui,consoles,config,discover,texto,sps}.c \
  "$L"/src/{discovery,base64,log,stoppipe,controller,time,thread,sock,http}.c \
  "$FT" -Wl,-headerpad_max_install_names -Wl,-rpath,"$(dirname "$FT")" -o "$OUT/test"
install_name_tool -change "$(otool -D "$FT" | tail -1)" "@rpath/$(basename "$FT")" "$OUT/test" 2>/dev/null
"$OUT/test" "$FONT" "$OUT/shots"
