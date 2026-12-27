#!/usr/bin/env python3
"""The Amiga disk's code against the MSX original: game state and picture after every frame.   amiga.py [seed] [frames] [area] [png prefix]"""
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
if os.environ.get('GFX', '1') != '0': g(ctypes.c_int, 'crowds').value = 0       # Amiga graphics show every sprite: the game is never told that a line has too many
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
word = lambda a: rom[a - 0x8000] | rom[a - 0x7fff] << 8
asked = []; first = {i: word(word(0xad86 + 2 * i) + 9) for i in (6, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 34)}        # where the notes of each effect begin
for f in range(N):
    if music is not None and f == 2: poke('amode', int(music))
    if f == 2: poke('asmsx', 1)                     # the weapon that runs round the ship: as fast as on the MSX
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
    for v in (3, 4):                                # a sound effect the MSX is about to begin
        b = 0x10c + 32 * v
        if f > 6 and ram[b] and not ram[b + 10] and ram[b + 13] == 1 and ram[b + 26] in first and ram[b + 7] | ram[b + 8] << 8 == first[ram[b + 26]]: asked.append((f, v - 1, ram[b + 26]))
    r = l.amiga_frame()
    if r == 1 or r and not os.environ.get('LOOSE'):
        print('seed %d frame %d %s %s' % (seed, f, {1: 'STOPPED', 2: 'DIFF'}[r], msg())); sys.exit(1)
    if music == '0' and f > 6:                      # the MSX sound: Paula must play the notes of the sound chip
        h = g(ctypes.c_uint16 * 256, 'hw'); ps = bytes((ctypes.c_ubyte * 16).from_address(ctypes.addressof(g(ctypes.c_ubyte * 0x80000, 'slow')) + base - 0xC00000 + syms['psg']))
        for c in range(3):
            tp = ps[2 * c] | (ps[2 * c + 1] & 15) << 8
            if not ps[7] >> c & 1 and tp >= 8 and ps[8 + c] & 15: notes += 1; wrong += h[0x53 + 8 * c] != tp * 16235 >> 10
    if alive and not ram[0x10] & 0x80: play.append(f); areas.add(ram[0x81])
    if f > 2 and (f % 7 == 0 or pic):
        l.picture(A); l.reference(M); shown += 1
        if bytes(A) != bytes(M) and bytes(A).translate(SWAP) != bytes(M):
            d = min(sum(x != y for x, y in zip(q, M)) for q in (bytes(A), bytes(A).translate(SWAP))); badpix[f] = d
            if pic and len(badpix) < 4: save('%sbad%d.png' % (pic, f))
    if os.environ.get('DUMP') and f % int(os.environ['DUMP']) == 0:       # colour numbers and palette of the picture
        l.picture(A); ca, cm = (ctypes.c_ubyte * 48)(), (ctypes.c_ubyte * 48)(); l.colours(ca, cm); open('%s%05d.idx' % (pic, f), 'wb').write(bytes(A) + bytes(ca))
    if pic and f % max(1, N // 6) == N // 6 - 1: save('%s%05d.png' % (pic, f))
q = lambda a, x: sorted(a)[min(len(a) - 1, int(len(a) * x))]
print('seed %d: %d frames, state identical; %d in play, areas %s; pictures compared %d, different %d %s; trouble %d' % (seed, N, len(play), sorted(areas), shown, len(badpix), list(badpix.items())[:8], trouble()))
if music == '0':
    print('  MSX sound: %d notes, %d with the wrong pitch' % (notes, wrong))
    if wrong * 50 > notes: sys.exit(1)
if play:
    cv, cr = g(ctypes.c_uint32 * 200000, 'cyc_vbl'), g(ctypes.c_uint32 * 200000, 'cyc_run')
    for n, v in (('interrupt', [cv[f] for f in play]), ('logic', [cr[f] for f in play]), ('total', [cv[f] + cr[f] for f in play])):
        print('  68000 %-9s median %6d  95%% %6d  99%% %6d  max %6d' % (n, q(v, .5), q(v, .95), q(v, .99), max(v)))
    print('  blits a frame %.0f, words %.0f' % (g(ctypes.c_long, 'blits').value / N, g(ctypes.c_long, 'blitw').value / N))
    if os.environ.get('PROF'):
        names = sorted((a + base, n) for n, a in syms.items() if a < syms['image_banks'])
        ns = g(ctypes.c_int, 'nslow').value; tot = {}
        for w, k in (('prof_all', N), ('prof_slow', max(1, ns))):
            P = g(ctypes.c_uint32 * 0x40000, w); j = 0
            for i in range(0x20000):
                if P[i]:
                    while j + 1 < len(names) and names[j + 1][0] <= 0xc00000 + 2 * i: j += 1
                    tot.setdefault(names[j][1], {}).setdefault(w, 0); tot[names[j][1]][w] += P[i] / k
        print('  slow frames', ns)
        for n, v in sorted(tot.items(), key=lambda x: -x[1].get('prof_slow', 0))[:34]: print('   %7d in slow frames, %6d average  %s' % (v.get('prof_slow', 0), v.get('prof_all', 0), n))

# the sound effects: each one the MSX plays must begin on its channel within a picture, unless one that matters more is sounding there
if music != '0':
    lg = g(ctypes.c_uint32 * 5 * 200000, 'alog'); log = [tuple(lg[i]) for i in range(g(ctypes.c_int, 'nalog').value)]
    hd = open(B + '/sfx.head', 'rb').read(); tab = [struct.unpack_from('>IHHHBB', hd, 8 + 12 * i) for i in range(16)]
    names = 'shot1 shot2 shot3 zap wall kill ground big death bomb ping spit plasma power up down'.split()
    use = {6: 'zap', 13: 'shot1', 14: 'shot2', 15: 'shot3', 16: 'death', 17: 'kill', 18: 'ground', 19: 'bomb', 20: 'ping', 21: 'spit', 22: 'plasma', 23: 'power', 24: 'wall', 34: 'wall'}
    sfx0 = 0x10000 + 0x10000 + 2 * 256 * 160 + 0x10000 + 1024 + 40 * 256 + 4100 + os.path.getsize(B + '/samples.bin') - os.path.getsize(B + '/samples.head'); begun = {}; heard = collections.Counter(); held = collections.Counter(); lost = []; music23 = 0
    for fr, c, a, p, v in log:
        k = [n for n, t in zip(names, tab) if t[0] + sfx0 == a and p == t[2]]
        if k: begun.setdefault(c, []).append((fr, k[0])); heard[k[0]] += 1
        elif c > 1: music23 += 1
    for fr, c, i in asked:
        if i not in use: continue
        w = {use[i]} | ({'big'} if i in (17, 18) else set()) | ({'up', 'down'} if i in (18, 24) else set())
        if any(0 <= x - fr <= 1 and n in w for cc in begun for x, n in begun[cc]): continue
        if any(0 < fr - x < 14 and n == use[i] for x, n in begun.get(c, [])): held[use[i]] += 1; continue          # the same one has just begun
        if i in (18, 24) and any(0 < fr - x < 14 and n in ('up', 'down') for x, n in begun.get(c, [])): held['menu'] += 1; continue
        pr = tab[names.index(use[i])][5]
        if any(0 <= fr - x + 1 <= tab[names.index(n)][3] and tab[names.index(n)][5] > pr for x, n in begun.get(c, [])) or any(x == fr and cc == c and u != i for x, cc, u in asked): held[use[i]] += 1
        else: lost.append((fr, c, use[i]))
    print('effects: asked %d, begun %s, held back %s, lost %d %s; music notes on their channels %d' % (len([1 for a in asked if a[2] in use]), dict(heard), dict(held), len(lost), lost[:6], music23))
    if len(lost) * 100 > len(asked): sys.exit(1)

# the soundtrack: every sample started by the player must be the next one of the arrangement, on its frame
if music != '0':
    lg = g(ctypes.c_uint32 * 5 * 200000, 'alog'); log = [tuple(lg[i]) for i in range(g(ctypes.c_int, 'nalog').value)]
    sl = bytes(g(ctypes.c_ubyte * 0x80000, 'slow')); off = lambda n: base - 0xC00000 + syms[n]
    mb = open(B + '/music.bin', 'rb').read(); sb = open(B + '/samples.bin', 'rb').read(); n = struct.unpack_from('>H', sb)[0]
    at = {struct.unpack_from('>I', sl, off('samples_bin') + 4 + 12 * i)[0]: i + 1 for i in range(n)}
    tun = {}; pt = struct.unpack_from('>I', mb, 144)[0]
    for t in range(36):
        o = struct.unpack_from('>I', mb, 4 * t)[0]
        if o:
            rows, loop = struct.unpack_from('>HH', mb, o); tun[t] = rows, loop, [[(i, v, p) for c in range(4) for i, n in [mb[o + 4 + 8 * r + 2 * c:][:2]] for p, v in [struct.unpack_from('>HH', mb, pt + 4 * n)]] for r in range(rows)]
    by = collections.defaultdict(list)
    for fr, c, a, p, v in log:
        if c < 2 and a in at: by[c].append((fr, at[a], p))
    good = sum(1 for c in by for x in by[c]); ok = 0; which = collections.Counter()
    for c in (0, 1):                                # leads and basses are never interrupted by effects
        ev = by[c]; i = 0
        while i < len(ev):
            best = (0, None)
            for t, (rows, loop, cells) in tun.items():
                for r0 in [r for r in range(rows) if cells[r][c][0] == ev[i][1] and cells[r][c][2] == ev[i][2]]:
                    k, r, fr = i, r0, ev[i][0]
                    while k < len(ev):
                        if ev[k][0] != fr or cells[r][c][0] != ev[k][1] or cells[r][c][2] != ev[k][2]: break
                        k += 1
                        while k < len(ev):
                            r = r + 1 if r + 1 < rows else loop; fr += 6
                            if cells[r][c][0] not in (0, 255) or fr > ev[k][0]: break
                    if k - i > best[0]: best = (k - i, t)
            i += max(1, best[0]); ok += best[0] if best[0] > 3 else 0; which[best[1]] += best[0]
    print('  soundtrack: %d samples started, %d of %d lead and bass notes in their place and on time, tunes %s' % (len(log), ok, good, dict(which)))

if os.environ.get('HOT'):                       # HOT=render,bob: the 68000 cycles of each instruction in frames that take too long
    dis = subprocess.check_output(['m68k-linux-gnu-objdump', '-d', '--no-show-raw-insn', B + '/am0.elf'], text=True)
    P = g(ctypes.c_uint32 * 0x40000, 'prof_slow'); ns = max(1, g(ctypes.c_int, 'nslow').value)
    for fn in os.environ['HOT'].split(','):
        i = dis.index('<%s>:' % fn); print('---', fn)
        for ln in dis[i:dis.index('\n\n', i)].splitlines()[1:]:
            if ':' not in ln: continue
            pc = int(ln.split(':')[0], 16); print('%6d %s' % (P[(pc + base - 0xC00000) >> 1] // ns, ln.strip()))
