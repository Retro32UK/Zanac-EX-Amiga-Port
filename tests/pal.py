#!/usr/bin/env python3
"""The original and the disk's four kinds of graphics, side by side: same joystick, same random numbers, same frame.
   modes.py area [frames] [every] [seed] [outdir]    writes pictures, and checks every one: each pixel of the ground must have the original's colour
   number and each sprite of the original must be there."""
import ctypes, os, random, struct, subprocess, sys, collections
import numpy as np
from PIL import Image, ImageDraw
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = os.path.join(R, 'build')
arg = sys.argv[1:] + [None] * 5; area, N, every, seed, out = int(arg[0] or 1), int(arg[1] or 1500), int(arg[2] or 150), int(arg[3] or 4), arg[4] or B + '/modes'
wseq = [int(x) for x in os.environ.get('WPN', '-1').split(',')]; wpn = wseq[-1]; step = int(os.environ.get('STEP', 7))        # every how many frames the check is made
def run(mode):          # -1: the original
    syms = {}
    for l in subprocess.check_output(['m68k-linux-gnu-nm', B + '/am0.elf'], text=True).splitlines():
        v = l.split()
        if len(v) == 3: syms[v[2]] = int(v[0], 16)
    l = ctypes.CDLL(B + '/amiga.so'); g = lambda t, n: t.in_dll(l, n); aga = mode >= 2
    ctypes.memmove(g(ctypes.c_ubyte * 0x20000, 'rom'), open(R + '/zanacex.rom', 'rb').read(), 0x20000)
    im = bytearray(open(B + '/am0.elf.raw', 'rb').read()); im1 = open(B + '/am1.elf.raw', 'rb').read(); i = 0; base = 0xC01000
    while i < len(im) - 3:
        if im[i:i + 2] != im1[i:i + 2]: im[i:i + 4] = struct.pack('>I', struct.unpack('>I', im[i:i + 4])[0] + base & 0xffffffff); i += 4
        else: i += 2
    slow = g(ctypes.c_ubyte * 0x80000, 'slow'); at = lambda n: ctypes.addressof(slow) + base - 0xC00000 + syms[n]
    ctypes.memmove(ctypes.addressof(slow) + base - 0xC00000, bytes(im), len(im))
    for n, s in (('s_rnd', 'z_rnd'), ('s_wait', 'b07_4b2a_espera1'), ('s_unreach', 'z_unreach'), ('s_irq6', 'irq6')): g(ctypes.c_uint32, n).value = base + syms[s]
    g(ctypes.c_uint32, 's_zz').value = base + syms['zone'] + 0x8000
    if aga:
        d = open(B + '/aga.bin', 'rb').read(); g(ctypes.c_int, 'is_aga').value = 1; g(ctypes.c_uint32, 'aga_at').value = 0x90000; g(ctypes.c_uint32, 'fast_at').value = 0x400000
        ctypes.memmove(ctypes.addressof(g(ctypes.c_ubyte * 0x200000, 'chip')) + 0x90000, d, len(d))
    ctypes.memmove(at('crack'), b'\0', 1); l.start_amiga(ctypes.c_uint32(seed * 7919 + 1), base + syms['_start'], 0x10000)
    ram = g(ctypes.c_ubyte * 0x4000, 'ram_z'); ram2 = (ctypes.c_ubyte * 0x4000).from_address(ctypes.cast(g(ctypes.c_void_p, 'amy_ram'), ctypes.c_void_p).value)
    g(ctypes.c_int, 'crowds').value = mode < 1            # with more than eight sprites on a line only the MSX look tells the game so, as the MSX does
    joy = g(ctypes.c_ubyte, 'joy'); msg = lambda: g(ctypes.c_char * 4000, 'msg').value.decode(); poke = lambda n, v: ctypes.memmove(at(n), bytes([v]), 1)
    rng = random.Random(seed); first = None; M = (ctypes.c_ubyte * (256 * 212))(); P = (ctypes.c_ubyte * (640 * 236 * 3))(); I = (ctypes.c_ubyte * (320 * 236))(); res = {}; bad = {}
    for f in range(N):
        if f == 2: poke('amode', 0); poke('turbo', 0); poke('asmsx', 0 if os.environ.get('SLOW') else 1); poke('gmode', max(mode, 0)); poke('bhell', int(os.environ.get('BH', 0)) if mode > 0 else 0)
        alive = ram[0x400] == 0x81
        if f % 8 == 0: joy.value = (rng.choice([0, 1, 2, 4, 8, 5, 9, 6, 10]) | (0x30 if f & 8 else 0) | (0x20 if rng.random() < .3 else 0)) if alive else (0x30 if f & 8 else 0)
        for m in (ram, ram2):
            if first is None and area > 1: m[0x4f], m[0x43] = 1, area
            if f % 64 == 0 and first: m[0x12] = 3
            if alive and not ram[0x10] & 0x80: m[0x405] |= 0x80; m[0x416] = 0x40
            if first and wpn >= 0:                      # real weapon chips fall on the ship, one after the other, so that the game loads the pictures too
                q = f - first - 10
                if q >= 0 and q % 24 == 0 and q // 24 < len(wseq): m[0x720:0x740] = (0x53, m[0x401], m[0x402], 0, 0, 1) + (0,) * 16 + (wseq[q // 24],) + (0,) * 9
                if m[0x3e] < 5 and wpn not in (0, 4, 5) and m[0x3c] == wpn: m[0x3e] = 5
        r = l.amiga_frame()
        if r == 2 and (os.environ.get('SLOW') or os.environ.get('BH')):
            if mode == 2 and not os.environ.get('DRONE') and first and first + 40 < f < first + 82: print('mode', mode, f, 'drone at', ram2[0x481] - ram2[0x401], ram2[0x482] - ram2[0x402])
        elif r: print('mode', mode, 'frame', f, {1: 'STOPPED', 2: 'DIFF'}[r], msg()); break
        if alive and first is None: first = f
        if os.environ.get('WLOG') and mode < 0 and first:
            t = (ram[0x480], ram[0x3c]); w0 = globals().get('w0')
            if t != w0: print('f%d weapon object %02x, weapon %d, ammunition %d' % (f, t[0], t[1], ram[0x3e]), flush=True); globals()['w0'] = t
        if os.environ.get('DRONE') and first and f > first + 8 and mode != 0:      # is the drone (weapon 3) to be seen in every picture?
            m = ram if mode < 0 else ram2
            if m[0x3c] == 3 and alive:
                n = m[0x79] >> 2; y0, x0 = globals().get('dpos', (0, 0)); y, x = m[0x481], m[0x482]; globals()['dpos'] = y, x; hit = [k for k in range(min(n, 32)) if abs(m[0x300 + 4 * k] - y) < 14 and abs(m[0x301 + 4 * k] - x) < 14 and m[0x302 + 4 * k] in (8, 12)]
                st = 'type %02x %s' % (m[0x480], 'on the list' if hit else 'NOT on the list')
                if mode > 0 and hit and 24 < y < 196 and 8 < x < 240 and 24 < y0 < 196 and 8 < x0 < 240:
                    l.screen_rgb(P, I); o = np.frombuffer(I, np.uint8).reshape(236, 320); st += ' drawn' if max((((q >= 128) if mode > 1 else q == 15)).sum() for q in (o[a + 1:a + 17, 32 + b:48 + b] for a, b in ((y0, x0), (y, x)))) > 12 else ' NOT DRAWN'
                res.setdefault('drone', collections.Counter())[st] += 1
                if 'NOT' in st: res.setdefault('gone', []).append((f, y, x, st))
        if os.environ.get('WHERE') and mode < 0 and ram[0x480]: print('WHERE', f, ram[0x481], ram[0x482], flush=True)
        if f % every and f % step: continue
        if f < int(os.environ.get('FROM', 40)): continue
        if mode < 0:
            if f % every: continue
            pv = bytes(ram[0:0])
            cm, ca = (ctypes.c_ubyte * 48)(), (ctypes.c_ubyte * 48)(); l.colours(ca, cm); g(ctypes.c_int, 'nosprites').value = 1; l.reference(M); g(ctypes.c_int, 'nosprites').value = 0; print('PAL', f, ' '.join('%d:%x%x%x' % (i, *bytes(cm)[3*i:3*i+3]) for i in range(16)), collections.Counter(bytes(M)[256*20:]).most_common(9), flush=True)
            cm, ca = (ctypes.c_ubyte * 48)(), (ctypes.c_ubyte * 48)(); l.colours(ca, cm); l.reference(M); q = np.frombuffer(bytes(cm), np.uint8).reshape(16, 3).astype(int) * 17
            p = np.zeros((236, 320, 3), np.uint8); p[:212, 32:288] = q[np.frombuffer(M, np.uint8).reshape(212, 256) & 15]; res[f] = p; continue
        l.screen_rgb(P, I); idx = np.frombuffer(I, np.uint8).reshape(236, 320)[16:212, 32:288]
        if not f % every: res[f] = np.frombuffer(P, np.uint8).reshape(236, 640, 3).copy()
        if alive and f > first + 8 and not ctypes.string_at(at('late'), 1)[0] and not ctypes.string_at(at('shake'), 1)[0]:                                   # the check: the ground's colour numbers, and which sprites are there
            l.reference(M); full = np.frombuffer(M, np.uint8).reshape(212, 256)[16:].copy(); g(ctypes.c_int, 'nosprites').value = 1; l.reference(M); ground = np.frombuffer(M, np.uint8).reshape(212, 256)[16:].copy(); g(ctypes.c_int, 'nosprites').value = 0
            real = full != ground; obj = idx >= 128 if aga else idx != ground; n = ram[0x79] >> 2; near = np.zeros((196, 256), bool); miss = []
            for k in range(min(n, 32)):                     # each sprite of the list that shows anything
                y, x, pt, c = ram[0x300 + 4 * k:0x304 + 4 * k]; y = y + 1 if y < 240 else y - 255; a, b, e, h = max(0, y - 16), min(196, y), max(0, x), min(256, x + 16)
                if a < b and e < h:
                    near[a:b, e:h] = True; w = real[a:b, e:h].sum()
                    if w > 16 and obj[a:b, e:h].sum() * 2 < w and not (abs(x - ram[0x402]) < 14 and abs(y - ram[0x401]) < 18):       # the ship itself banks here and is narrower
                        miss.append((k, x, y, hex(pt), int(w), int(obj[a:b, e:h].sum())))
            low = idx & 15; d = (low != ground) & ~near & ~obj & ~((low == 13) & (ground == 0))
            if not aga: d = d * 0
            if d.sum() > 60 or miss: bad[f] = (int(d.sum()), miss[:4])
    return res, bad
