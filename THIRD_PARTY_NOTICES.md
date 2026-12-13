# Third-party notices

Chiaki Wii U as a whole is [AGPL-3.0 with Chiaki's OpenSSL permission](LICENSE) (the GPL-3.0 allows this combination in its section 13). These are its parts;
the licence texts are in [licenses/](licenses/).

## In this repository

| Software | Where | Licence |
| --- | --- | --- |
| [moonlight-wiiu](https://github.com/GaryOderNichts/moonlight-wiiu) (GaryOderNichts), changed | `app/decode.c`, `app/net.c`, `app/proc.c`, `app/shaders/` | GPL-3.0 |
| [GreenU](https://github.com/ImperioYoshi363/GreenU) (ImperioYoshi363), changed | `app/gpu.*`, `app/texto.*`, the design of `app/ui.c`, `src/wiiu_recv.c` | GPL-3.0-or-later |
| [nanopb](https://github.com/nanopb/nanopb) output from chiaki-ng's `takion.proto` | `generated/takion.pb.*` | AGPL-3.0 (the definition) |
| Changes to chiaki-ng and mbedTLS | `patches/` | those of each project |
| Mozilla's list of certificate authorities, as published by [curl](https://curl.se/docs/caextract.html) on 2026-12-03; also inside chiaki.wuhb | `certs/cacert.pem` | MPL-2.0 |

## Inside chiaki.wuhb (downloaded by build.sh, or from devkitPro)

| Software | Licence |
| --- | --- |
| [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng) at commit `43728af2e639fecb8a7af1cd68c29820a40de973`, with `patches/chiaki-ng-wiiu.patch` | AGPL-3.0 with OpenSSL permission |
| [nanopb](https://github.com/nanopb/nanopb), [jerasure](https://github.com/streetpea/jerasure), [gf-complete](https://github.com/streetpea/gf-complete) | zlib, BSD-3-Clause, BSD-3-Clause |
| [munit](https://github.com/streetpea/munit) (the self-test) | MIT |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 2.28.8, with `patches/mbedtls-wiiu.patch` | Apache-2.0 |
| [FreeType](https://freetype.org) 2.14.1, used under the FreeType License | FTL |
| [Opus](https://opus-codec.org) 1.6.1 | BSD-3-Clause |
| [libpng](http://www.libpng.org) 1.6.55, [zlib](https://zlib.net) 1.3.1, [bzip2](https://sourceware.org/bzip2/) 1.0.8, [Brotli](https://github.com/google/brotli) 1.2.0 | libpng-2.0, zlib, bzip2, MIT |
| [wut](https://github.com/devkitPro/wut) 1.9.2 | zlib |
| devkitPPC runtime (newlib, libgcc) | newlib's licences; GCC Runtime Library Exception |

Portions of this software are copyright © 2025 The FreeType Project (https://freetype.org). All rights reserved.

## Trademarks

PlayStation, PS4, PS5 and DualShock are trademarks of Sony Interactive Entertainment. Wii U and Wii U GamePad are trademarks of Nintendo. This project is not affiliated
with, endorsed by or supported by either of them.
