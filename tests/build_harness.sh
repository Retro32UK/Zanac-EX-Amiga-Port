#!/bin/sh
# Builds build/harness.so and play.so from the vendored CPU cores.
cd "$(dirname "$0")"; M=third_party/musashi; mkdir -p ../build
[ -f $M/m68kops.c ] || (cd $M && gcc -O2 -w -o m68kmake m68kmake.c && ./m68kmake >/dev/null)
for t in harness play amiga; do gcc -O2 -shared -fPIC -w -I$M -I$M/softfloat -Ithird_party/z80 -o ../build/$t.so $t.c third_party/z80/z80.c $M/m68kcpu.c $M/m68kops.c $M/softfloat/softfloat.c -lm & done; wait
