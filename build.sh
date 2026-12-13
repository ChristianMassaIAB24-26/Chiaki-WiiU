#!/bin/bash
# Builds chiaki.wuhb from nothing: downloads the sources it is made of, patches them and compiles everything.
#
#   ./build.sh          everything (the first time it downloads chiaki-ng, mbedTLS...)
#   ./build.sh app      only app/ again: the usual thing after changing the app
#   ./build.sh lib app  Chiaki's library and src/, then the app: after changing src/, include/ or build/src/chiaki-ng
#   ./build.sh clean    removes what was compiled, keeps the downloads
#
# Result: build/out/chiaki.wuhb (to the SD card) and build/out/chiaki.elf (to put names to a crash).
# Needs devkitPro with: wiiu-dev ppc-freetype ppc-libopus ppc-libpng ppc-zlib ppc-bzip2 ppc-brotli. See README.md.
set -e
R="$(cd "$(dirname "$0")" && pwd)"
W="$R/build"; SRC="$W/src"; OUT="$W/out"
CH="$SRC/chiaki-ng"; MB="$SRC/mbedtls"; TP="$CH/third-party"

# The exact versions this was written and tested with.
CHIAKI_COMMIT=43728af2e639fecb8a7af1cd68c29820a40de973   # chiaki-ng 1.10.1 and a bit
MBEDTLS_TAG=v2.28.8
WUT_TAG=v1.9.2                                           # only if your wut does not bring libwhb.a

export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITPPC="${DEVKITPPC:-$DEVKITPRO/devkitPPC}"
GCC="$DEVKITPPC/bin/powerpc-eabi-gcc"; AR="$DEVKITPPC/bin/powerpc-eabi-ar"
WUT="$DEVKITPRO/wut"; PORTLIBS="$DEVKITPRO/portlibs/ppc"
JOBS="$( (command -v nproc >/dev/null && nproc) || sysctl -n hw.ncpu 2>/dev/null || echo 2)"
[ -x "$GCC" ] || { echo "devkitPPC not found in $DEVKITPPC (set DEVKITPRO)"; exit 1; }

# -ffile-prefix-map: nothing of this computer's folders ends up inside the program.
MACHINE=(-mcpu=750 -meabi -mhard-float -ffunction-sections -fdata-sections -D__WIIU__ -D__WUT__ "-ffile-prefix-map=$R=.")
SYSTEM=(-isystem "$WUT/include" -isystem "$PORTLIBS/include")
COMMON=(-I"$R/include" -include wiiu_compat.h -I"$CH/lib/include" -I"$R/generated")

# cc <object> <source> <flags...>: in the background, as many at once as processors
cc() {
  local o="$1" c="$2"; shift 2
  while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do sleep 0.05; done
  ( "$GCC" "$@" -c "$c" -o "$o" 2> "$o.log" || { rm -f "$o"; echo "FAILED ${c#$R/}"; head -30 "$o.log"; } ) &
}
# done_with <folder> <how many>: waits for them and checks that they are all there
done_with() {
  wait
  local n; n="$(find "$1" -name '*.o' | wc -l | tr -d ' ')"
  [ "$n" = "$2" ] || { echo "only $n of $2 files compiled"; exit 1; }
}
fresh() { rm -rf "$1"; mkdir -p "$1"; }

