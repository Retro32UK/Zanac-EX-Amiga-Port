"""The lettering of the game itself, 8 x 8: listing/font8.bin was taken from its video memory; the few signs it lacks are drawn to match. Run: build/font8.h"""
import os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); D = open(R + '/listing/font8.bin', 'rb').read()
G = {c: D[8 * i:8 * i + 8] for i, c in enumerate('\xa9ABCDEFGHIJKLMNOPQRSTUVWXYZ.!0123456789')}; G[' '] = bytes(8)
G.update({':': bytes([0, 0x70, 0x70, 0, 0x70, 0x70, 0, 0]), '-': bytes([0, 0, 0, 0x7c, 0x7c, 0, 0, 0]), '+': bytes([0, 0x38, 0x38, 0xfe, 0x38, 0x38, 0, 0]), ',': bytes([0, 0, 0, 0, 0x70, 0x70, 0x30, 0x60]),
          '(': bytes([0x1c, 0x38, 0x70, 0x70, 0x70, 0x38, 0x1c, 0]), ')': bytes([0x70, 0x38, 0x1c, 0x1c, 0x1c, 0x38, 0x70, 0]), ';': bytes([0, 0x70, 0x70, 0, 0x70, 0x70, 0x30, 0x60]),
          '/': bytes([0x0e, 0x0e, 0x1c, 0x38, 0x70, 0xe0, 0xe0, 0]), '@': bytes([0x7c, 0xe2, 0xee, 0xea, 0xee, 0xe0, 0x7c, 0])})
FONT = ' 0123456789:.-!+ABCDEFGHIJKLMNOPQRSTUVWXYZ@/,();'          # in the order of gl_of() in amiga/survive.c
def draw(im, x, y, text, colour, z=1):
    for n, c in enumerate(text):
        for r in range(8):
            for b in range(8):
                if G[c][r] >> (7 - b) & 1:
                    for i in range(z * z): im.putpixel((x + (8 * n + b) * z + i % z, y + r * z + i // z), colour)
def centre(im, y, text, colour, z=1): draw(im, (256 - 8 * z * len(text)) // 2 & ~7, y, text, colour, z)
def options(im, gfx):
    """the first screen: names, then the choices below; the program gives the colours, see screen() in amiga/native.c"""
    centre(im, 16, 'GAME OPTIONS', 7)
    for y, name, choices, c in ((40, 'MUSIC', ('MSX', 'AMIGA', 'METAL'), (9, 10, 1, 15)), (72, 'GRAPHICS', gfx, (11, 12, 5, 3, 2)), (110, 'BULLET HELL', ('OFF', 'ON', 'SURVIVAL'), (13, 14, 15, 12))):
        draw(im, 40, y, name, c[0]); x = 56
        for t, k in zip(choices, c[1:]): draw(im, x, y + 12, t, k); x += 8 * len(t) + 16
    centre(im, 144, 'START', 6); centre(im, 168, 'UP DOWN SELECT  FIRE CHANGE', 4); centre(im, 180, 'IN THE GAME F1 F2 F3  HELP F5', 4); centre(im, 196, 'TITLE: M MUSIC PLAYER  D DEMO', 4)
if __name__ == '__main__':
    open(R + '/build/font8.h', 'w').write('static const u8 glyph8[%d][8] = {%s};\n' % (len(FONT), ', '.join('{%s}' % ', '.join(map(str, G[c])) for c in FONT)))
