#!/bin/sh
cd "$(dirname "$0")"; M=third_party/musashi; gcc -O2 -shared -fPIC -w -I$M -I$M/softfloat -Ithird_party/z80 -o ../build/soak.so soak.c third_party/z80/z80.c $M/m68kcpu.c $M/m68kops.c $M/softfloat/softfloat.c -lm
