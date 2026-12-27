/* The third kind of graphics, for the AGA chips of the A1200 and A4000. The game still draws into "vram"; here its picture gets
   eight bitplanes instead of four, and with them 24-bit colours that depend on what a pixel belongs to:
     planes 1-4  the game's own colour number
     planes 5-6  a backdrop, 0 to 2, that scrolls at its own speed. It shows where the ground has its "nothing" colour, and gives the
                 rest of the ground a little light and shade. 3 is the ground in the light of a fire. That is also where the colours
                 of the hardware sprites are, for objects with plane 7: so plane 5 is wiped under objects that are in the light
     plane 7     on the ground: shadow; on an object: sixteen more colours, the same all the time (OWN in tools/mkart.py)
     plane 8     an object, so that objects have a palette of their own
   One copper list for each of two buffers, all colours in it. The title is made of two playfields of 16 colours. */
#define AL 240                                  /* bytes a line: 6 planes of 40 */
#define NSTEP 98                                /* every second line a new set of colours */
#define STEPW (2 + 12 + 144 + 8)               /* wait; pointers, where the buffer wraps; colours; a pause */
#define APART(n) (aga + ((u32 *)aga)[n])
struct rgb { u8 r, g, b; };
struct piece { s16 x, y, vx, vy; u8 age, life, kind, spare; };  /* 1/64 pixels; kind 1 fire, 2 weather */
#define NPART 200
#define NOLD 700
#define BIGN 11
#define SMALLN 10                               /* steps of the explosions of 48 x 48 and 32 x 32 */
/* ---- the queue of the blitter: arender() only writes down what is to be drawn. The blitter starts at once, and whenever it is done its
   interrupt gives it the next piece, while the processor is back at the game. Work for the processor that must come in between
   (the single dots) and the change to the new picture wait in the same queue. */
#define QMAX 230
static u32 LATE queue[QMAX][9]; static u32 (*volatile qin)[9], (*volatile qout)[9];
static void qstep(void) {                       /* the blitter is free */
    const u32 *e = *qout; volatile u32 *h = (volatile u32 *)0xdff040;
    if (qout == qin) { qon = 0; HW(0x9a) = 0x0040; return; }
    qout++;
    if (!e[8]) { ((void (*)(u32))e[0])(e[1]); return; }
    h[0] = e[0]; h[1] = e[1]; h[2] = e[2]; h[3] = e[3]; h[4] = e[4]; h[5] = e[5]; h[8] = e[6]; h[9] = e[7]; HW(0x58) = e[8];
}
__attribute__((noipa)) void qnext(void) { HW(0x9c) = 0x0040; while (qon && !(HW(2) & 0x4000)) qstep(); }
__attribute__((noipa)) void qdrain(void) {                             /* also from the main program: then no interrupt may come in between */
    u16 sr; asm volatile("move.w %%sr,%0" : "=d"(sr)); if (!(sr & 0x700)) asm volatile("move.w #0x2300,%%sr" : : : "cc", "memory");
    while (qon) if (!(HW(2) & 0x4000)) qstep();
    asm volatile("move.w %0,%%sr" : : "d"(sr) : "cc", "memory");
}
/* control words, masks, sources C, B, A, target; modulos of C and B, of A and D */
static void put(u32 con, u32 mask, u32 c, u32 b, u32 a, u32 d, u32 cb, u32 ad, u16 size) {
    u32 *e;
    if (qin == qout && size && !(HW(2) & 0x4000)) {     /* nothing waits: straight to the blitter */
        volatile u32 *h = (volatile u32 *)0xdff040; h[0] = con; h[1] = mask; h[2] = c; h[3] = b; h[4] = a; h[5] = d; h[8] = cb; h[9] = ad; HW(0x58) = size; qon = 1; return;
    }
    if (qin == queue + QMAX) { qdrain(); qin = qout = queue; }
    e = *qin; e[0] = con; e[1] = mask; e[2] = c; e[3] = b; e[4] = a; e[5] = d; e[6] = cb; e[7] = ad; e[8] = size; qin++; qon = 1;
    if (!(HW(2) & 0x4000)) qstep();
}
#define QCOPY(a, d, ad, size) put(0x09f00000, 0xffffffff, 0, 0, (u32)(a), (u32)(d), 0, ad, size)
#define QCALL(f, arg) put((u32)(f), arg, 0, 0, 0, 0, 0, 0, 0)
static void qshow(u32 l) { HWL(0x80) = l; SWAPPED(); }
static u8 *abuf[2], *aground, *abob, *aback, *aorig; static u16 *al[2]; static u8 an, gtail;
extern struct old aold[2][300]; static u16 anold[2];
static u16 asprite, abgp, afgp, acon1, acon0, acon0b, afm, apal, astep, apanel; /* places in the lists */
static u8 agrad[2], awrap[2] = {255, 255}, akind; static s16 abpos; static u8 ascroll; static const u8 *aarea;
static struct rgb LATE awc[4][NSTEP];
static u8 *alight; static const u8 *aart, *aglow, *anow; static u8 *ablast; static struct { u8 y, h; } bbox[21]; static u8 apic = 255; static u16 abrow;
static struct glw { u16 row, xb, h, w; s16 x, r; } lit[2][4] LATE; static u8 nlit[2];      /* what of the backdrop is lit, for each buffer */
static struct { s16 x, y; s8 age; u8 big, id; } bang[6];        /* explosions */
static struct { u16 row; u16 xb; u8 n, w; } wold[2][14] LATE; static u8 nwold[2];
static u16 *part; static u16 *pold[2]; static u16 npold[2];
static const u16 *ainfo; static u16 *atl;

