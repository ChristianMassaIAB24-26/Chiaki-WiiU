#!/bin/bash
# Turns crash addresses from the app's log into function names / source lines.
#   symbolize.sh chiaki.elf < chiaki.log          (reads the "*** PC= / LR= / btN" lines)
#   symbolize.sh chiaki.elf 0x0200abcd 0x02001234 (explicit addresses)
# chiaki.elf must be the one produced by the same build as the chiaki.wuhb you ran
# (it is kept next to the .wuhb in the release / build/out).
ELF="${1:?usage: symbolize.sh chiaki.elf [addresses...]}"; shift
A2L="${A2L:-$(command -v powerpc-eabi-addr2line || echo /opt/devkitpro/devkitPPC/bin/powerpc-eabi-addr2line)}"
addrs=()
if [ $# -gt 0 ]; then
  addrs=("$@")
else
  # (no mapfile: macOS ships bash 3.2)
  while IFS= read -r a; do addrs+=("0x$a"); done < <(grep -E '\*\*\* (PC=|bt)' \
    | sed -E 's/.*PC=([0-9a-f]{8}) LR=([0-9a-f]{8}).*/\1\n\2/; s/.*\*\*\* bt[0-9]+ +([0-9a-f]{8}).*/\1/' \
    | grep -E '^[0-9a-f]{8}$')
fi
[ ${#addrs[@]} -gt 0 ] || { echo "no addresses found"; exit 1; }
for a in "${addrs[@]}"; do
  printf '%s  ' "$a"; "$A2L" -f -C -s -e "$ELF" "$a" | paste -sd' ' -
done
