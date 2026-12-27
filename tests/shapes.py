#!/usr/bin/env python3
"""Collects every 16 x 16 shape the game shows while it plays: OUT=file GFX=1 shapes.py [seed] [frames] [area] pickles them, the 128 bytes of each as key.
   listing/shapes.bin, which tools/mkart.py paints, holds the keys of many such runs one after another; its order matters there."""
import ctypes, os, random, struct, subprocess, sys, collections
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = os.path.join(R, 'build')
seed, N, area = [int(x) for x in (sys.argv[1:4] + ['1', '3000', '1'][len(sys.argv) - 1:])[:3]]
pic = sys.argv[4] if len(sys.argv) > 4 else None
syms = {}
for l in subprocess.check_output(['m68k-linux-gnu-nm', B + '/am0.elf'], text=True).splitlines():
    v = l.split()
    if len(v) == 3: syms[v[2]] = int(v[0], 16)
l = ctypes.CDLL(B + '/amiga.so'); g = lambda t, n: t.in_dll(l, n)
rom = open(R + '/zanacex.rom', 'rb').read(); ctypes.memmove(g(ctypes.c_ubyte * 0x20000, 'rom'), rom, 0x20000)
im = bytearray(open(B + '/am0.elf.raw', 'rb').read()); im1 = open(B + '/am1.elf.raw', 'rb').read(); i = 0
base = 0xC01000
while i < len(im) - 3:
    if im[i:i + 2] != im1[i:i + 2]:
        im[i:i + 4] = struct.pack('>I', struct.unpack('>I', im[i:i + 4])[0] + base & 0xffffffff); i += 4
    else: i += 2
