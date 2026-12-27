#!/usr/bin/env python3
"""The tape deck of the music player (amiga/player.c): the cassette as a list of rectangles, the turning hubs, how wide a disc is on each row. Run: build/tape.h"""
import os, math
import numpy as np
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 224, 108; im = np.zeros((H, W), int)
def box(x, y, w, h, c): im[y:y + h, x:x + w] = c
def bevel(x, y, w, h, face, light, dark):
    box(x, y, w, h, face); box(x, y, w, 1, light); box(x, y, 1, h, light); box(x, y + h - 1, w, 1, dark); box(x + w - 1, y, 1, h, dark)
# steel plates like the bases of the game: 7 mid blue 8 dark steel 9 steel 10 light steel 3 navy
bevel(0, 0, W, H, 8, 10, 3); bevel(2, 2, W - 4, H - 4, 8, 9, 3)
for x, y in ((5, 5), (W - 10, 5), (5, H - 10), (W - 10, H - 10)): box(x, y, 5, 5, 3); box(x + 1, y + 1, 3, 3, 10); box(x + 1, y + 2, 3, 1, 3)
for x in range(16, W - 16, 16): box(x, 3, 1, 5, 3); box(x + 1, 3, 1, 5, 9)
bevel(14, 9, W - 28, 74, 15, 2, 9)                          # the label
box(15, 10, W - 30, 3, 11); box(15, 14, W - 30, 2, 4); box(15, 17, W - 30, 1, 5)
box(15, 38, W - 30, 1, 9)
for i, c in enumerate((11, 4, 5)): box(15, 74 + 3 * i, W - 30, 2, c)
bevel(36, 41, W - 72, 32, 3, 3, 2); box(38, 43, W - 76, 28, 0)           # the window
for y in range(88, H - 2):                                   # the thick part at the bottom
    d = (H - 3 - y) // 2; box(46 + d, y, W - 92 - 2 * d, 1, 9)
for d in range(10): im[88 + 2 * (9 - d):90 + 2 * (9 - d), 46 + d] = 10; im[88 + 2 * (9 - d):90 + 2 * (9 - d), W - 47 - d] = 3
im[88, 55:W - 55] = 10
for x in (68, 88, 132, 152): box(x - 3, 94, 7, 7, 3); box(x - 2, 95, 5, 5, 0)
used = np.zeros((H, W), bool); rect = []; used |= im == 8     # the face is one large rectangle
for y in range(H):
    for x in range(W):
        if used[y, x]: continue
        c = im[y, x]; w = 1
        while x + w < W and im[y, x + w] == c and not used[y, x + w]: w += 1
        h = 1
        while y + h < H and (im[y + h, x:x + w] == c).all() and not used[y + h, x:x + w].any(): h += 1
        used[y:y + h, x:x + w] = True; rect.append((x, y, w, h, c))
rect.insert(0, (0, 0, W, H, 8))
chk = np.zeros((H, W), int)
for x, y, w, h, c in rect: chk[y:y + h, x:x + w] = c
assert (chk == im).all()
# hubs, 32 x 32: eight steps make a sixth of a turn; bit set: plastic, clear: hole
def hub(k):
    a = np.zeros((32, 32), int); s = 4
    for y in range(32):
        for x in range(32):
            n = 0
            for i in range(s * s):
                X = x + (i % s + .5) / s - 16; Y = y + (i // s + .5) / s - 16; r = math.hypot(X, Y); t = (math.atan2(Y, X) + math.pi * 2 - k * math.pi / 24) % (math.pi / 3); d = abs(t - math.pi / 6) * r
                n += 9.2 < r < 12.4 or (5.2 < r <= 9.3 and d < 1.6)
            a[y, x] = n >= s * s / 2
    return a
def words(a): return ['0x%08x' % int(''.join(map(str, r)), 2) for r in a]
disc = np.array([[int(math.hypot(x - 15.5, y - 15.5) < 12.6) for x in range(32)] for y in range(32)])
o = 'static const u8 tape_rect[%d][5] = {%s};\n' % (len(rect), ', '.join('{%d,%d,%d,%d,%d}' % t for t in rect))
o += 'static const u32 tape_disc[32] = {%s};\nstatic const u32 tape_hub[8][32] = {%s};\n' % (', '.join(words(disc)), ', '.join('{%s}' % ', '.join(words(hub(k))) for k in range(8)))
o += 'static const u8 tape_half[%d][14] = {%s};       /* half the width of a pack of radius 14 and up, on the rows away from its middle */\n' % (50, ', '.join('{%s}' % ','.join(str(int(math.sqrt(max(0, r * r - (d + .5) ** 2)) + .5)) for d in range(14)) for r in range(14, 64)))
open(R + '/build/tape.h', 'w').write(o); print('tape: %d rectangles' % len(rect))