download() {
  mkdir -p "$SRC"
  if ! cmp -s "$R/patches/chiaki-ng-wiiu.patch" "$CH/.ready"; then  # not there, or with another version's changes
    echo "== chiaki-ng"; rm -rf "$CH"; git init -q "$CH"
    git -C "$CH" remote add origin https://github.com/chiaki-ng/chiaki-ng.git
    git -C "$CH" fetch -q --depth 1 origin "$CHIAKI_COMMIT"; git -C "$CH" -c advice.detachedHead=false checkout -q FETCH_HEAD
    git -C "$CH" submodule --quiet update --init --depth 1 third-party/nanopb third-party/jerasure third-party/gf-complete third-party/curl test/munit
    git -C "$CH" apply "$R/patches/chiaki-ng-wiiu.patch"; cp "$R/patches/chiaki-ng-wiiu.patch" "$CH/.ready"
  fi
  if ! cmp -s "$R/patches/mbedtls-wiiu.patch" "$MB/.ready"; then
    echo "== mbedTLS"; rm -rf "$MB"
    git -c advice.detachedHead=false clone -q --depth 1 --branch "$MBEDTLS_TAG" https://github.com/Mbed-TLS/mbedtls.git "$MB"
    git -C "$MB" apply "$R/patches/mbedtls-wiiu.patch"; cp "$R/patches/mbedtls-wiiu.patch" "$MB/.ready"
  fi
  if [ ! -f "$WUT/lib/libwhb.a" ] && [ ! -f "$SRC/wut/.ready" ]; then
    echo "== wut (libwhb)"; rm -rf "$SRC/wut"
    git -c advice.detachedHead=false clone -q --depth 1 --branch "$WUT_TAG" https://github.com/devkitPro/wut.git "$SRC/wut"; touch "$SRC/wut/.ready"
  fi
}