ctypes.memmove(ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'slow')) + base - 0xC00000, bytes(im), len(im))
for n, s in (('s_rnd', 'z_rnd'), ('s_wait', 'b07_4b2a_espera1'), ('s_unreach', 'z_unreach'), ('s_irq6', 'irq6')): g(ctypes.c_uint32, n).value = base + syms[s]
zone = base + syms['zone'] + 0x8000; g(ctypes.c_uint32, 's_zz').value = zone
ctypes.memmove(ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'slow')) + base - 0xC00000 + syms['crack'], b'\0', 1); l.start_amiga(ctypes.c_uint32(seed * 7919 + 1), base + syms['_start'], 0x10000)
ram = g(ctypes.c_ubyte * 0x4000, 'ram_z'); ram2 = (ctypes.c_ubyte * 0x4000).from_address(ctypes.cast(g(ctypes.c_void_p, 'amy_ram'), ctypes.c_void_p).value)
trouble = lambda: struct.unpack('>I', bytes((ctypes.c_ubyte * 4).from_address(ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'slow')) + base - 0xC00000 + syms['trouble'])))[0]
joy = g(ctypes.c_ubyte, 'joy'); msg = lambda: g(ctypes.c_char * 4000, 'msg').value.decode()
A, M = (ctypes.c_ubyte * (256 * 212))(), (ctypes.c_ubyte * (256 * 212))()
def save(path):
    from PIL import Image
    ca, cm = (ctypes.c_ubyte * 48)(), (ctypes.c_ubyte * 48)(); l.colours(ca, cm)
    o = Image.new('RGB', (520, 212))
    for k, (px, c) in enumerate(((M, cm), (A, ca))):
        if k:
            rp = bytes(g(ctypes.c_uint16 * 16 * 212, 'rowpal')); rp = struct.unpack('<3392H', rp); q = Image.new('RGB', (256, 212))
            q.putdata([tuple((rp[i // 256 * 16 + v] >> s & 15) * 17 for s in (8, 4, 0)) for i, v in enumerate(px)]); o.paste(q, (264, 0)); continue
        q = Image.frombytes('P', (256, 212), bytes(px)); q.putpalette([v * 17 for v in c] + [0] * 720); o.paste(q.convert('RGB'), (k * 264, 0))
    o.resize((1040, 424), 0).save(path)
SWAP = bytes([5, 1, 2, 3, 4, 0] + list(range(6, 256)))       # the title with clouds has colours 0 and 5 changed over
rng = random.Random(seed); play = []; areas = set(); badpix = collections.Counter(); shown = 0; notes = wrong = 0
music = os.environ.get('MUSIC')                     # which way the sound is made: 0 as on the MSX, 1 Amiga soundtrack (what the disk starts with)
def poke(n, v): (ctypes.c_ubyte * 1).from_address(ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'slow')) + base - 0xC00000 + syms[n])[0] = v
found={}; oldbk=b''
for f in range(N):
    if music is not None and f == 2: poke('amode', int(music))
    if f == 2: poke('turbo', int(os.environ.get('TURBO', '0')))
    if f == 2: poke('gmode', int(os.environ.get('GFX', '1')))
    if int(os.environ.get('HELL') or 0) and f == 2: poke('bhell', int(os.environ['HELL']))          # bullets: the game must be the same until one hits the ship
    alive = ram[0x400] == 0x81
    if f % 8 == 0:
        if alive: joy.value = rng.choice([0, 1, 2, 4, 8, 5, 9, 6, 10]) | (0x10 if f & 8 else 0) | (0x20 if rng.random() < .3 else 0)
        else: joy.value = 0x10 if f & 8 else 0
        if joy.value & 0x10: joy.value |= 0x20      # the Amiga side has one button for both
    if os.environ.get('HANDS'):                     # HANDS=n: nobody touches the joystick for n frames, fire at n and n + 60
        h = int(os.environ['HANDS'])
        if f < h or not alive: joy.value = 0x30 if f >= h and (f - h) % 60 < 4 else 0
    if not play and area > 1:
        for m in (ram, ram2): m[0x4f], m[0x43] = 1, area
    if f % 64 == 0 and play: ram[0x12] = ram2[0x12] = 3
    if os.environ.get('CHIPS') and f > 90 and f % 60 == 30:         # weapon chips fall on the ship, each kind up to its top level, and wider shots
        w = rng.choice([0, 1, 2, 3, 4, 5, 6, 7]) if rng.random() < .5 or f < 100 else ram[0x3c] & 7
        for m in (ram, ram2): m[0x12] = 3; m[0x720:0x740] = (0x53, m[0x401], m[0x402], 0, 0, 1) + (0,) * 16 + (w,) + (0,) * 9; m[0x16] = rng.choice([1, 2, 3, 4]) if m is ram else ram[0x16]
    r = l.amiga_frame()
    if r and not (r == 2 and os.environ.get('CHIPS') and os.environ.get('GFX') != '0'):
        print('seed %d frame %d %s %s' % (seed, f, {1: 'STOPPED', 2: 'DIFF'}[r], msg())); sys.exit(1)
    if music == '0' and f > 6:                      # the MSX sound: Paula must play the notes of the sound chip
        h = g(ctypes.c_uint16 * 256, 'hw'); ps = bytes((ctypes.c_ubyte * 16).from_address(ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'slow')) + base - 0xC00000 + syms['psg']))
        for c in range(3):
            tp = ps[2 * c] | (ps[2 * c + 1] & 15) << 8
            if not ps[7] >> c & 1 and tp >= 8 and ps[8 + c] & 15: notes += 1; wrong += h[0x53 + 8 * c] != tp * 16235 >> 10
    if alive and not ram[0x10] & 0x80: play.append(f); areas.add(ram[0x81])
    if f > 60:
        SL=ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'slow')) + base - 0xC00000; CH=ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'chip'))
        bk=ctypes.string_at(SL+syms['bobkey'],1024)
        if f==61 or bk!=oldbk:
            bb=struct.unpack('>I',ctypes.string_at(SL+syms['bobs'],4))[0]
            for e in range(256):
                k=bk[4*e:4*e+4]
                if k!=b'\0\0\0\0' and (f==61 or k!=oldbk[4*e:4*e+4]):
                    c=ctypes.string_at(CH+bb+256*e,136)[:130]
                    if c[:128] not in found: found[c[:128]]=[ram[0x81],f,e,k,0,ctypes.string_at(SL+syms['pal'],32),ram[0x10]]
                    found[c[:128]][4]+=1
            # which objects of the game are where, to know what a shape is
        oldbk=bk
    if f > 2 and (f % 7 == 0 or pic):
        l.picture(A); l.reference(M); shown += 1
        if bytes(A) != bytes(M) and bytes(A).translate(SWAP) != bytes(M):
            d = min(sum(x != y for x, y in zip(q, M)) for q in (bytes(A), bytes(A).translate(SWAP))); badpix[f] = d
            if pic and len(badpix) < 4: save('%sbad%d.png' % (pic, f))
    if os.environ.get('DUMP') and f % int(os.environ['DUMP']) == 0:       # colour numbers and palette of the picture
        l.picture(A); ca, cm = (ctypes.c_ubyte * 48)(), (ctypes.c_ubyte * 48)(); l.colours(ca, cm); open('%s%05d.idx' % (pic, f), 'wb').write(bytes(A) + bytes(ca))
    if pic and f % max(1, N // 6) == N // 6 - 1: save('%s%05d.png' % (pic, f))
import pickle; pickle.dump(found,open(os.environ['OUT'],'wb')); print(seed,N,sorted(areas),len(found)); sys.exit()