static struct rgb arich(u16 c) {                /* 512 colours of the MSX, less raw */
    s16 r = (c >> 8) * 17, g = (c >> 4 & 15) * 17, b = (c & 15) * 17; struct rgb o;
    if (b > 2 * (r + g)) { g += b >> 2; b -= b >> 4; r -= r >> 3; } else if (r > g + b + 48) { g += r >> 3; b += r >> 5; }
    o.r = r > 255 ? 255 : r; o.g = g > 255 ? 255 : g; o.b = b > 255 ? 255 : b; return o;
}
#define HI(c) ((u16)((c).r >> 4) << 8 | (c).g & 0xf0 | (c).b >> 4)
#define LO(c) ((u16)((c).r & 15) << 8 | ((c).g & 15) << 4 | (c).b & 15)
__attribute__((noipa)) static void aset(u16 i, struct rgb c, u16 *l) { u16 *q = l + apal + 132 * (i >> 5) + 3 + 2 * (i & 31); q[0] = HI(c); q[66] = LO(c); }
static struct rgb scale(struct rgb c, u16 f, u16 add) {   /* f / 256 */
    u16 r = ((u32)mul(c.r, f) >> 8) + add, g = ((u32)mul(c.g, f) >> 8) + add, b = ((u32)mul(c.b, f) >> 8) + add; c.r = r > 255 ? 255 : r; c.g = g > 255 ? 255 : g; c.b = b > 255 ? 255 : b; return c;
}
static struct rgb warm(struct rgb c, u16 f) {    /* in the light of a fire */
    u16 r = c.r, g = c.g, b = c.b, y = (u16)(2 * r + 5 * g + b) >> 3;       /* orange whatever the ground's own colour: mostly its brightness counts */
    if (f == 1) { r += (r >> 2) + (y >> 2) + 36; g += (g >> 3) + 14; b -= b >> 3; } else { r = (r >> 1) + y + 116; g = (g >> 1) + (y >> 1) + 48; b = (b >> 2) + (y >> 3) + 6; }
    c.r = r > 255 ? 255 : r; c.g = g > 255 ? 255 : g; c.b = b > 255 ? 255 : b; return c;
}
static void apointer(u16 i, u32 a) { u16 n; for (n = 0; n < 2; n++) { u16 *q = al[n] + asprite + 4 * i; q[1] = a >> 16; q[3] = a; } }
static void aspritecolours(u16 a, u16 b, u16 c) {
    u16 n, i; for (n = 0; n < 2; n++) for (i = 240; i < 256; i += 4) { struct rgb x; u16 k, v; for (k = 1; k < 4; k++) { v = k == 1 ? a : k == 2 ? b : c; x.r = (v >> 8) * 17; x.g = (v >> 4 & 15) * 17; x.b = (v & 15) * 17; aset(i + k, x, al[n]); } }
}
/* the clouds: a faint veil, which fades with everything else */
static void amist(struct rgb g) {
    { u16 y = (g.r + g.g + g.g + g.b) >> 2; g.r = (3 * g.r + y) >> 2; g.g = (3 * g.g + y) >> 2; g.b = (3 * g.b + y) >> 2; }      /* as bright as the ground, but a little grey: other ground may be under it as well */
    const u16 *t = cloudc[akind]; u16 n, i, k; if (akind > 10 || !t[0]) return;
    for (k = 0; k < 3; k++) { struct rgb x; static const u8 s[3] = {3, 5, 7}; u16 v = t[k], f = s[k] * (pal[7] & 15); x.r = (u16)((v >> 8) * 17 * f) >> 8; x.g = (u16)((v >> 4 & 15) * 17 * f) >> 8; x.b = (u16)((v & 15) * 17 * f) >> 8;
        { u16 up = 9 + 11 * k, a; a = g.r + up; if (a > 255) a = 255; if (x.r < a) x.r = a; a = g.g + up; if (a > 255) a = 255; if (x.g < a) x.g = a; a = g.b + up; if (a > 255) a = 255; if (x.b < a) x.b = a; }      /* never darker than the ground */
        for (n = 0; n < 2; n++) for (i = 241 + k; i < 256; i += 4) aset(i, x, al[n]); }
}
__attribute__((noipa)) static void ashake(u16 v) { al[0][acon1] = al[1][acon1] = v; }
__attribute__((noipa)) static void afmode(u16 v) { if (v > 3) wide = 1; al[0][afm] = al[1][afm] = v; }
/* a step of the gradients: three colours of the ground and the one the backdrop shows through, each on the three kinds of backdrop, light and in shadow */
static struct rgb gbase[4]; static u8 gnum[4];
static u8 LATE darkg[256], LATE darkb[256];        /* a value in shadow: times 152 / 256, 200 / 256 */
static void agradient(u16 *l, u16 k) {
    u16 *q = l + astep + (u16)mul(k, STEPW) + 2 + 12, s, i, b, j, f = 176 + (u16)(k * 3 >> 2), haze = k < 60 ? (60 - k) >> 1 : 0, hi[2][16], lo[2][16]; struct rgb c[4], d;
    u8 hole = gnum[3] < 16 && pal[gnum[3]] && pal[gnum[3]] == pal[gnum[0]];      /* the game has filled the depths with the colour of the ground: no backdrop there */
    if (!darkg[255]) for (i = 0; i < 256; i++) { darkg[i] = (u16)(i * 152) >> 8; darkb[i] = (u16)(i * 200) >> 8; }
    for (i = 0; i < 4; i++) {
        const u8 *t = i == 3 && !hole ? darkb : darkg; u16 *h = hi[0] + i, *o = lo[0] + i;
        if (i < 3 || hole) {
            d = scale(gbase[i < 3 ? i : 0], f, 0); { u16 v = d.b + haze; d.b = v > 255 ? 255 : v; d.g += (255 - d.g) * (haze >> 1) >> 8; }
            if (PLUS) { c[0] = scale(d, 206, 0); c[1] = scale(d, 246, 0); c[2] = warm(d, 1); c[3] = warm(d, 2); }
            else { c[0] = d; c[1] = c[2] = scale(d, 284, 5); c[3] = warm(d, 2); }
        } else for (b = 0; b < 4; b++) c[b] = awc[b][k];
        for (b = 0; b < 4; b++, h += 4, o += 4) {       /* all of it looked up: this has to be done for every second line when the ground changes its colours */
            u16 r = c[b].r, g = c[b].g, v = c[b].b; h[0] = (r >> 4) << 8 | (g & 0xf0) | v >> 4; o[0] = (r & 15) << 8 | (g & 15) << 4 | (v & 15);
            r = t[r]; g = t[g]; v = t[v]; h[16] = (r >> 4) << 8 | (g & 0xf0) | v >> 4; o[16] = (r & 15) << 8 | (g & 15) << 4 | (v & 15);
        }
    }
    for (s = 0; s < 2; s++) for (b = 0; b < 2; b++) {   /* the four banks of 32 colours these are in: backdrop 0 and 1, then 2 and 3 */
        const u16 *h = hi[s] + 8 * b, *o = lo[s] + 8 * b; u16 *z = q + 2;
        q[1] = 0xa0 | (u16)(2 * s + b) << 13; q[19] = q[1] | 0x200;
        for (j = 0; j < 2; j++) for (i = 0; i < 4; i++, z += 2) {
            u16 v = *h++, reg = gnum[i] == 255 ? 0x1fe : 0x180 + 2 * (gnum[i] + 16 * j);
            z[18] = reg; z[19] = *o++; z[0] = k && v == z[1 - STEPW] ? 0x1fe : reg; z[1] = v;       /* setting the upper half upsets the lower for a moment, and these are in sight: only when it must be */
            if (!k && gnum[i] != 255) { u16 n = gnum[i] + 32 * b + 16 * j + 64 * s, *p = l + apal + 132 * (n >> 5) + 3 + 2 * (n & 31); p[0] = v; p[66] = z[19]; }
        }
        q += 36;
    }
}
static const u8 own[16][3] = { {0x0a, 0x0c, 0x1a}, {0x1c, 0x26, 0x42}, {0x38, 0x4c, 0x70}, {0x64, 0x80, 0xa6}, {0x9c, 0xb8, 0xd8}, {0xd6, 0xe8, 0xf6}, {0x0c, 0x34, 0x80}, {0x16, 0x70, 0xcc},
    {0x88, 0xe2, 0xff}, {0x38, 0x0a, 0x0a}, {0x9c, 0x2c, 0x10}, {0xff, 0xac, 0x68}, {0x6e, 0x3c, 0x0a}, {0xc4, 0x86, 0x0e}, {0xff, 0xf2, 0x9a}, {0x2a, 0x9c, 0xe8} };
#define PANELW 22                               /* words of the list for each line of the panel */
static const u8 steel[16][3] = { {150, 176, 220}, {70, 94, 150}, {40, 56, 110}, {32, 46, 98}, {25, 37, 86}, {19, 29, 74}, {15, 23, 62}, {12, 18, 52}, {34, 48, 100}, {27, 39, 86}, {21, 31, 72}, {16, 24, 60}, {12, 18, 48}, {8, 12, 36}, {0}, {0} };
static const u8 letters[8][9] = { {255, 255, 255, 255, 226, 132, 255, 255, 205}, {240, 247, 255, 255, 202, 84, 255, 250, 150}, {212, 230, 255, 255, 174, 48, 255, 238, 90}, {176, 204, 248, 250, 142, 24, 250, 214, 40}, {136, 168, 222, 216, 104, 12, 222, 170, 16},
    {198, 218, 250, 255, 150, 40, 255, 214, 60}, {236, 245, 255, 255, 190, 84, 255, 240, 120}, {255, 255, 255, 255, 214, 120, 255, 252, 170} };       /* chrome, gold and yellow, top to bottom */
