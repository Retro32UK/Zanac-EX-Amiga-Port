/* The trainer: a screen in the manner of the old cracktros, before anything else. Written by hand like those: copper bars, stars, a cube in a cube drawn by the blitter,
   sprites on a string, a scroller on a sine and a tune of tiny waves. Two playfields: text in front (plane 1, its shadow in plane 3), cube (2) and stars (4) behind, balls between.
   It works in the display buffers and leaves them empty. The data come from tools/mkcrack.py */
#include "../build/crack.h"
static u8 tr_ships, tr_ammo, tr_gift, tr_skip, tr_area = 1;            /* what was chosen; the shield is `god` */
static u8 *cr_txt, *cr_cube[2], *cr_star, *cr_strip; static u16 *cr_cop[2]; static s8 *cr_wave;
#define CRL 40
#define SCRY 208                                /* the scroller's part of the screen */
static const char cr_scroll[] = "YO! RETRO32 IS BACK ON THE WIRE WITH ZANAC EX PLUS 6 ... FROM THE MSX2 TO YOUR AMIGA, AND IT ONLY TOOK 40 YEARS ...    "
    "NOTHING WAS CRACKED HERE. IT WAS PORTED BY A ROBOT, WHICH IS WORSE ...    PICK YOUR CHEATS, NOBODY IS LOOKING ...    "
    "NOW CALL THE BEST BOARD IN TOWN: RETRO32 BBS ... BBS.RETRO32.COM ... PORT 1137 ... NO LAMERS, NO WAITING FOR MUM TO GET OFF THE PHONE ...    "
    "GREETINGS FLY OUT TO  - TTE -  - FUZION -  - SPAG -  AND ALL THE REAL AMIGA DEVELOPERS WHO COUNT CYCLES AND DO IT PROPERLY. BUY THEIR GAMES! ...    "
    "HELLO TO EVERYBODY WITH A YELLOW A500, A LEAKY CAPACITOR AND A BOX OF DISKS MARKED DO NOT FORMAT ...    "
    "NO GREETINGS TO: DISK 2 OF 11, READ ERRORS, DRIVE CLICK AND THE GURU ...    RESPECT TO COMPILE FOR THE ORIGINAL ...    SPREAD IT, SWAP IT, BUT NEVER SELL IT ...    WRAP!          ";