mbedtls() {
  echo "== compiling mbedTLS"; local o="$W/obj/mbedtls" n=0 f; fresh "$o"
  for f in "$MB"/library/*.c; do cc "$o/$(basename "$f" .c).o" "$f" "${MACHINE[@]}" -O2 -I"$MB/include" -I"$MB/library" "${SYSTEM[@]}"; n=$((n+1)); done
  done_with "$o" $n; rm -f "$W/libmbedtls.a"; "$AR" rcs "$W/libmbedtls.a" "$o"/*.o
}

lib() {
  echo "== compiling Chiaki and src/"; local o="$W/obj/lib" n=0 f b; fresh "$o"
  for f in "$CH"/lib/src/*.c "$CH"/lib/src/remote/*.c "$TP"/nanopb/pb_{common,decode,encode}.c "$R"/generated/takion.pb.c "$R"/src/*.c \
    "$TP"/gf-complete/src/{gf,gf_wgen,gf_w4,gf_w8,gf_w16,gf_w32,gf_w64,gf_w128,gf_rand,gf_general,gf_cpu}.c \
    "$TP"/jerasure/src/{galois,jerasure,reed_sol,cauchy,liberation}.c; do
    b="$(basename "$f" .c)"
    case "$b" in pidecoder|ffmpegdecoder|aia|aia_openssl|holepunch|holepunch-test) continue;; esac  # not for the Wii U
    cc "$o/$b.o" "$f" "${MACHINE[@]}" -std=gnu11 -O2 -Wall -Wno-unused-function -DPB_C99_STATIC_ASSERT \
      -DCHIAKI_LIB_ENABLE_MBEDTLS -DCHIAKI_VERSION_MAJOR=1 -DCHIAKI_VERSION_MINOR=10 -DCHIAKI_VERSION_PATCH=1 '-DCHIAKI_VERSION="1.10.1"' \
      "${COMMON[@]}" -I"$TP/nanopb" -I"$TP/curl/include" -I"$TP/jerasure/include" -I"$TP/gf-complete/include" -isystem "$MB/include" "${SYSTEM[@]}"
    n=$((n+1))
  done
  done_with "$o" $n; rm -f "$W/libchiaki.a"; "$AR" rcs "$W/libchiaki.a" "$o"/*.o
}

# Chiaki's own unit tests go inside the app: Options > "Probar esta Wii U" runs them on the console.
unit() {
  echo "== compiling Chiaki's unit tests"; local o="$W/obj/unit" n=0 f b x; fresh "$o"
  # elf2rpl cannot handle thread-local storage: munit's variables become plain ones
  sed 's/^#  define MUNIT_THREAD_LOCAL __thread$/#  define MUNIT_THREAD_LOCAL/' "$CH/test/munit/munit.c" > "$o/munit.c"
  for b in munit seqnum keystate feedback reorderqueue rpcrypt gkcrypt takion fec bitstream regist test_log; do  # http needs socketpair
    f="$CH/test/$b.c"; [ $b = munit ] && f="$o/munit.c"
    x=""; [ $b = takion ] && x=-DSO_RCVTIMEO=0x1006  # not in wut's headers
    cc "$o/$b.o" "$f" "${MACHINE[@]}" -D_GNU_SOURCE -O2 -std=gnu11 -DMUNIT_NO_FORK -DMUNIT_NO_BUFFER -DCHIAKI_LIB_ENABLE_MBEDTLS -w $x \
      -I"$CH/test/munit" -I"$CH/test" "${COMMON[@]}" -I"$CH/lib/src" -I"$TP/curl/include" -isystem "$MB/include" "${SYSTEM[@]}"
    n=$((n+1))
  done
  done_with "$o" $n; rm -f "$W/libchiaki-unit.a"; "$AR" rcs "$W/libchiaki-unit.a" "$o"/*.o
}

whb() {
  [ -f "$WUT/lib/libwhb.a" ] && return
  echo "== compiling libwhb"; local o="$W/obj/whb" s="$SRC/wut/libraries/libwhb" n=0 f; fresh "$o"
  for f in "$s"/src/*.c; do cc "$o/$(basename "$f" .c).o" "$f" "${MACHINE[@]}" -O2 -std=gnu11 -I"$s/include" -I"$s/src" -isystem "$WUT/include"; n=$((n+1)); done
  done_with "$o" $n; rm -f "$W/libwhb.a"; "$AR" rcs "$W/libwhb.a" "$o"/*.o
}

app() {
  echo "== compiling the app"; local o="$W/obj/app" n=0 f; fresh "$o"; mkdir -p "$OUT"
  for f in "$R"/app/*.c; do
    cc "$o/$(basename "$f" .c).o" "$f" "${MACHINE[@]}" -D_GNU_SOURCE -O2 -Wall -Wno-unused-function -std=gnu11 -I"$R/app" "${COMMON[@]}" \
      -Wa,-I"$R/certs" $APP_FLAGS \
      -isystem "$MB/include" -I"$CH/test/munit" "${SYSTEM[@]}" -isystem "$PORTLIBS/include/freetype2"
    n=$((n+1))
  done
  done_with "$o" $n; cat "$o"/*.log
  "$GCC" "${MACHINE[@]}" -specs="$WUT/share/wut.specs" "$o"/*.o \
    -Wl,--whole-archive "$W/libchiaki-unit.a" -Wl,--no-whole-archive "$W/libchiaki.a" "$W/libmbedtls.a" "$W/libchiaki.a" \
    -L"$W" -L"$PORTLIBS/lib" -L"$WUT/lib" \
    -lmbedtls -lopus -lfreetype -lpng16 -lbz2 -lbrotlidec -lbrotlicommon -lz -lwhb -lwut -lm -o "$OUT/chiaki.elf"
  "$DEVKITPRO/tools/bin/elf2rpl" "$OUT/chiaki.elf" "$OUT/chiaki.rpx"
  "$DEVKITPRO/tools/bin/wuhbtool" "$OUT/chiaki.rpx" "$OUT/chiaki.wuhb" \
    --name="${APP_NAME:-Chiaki Wii U}" --short-name="${APP_NAME:-Chiaki}" --author="Chiaki Wii U port (unofficial)" \
    --icon="$R/meta/icon.png" --tv-image="$R/meta/splash_tv.png" --drc-image="$R/meta/splash_drc.png" > /dev/null
  ls -l "$OUT/chiaki.wuhb"
}

[ $# -gt 0 ] || set -- download mbedtls lib unit whb app
for step in "$@"; do
  case "$step" in
    download|mbedtls|lib|unit|whb|app) "$step";;
    clean) rm -rf "$W/obj" "$OUT" "$W"/*.a "$W/test";;
    *) sed -n '2,12p' "$0"; exit 1;;
  esac
done