static struct rgb neon;
static void panelline(u16 *l, u16 k, u16 more) {        /* more: a glint passes */
    u16 *q = l + apanel + PANELW * k, i; const u8 *p = steel[k], *t = letters[k & 7]; u16 f = (u16)((u16)((pal[7] >> 8) + (pal[7] >> 4 & 15) + (pal[7] & 15)) << 8) / (u16)45; struct rgb c;
    c.r = p[0]; c.g = p[1]; c.b = p[2]; if (k == 14) c = neon; c = scale(c, 256, k < 14 ? more : 0); q[5] = HI(c); q[15] = LO(c);
    for (i = 0; i < 3; i++, t += 3) { c.r = t[0]; c.g = t[1]; c.b = t[2]; c = scale(c, f, 0); q[7 + 2 * i] = HI(c); q[17 + 2 * i] = LO(c); }
}
static void apalette(u16 *l, u16 m) {           /* the colours that are the same all the way down */
    u16 n, b;
    for (n = 0; n < 16; n++) if (m >> n & 1) {
        struct rgb c = arich(n || vr[8] & 0x20 ? pal[n] : pal[vr[7] & 15]), dim = scale(c, 152, 0);
        u8 g = n == gnum[0] || n == gnum[1] || n == gnum[2] || n == gnum[3];
        for (b = 0; b < 4; b++) {
            struct rgb e = c; if (PLUS && !(!b && (n == 6 || n == 8 || n == 10))) e = b == 0 ? scale(c, 206, 0) : b == 1 ? scale(c, 246, 0) : warm(c, b - 1); else if (b == 3) e = warm(c, 2);
            if (!g) { aset(n + 16 * b, e, l); aset(n + 16 * b + 64, PLUS || b == 3 ? scale(e, 152, 0) : dim, l); }
            aset(n + 16 * b + 128, c, l);
        }
        if (n == 7) { u16 v = pal[7], f = (u16)(((v >> 8) + (v >> 4 & 15) + (v & 15)) << 8) / (u16)45, z; for (z = 0; z < 16; z++) { struct rgb e; e.r = own[z][0]; e.g = own[z][1]; e.b = own[z][2]; e = scale(e, f, 0); for (b = 0; b < 3; b++) aset(z + 16 * b + 192, e, l); } }
        if (n == 7) { static u16 was[2] = {0xffff, 0xffff}; u16 z = l == al[1]; if (was[z] != pal[7]) { was[z] = pal[7]; for (b = 0; b < 16; b++) panelline(l, b, 0); } }
    }
}
void light_init(void *f); void light_back(void *f, const u8 *pic, long mist); void light_clear(void *f, u32 level); void light_add(void *f, long x, long y, long r, long power); void light_ring(void *f, long x, long y, long r, long power); void light_dot(void *f, long x, long y, long power); void light_draw(void *f, u32 *d, long back);
static void weather(u16 a);
static void anewarea(void) {
    u16 a = Z(0xc081) > 13 ? 13 : Z(0xc081), i, k; const u8 *p = APART(7) + 20 * a;
    if (a == akind) {
        for (i = 1, k = 0; i < 3; i++) if (gnum[i] != slot(a, i)) { gnum[i] = slot(a, i); k = 1; }
        if (k) { adirty[0] = adirty[1] = 0xffff; agrad[0] = agrad[1] = 0; }
        return;
    }
    akind = a; aarea = p; for (i = 0; i < 3; i++) gnum[i] = slot(a, i); gnum[3] = p[1]; p += 2;
    for (i = 0; i < 3; i++, p += 6) for (k = 0; k < NSTEP; k++) {
        s16 f = (u16)(k * 256) / (u16)NSTEP; awc[i][k].r = p[0] + ((s32)(s16)(p[3] - p[0]) * f >> 8); awc[i][k].g = p[1] + ((s32)(s16)(p[4] - p[1]) * f >> 8); awc[i][k].b = p[2] + ((s32)(s16)(p[5] - p[2]) * f >> 8);
    }
    for (k = 0; k < NSTEP; k++) awc[3][k] = warm(awc[2][k], 2);
    if (PLUS) light_back((void *)afast, aorig + 80 * aarea[0], aarea[0] != 1);
    else if (apic != aarea[0]) {                /* three times the same */
        apic = aarea[0]; for (i = 0; i < 3; i++) for (k = 0; k < 2; k++) {
            bsync(); HWL(0x40) = 0x09f00000; HWL(0x44) = 0xffffffff; HW(0x64) = HW(0x66) = AL - 80; HWL(0x50) = (u32)aorig + 80 * apic; HWL(0x54) = (u32)aback + 80 * i + (k ? 256L * AL : 0); HW(0x58) = (k ? 212 : 256) << 6 | 40;
        }
        nlit[0] = nlit[1] = 0;
    }
    weather(a);
    adirty[0] = adirty[1] = 0xffff; agrad[0] = agrad[1] = 0;
}
static void alist(u8 *d, u16 scroll) {
    u16 *l = al[an], w = (256 - scroll) & 255, i, m; u8 k = awrap[an]; u32 a; static const u8 pl[6] = {0, 1, 2, 3, 6, 7};
    if (k != 255) { u16 *q = l + astep + (u16)mul(k, STEPW); q[0] = (TOP + 16 + 2 * k & 255) << 8 | 0xd9; for (i = 0; i < 6; i++) q[2 + 2 * i] = 0x1fe; awrap[an] = 255; }
    a = (u32)d + mul((scroll + 16) & 255, AL);
    for (i = 0; i < 4; i++) { u16 *q = l + afgp + 4 * i; q[1] = a >> 16; q[3] = a; a += 40; }
    for (i = 6; i < 8; i++) { u16 *q = l + abgp + 4 * (i - 4); q[1] = a >> 16; q[3] = a; a += 40; }
    a = (u32)anow;
    for (i = 4; i < 6; i++) { u16 *q = l + abgp + 4 * (i - 4); q[1] = a >> 16; q[3] = a; a += 40; }
    if (w > 16 && w < 212) {
        u16 r = TOP + w - 1, *q; k = (r - TOP - 16) >> 1; q = l + astep + (u16)mul(k, STEPW); q[0] = (r & 255) << 8 | 0xd9; q += 2; a = (u32)d;
        for (i = 0; i < 6; i++, a += 40, q += 2) { q[0] = 0xe2 + 4 * pl[i]; q[1] = a; }     /* a buffer lies within 64 K: the upper half stays */
        awrap[an] = k;
    }
    m = adirty[an]; if (m) { adirty[an] = 0; for (i = 0; i < 3; i++) gbase[i] = arich(pal[gnum[i]]);
        { static u16 was[2][4]; for (i = 0; i < 4; i++) if (gnum[i] < 16 && was[an][i] != pal[gnum[i]]) { was[an][i] = pal[gnum[i]]; agrad[an] = 0; } }      /* only for colours that are really new */
        apalette(l, m); { static u16 was, was2; static u8 where = 99; if (was != pal[7] || was2 != pal[gnum[0]] || where != akind) { was = pal[7]; was2 = pal[gnum[0]]; where = akind; amist(gbase[0]); } } }
    if (agrad[an] < NSTEP) {
        for (i = PLUS ? 49 : busy ? 3 : 6; i && agrad[an] < NSTEP; i--) agradient(l, agrad[an]++);
        if (agrad[an] < NSTEP) {                /* the next one, still old, must not build on the new */
            u16 *q = l + astep + (u16)mul(agrad[an], STEPW) + 14, s, r2; for (s = 0; s < 4; s++) { r2 = 8; q += 2; for (i = 0; i < r2; i++, q += 2) if (q[0] == 0x1fe) q[0] = q[2 * r2 + 2]; q += 2 + 2 * r2; }
        }
    }
    if (pal[7] == 0xfff) {                      /* the glow around shots beats, and that around fire */
        s16 p = sin32[frames & 31]; struct rgb e; e.r = 0x2a + (p >> 1 < 0 ? 0 : p >> 1); e.g = 0x98 + (p >> 1); e.b = 0xe0 + (p >> 2); for (i = 0; i < 3; i++) aset(207 + 16 * i, e, l);
        e.r = 0xa8 + (p >> 1); e.g = 0x34 + (p >> 2); e.b = 0x10; for (i = 0; i < 3; i++) aset(202 + 16 * i, e, l);
    }
    {   /* the lights of the scenery breathe, in eight steps on the plain A1200, and a glint runs down the panel, there only while there is time */
        static u8 did[2], glint[2]; u8 step = PLUS ? (u8)(frames >> 1) : (u8)(frames >> 3) << 2 | 1; u16 g = frames & 255, b;
        u8 c = gnum[0] == 15 || gnum[1] == 15 || gnum[2] == 15 || gnum[3] == 15 ? 2 : 15;
        if (did[an] != step || m >> c & 1) {
            s16 p = sin32[step & 31];
            did[an] = step; neon = scale(arich(pal[c]), 210 + p, p > 0 ? p >> 1 : 0);
            for (b = 0; b < 4; b++) { struct rgb e = PLUS && b < 2 ? scale(neon, b ? 250 : 200, 0) : b == 3 ? warm(neon, 1) : neon; aset(c + 16 * b, e, l); aset(c + 16 * b + 64, scale(e, 150, 0), l); }
            panelline(l, 14, 0);
        }
        if (g < 44 && (PLUS || (!bhell && !busy))) { u16 j = g >> 1; static const u8 w[6] = {30, 70, 110, 60, 24, 0}; glint[an] = 1; for (i = 0; i < 6; i++) if ((u16)(j - i) < 14) panelline(l, j - i, w[i]); }
        else if (glint[an]) { glint[an] = 0; for (i = 0; i < 14; i++) panelline(l, i, 0); }
    }
    l[acon0] = Z(0xf3e0) & 0x40 ? 0x4201 : 0x0201; l[acon0b] = Z(0xf3e0) & 0x40 ? 0x0211 : 0x0201;
    an ^= 1; QCALL(qshow, (u32)l);
}
static void aonoff(void) { u16 n, on = Z(0xf3e0) & 0x40; for (n = 0; n < 2; n++) { al[n][acon0] = on ? 0x4201 : 0x0201; al[n][acon0b] = on ? 0x0211 : 0x0201; } }
/* ---- drawing */
static void toground(u16 y, u16 h, u16 xb, u16 wb) {
    u16 x = xb & ~1, w = (xb + wb + 1 - x) >> 1, p; if (!h || !w) return;
    for (p = 0; p < 4; p++) {
        QCOPY((u32)vram + ((u32)y << 7) + 32 * p + x, (u32)aground + mul(y, AL) + 40 * p + 4 + x, (u32)(VL - 2 * w) << 16 | (AL - 2 * w), h << 6 | w);
    }
    if (gnum[3] == 13 && !pal[13]) {                        /* the first area has two blacks, 13 for the depths and 0 at their edges: the backdrop is to be seen through both, so 0 becomes 13 */
        u32 g = (u32)aground + mul(y, AL) + 4 + x, m = AL - 2 * w, t = (u32)ablast + 11 * 3456L + 10 * 1536;       /* t: 512 bytes, 16 rows */
        while (h) {
            u16 n = h > 16 ? 16 : h, z = n << 6 | w;
            put(0x0f010000, 0xffffffff, g, g + 40, g + 80, t, m << 16 | m, m << 16, z);                  /* where three planes are empty */
            put(0x0fba0000, 0xffffffff, g, g + 120, t, g, m << 16 | m, m, z);
            put(0x0fba0000, 0xffffffff, g + 80, g + 120, t, g + 80, m << 16 | m, m, z);
            put(0x0bfa0000, 0xffffffff, g + 120, 0, t, g + 120, m << 16, m, z);
            h -= n; g += mul(n, AL);
        }
    }
}
static void fromground(u8 *d, u16 y, u16 h, u16 xb, u16 wb) {
    u16 x = xb & ~1, w = (xb + wb + 1 - x) >> 1; u32 o = mul(y, AL) + 4 + x;
    while (h) {
        u16 n = h > 160 ? 160 : h;
        QCOPY((u32)aground + o, (u32)d + o, (u32)(40 - 2 * w) << 16 | (40 - 2 * w), (n * 6 & 1023) << 6 | w); h -= n; o += mul(n, AL);
    }
}
static struct box { u8 y, h; u16 cols; } abox[NBOB] LATE;      /* the part of each shape that is not empty: rows, and which columns */
/* a shape was made from the game's own data, as for the first Amigas; if there is a painted picture of it, that is taken instead */
#ifdef PROF
static u32 pmiss[2];
#endif
static void aconvert(const u8 *im, u16 e) {
    u16 *d = (u16 *)(abob + mul(e, 384)), r; const u16 *s = (const u16 *)im, *slot = (const u16 *)aart, *a = 0; u16 cols = 0, y0 = 16, y1 = 0; u32 h = 0; const u32 *z = (const u32 *)im;
    for (r = 0; r < 32; r++) h = (h << 7 | h >> 25) + *z++;
    for (r = h & 1023; slot[r]; r = r + 1 & 1023) { const u8 *p = aart + 2048 + mul(slot[r] - 1, 164); if (*(const u32 *)p == h) { a = (const u16 *)(p + 4); break; } }
#ifdef PROF
    pmiss[!a]++;
#endif
    for (r = 0; r < 16; r++, s += 4) {
        u16 m = s[64]; u32 mm;
        if (a) { m = a[0] | a[1] | a[2] | a[3] | a[4]; *(u32 *)d = *(const u32 *)a; *(u32 *)(d + 2) = *(const u32 *)(a + 2); d[4] = a[4]; a += 5; } else { *(u32 *)d = *(const u32 *)s; *(u32 *)(d + 2) = *(const u32 *)(s + 2); d[4] = 0; }
        if (m) { if (y0 == 16) y0 = r; y1 = r; } cols |= m; d[5] = m; mm = (u32)m << 16 | m; *(u32 *)(d + 96) = mm; *(u32 *)(d + 98) = mm; *(u32 *)(d + 100) = mm; d += 6;
    }
    abox[e].y = y0 & 15; abox[e].h = cols ? y1 - y0 + 1 : 0; abox[e].cols = cols;
}
static u16 ashape(u8 *im) { u16 e = (u32)(im - bobs) >> 8; if (akey[e] != bobkey[e]) { akey[e] = bobkey[e]; aconvert(im, e); } return e + 1; }     /* its number, from 1 */
static struct old *ablit(struct old *o, u8 *d, u16 e, u16 row, u16 x) {
    const struct box *z = abox + e; u16 xb = x >> 4 << 1, sh = x << 12, n = z->h, w, over = 0; u32 im = (u32)abob + mul(e, 384) + 12 * z->y, t;
    if (!n) return o;
    w = (u16)(z->cols << 1 << (~x & 15)) ? 2 : 1;       /* does any of it reach into the next word? */
    row = row + z->y & 255; if (row + n > 256) { over = row + n - 256; n -= over; }
    t = (u32)d + mul(row, AL) + 4 + xb;
    { u32 con = (u32)(sh | 0x0fca) << 16 | sh, m = w == 2 ? 0xffff0000 : 0xffffffff, cb = w == 2 ? 36L << 16 | (u16)-2 : 38L << 16, ad = w == 2 ? (u32)(u16)-2 << 16 | 36 : 38;
    put(con, m, t, im, im + 192, t, cb, ad, (n * 6) << 6 | w);
    o->row = row; o->xb = xb; o->n = n; o->pad = w; o++;
    if (over) { t = (u32)d + 4 + xb; im += 12 * n; put(con, m, t, im, im + 192, t, cb, ad, (over * 6) << 6 | w); o->row = 0; o->xb = xb; o->n = over; o->pad = w; o++; } }
    return o;
}
static struct old *ashadow(struct old *o, u8 *d, u16 e, u16 row, u16 x) {
    const struct box *z = abox + e; u16 xb = x >> 4 << 1, sh = x << 12, n = z->h, over = 0; u32 im = (u32)abob + mul(e, 384) + 192 + 12 * z->y, t;
    if (!n) return o;
    row = row + z->y & 255; if (row + n > 256) { over = row + n - 256; n -= over; }
    t = (u32)d + mul(row, AL) + 164 + xb;
    put((u32)(sh | 0x0bfa) << 16, 0xffff0000, t, 0, im, t, 236L << 16, 8L << 16 | 236, n << 6 | 2);
    o->row = row; o->xb = xb; o->n = n; o->pad = 3; o++;
    if (over) { t = (u32)d + 164 + xb; put((u32)(sh | 0x0bfa) << 16, 0xffff0000, t, 0, im + 12 * n, t, 236L << 16, 8L << 16 | 236, over << 6 | 2); o->row = 0; o->xb = xb; o->n = over; o->pad = 3; o++; }
    return o;
}
/* the explosions, w words wide and 16 w high */
static void ablastdraw(u8 b, u8 *d, u8 scroll) {
    u16 i;
    for (i = 0; i < 6; i++) if (bang[i].age > 0) {
        if (busy && !bang[i].id) { bang[i].age = 0; continue; }          /* late: only the middle of the large ones */
        u16 f = (bang[i].age - 1) >> 1, w = bang[i].big ? 3 : 2, z = w == 3 ? f : BIGN + f, h = bbox[z].h, x = bang[i].x + 32 - 8 * w, row = (u8)(scroll + bang[i].y - 8 * w + bbox[z].y), xb = x >> 4 << 1, sh = x << 12, n = row + h > 256 ? 256 - row : h; const u8 *im = ablast + (w == 3 ? mul(f, 3456) : BIGN * 3456L + mul(f, 1536)) + mul(12 * w, bbox[z].y); u32 t = (u32)d + mul(row, AL) + xb;
        u32 con = (u32)(sh | 0x0fca) << 16 | sh, cb = (u32)(38 - 2 * w) << 16 | (u16)-2, ad = (u32)(u16)-2 << 16 | (38 - 2 * w);
        put(con, 0xffff0000, t, (u32)im, (u32)im + 192 * w * w, t, cb, ad, (n * 6) << 6 | w + 1);
        { u8 q = nwold[b]++; wold[b][q].row = row; wold[b][q].xb = xb; wold[b][q].n = n; wold[b][q].w = w + 1; }
        if (n < h) { u8 q = nwold[b]++; t = (u32)d + xb; im += mul(12 * w, n); put(con, 0xffff0000, t, (u32)im, (u32)im + 192 * w * w, t, cb, ad, ((h - n) * 6) << 6 | w + 1); wold[b][q].row = 0; wold[b][q].xb = xb; wold[b][q].n = h - n; wold[b][q].w = w + 1; }
    }
}
static void addbang(s16 x, s16 y, u8 big) {
    static u8 at, id; static const s8 dx[4] = {0, -15, 14, 3}, dy[4] = {0, -7, -12, 15}; u8 i, n = big ? 4 : 1;
#ifdef NOBANG
    return;
#endif
    for (i = 0; i < n; i++) { bang[at].x = x + dx[i]; bang[at].y = y + dy[i]; bang[at].big = big && !i; if (!i && !++id) id = 1; bang[at].id = i ? 0 : id; bang[at].age = i ? -5 * i : 1; if (++at == 6) at = 0; }
}
#define PANEL 16                                /* lines of the panel; the backdrop begins below it */
/* light on the backdrop for the slower machines: ready-made round patterns are put over it, and wiped with the copy that has none */
static void stamp(s16 x, s16 y, u16 size, u16 which) {
    u16 r = size >> 1, h = size, w = (size >> 4) + 1, px, xb, i; s16 top = y - r; const u8 *im = aglow + (size == 64 ? which << 9 : size == 32 ? 3072 + (which << 7) : 3584 + mul(which, 1152)); struct glw *g = &lit[an][nlit[an]]; u32 t;
    if (x < 0 || x > 255) return;
    if (size == 96 && (x < 16 || x > 239)) { stamp(x, y, 64, which); return; }       /* it would reach out of the picture */
    if (top < 0) { h += top; im += mul(-top, size >> 3); top = 0; } if ((s16)(top + h) > 196) h = 196 - top; if ((s16)h <= 0 || top >= 196) return;
    px = x + 32 - r; xb = px >> 4 << 1; g->row = abrow + top; g->xb = xb; g->h = h; g->w = w; g->x = x; g->r = r; nlit[an]++;
    t = (u32)aback + 80 * an + mul(g->row, AL) + xb;
    for (i = 0; i < 2; i++, t += 40) put((u32)(u16)(px << 12 | 0x0bfa) << 16, 0xffff0000, t, 0, (u32)im, t, (u32)(AL - 2 * w) << 16, (u32)(u16)-2 << 16 | (AL - 2 * w), h << 6 | w);
}
static void unstamp(void) {                     /* the last of the list */
    const struct glw *g = &lit[an][--nlit[an]]; u32 o = mul(g->row, AL) + g->xb; u16 k;
    for (k = 0; k < 2; k++, o += 40) QCOPY((u32)aback + 160 + o, (u32)aback + 80 * an + o, (u32)(AL - 2 * g->w) << 16 | (AL - 2 * g->w), g->h << 6 | g->w);
}
static void backdrop(u8 scroll) {               /* moves it, and lights it */
    static u16 had[2][2], from[2]; static u8 engine[2];
    s8 moved = scroll - ascroll; u16 i, want[2] = {0, 0}, n = 0; const u8 b = an; u8 all, burning = !busy && !bhell && Z(0xc400) & 0x80 && fsize > 1; s16 ex = Z(0xc402), ey = Z(0xc401) + 11 - PANEL;
    ascroll = scroll;
    abpos += moved * 128 - 20; abrow = (u16)abpos >> 8;       /* half as fast as the ground, and drifting by itself; 1/256 lines */
    if (PLUS) { anow = alight + 80 * b; light_draw(afast, (u32 *)(anow + 4), abrow); return; }
    anow = aback + 80 * b + mul(abrow, AL);
#ifdef NOGLOW
    return;
#endif
    /* the light of the explosions, two at most, stays where it is on the backdrop until it changes: that costs next to nothing */
    if (!busy) for (i = 0; i < 6 && n < (bhell ? 1 : 2); i++) if (bang[i].age > 0 && bang[i].id) { u16 f = (u16)(bang[i].age - 1) >> 2; if (f < 5) want[n++] = bang[i].id << 8 | i << 4 | f + 1; }
    if (engine[b] && nlit[b]) unstamp();
    all = want[0] != had[b][0] || want[1] != had[b][1] || (u16)(abrow - from[b] + 100) > 200;
    if (!all && engine[b]) for (i = 0; i < nlit[b]; i++) { const struct glw *g = &lit[b][i], *e = &lit[b][nlit[b]];      /* has wiping the engine's old light taken a piece out of it? */
        if (e->xb < g->xb + 2 * g->w && g->xb < e->xb + 2 * e->w && e->row < g->row + g->h && g->row < e->row + e->h) all = 1; }
    engine[b] = 0;
    if (all) {
        while (nlit[b]) unstamp();
        for (i = 0; i < 2; i++) { had[b][i] = want[i]; if (want[i]) { u16 k = want[i] >> 4 & 15; stamp(bang[k].x, bang[k].y - PANEL, bang[k].big ? 96 : 64, (want[i] & 15) - 1); } }
        from[b] = abrow;
    }
    if (burning) { u8 q = nlit[b]; stamp(ex, ey, 32, fsize < 5 ? fphase >> 1 & 1 : fsize < 9 ? 1 + (fphase >> 1 & 1) : 2 + (fphase >> 1 & 1)); engine[b] = nlit[b] != q; }
}
static u8 near(s16 x, s16 y, s16 r) {           /* for the processor's own light */
    const u8 *m = afast; s16 q; r >>= 1;
    for (q = 0; q < 5; q++) { s16 cx = x + (q == 1 || q == 3 ? r : q ? -r : 0) >> 2, cy = y + (q == 1 || q == 4 ? r : q ? -r : 0) >> 2; if (cx >= 0 && cx < 64 && cy >= 0 && cy < 53 && m[(cy << 6) + cx] > 3) return 1; }
    return 0;
}
/* plane 5 off under an object of w words; its outline is the sixth plane of its picture */
static void unlight(const u8 *im, u16 w, s16 x, s16 y) {
    s16 h = 16 * w; u16 px = x + 32, xb = px >> 4 << 1; u32 t; im += 10 * w;
    if (y < 0) { im += mul(12 * w, -y); h += y; y = 0; } if (y + h > 196) h = 196 - y; if (h <= 0) return;
    t = (u32)anow + mul(y, AL) + xb;
    put((u32)(u16)(px << 12 | 0x0b0a) << 16, 0xffff0000, t, 0, (u32)im, t, (u32)(AL - 2 * w - 2) << 16, (u32)(10 * w - 2) << 16 | (AL - 2 * w - 2), h << 6 | w + 1);
}
/* ---- glowing pieces and weather: single dots, put in by the processor */
static u16 prand(void) { static u16 r = 4711; r = r * 25173 + 13849; return r >> 4; }
static const struct { s8 vx, vy, rx, ry; u8 len, colour, few, many; } wea[14] = {      /* speed in 1/8 pixels and what chance adds; dots each, 16 lit; how many: A1200, faster */
    {0}, {0}, {-3, 8, 7, 7, 1, 4, 10, 40}, {-6, 44, 1, 15, 4, 5, 14, 70}, {30, 6, 15, 7, 1, 6, 14, 60}, {0, 40, 0, 63, 3, 7, 14, 50}, {2, 10, 3, 15, 1, 5, 6, 26}, {0, 24, 0, 31, 2, 5, 8, 30}, {-4, -12, 7, 7, 1, 6, 12, 80},
    {0}, {-6, 44, 1, 15, 4, 5, 14, 70}, {0, 40, 0, 63, 3, 7, 14, 50}, {2, 10, 3, 15, 1, 5, 6, 26}, {0, 24, 0, 31, 2, 5, 8, 30} };