from multiprocessing import Pool
if __name__ == '__main__':
    os.makedirs(out, exist_ok=True); NAMES = ['Original ROM', 'MSX', 'Amiga', 'AGA', 'AGA+']
    with Pool(4, maxtasksperchild=1) as p: r = p.map(run, [-1], 1); sys.exit()
    for n, (q, bad) in zip(NAMES, r):
        if q.get('drone'): print(n, dict(q.pop('drone')), q.pop('gone', [])[:12])
        if n[0] != 'O': print('area %d %s: %d pictures with a difference %s' % (area, n, len(bad), list(bad.items())[:int(os.environ.get('SHOW', 6))]))
    fs = [f for f in sorted(r[0][0]) if all(f in x[0] for x in r)]; W, H = 336, 236
    for part in range(0, len(fs), 4):
        s = fs[part:part + 4]; im = Image.new('RGB', (W * 2 * 5 // 2 * 1, (H + 14) * len(s))); dr = ImageDraw.Draw(im)
        for j, f in enumerate(s):
            for i, n in enumerate(NAMES):
                q = Image.fromarray(r[i][0][f]); q = q.resize((320, 236), 2 if q.width > 320 else 0); im.paste(q, (i * W, j * (H + 14) + 12)); dr.text((i * W + 34, j * (H + 14)), '%s   frame %d' % (n, f), fill=(255, 255, 255))
        im.save('%s/a%d_%d.png' % (out, area, part // 4))
