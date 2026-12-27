#!/usr/bin/env python3
"""The trainer screen before the game: logo, ball, sines and its tune, for amiga/cracktro.c.   Run: build/crack.h"""
import math, os
from PIL import Image
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); out = []
def arr(t, n, v): out.append('static const %s %s[%d] = {%s};\n' % (t, n, len(v), ', '.join(map(str, v))))
# the logo in two planes: letters, and the red of the hat
g = Image.open(R + '/assets/retro32.png').convert('RGBA'); g = g.crop(g.getbbox()); g = g.resize((176, 56), Image.LANCZOS); a, b = [], []
for y in range(56):
    for x in range(0, 176, 16):
        p = q = 0
        for i in range(16):
            r, gg, bb, al = g.getpixel((x + i, y)); red = r > 110 and gg < 110; p = p << 1 | (al > 120 and not red); q = q << 1 | (al > 120 and red)
        a.append(p); b.append(q)
arr('u16', 'cr_logo', a); arr('u16', 'cr_hat', b)
# a shiny ball for the sprites
ball = []
for y in range(16):
    p = q = 0
    for x in range(16):
        u, v = (x - 7.5) / 7.8, (y - 7.5) / 7.8; r = u * u + v * v; c = 0
        if r < 1: z = math.sqrt(1 - r); l = -.5 * u - .6 * v + .62 * z; c = 3 if l > .86 else 2 if l + ((x ^ y) & 1) * .12 > .42 else 1
        p = p << 1 | c & 1; q = q << 1 | c >> 1
    ball += [p, q]
arr('u16', 'cr_ball', ball)
arr('s8', 'cr_sin', [round(127 * math.sin(i * math.pi / 128)) for i in range(256)])
# ---- the tune: A minor, 125 beats a minute, four channels, everything made of waves of 32 bytes
N = {'C-': 0, 'C#': 1, 'D-': 2, 'D#': 3, 'E-': 4, 'F-': 5, 'F#': 6, 'G-': 7, 'G#': 8, 'A-': 9, 'A#': 10, 'B-': 11}
arr('u16', 'cr_per', [0] + [min(65535, round(3546895 / 32 / (440 * 2 ** ((n - 45) / 12)))) for n in range(1, 72)])      # note 45 is A-4 (0 is C-1)
def note(s): return 0 if s in ('.', '...') else 255 if s == '=' else N[s[:2]] + 12 * (int(s[2]) - 1)
def bar(t):
    v = [note(x) for x in t.split()]; assert len(v) == 16, t; return v
LEAD = [bar(x) for x in '''
. . . . . . . . . . . . . . . .
A-4 . . C-5 . . E-5 . D-5 . C-5 . B-4 . C-5 .
A-4 . . . . . F-4 . A-4 . . C-5 . . A-4 .
G-4 . . C-5 . . E-5 . G-5 . E-5 . D-5 . C-5 .
B-4 . . D-5 . . B-4 . G-4 . A-4 . B-4 . D-5 .
E-5 . . E-5 . D-5 C-5 . E-5 . . A-5 . . G-5 .
F-5 . . E-5 . D-5 C-5 . A-4 . . C-5 . . F-5 .
G-5 . . F-5 . E-5 D-5 . B-4 . . D-5 . . G-5 .
G#5 . . E-5 . . B-4 . G#4 . B-4 . E-5 . G#5 .
D-5 F-5 A-5 F-5 D-5 F-5 A-5 F-5 D-5 F-5 A-5 F-5 E-5 D-5 C-5 D-5
C-5 E-5 A-5 E-5 C-5 E-5 A-5 E-5 C-5 E-5 A-5 E-5 D-5 C-5 B-4 C-5
B-4 E-5 G#5 E-5 B-4 E-5 G#5 E-5 B-4 E-5 G#5 E-5 D-5 B-4 G#4 B-4
A-4 C-5 E-5 C-5 A-5 . . . = . E-5 . A-5 . . .
A-4 C-5 F-5 C-5 A-5 C-5 F-5 C-5 A-4 C-5 F-5 C-5 A-5 G-5 F-5 E-5
E-4 G#4 B-4 E-5 G#4 B-4 E-5 G#5 B-4 E-5 G#5 B-5 G#5 E-5 B-4 G#4'''.strip().split('\n')]
CH = {'Am': (9, 0), 'F': (5, 1), 'C': (0, 1), 'G': (7, 1), 'E': (4, 1), 'Dm': (2, 0)}          # root, major
SONG = [('Am', 0, 0), ('F', 0, 0), ('C', 0, 1), ('G', 0, 2)] + 2 * ([('Am', 1, 1), ('F', 2, 1), ('C', 3, 1), ('G', 4, 1), ('Am', 5, 1), ('F', 6, 1), ('G', 7, 1), ('E', 8, 2)]) + [
        ('Dm', 9, 1), ('Am', 10, 1), ('E', 11, 1), ('Am', 12, 2), ('Dm', 9, 1), ('F', 13, 1), ('E', 11, 1), ('E', 14, 2)]
DRUM = ['K.h.h.h.K.h.h.hh', 'K.h.S.h.K.hKS.h.', 'K.h.S.hhK.S.SSSS']; BASS = 'o.Oo.oO.o.Oo.OoO'       # o the root, O an octave higher
arr('u8', 'cr_lead', sum(LEAD, [])); arr('u8', 'cr_drum', [' .hSK'.index(c) - 1 for d in DRUM for c in d]); arr('u8', 'cr_bass', ['.oO'.index(c) for c in BASS])
arr('u8', 'cr_song', [v for c, l, d in SONG for v in (CH[c][0], CH[c][1], l, d)]); out.append('#define CR_BARS %d\n' % len(SONG))
open(R + '/build/crack.h', 'w').write(''.join(out)); print('crack.h: %d bars' % len(SONG))
