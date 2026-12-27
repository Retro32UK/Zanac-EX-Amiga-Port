"""Shows shapes that have no painted picture yet: seenew.py pickle out.png  (pickle: a list of (128 bytes, times seen, areas))"""
import pickle, sys, os; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import numpy as np; from PIL import Image, ImageDraw; import mkart
C = [0, 0xff2200, 0x3030ff, 0x505050, 0xff6622, 0x22bbff, 0xffdd00, 0xffffff, 0x992200, 0x909000, 0xa000a0, 0x00a0a0, 0x00ff00, 0xff00ff, 0xffb0b0, 0x80ff80]
new = pickle.load(open(sys.argv[1], 'rb')); n = 16; im = Image.new('RGB', (n * 100, (len(new) + n - 1) // n * 116), (40, 44, 60)); d = ImageDraw.Draw(im)
for i, (b, c, w) in enumerate(new):
    q = mkart.shape(b); a = np.array([[[v >> 16, v >> 8 & 255, v & 255] for v in (C[k] if k else 0x282c3c for k in r)] for r in q], np.uint8)
    x, y = i % n * 100 + 2, i // n * 116 + 2; im.paste(Image.fromarray(a).resize((96, 96), 0), (x, y)); d.text((x, y + 98), '%d x%d %s' % (i, c, ''.join(map(str, w))[:8]), fill=(255, 255, 0))
im.save(sys.argv[2])
