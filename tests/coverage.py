#!/usr/bin/env python3
"""Adds up the cover*.txt left by test_game.py: which instructions ran in runs that matched."""
import collections, glob
from common import *
p = program()
got = {tuple(map(int, l.split())) for f in glob.glob(os.path.join(BUILD, 'cover*.txt')) for l in open(f)}
c = collections.Counter(k[0] for k in p.order)
g = collections.Counter(k[0] for k in got)
print('executed and equal: %d of %d instructions (%.1f%%)' % (len(got), len(p.order), 100 * len(got) / len(p.order)),
      ' '.join('bank%d %d/%d' % (b, g[b], c[b]) for b in sorted(c)))
