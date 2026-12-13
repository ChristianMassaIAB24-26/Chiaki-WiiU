#!/bin/bash
# Tests the updater on a Mac: the real app/update.c and app/https.c, with mbedTLS, against a made-up GitHub on this
# computer that fails in every way it can think of.      usage: test/update/run.sh [real]
#   real: also asks the real GitHub and downloads the published version
set -e
R="$(cd "$(dirname "$0")/../.." && pwd)"; W="$R/build"; T="$R/test/update"; OUT="$W/test-update"; M="$W/src/mbedtls"; L="$W/src/chiaki-ng/lib"
chmod -R u+w "$OUT" 2>/dev/null || true; rm -rf "$OUT/card"; mkdir -p "$OUT/card" "$OUT/mbedtls"
VERSION="${VERSION:-0.7.9}"; PORT="${PORT:-18443}"
SAN=(-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined)
if [ ! -f "$OUT/libmbedtls.a" ]; then
  (cd "$OUT/mbedtls" && clang "${SAN[@]}" -w -I"$M/include" -I"$M/library" -c "$M"/library/*.c && ar rcs ../libmbedtls.a ./*.o)
fi
clang "${SAN[@]}" -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -DAPP_VERSION="\"$VERSION\"" \
  -include "$T/shim.h" \
  -I"$R/test/shim" -I"$R/app" -I"$L/include" -I"$L/src" -idirafter "$M/include" -DCHIAKI_LIB_ENABLE_MBEDTLS \
  "$T"/{test,fakes}.c "$R"/app/{update,https}.c "$L"/src/{stoppipe,thread,sock,time}.c "$OUT/libmbedtls.a" -o "$OUT/test"
APP_VERSION="$VERSION" python3 "$T/server.py" "$OUT/card" "$PORT" & S=$!
trap 'kill $S 2>/dev/null' EXIT
for _ in $(seq 100); do [ -f "$OUT/card/ready" ] && break; sleep 0.1; done
"$OUT/test" "$OUT/card" "$OUT/card/good-ca.pem" "$PORT"
[ "$1" != real ] || "$OUT/test" "$OUT/card" "$R/certs/cacert.pem" 443 real