static u8 rawkey(void) {                        /* a key that went down, or 255 */
    u8 k; u16 d; if (!(CIAA(13) & 8)) return 255;
    k = ~CIAA(12); k = k >> 1 | k << 7; CIAA(14) |= 0x40; for (d = 0; d < 3; ) { u8 l = HW(6) >> 8; while ((HW(6) >> 8 & 255) == l) ; d++; } CIAA(14) &= ~0x40;
    return k & 0x80 ? 255 : k;
}
/* ---- tune */
static struct { u8 tick, step, bar, hit, note, age, bnote, bage, dkind, dage; u16 dper; } cm;
static void crwave(u16 c, u16 n) { HWL(0xa0 + 16 * c) = (u32)cr_wave + 32 * n; HW(0xa4 + 16 * c) = 16; }
static void crtune(void) {                      /* a fiftieth of a second */
    const u8 *s = cr_song + 4 * cm.bar; static u8 f; static const u8 third[2][4] = {{0, 3, 7, 12}, {0, 4, 7, 12}}; u16 v, p; f++;
    if (!cm.tick) {
        u8 n = cr_lead[s[2] * 16 + cm.step], b = cr_bass[cm.step], d = cr_drum[s[3] * 16 + cm.step];
        if (n == 255) cm.age = 200; else if (n) { cm.note = n; cm.age = 0; }
        if (b) { cm.bnote = s[0] + (b == 2 ? 24 : 12); cm.bage = 0; }
        if (d) { cm.dkind = d; cm.dage = 0; HW(0x96) = 8; if (d == 3) { crwave(3, 5); cm.dper = 500; } else { HWL(0xd0) = (u32)cr_wave + 256; HW(0xd4) = 512; cm.dper = d == 2 ? 260 : 130; } HW(0xd6) = cm.dper; cm.hit = 1; }
    }
    if (++cm.tick >= 6) { cm.tick = 0; if (++cm.step >= 16) { cm.step = 0; if (++cm.bar >= CR_BARS) cm.bar = 4; } }
    p = s[0] + 24 + third[s[1]][f & 3]; HW(0xa6) = cr_per[p]; crwave(0, f >> 5 & 3); HW(0xa8) = 14 + (cm.tick < 3 ? 10 : 0);        /* chords, as fast as the eye */
    crwave(1, 4); HW(0xb6) = cr_per[cm.bnote]; v = cm.bage < 14 ? 56 - 3 * cm.bage : 14; HW(0xb8) = v; if (cm.bage < 99) cm.bage++;
    p = cr_per[cm.note]; if (cm.age > 9) p += cr_sin[(u8)(f * 40)] >> 5; crwave(2, 1 + (f >> 4 & 1)); HW(0xc6) = p < 124 ? 124 : p; v = cm.age < 40 ? 44 - (cm.age >> 1) : cm.age < 88 ? 24 - (cm.age - 40 >> 1) : 0; HW(0xc8) = cm.note ? v : 0; if (cm.age < 199) cm.age++;
    v = cm.dkind == 3 ? cm.dage < 12 ? 64 - 5 * cm.dage : 0 : cm.dkind == 2 ? cm.dage < 9 ? 56 - 6 * cm.dage : 0 : cm.dage < 3 ? 26 - 8 * cm.dage : 0; HW(0xd8) = v;
    if (cm.dkind == 3 && cm.dper < 2600) { cm.dper += 170; HW(0xd6) = cm.dper; } if (cm.dage < 99) cm.dage++;
}
/* ---- drawing */
static void crbig(const u8 *g, u16 *d) {        /* a letter twice as large, its corners filled */
    s16 y, x; for (y = 0; y < 8; y++) { u16 u = 0, l = 0, m = g[y] << 1, a = (y ? g[y - 1] : 0) << 1, b = (y < 7 ? g[y + 1] : 0) << 1;
        for (x = 8; x > 0; x--) {
            u8 P = m >> x & 1, A = a >> x & 1, D = b >> x & 1, C = m >> (x + 1) & 1, B = m >> (x - 1) & 1;
            u = u << 2 | (C == A && C != D && A != B ? A : P) << 1 | (A == B && A != C && B != D ? B : P); l = l << 2 | (D == C && D != B && C != A ? C : P) << 1 | (B == D && B != A && D != C ? D : P); }
        *d++ = u; *d++ = l; }
}
static void crtext(const char *t, u16 col, u16 y) { for (; *t; t++, col++) { const u8 *g = glyph8[gl_of(*t)]; u8 *d = cr_txt + mul(y, CRL) + col, r; for (r = 0; r < 8; r++, d += CRL) *d = g[r]; } }
static void crlarge(const char *t, u16 col, u16 y) { u16 q[16], r; for (; *t; t++, col += 2) { u8 *d = cr_txt + mul(y, CRL) + col; crbig(glyph8[gl_of(*t)], q); for (r = 0; r < 16; r++, d += CRL) { d[0] = q[r] >> 8; d[1] = q[r]; } } }
static void crline(u8 *b, s16 x0, s16 y0, s16 x1, s16 y1) {
    s16 dx = x1 - x0, dy = y1 - y0, n, m; u16 o = 1; u8 *a = b + mul(y0, CRL) + (x0 >> 4 << 1);
    u8 l = dx < 0, u = dy < 0; if (l) dx = -dx; if (u) dy = -dy;
    if (dx >= dy) { m = dx; n = dy; o |= 16 | u << 3 | l << 2; } else { m = dy; n = dx; o |= l << 3 | u << 2; }
    if (2 * n - m < 0) o |= 64;
    bwait(); HW(0x40) = (x0 & 15) << 12 | 0x0bca; HW(0x42) = o; HWL(0x44) = 0xffffffff; HW(0x62) = 4 * n; HW(0x64) = 4 * (n - m); HW(0x60) = HW(0x66) = CRL; HW(0x74) = 0x8000; HW(0x72) = 0xffff;
    HWL(0x50) = (u16)(4 * n - 2 * m); HWL(0x48) = (u32)a; HWL(0x54) = (u32)a; HW(0x58) = (u16)(m + 1) << 6 | 2;
}
static s16 sdiv(s32 a, s16 b) { __asm__("divs.w %1,%0" : "+d"(a) : "d"(b) : "cc"); return a; }
static void crcube(u8 *b, u16 f) {              /* a cube inside a cube, corner tied to corner */
    s16 p[16][2]; u16 i, j; u8 ax = f, ay = f + (f >> 1), az = f >> 1; s16 sx = cr_sin[ax], cx = cr_sin[(u8)(ax + 64)], sy = cr_sin[ay], cy = cr_sin[(u8)(ay + 64)], sz = cr_sin[az], cz = cr_sin[(u8)(az + 64)];
    s16 in = 26 + (cr_sin[(u8)(f * 3)] >> 3);
    bwait(); HW(0x40) = 0x0100; HW(0x42) = 0; HW(0x66) = CRL - 24; HWL(0x54) = (u32)b + 40 * CRL + 8; HW(0x58) = 150 << 6 | 12;
    for (i = 0; i < 16; i++) {
        s16 r = i & 8 ? in : 52, x = i & 1 ? r : -r, y = i & 2 ? r : -r, z = i & 4 ? r : -r, t, d;
        t = (s16)(y * cx) - (s16)(z * sx) >> 7; z = (s16)(y * sx) + (s16)(z * cx) >> 7; y = t;
        t = (s16)(x * cy) + (s16)(z * sy) >> 7; z = (s16)(z * cy) - (s16)(x * sy) >> 7; x = t;
        t = (s16)(x * cz) - (s16)(y * sz) >> 7; y = (s16)(x * sz) + (s16)(y * cz) >> 7; x = t;
        d = 280 + z; p[i][0] = 160 + sdiv(x * 190, d); p[i][1] = 115 + sdiv(y * 190, d);
    }
    for (i = 0; i < 16; i++) { for (j = 1; j < 8; j <<= 1) if (!(i & j)) crline(b, p[i][0], p[i][1], p[i | j][0], p[i | j][1]); if (i < 8) crline(b, p[i][0], p[i][1], p[i + 8][0], p[i + 8][1]); }
}
static u16 crmix(u16 a, u16 b, u16 k) {         /* k sixteenths of b */
    u16 j = 16 - k; return ((u16)((a >> 8 & 15) * j + (b >> 8 & 15) * k) >> 4) << 8 | ((u16)((a >> 4 & 15) * j + (b >> 4 & 15) * k) >> 4) << 4 | (u16)((a & 15) * j + (b & 15) * k) >> 4;
}
#define CRW 10                                  /* words a line in the copper list: wait, background, letters, letters over their shadow, shift */
static u16 *crlines(u16 *c) { return c + 54; }  /* the lines begin here */
static void crlist(u16 *c, u8 *cube) {
    u16 *q = c, i, y; static const u16 fix[] = {0x1fc, 0, 0x106, 0x0c00, 0x10c, 0x11, 0x8e, 0x2c81, 0x90, 0x2cc1, 0x92, 0x38, 0x94, 0xd0, 0x100, 0x4600, 0x104, 0x20, 0x108, 0, 0x10a, 0, 0x180, 0, 0x184, 0xe12, 0x192, 0x437, 0x194, 0xbbc, 0x196, 0xbbc};
    u32 pt[4]; pt[0] = (u32)cr_txt; pt[1] = (u32)cube; pt[2] = (u32)cr_txt + 256 * CRL + 2 * CRL; pt[3] = (u32)cr_star;
    for (i = 0; i < sizeof fix / 2; i++) *q++ = fix[i];
    for (i = 0; i < 4; i++) { *q++ = 0xe0 + 4 * i; *q++ = pt[i] >> 16; *q++ = 0xe2 + 4 * i; *q++ = pt[i]; }
    while (q < crlines(c)) { *q++ = 0x1fe; *q++ = 0; }
    for (y = 0; y < 256; y++) {
        if (y == 212) { *q++ = 0xffdf; *q++ = 0xfffe; }
        *q++ = (0x2c + y & 255) << 8 | 7; *q++ = 0xfffe; *q++ = 0x180; *q++ = 0; *q++ = 0x182; *q++ = 0xfff; *q++ = 0x186; *q++ = 0xfff; *q++ = 0x102; *q++ = 0;
        if (y == 60) { u32 a = (u32)cr_txt + 59 * CRL; *q++ = 0xe8; *q++ = a >> 16; *q++ = 0xea; *q++ = a; *q++ = 0x184; *q++ = 0x102; }      /* below the logo the third plane is the shadow of the first */
    }
    *q++ = 0x2c07; *q++ = 0xfffe; *q++ = 0x180; *q++ = 0; *q++ = 0xffff; *q++ = 0xfffe;
}
static u16 *crline_at(u16 *c, u16 y) { return crlines(c) + mul(y, CRW) + (y > 60 ? 6 : 0) + (y >= 212 ? 2 : 0); }
#define NCRS 64
static u8 crack = 1;                            /* the tests put 0 here and go straight on */
static void cracktro(void) {
    static const char *const item[7] = {"F1  UNLIMITED SHIELD", "F2  UNLIMITED SHIPS", "F3  UNLIMITED WEAPON", "F4  EXTRA SHIPS", "F5  N KEY SKIPS A LEVEL", "F6  START AT LEVEL", "SPACE  PLAY ZANAC EX"};
    static const u16 hot[6] = {0xf00, 0xf80, 0xff0, 0x0f0, 0x08f, 0xc0f}, ballc[4][3] = {{0x702, 0xe25, 0xfde}, {0x037, 0x19e, 0xdff}, {0x052, 0x2c4, 0xeff}, {0x740, 0xfa0, 0xffd}};
    u8 *m = buf[0]; u16 i, f = 0, y, at = 0; u32 *d; u16 *spr[8], sx[NCRS], rnd = 0x1234; u8 sy[NCRS], cur = 0, held = 15, last, page = 0, up = 0, go = 0, fine = 0, redraw = 1, flash = 0;
    static u16 rain[96], grad[60];
    cr_txt = m; m += 256 * CRL + 2 * CRL + 60 * CRL; cr_cube[0] = m; m += 256 * CRL; cr_cube[1] = m; m += 256 * CRL; cr_star = m; m += 256 * CRL; m += 4; cr_strip = m; m += 46 * 17;
    cr_cop[0] = (u16 *)m; m += 256 * 2 * CRW + 200; cr_cop[1] = (u16 *)m; m += 256 * 2 * CRW + 200; cr_wave = (s8 *)m; m += 256 + 1024; for (i = 0; i < 8; i++) { spr[i] = (u16 *)m; m += 72; }
    for (d = (u32 *)buf[0], i = 0; i < 20480; i++) *d++ = 0;
    /* waves: four pulses, a saw, a triangle, then noise */
    for (y = 0; y < 4; y++) for (i = 0; i < 32; i++) cr_wave[32 * y + i] = i < 4 + 4 * y ? 100 : -100;
    for (i = 0; i < 32; i++) { cr_wave[128 + i] = 112 - 7 * i; cr_wave[160 + i] = i < 16 ? 15 * i - 112 : 112 - 15 * (i - 16); }
    for (i = 0; i < 1024; i++) { rnd = rnd * 25173 + 13849; cr_wave[256 + i] = rnd >> 8; }
    for (y = 0; y < 56; y++) for (i = 0; i < 11; i++) { *(u16 *)(cr_txt + mul(y + 2, CRL) + 8 + 2 * i) = cr_logo[mul(y, 11) + i]; *(u16 *)(cr_txt + mul(258 + y + 2, CRL) + 8 + 2 * i) = cr_hat[mul(y, 11) + i]; }
    crtext("PRESENTS  ZANAC EX  PLUS 6 TRAINER", 3, 62);
    crtext("CALL NOW", 16, 157); crlarge("RETRO32 BBS", 9, 167); crlarge("BBS.RETRO32.COM", 1, 185); crtext("PORT", 33, 185); crtext("1137", 33, 194);
    for (i = 0; i < 7; i++) crtext(item[i], 6, 76 + 11 * i);
    for (i = 0; i < 8; i++) { for (y = 0; y < 32; y++) spr[i][2 + y] = cr_ball[y]; spr[i][34] = spr[i][35] = 0; }
    for (i = 0; i < NCRS; i++) { rnd = rnd * 25173 + 13849; sx[i] = rnd >> 4 & 1023; if (sx[i] > 639) sx[i] -= 384; sy[i] = (u8)(4 * i + (rnd & 3)); }
    for (i = 0; i < 96; i++) { u16 k = i >> 4; rain[i] = crmix(hot[k], hot[k == 5 ? 0 : k + 1], i & 15); }
    for (i = 0; i < 60; i++) grad[i] = i < 18 ? 0xeef : i < 38 ? crmix(0x02b, 0xdff, (u16)((i - 18) * 16) / (u16)20) : i < 40 ? 0x210 : crmix(0x930, 0xffa, (u16)((i - 40) * 16) / (u16)20);        /* chrome: sky, horizon, desert */
    crlist(cr_cop[0], cr_cube[0]); crlist(cr_cop[1], cr_cube[1]);
    for (i = 0; i < 12; i++) HW(0x1a2 + 2 * i + 2 * (i / 3)) = ballc[i / 3][i % 3];
    HW(0x96) = 15; HW(0x9e) = 0x00ff; for (i = 0; i < 4; i++) { HW(0xa8 + 16 * i) = 0; crwave(i, 0); HW(0xa6 + 16 * i) = 400; }
    CIAA(10) = 0; CIAA(9) = 0; CIAA(8) = 0; last = 0; cm.tick = cm.step = cm.bar = cm.note = 0; cm.bnote = 21;
    wait50(); HWL(0x80) = (u32)cr_cop[0]; HW(0x88) = 0; wait50(); HW(0x96) = 0x83e7;
    while (!go) {
        u16 *c; u8 k, v = 0, t; u16 j;
        wait50(); f++;
        /* the balls, while the beam is above the picture */
        for (i = 0; i < 8; i++) {
            u8 a = f * 2 - 9 * i, b = f * 3 - 11 * i; u16 h = 0x80 + 152 + cr_sin[a] + (cr_sin[(u8)(b + f)] >> 4), w = 0x2c + 104 + ((s16)(cr_sin[b] * 5) >> 3), e = w + 16;
            spr[i][0] = (w & 255) << 8 | h >> 1; spr[i][1] = (e & 255) << 8 | (w >> 8) << 2 | (e >> 8) << 1 | h & 1; HWL(0x120 + 4 * i) = (u32)spr[i];
        }
        t = CIAA(8); for (k = t - last, last = t, k = k > 5 ? 5 : k; k; k--) crtune();
        if (cm.hit) { if (cm.dkind > 1) flash = 6; }
        /* the list that is not on show */
        page ^= 1; c = cr_cop[page];
        for (i = 0; i < 60; i++) { u16 *q = crline_at(c, i), s = 8 + (cr_sin[(u8)(3 * i + 4 * f)] >> 4) ; if (cr_sin[(u8)f] > 0) s = 8; q[3] = 0; q[5] = q[7] = grad[i]; q[9] = s > 15 ? 15 : s; }
        for (i = 0; i < 6; i++) {               /* copper bars swing behind the logo */
            s16 b = 24 + (cr_sin[(u8)(3 * f + 14 * i)] >> 2); static const u8 lum[11] = {3, 6, 9, 12, 14, 16, 14, 12, 9, 6, 3};
            if (b < 0) b = 0; if (b > 48) b = 48; for (j = 0; j < 11; j++) crline_at(c, b + j)[3] = crmix(0, j == 5 ? 0xfff : hot[i], lum[j]);
        }
        for (i = 60; i < 72; i++) { u16 *q = crline_at(c, i); q[5] = q[7] = rain[(u16)(i * 2 + f) % (u16)96]; }
        for (i = 0; i < 7; i++) {               /* the menu; a bar lies under the chosen line */
            static const u16 bar[11] = {0x103, 0x206, 0x309, 0x40c, 0x51e, 0x62f, 0x51e, 0x40c, 0x309, 0x206, 0x103}; u16 *q = crline_at(c, 75 + 11 * i), w = i == cur ? f & 8 ? 0xff4 : 0xfff : i == 6 ? 0x4f8 : 0x8ad;
            for (j = 0; j < 11; j++, q += CRW) { q[3] = i == cur ? bar[j] : 0; q[5] = q[7] = w; }
        }
        for (i = 156; i < 204; i++) { u16 *q = crline_at(c, i), w = i < 166 ? f & 16 ? 0xf33 : 0x511 : rain[(u16)(i + 96 - (f * 2 & 63)) % (u16)96]; q[5] = q[7] = w; }
        for (i = SCRY; i < 256; i++) { u16 *q = crline_at(c, i), z = i - SCRY; q[3] = crmix(0x000, 0x04a, z >> 2); q[5] = q[7] = crmix(rain[(u16)(z + (f >> 1)) % (u16)96], 0xfff, 5); }
        if (flash) flash--; c[27] = crmix(0x326, 0xf5c, flash * 2);              /* the cube jumps with the drums */
        /* cube and pointers */
        crcube(cr_cube[page], f);
        /* stars, three speeds */
        for (i = 0; i < NCRS; i++) { u8 *q = cr_star + mul(sy[i], CRL); u16 x = sx[i] >> 1, sp = 1 + (i % (u16)3) * 2; q[x >> 3] &= ~(0x80 >> (x & 7)); sx[i] += sp; if (sx[i] >= 640) sx[i] -= 640; x = sx[i] >> 1; q[x >> 3] |= 0x80 >> (x & 7); }
        /* the scroller: the strip moves two pixels, then goes out in slices of four */
        bwait(); HW(0x40) = 0xe9f0; HW(0x42) = 0; HWL(0x44) = 0xffffffff; HWL(0x64) = 0; HWL(0x50) = (u32)cr_strip; HWL(0x54) = (u32)cr_strip - 2; HW(0x58) = 16 << 6 | 23;
        if (!fine) { u16 q[16]; char ch = cr_scroll[at++]; if (!cr_scroll[at]) at = 0; crbig(glyph8[gl_of(ch)], q); bwait(); for (i = 0; i < 16; i++) *(u16 *)(cr_strip + 46 * i + 42) = q[i]; }
        fine = fine + 1 & 7;
        bwait(); HW(0x40) = 0x0100; HW(0x66) = 0; HWL(0x54) = (u32)cr_txt + (SCRY + 0L) * CRL; HW(0x58) = 48 << 6 | 20;
        bwait(); HW(0x40) = 0x0bfa; HW(0x64) = 44; HW(0x60) = HW(0x66) = 38;
        { u8 a = f * 3; u16 ms = 0xf000; u32 s = (u32)cr_strip, e = (u32)cr_txt + (SCRY + 16L) * CRL;
          for (i = 0; i < 80; i++) { u32 o = e + (s16)((cr_sin[a] >> 3) * CRL); a += 3; bwait(); HWL(0x44) = (u32)ms << 16 | ms; HWL(0x50) = s; HWL(0x48) = o; HWL(0x54) = o; HW(0x58) = 16 << 6 | 1; ms >>= 4; if (!ms) { ms = 0xf000; s += 2; e += 2; } } }
        bwait(); HWL(0x80) = (u32)c;
        if (cm.hit) { cm.hit = 0; HW(0x96) = 0x8208; }
        /* the choices */
        k = rawkey(); j = HW(0x0c); if (((j >> 1) ^ j) & 0x100) v |= 1; if (((j >> 1) ^ j) & 1) v |= 2; if (j & 0x202) v |= 4; if (pressed()) v |= 8; t = v & ~held; held = v;
        if (k == 0x4c || t & 1) cur = cur ? cur - 1 : 6; if (k == 0x4d || t & 2) cur = cur == 6 ? 0 : cur + 1;
        if (!(v & 8)) up = 1; i = 99; if (k >= 0x50 && k < 0x56) i = cur = k - 0x50; if (k == 0x40) go = 1; if (k == 0x44 || k == 0x4e || k == 0x4f || t & 4 || (t & 8 && up)) i = cur;
        if (i == 0) god ^= 1; if (i == 1) tr_ships ^= 1; if (i == 2) tr_ammo ^= 1; if (i == 3) tr_gift = tr_gift == 0 ? 3 : tr_gift == 3 ? 10 : tr_gift == 10 ? 50 : 0; if (i == 4) tr_skip ^= 1;
        if (i == 5) tr_area = (k == 0x4f || (t & 4 && j & 0x200)) ? tr_area == 1 ? 12 : tr_area - 1 : tr_area == 12 ? 1 : tr_area + 1; if (i == 6 && k != 0x4f && k != 0x4e && !(t & 4)) go = 1;
        if (i < 6 || redraw) {
            char s[4]; const u8 on[5] = {god, tr_ships, tr_ammo, 0, tr_skip}; redraw = 0; bwait(); s[3] = 0;
            for (i = 0; i < 6; i++) { if (i == 3) { s[0] = tr_gift ? '+' : ' '; s[1] = tr_gift > 9 ? '0' + tr_gift / 10 : ' '; s[2] = '0' + tr_gift % 10; } else if (i == 5) { s[0] = ' '; s[1] = tr_area > 9 ? '1' : ' '; s[2] = '0' + tr_area % 10; } crtext(i == 3 || i == 5 ? s : on[i] ? " ON" : "OFF", 31, 76 + 11 * i); }
        }
    }
    for (i = 0; i < 16; i++) { wait50(); HWL(0x80) = (u32)cr_cop[0]; if (!i) { u16 *q = crlines(cr_cop[0]); HW(0x96) = 0x0120; q[0] = 0xffff; q[1] = 0xfffe; } HW(0x180) = crmix(0xfff, 0, i); for (y = 0; y < 4; y++) HW(0xa8 + 16 * y) = 15 - i; }      /* out with a flash */
    HW(0x96) = 0x002f; HW(0x9a) = 0; for (i = 0; i < 8; i++) HWL(0x144 + 8 * i) = 0; HW(0x180) = 0; HW(0x104) = 0; bwait(); while (pressed()) wait50();
    for (d = (u32 *)buf[0], i = 0; i < 20480; i++) *d++ = 0;
}
/* during the game, every picture */
static void trainer(void) {
    static u8 gifted;
    if (!(vr[0] & 0x10)) { gifted = 0; if (tr_area > 1) { Z(0xc04f) = 1; Z(0xc043) = tr_area; } return; }
    if (Z(0xc400) != 0x81 || Z(0xc010) & 0x80) return;
    if (tr_ships | tr_ammo | tr_gift | tr_skip | (tr_area > 1)) cheated = 1;
    if (bhell != 2 && !gifted) { u8 n; gifted = 1; if (tr_gift) { Z(0xc012) += tr_gift; n = Z(0xc012) - 1; for (u8 i = 0; i < 2; i++) { const u8 *g = glyph8[gl_of('0' + (i ? n % (u16)10 : n / (u16)10))]; u8 *q = vram + 0x1e0L * VL + 11 + i, r, p; for (r = 0; r < 8; r++, q += VL) for (p = 0; p < 4; p++) q[32 * p] = p == 2 && (i || n > 9) ? g[r] : 0; } } }
    if (tr_ships && bhell != 2 && Z(0xc012) < 3) Z(0xc012) = 3;
    if (tr_ammo) { u8 w = Z(0xc03c); if (w && w != 4 && w != 5 && Z(0xc03e) < 20) Z(0xc03e) = 20; }
}
