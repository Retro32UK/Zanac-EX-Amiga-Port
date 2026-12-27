#!/usr/bin/env python3
"""The sound of slop hitting the page: build/slop.bin, 8 bits at 11 kHz. All of it in the first moment, when the stamp lands: a crack, a wet slap, a thump; then three quiet drips."""
import math, os, random, sys, wave
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); SR = 3546895 / 322; N = int(.95 * SR) & ~3
random.seed(32); out = [0.0] * N
def add(t0, dur, f):
    a = int(t0 * SR)
    for i in range(min(int(dur * SR), N - a)): out[a + i] += f(i / SR)
def wet(t0, dur, f0, f1, q, amp, wob=0, rate=0, att=.004):       # noise through a mouth that opens and closes
    lo = bp = 0.0; a = int(t0 * SR); n = int(dur * SR)
    for i in range(min(n, N - a)):
        u = i / n; f = f0 * (f1 / f0) ** u * (1 + wob * math.sin(2 * math.pi * rate * i / SR)); k = 2 * math.sin(math.pi * min(f, SR / 7) / SR)
        lo += k * bp; hp = random.uniform(-1, 1) - lo - bp / q; bp += k * hp
        e = min(1, i / SR / att) * (1 - u) ** 1.6 * (1 if not rate else .35 + .65 * max(0, math.sin(2 * math.pi * rate * i / SR + 1)))
        out[a + i] += amp * bp * e
def bubble(t0, f0, f1, dur, amp):
    p = 0.0; a = int(t0 * SR); n = int(dur * SR)
    for i in range(min(n, N - a)):
        u = i / n; p += 2 * math.pi * (f0 + (f1 - f0) * u ** 2) / SR; out[a + i] += amp * (math.sin(p) + .25 * math.sin(2 * p)) * math.sin(math.pi * u) ** .6 * (1 - .5 * u)
ph = [0.0]
def thump(t): ph[0] += 2 * math.pi * (48 + 130 * math.exp(-t * 22)) / SR; return 1.1 * math.sin(ph[0]) * math.exp(-t * 11)
add(0, .22, lambda t: .9 * thump(t) * math.exp(-t * 9))
add(0, .03, lambda t: 1.5 * random.uniform(-1, 1) * math.exp(-t * 130))                      # the crack: the first thing one hears
wet(0, .13, 2600, 500, 1.6, 1.7, att=.0005); wet(0, .24, 950, 260, 3.5, 1.0, att=.001)
for t, a, b, d, v in ((.33, 190, 520, .06, .16), (.50, 260, 760, .05, .12), (.74, 210, 620, .06, .10)): bubble(t, a, b, d, v)
m = max(abs(math.tanh(1.3 * v)) for v in out)
o = [int(max(-127, min(127, 124 * math.tanh(1.3 * v) / m * min(1, (N - 1 - i) / 300)))) for i, v in enumerate(out)]
o[0] = o[1] = 0
open(R + '/build/slop.bin', 'wb').write(bytes(v & 255 for v in o))
if len(sys.argv) > 1:
    w = wave.open(sys.argv[1], 'wb'); w.setparams((1, 1, int(SR), 0, 'NONE', '')); w.writeframes(bytes(v + 128 for v in o)); w.close()
