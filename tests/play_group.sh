#!/bin/sh
# whole-game runs for one group (1-4): three start areas each
for add in 0 4 8; do
    python3 tests/play.py $(($1 + add + 100)) 24000 $(($1 + add)) || exit 1
done