static u16 pnext, nwea; static u8 pwea;
static void drop(struct piece *p) { p->vx = (wea[pwea].vx + (prand() & wea[pwea].rx)) << 3; p->vy = (wea[pwea].vy + (prand() & wea[pwea].ry)) << 3; }
static void weather(u16 a) {
    struct piece *p = (struct piece *)part; u16 i, n; pwea = a; n = PLUS ? wea[a].many : bhell ? wea[a].few >> 1 : wea[a].few;
    for (i = 0; i < NPART; i++, p++) { p->kind = 0; if (i < n) { p->kind = 2; p->x = (prand() & 255) << 6; p->y = (16 + (u16)(prand() & 255) * 3 / 4) << 6; drop(p); } }
    pnext = nwea = n;
}
static void burst(u8 x, u8 y, u8 big) {
    u16 i, n, first; if (ashow != 1) return;
    addbang(x, y, big);
    first = nwea; n = PLUS ? big ? 64 : 26 : big ? 12 : 4;
    for (i = 0; i < n; i++) {
        struct piece *p; u16 a = prand() & 31, sp = PLUS && i < n >> 1 && big ? 150 : 30 + (prand() & 127);
        if (pnext < first || pnext >= (PLUS ? NPART : first + 16)) pnext = first; p = (struct piece *)part + pnext++;
        p->x = x << 6; p->y = y << 6; p->vx = (s16)(sin32[a + 8] * (s16)sp) >> 6; p->vy = (s16)(sin32[a] * (s16)sp) >> 6; p->age = 0; p->life = 16 + (prand() & 31); p->kind = 1;
    }
}
static void pwipe(u8 b, u8 *d) {
    const u16 *o = pold[b]; u16 n = npold[b];
    for (; n; n--) { u16 t = *o++; const u8 *s = aground + t; u8 *q = d + t; q[0] = s[0]; q[40] = s[40]; q[80] = s[80]; q[120] = s[120]; q[160] = s[160]; q[200] = s[200]; }
    npold[b] = 0;
}
static void pdraw(u8 b, u8 *d, u8 scroll) {
    struct piece *p = (struct piece *)part; u16 i, *o = pold[b], *end = o + NOLD - 6, lim = PLUS ? NPART : nwea + 16;
    for (i = 0; i < lim; i++, p++) if (p->kind && o < end) {
        s16 x = (p->x += p->vx) >> 6, y = (p->y += p->vy) >> 6; u8 c, len = 1, wide = 0, k;
        if (p->kind == 1) {
            u16 f; if (++p->age > p->life) { p->kind = 0; continue; }
            p->vx -= p->vx >> 4; p->vy -= p->vy >> 4; u16 ag = p->age << 3, li = p->life; f = ag / li; c = f < 2 ? 7 : f < 4 ? 6 : f < 6 ? 1 : 8; if (f < 4) { len = 2; wide = 1; }
            if ((u16)x > 254 || (u16)(y - 16) > 192) { p->kind = 0; continue; }
        } else {
            c = wea[pwea].colour; len = wea[pwea].len;
            if (y > 208 || y < 16) { p->y = (y > 208 ? 16 : 207) << 6; p->x = (prand() & 255) << 6; drop(p); continue; }
            if (x < 0) p->x += 255 << 6; if (x > 254) p->x -= 254 << 6; x = p->x >> 6;
            if (y + len > 211) len = 1;
        }
        { u16 t = mul((u8)(scroll + y), AL), xb = (x >> 3) + 4; u8 m = wide && (x & 7) < 7 ? 0xc0 >> (x & 7) : 0x80 >> (x & 7), row = scroll + y;
          for (k = 0; k < len; k++, row++) {
            u8 *q; u16 z; if (!row) t = 0; q = d + t + xb; *o++ = t + xb;
            for (z = c; z; ) { if (z & 1) *q |= m; else *q &= ~m; q += 40; z >>= 1; if (q >= d + t + xb + 200) break; }
            for (; q < d + t + xb + 200; q += 40) *q &= ~m;
            *q |= m; t += AL;
          } }
    }
    npold[b] = o - pold[b];
}
static struct { u8 b, scroll; u8 *d; } dots;
static void qwipe(u32 x) { (void)x; pwipe(dots.b, dots.d); }
static void qdots(u32 x) { (void)x; pdraw(dots.b, dots.d, dots.scroll); }
static u8 faint;
static void glow(u16 x, u16 y, u16 r, u16 power) { light_add(afast, x, (s16)(y - PANEL), r, power >> faint); }
static void lights(void) {                      /* everything that shines */
    static u8 bolt; u16 i; const u8 *o = &Z(0xc420); u8 a = Z(0xc081);
    if (a == 3 || a == 10) { if (bolt) bolt--; else if (!(prand() & 255)) bolt = 14; }  /* lightning in the rain */ else bolt = 0;
    faint = a == 5 || a == 11 ? 2 : 0;         /* nothing out there to shine on, only thin gas */
    light_clear(afast, bolt > 10 ? 40 : bolt > 7 ? 6 : bolt > 4 ? 50 : bolt << 2);
    if (Z(0xc400) & 0x80 && fsize) glow( Z(0xc402), Z(0xc401) + 11, 7 + (fsize >> 2), 22 + fsize + (fphase & 3));
    for (i = 0; i < 4; i++, o += 32) if (o[0] & 0x80) glow( o[2], o[1], 6, 26);
    for (o = &Z(0xc4a0), i = 0; i < 21; i++, o += 32) { u8 t = o[0] & 127; if (t == 0x23 || t == 0x50) glow( o[2], o[1], 9, 40 + (prand() & 7)); }
    for (i = 0; i < 3; i++) if (spark[i].age) glow( spark[i].x, spark[i].y, 18 - (spark[i].age >> 1), 54 - 2 * spark[i].age);
    for (i = 0; i < 6; i++) if (bang[i].age > 0 && bang[i].id) { u16 a = bang[i].age; light_ring(afast, bang[i].x, bang[i].y - PANEL, 2 + (bang[i].big ? a * 3 >> 2 : a >> 1), (40 - a - (a >> 2) < 0 ? 0 : 40 - a - (a >> 2)) >> faint); }
    if (bhell) { const struct bul *b = bul; for (i = nbul; i; i--, b++) light_dot(afast, b->x >> 6, (b->y >> 6) - PANEL, 24 >> faint); }
}
#ifdef PROF
u32 mixl; static u32 pstat[20], plog[1188]; static u16 lapmax, lapwho; static u16 pline(void) { return HWL(4) >> 8 & 511; }
#define LAP(n) { u16 q_ = pline(); u16 e_ = q_ >= plast ? q_ - plast : q_ + 313 - plast; pstat[n] += e_; if (e_ > lapmax) { lapmax = e_; lapwho = n; } plast = q_; }
static void psave(void); static u8 alivep(void) { return Z(0xc400) == 0x81 && !(Z(0xc010) & 0x80); }
static void gtime(u16 n) { static u16 last; u16 q = pline(); if (gmode == 1 && pstat[0] && n) pstat[n] += q >= last ? q - last : q + 313 - last; last = q; }
static void gstat(void) { static u16 s0, f0, ff, on; static u32 w0; if (alivep()) { u16 dt = frames - ff; pstat[0]++; pstat[dt < 2 ? 1 : dt == 2 ? 2 : 3]++; if (!on) { on = 1; s0 = pstep; f0 = frames; } plog[pstat[0]] = (u32)(dt > 255 ? 255 : dt) << 24;
        if (nbul > pstat[13]) pstat[13] = nbul; pstat[12] = (u32)(u16)(pstep - s0) << 16 | (u16)(frames - f0); if (pstat[0] == 1100) { pstat[13] = mixl >> 12; psave(); } } ff = frames; (void)w0; }
