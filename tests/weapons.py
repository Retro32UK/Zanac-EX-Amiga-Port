#!/usr/bin/env python3
"""Each special weapon enlarged, frame by frame: the original above, AGA+ below.   weapons.py outfile [area]    (uses modes.py)"""
import os, subprocess, sys, re
from PIL import Image, ImageDraw
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); out = sys.argv[1]; area = sys.argv[2] if len(sys.argv) > 2 else '1'
F = range(int(os.environ.get('AT', 280)), int(os.environ.get('AT', 280)) + 24, 2); sheet = Image.new('RGB', (30 + 12 * 132, 8 * 270)); dr = ImageDraw.Draw(sheet)
for w in range(8):
    d = R + '/build/wpn%d' % w
    t = subprocess.run([sys.executable, R + '/tests/modes.py', area, str(F[-1] + 5), '1', '11', d], env=dict(os.environ, WPN=os.environ.get('PRE', '') + str(w), WHERE='1', STEP='1'), capture_output=True, text=True).stdout
    at = {int(a): (int(y), int(x)) for a, y, x in re.findall(r'WHERE (\d+) (\d+) (\d+)', t)}; dr.text((2, w * 270 + 60), str(w), fill=(255, 255, 0)); print(w, [l for l in t.splitlines() if 'WHERE' not in l and ' 0 pic' not in l][:4])
    for i, f in enumerate(F):
        if f not in at: continue
        im = Image.open('%s/a%s_%d.png' % (d, area, (f - 40) // 4)); y, x = at[f]
        for k, p in enumerate((0, 4)):
            q = im.crop((p * 336 + 32 + x - 8, (f - 40) % 4 * 250 + 12 + y - 8, p * 336 + 32 + x + 24, (f - 40) % 4 * 250 + 12 + y + 24)).resize((128, 128), 0); sheet.paste(q, (30 + i * 132, w * 270 + k * 132))
sheet.save(out)