#else
#define LAP(n)
#endif
__attribute__((noipa)) static void arender(void) {
    if (late) { busy = 12; return; }             /* the last one was not ready in time and the one before is still on show: the game goes on, this picture is left out */
#ifdef PROF
    static u16 pf; u16 plast = pline(), p0 = plast; { u16 dt = frames - pf; pf = frames; if (alivep()) { pstat[0]++; pstat[dt < 2 ? 1 : dt == 2 ? 2 : 3]++; if (dt == 1 && 0) p0 = 0; if (nbul > pstat[13]) pstat[13] = nbul;  pstat[15] += p0; { static u16 s0, f0; if (pstat[0] == 1) { s0 = pstep; f0 = frames; } pstat[12] = (u32)(u16)(pstep - s0) << 16 | (u16)(frames - f0); } lapmax = 0; if (pstat[0] == 1100) { pstat[13] = mixl >> 12; psave(); } plog[pstat[0]] = (u32)(dt > 255 ? 255 : dt) << 24 | 0 | (patdirty ? 128 : 0) | (busy ? 64 : 0); } }
#endif
    u8 b = back, *d = abuf[b], scroll = Z(0xc088); u16 i, j, n = Z(0xc079) >> 2, k = 0; struct old *o = aold[b];
    static const u8 LATE *order[100]; static u16 LATE im[100]; static u8 LATE two[100], LATE prev[32][8], LATE ghost[32][8]; static u16 nprev; const u8 *l = &Z(0xc300), *ship = 0;
    if (ashow != 1) { ashow = 1; dfull[0] = dfull[1] = 1; akind = 99; ascroll = scroll; nprev = 0; ashake(0); apic = 255; for (i = 0; i < 6; i++) bang[i].age = 0; }
    anewarea(); qin = qout = queue; dots.b = b; dots.d = d; dots.scroll = scroll;
    blink = Z(0xc01a) & 0x40 ? vr[6] : (u8)(Z(0xc07a) + 1) >> 3;
    LAP(4) if (patdirty) shapes();
    if (dfull[b]) { dfull[b] = 0; dtail[b] = gtail = dhead; toground(0, 256, 0, 32); fromground(d, 0, 256, 0, 32); anold[b] = 0; }
    while (gtail != dhead) { struct rect *r = &dirty[gtail++]; toground(r->y, r->h, r->xb, r->wb); }
    while (dtail[b] != dhead) { struct rect *r = &dirty[dtail[b]++]; fromground(d, r->y, r->h, r->xb, r->wb); }
    { u16 m; static const u16 mod[4] = {0, 38, 36, AL - 4};
      for (i = anold[b]; i; i--, o++) {
        u32 t = mul(o->row, AL) + 4 + o->xb; u16 w = o->pad, z = w == 1 ? (o->n * 6) << 6 | 1 : w == 2 ? (o->n * 6) << 6 | 2 : o->n << 6 | 2; if (w == 3) t += 160;
        m = mod[w]; QCOPY((u32)aground + t, (u32)d + t, (u32)m << 16 | m, z);
      } }
   
    for (i = 0; i < nwold[b]; i++) { u16 w = wold[b][i].w; u32 t = mul(wold[b][i].row, AL) + wold[b][i].xb; QCOPY((u32)aground + t, (u32)d + t, (u32)(40 - 2 * w) << 16 | (40 - 2 * w), (wold[b][i].n * 6) << 6 | w); }
    nwold[b] = 0; QCALL(qwipe, 0); LAP(5)
    if (n > 32) n = 32;
    for (i = 0; i < n; i++, l += 4) {
        order[k] = l; two[k] = 0;
        if (i + 1 < n && l[7] >= 0x10 && l[7] < 0x20 && l[4] == l[0] && l[5] == l[1]) { two[k] = 1; i++; l += 4; }
        if (two[k] && !order[k][2] && order[k][6] == 4 && (u8)(order[k][1] + 8) == Z(0xc402)) ship = order[k];
        k++;
    }
    { u16 real = k, g = 0;                      /* the MSX can only show 32 sprites and leaves some out in turn: those stay for the picture they miss */
      if (n >= 31) for (i = 0; i < nprev; i++) {
        const u8 *p = prev[i]; for (j = 0; j < real; j++) { const u8 *q = order[j]; if (q[2] == p[2] && (u8)(q[0] - p[0] + 6) < 13 && (u8)(q[1] - p[1] + 6) < 13) break; }
        if (j < real && j == real - 1 && !two[j] && p[7]) {     /* or the list ends in the middle of an object of two colours: the other half as before */
            u8 *e = ghost[g++], m; const u8 *q = order[j]; for (m = 0; m < 4; m++) e[m] = q[m]; e[4] = q[0]; e[5] = q[1]; e[6] = p[6]; e[7] = p[7]; order[j] = e; two[j] = 1; continue;
        }
        if (j == real && !(p[2] < 8)) { *(u32 *)ghost[g] = *(const u32 *)p; *(u32 *)(ghost[g] + 4) = *(const u32 *)(p + 4); two[k] = p[7] >= 0x10 && p[7] < 0x20 && p[4] == p[0] && p[5] == p[1]; order[k++] = ghost[g++]; }
      }
      for (i = 0; i < real; i++) { for (j = 0; j < 8; j++) prev[i][j] = order[i][j]; if (!two[i]) prev[i][7] = 0; } nprev = real; }
    ne = 0; if (ship && burn(ship)) ne = 1;
    events();
    if (ne) { two[k] = 0; order[k++] = extra[0]; }
    for (j = 0; j < k; j++) {
        l = order[j]; im[j] = 0;
        if (l >= extra[0] && l < extra[NEXTRA]) { if (l[0] < 211) im[j] = l == extra[0] ? ashape(flamebob()) : 0; continue; }
        if (l[0] >= 211 && l[0] < 240) continue;
        if (l != ship) im[j] = ashape(bobof(j, l, two[j]));
        else im[j] = ashape(shipbob(0x80000000 | (u32)(blink & 3) << 24 | (u32)l[2] << 6 | l[3] | (u32)(((l[6] & 0xfc) << 2 | (l[7] & 15)) + 1) << 14, l));
    }
    LAP(6) o = aold[b];
#ifdef PROF
    for (j = 0; j < k; j++) if (im[j]) pstat[14]++;
#endif

    if (Z(0xc081) != 5 && !(busy && bhell && !PLUS)) for (j = 0; j < k; j++) if (im[j] && (two[j] == 1 || order[j] == ship) && order[j][0] < 190 && order[j][1] < 238) o = ashadow(o, d, im[j] - 1, (u8)(scroll + order[j][0] + 14), order[j][1] + 9);
    for (j = k; j--; ) if (im[j]) o = ablit(o, d, im[j] - 1, (u8)(scroll + order[j][0] + 1), order[j][1]);
    anold[b] = o - aold[b];
    for (i = 0; i < 6; i++) if (bang[i].age) { s8 a = ++bang[i].age; if (!a) bang[i].age = 1; else if (a > (bang[i].big ? 2 * BIGN : 2 * SMALLN)) bang[i].age = 0; }
    ablastdraw(b, d, scroll);
    QCALL(qdots, 0); LAP(7) if (PLUS) lights(); LAP(8)
    backdrop(scroll);
    {   /* plane 5 away from everything that stands in the light */
        static u8 LATE hit[100]; const struct glw *g = lit[an]; for (j = 0; j < k; j++) hit[j] = PLUS && im[j] ? near(order[j][1] + 8, order[j][0] + 9 - PANEL, 8) : 0;
        if (!PLUS) for (i = nlit[an]; i; i--, g++) { u16 x0 = g->x - g->r - 15, y0 = g->row - abrow + PANEL - 16, w = 2 * g->r + 15, h = g->h + 15; for (j = 0; j < k; j++) if ((u16)(order[j][1] - x0) < w && (u16)(order[j][0] - y0) < h) hit[j] = 1; }
        for (j = 0; j < k; j++) if (hit[j] && im[j]) unlight(abob + mul(im[j] - 1, 384), 1, order[j][1], order[j][0] + 1 - PANEL);
        for (i = 0; i < 6; i++) if (bang[i].age > 0 && (PLUS || nlit[an])) { u16 f = (bang[i].age - 1) >> 1, w = bang[i].big ? 3 : 2; unlight(ablast + (w == 3 ? mul(f, 3456) : BIGN * 3456L + mul(f, 1536)), w, bang[i].x - 8 * w, bang[i].y - 8 * w - PANEL); }
    }
    alist(d, scroll); back ^= 1; if (qon) HW(0x9a) = 0x8040; LAP(9)
#ifdef PROF
    { u16 q = pline(); if (pstat[0]) { plog[pstat[0]] |= (u32)(lapwho << 4 | (lapmax >> 5 > 15 ? 15 : lapmax >> 5)) << 16 | (u32)(q >> 1) << 8 | (k > 63 ? 63 : k); pstat[10] += q; if (q > pstat[11]) pstat[11] = q;  } }
#endif
}
/* ---- sprites: two clouds of 128 x 64, their dots half as wide as those of the picture (0x80 in register 106) */
static u32 *acloud[2][8]; static void asky(u8 live);
__attribute__((noipa)) static void aplace(void) {
    static u16 at[2] = {17 << 4, 200 << 4}; static s16 wx[2] = {20, 120}; static const u8 sp4[2] = {16, 25}; static u8 f; static u16 r = 77; u16 g, i, j;
    static const s8 sh[8] = {0, 2, 1, 3, 0, 1, 2, 0}; u8 on = ashow == 1 && Z(0xf3e0) & 0x40 && akind < 11 && cloudc[akind][0];
    static u32 *kq[2][8], kept[2][8][4]; u32 **kp, (*keep)[4];
    f ^= 1; kp = kq[f]; keep = kept[f];         /* each cloud exists twice: the one on show is left alone */
    for (i = 0; i < 8; i++) if (kp[i]) { for (j = 0; j < 4; j++) kp[i][j] = keep[i][j]; kp[i] = 0; }
    if (shake) shake--; if (ashow == 1) ashake(shake ? (u16)sh[shake & 7] * 0x11 : 0);
    afmode(on ? 15 : 3);
    for (i = 0; i < 8; i++) sp[i] = (u32)gl[1] - 8;
    if (ashow == 2) { asky(1); return; }
    if (!on) return;
    for (g = 0; g < 2; g++) {
        s16 y; u16 skip = 0, y0, y1;
        at[g] += sp4[g]; if (at[g] >= (212 + 64 + 90) << 4) { at[g] = 0; r = r * 25173 + 13849; wx[g] = (s16)(r >> 6 & 255) - 48; }
        y = (at[g] >> 4) - 64 + 17; if (y < 17) { skip = 17 - y; y = 17; }
        y0 = TOP + y; y1 = y0 + 64 - skip; if (y1 > TOP + 212) y1 = TOP + 212;
        if (skip >= 64 || y >= 211) continue;
        for (i = 0; i < 4; i++) {
            u16 n = 4 * g + i, h = 0xa0 + wx[g] + 32 * i; u32 *p = acloud[f][n] + 4 * skip;
            if (h >= 0x1b8) continue;
            kp[n] = p; for (j = 0; j < 4; j++) keep[n][j] = p[j];
            p[0] = (u32)((y0 & 255) << 8 | h >> 1) << 16; p[1] = 0; p[2] = (u32)((y1 & 255) << 8 | (y0 >> 8) << 2 | (y1 >> 8) << 1 | h & 1) << 16; p[3] = 0; sp[n] = (u32)p;
        }
    }
}
/* ---- title */
static void asky(u8 live) {                     /* live: its list is the one on show */
    static u32 at[7]; const u16 *speed = ainfo + 31; u16 b, last = 0;
    for (b = 0; b < 7; b++) {
        u16 q, s, pt; at[b] = at[b] + speed[b] & 0x1ffff; q = 576 - (at[b] >> 8); if (q > 575) q -= 512; s = (64 - (q & 63)) & 63; pt = (q - 64 + s) >> 6;
        s = (s & 15) << 4 | (s >> 4) << 14; atl[ainfo[11 + b]] = s;
        if (b) atl[ainfo[18 + b - 1]] = 400 + 8 * pt - last;
        else { u32 a = (u32)APART(1) + 8 * pt; u16 p, l = HW(6) >> 8; for (p = 0; p < 4; p++, a += 112) { u16 *z = atl + ainfo[7 + p]; z[0] = a >> 16; z[2] = a; if (l < 40 && !(HW(4) & 1) && live) HWL(0xe4 + 8 * p) = a; } if (live) HW(0x102) = s; }
        last = 8 * pt;
    }
}
static u8 brightest(void) { u16 p, most = 0, v; u8 c = 7; for (p = 1; p < 16; p++) { v = (pal[p] >> 8) + (pal[p] >> 4 & 15) + (pal[p] & 15); if (p != 5 && p != 6 && v > most) { most = v; c = p; } } return c; }
__attribute__((noipa)) static void shine(void) {                       /* a glint runs down the logo */
    static u8 at = 0; const u16 *t = (const u16 *)APART(10); u16 i; static const u8 w[8] = {3, 7, 12, 15, 15, 11, 6, 2};
    if (++at > 230) at = 0;
    for (i = 0; i < 9; i++) {
        s16 r = at - i; const u16 *e; u16 *z, h, l, k, o = 0, ol = 0; if (r < 0 || r >= 64) continue;
        e = t + 3 * r; z = atl + e[0]; h = e[1]; l = e[2];
        if (i < 8) { for (k = 0; k < 12; k += 4) { u16 v = (h >> k & 15) << 4 | l >> k & 15; v += (u16)((255 - v) * w[i]) >> 4; o |= (v >> 4) << k; ol |= (v & 15) << k; } h = o; l = ol; }
        z[0] = h; z[6] = l;
    }
}
__attribute__((noipa)) static u8 agatitle(u8 *page) {                  /* 1: this picture is dealt with */
    u16 n, m, k, lo; bsync();
    if (!title() || tn < 9) { if (ashow) { ashow = 0; tn = 0; tshown = 0; recolour = 2; gkey = 98; gver++; dfull[0] = dfull[1] = 1; } return 0; }
    titlecopy(page); helpbar(); shine();
    m = adirty[0] | adirty[1]; adirty[0] = adirty[1] = 0; if (ashow != 2) m = 0xffff;
    for (n = 0; n < 16; n++) if (m >> n & 1) {  /* 0 and 5 have changed places */
        struct rgb c = arich(pal[n]); k = n == 0 ? 5 : n; if (n == 5 || n == 6) continue;
        for (lo = 0; lo < 2; lo++) atl[ainfo[1 + lo] + 2 * k] = lo ? LO(c) : HI(c);
    }
    if (ashow != 2) { ashow = 2; tshown = 2; asky(0); }
    { u32 a = (u32)buf[1] - 8 - (u32)slide() * BL; for (n = 0; n < 4; n++, a += 40) { atl[ainfo[3 + n]] = a >> 16; atl[ainfo[3 + n] + 2] = a; } }
    HWL(0x80) = Z(0xf3e0) & 0x40 ? (u32)atl : (u32)dark; return 1;
}
/* ---- everything once */
#define AROOM 516200                            /* behind the pictures; tools/mkadf.py reads it here */
__attribute__((noipa)) static void aga_init(void) {
    const u32 *t = (const u32 *)aga; u8 *w = aga + t[15]; u16 n, k, i; u32 *d;
    /* the two pictures begin at multiples of 64 KB, wherever this memory happens to be: the other blocks are shared out between the room before them and the room behind, so that
       next to nothing is lost. The sizes are known to tools/mkadf.py as well; tests/soak.py watches that nothing is written behind the end */
    static const u32 size[7] = {468L * AL + 16, 256L * AL + 16, 256L * 384 + 16, 16 * 1072 + 16, 35616, 35616, NPART * sizeof(struct piece) + 4 * NOLD + 24 * 804 + 64};
    u8 *room[7], *end = w + AROOM;
    for (k = 0; k < 128; k++) {
        u8 *a = w, *b; for (i = 0; i < 7; i++) if (k >> i & 1) { room[i] = a; a += size[i]; }
        a = (u8 *)((u32)a + 65535 & ~65535UL); b = a + 65536 + 256L * AL; for (i = 0; i < 7; i++) if (!(k >> i & 1)) { room[i] = b; b += size[i]; }
        abuf[0] = a; abuf[1] = a + 65536; if (b <= end) break;
    }
    for (i = 0; i < 7; i++) room[i] = (u8 *)((u32)room[i] + 15 & ~15UL);
    aback = aga + t[0]; atl = (u16 *)(aga + t[2]); ainfo = (const u16 *)(aga + t[3]);
    aorig = aback; aback = alight = room[0];          /* room for three copies of one of the three backdrops, each going round once more below: two to show, with the light in them, and one without */
    aground = room[1]; abob = room[2]; w = room[3];
    for (n = 0; n < 8; n++) for (i = 0; i < 2; i++) { const u32 *c = (const u32 *)(aga + t[6]) + (n & 3) * 528 + i * 264; w = (u8 *)((u32)w + 15 & ~15UL); acloud[n >> 2][2 * (n & 3) + i] = d = (u32 *)w; for (k = 0; k < 264; k++) *d++ = *c++; w = (u8 *)d; }
    aart = aga + t[11]; aglow = aga + t[13]; ablast = aga + t[5];       /* 53376 bytes and the 512 of toground(), over the two option screens, which are not seen again */
    { const u16 *q = (const u16 *)(aga + t[12]); u16 *e = (u16 *)ablast, f, y, p, m[3];
      for (f = 0; f < BIGN + SMALLN; f++) { u16 ww = f < BIGN ? 3 : 2, hh = 16 * ww; bbox[f].y = 255; for (y = 0; y < hh; y++) { m[0] = m[1] = m[2] = 0; for (p = 0; p < 5; p++) for (k = 0; k < ww; k++) m[k] |= *e++ = *q++; for (k = 0; k < ww; k++) *e++ = m[k]; if (m[0] | m[1] | m[2]) { if (bbox[f].y == 255) bbox[f].y = y; bbox[f].h = y - bbox[f].y + 1; } } 
        { u16 *z = e - 6 * ww * hh + 5 * ww; for (y = 0; y < hh; y++, z += 6 * ww) for (p = 0; p < 6; p++) for (k = 0; k < ww; k++) *e++ = z[k]; } } }
    for (n = 0; n < 2; n++) {
        u16 *c = al[n] = (u16 *)room[4 + n], *q = c;
        afm = 1; *q++ = 0x1fc; *q++ = 3; acon0 = 3; *q++ = 0x100; *q++ = 0x0201; *q++ = 0x104; *q++ = 0x24; *q++ = 0x10c; *q++ = 0x10ff; *q++ = 0x102; *q++ = 0x8800; *q++ = 0x108; *q++ = 88; *q++ = 0x10a; *q++ = 88;
        *q++ = 0x92; *q++ = 0x38; *q++ = 0x94; *q++ = 0xb8; *q++ = 0x8e; *q++ = TOP << 8 | 0xa1; *q++ = 0x90; *q++ = (TOP + 212 & 255) << 8 | 0xa1;
        asprite = q - c; q = spritemoves(q);
        { u32 a = (u32)vram + 0x1d8L * VL; for (i = 0; i < 4; i++, a += 32) { *q++ = 0xe0 + 4 * i; *q++ = a >> 16; *q++ = 0xe2 + 4 * i; *q++ = a; } }
        abgp = q - c; for (i = 4; i < 8; i++) { *q++ = 0xe0 + 4 * i; *q++ = 0; *q++ = 0xe2 + 4 * i; *q++ = 0; }
        apal = q - c; for (k = 0; k < 16; k++) { *q++ = 0x106; *q++ = (k >> 1) << 13 | (k & 1) << 9 | 0xa0; for (i = 0; i < 32; i++) { *q++ = 0x180 + 2 * i; *q++ = 0; } }
        apanel = q - c;
        for (k = 0; k < 16; k++) {              /* the panel with the score, a colour for each line; it uses colours 16 to 31, which no dusk dims */
            *q++ = (TOP + k) << 8 | 7; *q++ = 0xfffe; for (i = 0; i < 2; i++) { *q++ = 0x106; *q++ = i ? 0x2a0 : 0xa0; *q++ = 0x1a0; *q++ = 0; *q++ = 0x1ae; *q++ = 0; *q++ = 0x1a8; *q++ = 0; *q++ = 0x1ac; *q++ = 0; }
        }
        *q++ = (TOP + 15) << 8 | 0xd9; *q++ = 0xfffe; acon0b = q - c + 1; *q++ = 0x100; *q++ = 0x0201; acon1 = q - c + 1; *q++ = 0x102; *q++ = 0; *q++ = 0x10c; *q++ = 0xff; *q++ = 0x108; *q++ = 200; *q++ = 0x10a; *q++ = 200;
        afgp = q - c; for (i = 0; i < 4; i++) { *q++ = 0xe0 + 4 * i; *q++ = 0; *q++ = 0xe2 + 4 * i; *q++ = 0; } *q++ = 0x106; *q++ = 0xa0;
        astep = q - c;
        for (k = 0; k < NSTEP; k++) { *q++ = (TOP + 16 + 2 * k & 255) << 8 | 0xd9; *q++ = 0xfffe; for (i = 1; i < STEPW / 2; i++) { *q++ = 0x1fe; *q++ = 0; } }
        *q++ = 0xffff; *q++ = 0xfffe;
        for (k = 0; k < NSTEP; k++) { static const u8 sel[8] = {0, 18, 36, 54, 72, 90, 108, 126}; u16 z; for (z = 0; z < 8; z++) c[astep + k * STEPW + 14 + sel[z]] = 0x106; }
    }
    w = room[6]; part = (u16 *)w; w += NPART * sizeof(struct piece); pold[0] = (u16 *)w; w += 2 * NOLD; pold[1] = (u16 *)w; w += 2 * NOLD;
    for (n = 0; n < 3; n++) for (i = 0; i < 8; i++) { blist[n][i] = (u32 *)w; *blist[n][i] = 0; w += 201 * 4; } blong = 1; if (afast) light_init(afast);
    { u32 a = (u32)buf[1] - 8 + 212 * BL; for (i = 0; i < 4; i++, a += 40) { atl[ainfo[38 + i]] = a >> 16; atl[ainfo[38 + i] + 2] = a; } }
    akind = 99; for (n = 0; n < NBOB; n++) akey[n] = 0;
}
