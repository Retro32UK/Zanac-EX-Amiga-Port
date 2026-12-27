/* The MSX2 machine as seen by the translated game, done with Amiga hardware.

   video memory lines 0-511 of SCREEN 5 live in "vram" as interleaved bitplanes (4 x 32 bytes a line). Lines 0-255 are the
   playfield, a ring that scrolls vertically; two display buffers hold copies of it with the sprites drawn in. */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32; typedef signed char s8; typedef short s16; typedef long s32;
#define HW(r) (*(volatile u16 *)(0xdff000 + (r)))
#define LATE __attribute__((section(".bss.late")))     /* not used before the options are left: has the place of their picture */
#define HWL(r) (*(volatile u32 *)(0xdff000 + (r)))
#define CIAA(r) (*(volatile u8 *)(0xbfe001 + ((r) << 8)))
#define VL 128                                  /* bytes a line in vram */
#define BL 160                                  /* bytes a line in the display buffers (4 x 40, 32 pixels of margin each side) */
#define TOP 0x42                                /* first raster line: 212 lines centred on a PAL screen */
#define NBOB 256

u8 *zz;                                         /* Z80 address 0 (signed 16-bit offsets) */
u8 bigbang, *vram, *buf[2], *bobs; u16 *cop[2]; s8 *smp;
u8 vr[64], psg[16], keys[12];
u8 latch, have, palphase, patdirty, back, copn, joy, inisr;
u16 vaddr, frames, nold[2]; u16 pal[16]; u32 trouble; u32 c2p[256]; u32 LATE p2c[256]; extern u32 pats[0x800]; u8 patline[64];
u32 LATE bobkey[NBOB]; static u32 LATE akey[NBOB];
struct rect { u16 y, h, xb, wb; } dirty[256]; u8 dhead, dtail[2], dfull[2];
struct old { u16 row; s16 xb; u16 n, pad; } olds[2][120] LATE;      /* olds: where in vram, where in the buffer, size for the blitter; aold in aga.c as the names say */
#define KEEP(o, r, x, k) (o->row = ((r) << 7) + (x), o->xb = (lineof[r] << 5) + (x), o->n = (k) << 8 | 2, o++)
/* HMMC in progress */
u16 hx, hy, hn, hleft, hrows; u32 hacc;
#define Z(a) zz[(s16)(a)]

static volatile u8 qon; static u8 late; void qdrain(void), qnext(void);      /* blits wait in a queue, see aga.c */
static volatile u16 beat; static u16 stuck; extern u32 frame3, frame6; void crash(u32 n, u16 *f);
static inline void bwait(void) { while (HW(2) & 0x4000) ; }
static inline void bsync(void) { if (qon) qdrain(); bwait(); }          /* where the queue of the AGA modes may still be at work */

static void mark(u16 y, u16 h, u16 xb, u16 wb) {
    u8 last = dhead - 1;
    if (y >= 256) {                             /* lines 320-383 hold the sprite shapes, one byte for two pixels */
        for (; h; h--, y++) if (y >= 320 && y < 384) patline[y - 320] = patdirty = 1;
        return;
    }
    if (y + h > 256) h = 256 - y;
    if (dhead != dtail[0] && dhead != dtail[1] && dirty[last].y == y && dirty[last].h == h && dirty[last].xb + dirty[last].wb == xb) { dirty[last].wb += wb; return; }
    dirty[dhead].y = y; dirty[dhead].h = h; dirty[dhead].xb = xb; dirty[dhead].wb = wb;
    dhead++;
    if (dhead == dtail[0]) { dfull[0] = 1; dtail[0] = dhead; }
    if (dhead == dtail[1]) { dfull[1] = 1; dtail[1] = dhead; }
}
static void setpx(u16 x, u16 y, u8 c) {
    u8 *p = vram + ((u32)(y & 511) << 7) + ((x & 255) >> 3), m = 0x80 >> (x & 7); u16 i;
    for (i = 0; i < 4; i++, p += 32, c >>= 1) if (c & 1) *p |= m; else *p &= ~m;
}
static u8 getpx(u16 x, u16 y) {
    u8 *p = vram + ((u32)(y & 511) << 7) + ((x & 255) >> 3), m = 0x80 >> (x & 7), c = 0;
    if (p[0] & m) c |= 1; if (p[32] & m) c |= 2; if (p[64] & m) c |= 4; if (p[96] & m) c |= 8;
    return c;
}
static void copy8(const u8 *s, u8 *d) {         /* one 8 x 8 cell */
#define L(o) d[o] = s[o]; d[o + 32] = s[o + 32]; d[o + 64] = s[o + 64]; d[o + 96] = s[o + 96];
    L(0) L(128) L(256) L(384) L(512) L(640) L(768) L(896)
}
static void hbyte(u8 v) {
    if (!hrows) return;
    if (!((hx | vr[40]) & 7)) {                 /* whole cells: gather 8 pixels */
        hacc = hacc << 2 | c2p[v];
        if (!((hn += 2) & 7)) {
            u8 *p = vram + ((u32)(hy & 511) << 7) + ((hx + hn - 8) >> 3);
            p[0] = hacc; p[32] = hacc >> 8; p[64] = hacc >> 16; p[96] = hacc >> 24; hacc = 0;
        }
    } else { setpx(hx + hn, hy, v >> 4); setpx(hx + hn + 1, hy, v & 15); hn += 2; }
    if (hn >= hleft) { hn = 0; hacc = 0; hy++; if (!--hrows) { u16 h = vr[42] | (vr[43] & 3) << 8; mark(hy - h, h, hx >> 3, (hleft + 7) >> 3); } }
}
static void cmd(void) {
    u16 sx = vr[32], sy = vr[34] | (vr[35] & 3) << 8, dx = vr[36], dy = vr[38] | (vr[39] & 3) << 8;
    u16 nx = vr[40] | (vr[41] & 1) << 8, ny = vr[42] | (vr[43] & 3) << 8, c = vr[46] >> 4, i, j;
    if (!nx) nx = 256;
    if (vr[45] & 0x0d) trouble |= 1;
    if (dy > 511 || (c != 15 && c != 12 && sy > 511)) { trouble |= 2; return; }
    switch (c) {
    case 15: hx = dx; hy = dy; hn = 0; hleft = nx; hrows = ny; hacc = 0; hbyte(vr[44]); return;
    case 13:
        if (!((sx | dx | nx) & 7)) {
            u8 *s = vram + ((u32)sy << 7) + (sx >> 3), *d = vram + ((u32)dy << 7) + (dx >> 3);
            nx >>= 3;
            if (nx == 1 && ny == 8) copy8(s, d);
            else for (j = 0; j < ny * 4; j++, s += 32, d += 32) for (i = 0; i < nx; i++) d[i] = s[i];
            mark(dy, ny, dx >> 3, nx); return;
        }
        for (j = 0; j < ny; j++) for (i = 0; i < nx; i++) setpx(dx + i, dy + j, getpx(sx + i, sy + j));
        break;
    case 9:
        for (j = 0; j < ny; j++) for (i = 0; i < nx; i++) { u8 v = getpx(sx + i, sy + j), o; if (!v && vr[46] & 8) continue;
            if ((o = vr[46] & 7)) { u8 w = getpx(dx + i, dy + j); v = o == 1 ? v & w : o == 2 ? v | w : o == 3 ? v ^ w : v ^ 15; }      /* the ending does this */
            setpx(dx + i, dy + j, v); }
        if ((vr[46] & 7) > 4) trouble |= 4;
        break;
    case 12:
        if (!((dx | nx) & 7)) {
            u32 v = c2p[vr[44]]; u8 *d = vram + ((u32)dy << 7) + (dx >> 3), p;
            nx >>= 3;
            for (j = 0; j < ny; j++) for (p = 0; p < 4; p++, d += 32) { u8 b = (v >> (8 * p) & 3) * 0x55; for (i = 0; i < nx; i++) d[i] = b; }
            mark(dy, ny, dx >> 3, nx); return;
        }
        for (j = 0; j < ny; j++) for (i = 0; i < nx; i++) setpx(dx + i, dy + j, i & 1 ? vr[44] & 15 : vr[44] >> 4);
        break;
    default: trouble |= 8; return;
    }
    mark(dy, ny, dx >> 3, ((dx & 7) + nx + 7) >> 3);
}
static void colours(void);
#ifndef GM
#define GM 1
#endif
u8 *aga, *afast; static u8 gmax = 1, rapid; static void speed(void); static u16 line(void); static u8 ashow;                          /* what the loader put in memory for the AGA chips; 1: one of their lists is on show, 2: the title's */
extern u8 amode, bhell; u8 gmode = GM;           /* 1: Amiga graphics */
 static u16 grade(u16 c); static void gpal(u16 n);
void wreg(u16 n, u16 v) {
    vr[n] = v;
    if (n == 44) hbyte(v); else if (n == 46) cmd(); else if (n == 16) palphase = 0; else if (n == 7 || n == 8) colours();
}
void vout(u16 port, u16 v) {
    port &= 0xff; v &= 0xff;
    if (port == 0x9b) { u16 n = vr[17] & 63; if (!(vr[17] & 0x80)) vr[17] = (n + 1) & 63; if (n != 17) wreg(n, v); }
    else if (port == 0x99) { if (!have) { latch = v; have = 1; } else { have = 0; if (v & 0x80) wreg(v & 63, latch); else vaddr = (v & 63) << 8 | latch; } }
    else if (port == 0x98) {
        u32 a = (u32)(vr[14] & 7) << 14 | vaddr;
        have = 0;
        if (++vaddr > 0x3fff) { vaddr = 0; vr[14]++; }
        if (a < 0xfc00) {
            u8 *p = vram + ((a >> 7) << 7) + ((a & 127) >> 2), s = 6 - 2 * (a & 3), m = ~(3 << s), i; u32 b = c2p[v];
            for (i = 0; i < 4; i++, p += 32, b >>= 8) *p = (*p & m) | ((u8)b & 3) << s;
            if (a < 0x8000) mark(a >> 7, 1, (a & 127) >> 2, 1);
            else if (a >= 0xa000 && a < 0xc000) patline[(a - 0xa000) >> 7] = patdirty = 1;
        }
    } else if (port == 0x9a) {
        u16 n = vr[16] & 15;
        if (!palphase) { u16 r = v >> 4 & 7, b = v & 7; palphase = 1; pal[n] = (pal[n] & 0x0f0) | (r * 2 + (r >> 2)) << 8 | (b * 2 + (b >> 2)); }
        else { u16 g = v & 7; palphase = 0; pal[n] = (pal[n] & 0xf0f) | (g * 2 + (g >> 2)) << 4; vr[16] = (n + 1) & 15; gpal(n); colours(); }
    }
}
/* a row of 8 x 8 cells of the playfield: tiles at t, first at x,y */
void cells(const u8 *t, u16 n, u16 xy) {
    u16 x = xy >> 11, y = xy & 255; u8 *d = vram + ((u32)y << 7) + x; const u8 *tiles = vram + 32768;
    mark(y, 8, x, n);
    while (n--) { u16 c = *t++; copy8(tiles + ((c & 0xe0) << 5) + (c & 31), d++); }
}
/* ---- display */
static u16 *ptrs(u16 *c, u32 a) {
    u16 i, step = 32;
    if (a >= (u32)buf[0] && a < (u32)buf[0] + 512L * BL) step = 40;
    for (i = 0; i < 4; i++, a += step) { *c++ = 0xe0 + 4 * i; *c++ = a >> 16; *c++ = 0xe2 + 4 * i; *c++ = a; }
    return c;
}
static u16 *lwait(u16 *c, u16 row, u8 *far) {   /* end of the picture on this row */
    u16 l = TOP + row;
    if (l > 255 && !*far) { *c++ = 0xffdf; *c++ = 0xfffe; *far = 1; }
    *c++ = (l & 255) << 8 | 0xd1; *c++ = 0xfffe;
    return c;
}
static u8 title(void); static void helpbar(void); static u8 bar, belows, recolour; static u32 sp[8];         /* where the sprites are; the lists load it, so that a late frame does no harm */
static u8 stale;                                 /* the list just set waits for the next picture although that one's interrupt is already due: we are late.
                                                   The list and buffer on show would be the next to be written, so that turn is left out */
#define SWAPPED() (stale = HW(0x1e) >> 5 & 1)
static u16 *window(u16 *c, u8 wide, u16 rows) { *c++ = 0x1fc; *c++ = 0; *c++ = 0x106; *c++ = 0x0c00; *c++ = 0x10c; *c++ = 0x11; /* as on the first Amigas */   /* part of each list, so that it changes together with the picture */
    *c++ = 0x8e; *c++ = TOP << 8 | (wide ? 0x71 : 0xa1); *c++ = 0x90; *c++ = (TOP + rows & 255) << 8 | (wide ? 0xc9 : 0xa1);
    *c++ = 0x92; *c++ = wide ? 0x38 : 0x48; *c++ = 0x94; *c++ = wide ? 0xd0 : 0xc0; return c;
}
static u16 *spritemoves(u16 *c) { u16 i; for (i = 0; i < 8; i++) { *c++ = 0x120 + 4 * i; *c++ = sp[i] >> 16; *c++ = 0x122 + 4 * i; *c++ = sp[i]; } return c; }
static void copper(u8 split, u8 *page, u16 mod, u16 off, u16 line, u16 scroll) {
    u16 *c = cop[copn], w = (256 - scroll) & 255; u8 far = 0, below = !split && title() && !scroll && Z(0xf3e0) & 0x40;
    *c++ = 0x100; *c++ = Z(0xf3e0) & 0x40 ? 0x4200 : 0x0200; c = spritemoves(c); c = window(c, 0, !split && title() && !scroll ? 236 : 212);
    if (below) { u16 i; helpbar(); belows = 1; for (i = 1; i < 4; i++) { *c++ = 0x180 + 2 * i; *c++ = pal[i]; } } else if (belows) { belows = 0; recolour = 2; }      /* it has changed these */
    if (split) {
        *c++ = 0x108; *c++ = 96; *c++ = 0x10a; *c++ = 96;
        c = ptrs(c, (u32)vram + (u32)0x1d8 * VL);
        c = lwait(c, 15, &far);
        *c++ = 0x108; *c++ = mod; *c++ = 0x10a; *c++ = mod;
        c = ptrs(c, (u32)page + (u32)((scroll + 16) & 255) * line + off);
        if (w <= 16) w = 0;
    } else { *c++ = 0x108; *c++ = mod; *c++ = 0x10a; *c++ = mod; c = ptrs(c, (u32)page + (u32)scroll * line + off); }
    if (w && w < 212) { c = lwait(c, w - 1, &far); c = ptrs(c, (u32)page + off); }
    if (below) {                                /* below the picture: the help */
        c = lwait(c, 211, &far); *c++ = 0x100; *c++ = 0x2200; c = ptrs(c, (u32)buf[1] + 212 * BL + 4) - 8; *c++ = 0x108; *c++ = BL - 32; *c++ = 0x10a; *c++ = BL - 32;
        *c++ = 0x182; *c++ = 0xfff; *c++ = 0x184; *c++ = 0xfc4; *c++ = 0x186; *c++ = 0x113;
    }
    *c++ = 0xffff; *c++ = 0xfffe;
    HWL(0x80) = (u32)cop[copn]; copn ^= 1; SWAPPED();
}
static void glist(u8 split, u8 *page, u16 mod, u16 off, u16 line, u16 scroll);
static void blitrect(u8 *d, u16 y, u16 h, u16 xb, u16 wb) {
    u16 x = xb & ~1, w = (xb + wb + 1 - x) >> 1;
    bwait();
    HWL(0x40) = 0x09f00000; HWL(0x44) = 0xffffffff;
    HW(0x64) = 32 - 2 * w; HW(0x66) = 40 - 2 * w;
    HWL(0x50) = (u32)vram + ((u32)y << 7) + x; HWL(0x54) = (u32)d + (u32)y * BL + 4 + x;
    HW(0x58) = (h * 4) << 6 | w;
}
#ifdef PROF
static u16 pstep, conv; static void gstat(void), gend(void), gtime(u16 n); static u16 gt0;
#endif
static u8 blink;                                /* which of the four sets of shapes */
static u32 pl01[16], pl23[16];                  /* colour -> which planes are set, as masks for two 16-bit planes */
void light(u32 *im); static void arender(void);
static u8 LATE bobused[NBOB]; static u8 bobnow;      /* the picture each was last used in: two shapes of one picture must not share a place */
#define KEPT(e) ((u16)((e) - 200) < 28 || (e) >= 248)      /* places of the flame and of the leaning ship */
static u8 LATE boxtop[NBOB], boxlen[NBOB];     /* the rows of a shape that are not empty: only those are drawn, and put back */
static void box(u16 e) {
    const u32 *m = (const u32 *)(bobs + ((u32)e << 8)) + 32; u16 a = 0, z = 16;
    while (a < 16 && !m[2 * a]) a++; while (z > a && !m[2 * z - 2]) z--;
    boxtop[e] = a; boxlen[e] = z - a;
}
static u32 meet(u32 v, u32 w, u8 pair) { u16 x = w; if (pair > 32) x >>= pair - 32; else x <<= 32 - pair; w = x; return (w | w << 16) & v; }
static u8 *bob(u32 key, const u8 *l, u8 pair) {      /* pair: 1 two in the same place, else 32 + how far to the right the second is: only the colour where they meet */
    u16 e = ((l[2] >> 2) + ((u16)(blink & 3) << 6) + (u16)l[3] * 11 + (pair ? 101 : 0)) & (NBOB - 1), r = 16; u32 *im;
    if (bobkey[e] != key) {                     /* one or two places further on, if another of this picture was here first? */
        u16 i, f = e; for (i = 0; i < 3; i++) { f = (f + 1) & (NBOB - 1); if (bobkey[f] == key) { e = f; break; } }
        if (i == 3) for (;; e = (e + 1) & (NBOB - 1)) { if ((u16)(e - 200) < 28) e = 228; else if (e >= 248) e = 0; if (bobused[e] != bobnow || bobkey[e] == key) break; }
    }
    bobused[e] = bobnow; im = (u32 *)(bobs + ((u32)e << 8));
    if (bobkey[e] == key) return (u8 *)im;
#ifdef PROF
    conv++;
#endif
    bobkey[e] = key; if (gmode < 2) bwait();        /* AGA: nothing that is in the queue uses this place */
    { u16 bank = (u16)(blink & 3) << 11;
      const u8 *p = (u8 *)pats + bank + ((u16)(l[2] & 0xfc) << 3), *c = &Z(0xcd00) + ((u16)l[3] << 4);
      if (l[3] < 0x20) {                        /* one colour, or two */
        u16 x = l[3] & 15, y = pair ? l[7] & 15 : 0; u32 x0 = pl01[x], x1 = pl23[x], y0 = pl01[y], y1 = pl23[y];
        const u8 *q = (u8 *)pats + bank + ((u16)(l[6] & 0xfc) << 3);
        if (!y) for (; r; r--) { u32 v = 0; if (x) { v = p[0] << 8 | p[16]; v |= v << 16; } p++; im[32] = im[33] = v; *im++ = v & x0; *im++ = v & x1; }
        else for (; r; r--) { u32 v = (u16)(p[0] << 8 | p[16]), w = (u16)(q[0] << 8 | q[16]); v |= v << 16; w |= w << 16; p++; q++; if (pair > 1) w = meet(v, w, pair); if (!x) v = 0;      /* colour 0 shows the ground */
            im[32] = im[33] = v | w; *im++ = v & x0 | w & y0; *im++ = v & x1 | w & y1; }
      } else {
        const u8 *q = (u8 *)pats + bank + ((u16)(l[6] & 0xfc) << 3); u16 y = pair ? l[7] & 15 : 0;
        for (; r; r--) { u16 x = *c++ & 15; u32 v = 0, w = 0;
            if (x) { v = (u16)(p[0] << 8 | p[16]); v |= v << 16; } if (y) { w = (u16)(q[0] << 8 | q[16]); w |= w << 16; } p++; q++; if (pair > 1) w = meet(v, w, pair);
            im[32] = im[33] = v | w; *im++ = v & pl01[x] | w & pl01[y]; *im++ = v & pl23[x] | w & pl23[y]; }
      }
    }
    if (gmode) light((u32 *)(bobs + ((u32)e << 8)));
    box(e);
    return bobs + ((u32)e << 8);
}
/* the ship leans into its turns: its shape drawn again narrower, more so on the side that goes down, that side in shade and a
   line lower, the other a line higher. Four extra shapes, made when first needed. And its engine burns. */
#define NEXTRA 13                               /* things the MSX does not draw: the flame, and up to 3 x 4 pieces of sparks */
static u8 tn, tshown, busy, extra[NEXTRA + 1][4], ne, shake; static u8 *xbobs;
static s8 lean; static u8 fsize, fphase;
#define flame extra[0]
static struct { u8 x, y, age; } spark[3];
static void burst(u8 x, u8 y, u8 big);
static void events(void) {                      /* watches the game's objects for what blows up */
    static u8 was[21]; const u8 *o = &Z(0xc4a0); u16 i, q; static u8 next, ship0;
    for (i = 0; i < 21; i++, o += 32) {
        u8 t = o[0] & 127, w = was[i]; if (t == w) continue; was[i] = t;
        if (t == 0x23 || t == 0x50) { burst(o[2], o[1], (w >= 0x31 && w <= 0x34) || (w >= 7 && w <= 9) || (w >= 0x49 && w <= 0x4f) || w == 0x5a); spark[next].x = o[2]; spark[next].y = o[1]; spark[next].age = 1; if (++next == 3) next = 0; }
        if ((w >= 0x31 && w <= 0x34) || (w >= 7 && w <= 9) || (w >= 0x49 && w <= 0x4f) || w == 0x5a) if (t == 0x23 || t == 0x50) shake = bigbang = 14;
    }
    i = (Z(0xc400) & 127) == 0x3c; if (i && !ship0) { burst(Z(0xc402), Z(0xc401), 1); shake = 20; spark[next].x = Z(0xc402); spark[next].y = Z(0xc401); spark[next].age = 1; if (++next == 3) next = 0; } ship0 = i;
    if (!ne) ne = 1, extra[0][0] = 220, extra[0][2] = 0xff;
    for (i = 0; i < 3; i++) if (spark[i].age) {
        if (busy) { spark[i].age = 0; continue; }
        u16 g = (spark[i].age - 1) >> 1; if (++spark[i].age > 20) { spark[i].age = 0; continue; }
        for (q = 0; q < 4; q++) {
            s16 x = spark[i].x - (q & 1 ? 0 : 16), y = spark[i].y - (q & 2 ? 0 : 16); u8 *e = extra[ne];
            if (x < 0 || x > 240 || y < 17 || y > 195) continue;
            e[0] = y - 1; e[1] = x; e[2] = 4 * g + q; e[3] = 0; ne++;
        }
    }
}
static void sparks(void) {                      /* ten steps of a burst, 32 x 32 in four pieces */
    static const s8 dx[14] = {15, 12, 8, 2, -5, -10, -14, -15, -11, -6, 0, 6, 11, 13}, dy[14] = {2, 9, 13, 15, 13, 10, 5, -3, -9, -14, -15, -12, -8, -4};
    u16 g, i, z; u32 *c = (u32 *)xbobs; for (i = 0; i < 40 * 64; i++) c[i] = 0;
    for (g = 0; g < 10; g++) for (i = 0; i < 14; i++) for (z = 0; z < 4; z++) {
        s16 f = g + 2 + (i & 3), far = (s16)(f * (26 - f)) >> 3, x = 16 + ((s16)(dx[i] * far) >> 4) + (z & 1), y = 16 + ((s16)(dy[i] * far) >> 4) + (z >> 1); u16 *b, m; u8 col;
        if ((g > 5 && z) || (g > 7 && i & 1) || x < 0 || x > 31 || y < 0 || y > 31) continue;
        b = (u16 *)(xbobs + ((u32)(4 * g + (x >> 4) + (y >> 4 << 1)) << 8)) + 4 * (y & 15); m = 0x8000 >> (x & 15);
        col = g < 2 ? 7 : g < 5 ? 6 : g < 8 ? 1 : 8;
        if (col & 1) b[0] |= m; if (col & 2) b[1] |= m; if (col & 4) b[2] |= m; if (col & 8) b[3] |= m;
        b[64] |= m; b[65] |= m; b[66] |= m; b[67] |= m;
    }
}
extern u16 turn[4][2][256];                     /* what becomes of the left and the right half of a row */
static const u8 from[2][16] = { {255, 0, 1, 2, 4, 5, 6, 7, 8, 9, 11, 13, 15, 255, 255, 255}, {255, 255, 0, 2, 4, 5, 6, 7, 8, 10, 12, 15, 255, 255, 255, 255} };
static void turns(void) {
    u16 v, i, c, k, p;
    for (i = 0; i < 256; i++) { p2c[i] = 0; for (p = 0; p < 4; p++) p2c[i] |= (u32)((i >> (6 - 2 * p) & 2) << 3 | (i >> (6 - 2 * p) & 1)) << (24 - 8 * p); }
    for (v = 0; v < 4; v++) for (i = 0; i < 16; i++) if ((c = from[v & 1][i]) != 255) {
        u16 sm = 0x8000 >> (v & 2 ? 15 - c : c), dm = 0x8000 >> (v & 2 ? 15 - i : i);
        for (k = 0; k < 256; k++) { if (sm >> 8 & k) turn[v][0][k] |= dm; if (sm & k) turn[v][1][k] |= dm; }
    }
}
static u8 *shipbob(u32 key, const u8 *l) {
    /* columns that go down a line, up a line, and into the shade */
    static const u16 dn[4] = {0x0018, 0x0030, 0x1800, 0x0c00}, upw[4] = {0, 0x3000, 0, 0x000c}, dark[4] = {0x0078, 0x0070, 0x1e00, 0x0e00};
    s16 q = lean < 0 ? -lean : lean; u16 lev = q >= 8 ? 2 : q >= 3 ? 1 : 0, v, e, r, w; u8 *s = bob(key, l, 1); u16 *d; const u16 *a = (const u16 *)s;
    if (!lev) return s;
    v = lev - 1 + (lean < 0 ? 2 : 0); e = 248 + v + (l[3] & 1 ? 0 : 4); d = (u16 *)(bobs + ((u32)e << 8));
    key = key & 0xffffff | (u32)v << 24 | 0x20000000;
    if (bobkey[e] == key) return (u8 *)d;
    bobkey[e] = key; if (gmode < 2) bwait();        /* AGA: nothing that is in the queue uses this place */
    { const u16 *hi = turn[v][0], *lo = turn[v][1]; u16 md = dn[v], mu = upw[v], mid = ~(md | mu), above[5] = {0, 0, 0, 0, 0}, *m;
      for (r = 0; r < 16; r++, a += 4, d += 4) {
        const u8 *z = (const u8 *)a;
        for (w = 0; w < 5; w++) {
            u16 o = w == 4 ? 128 : 2 * w, x = hi[z[o]] | lo[z[o + 1]], y = x & mid | above[w] & md;
            if (mu && r < 15) y |= (hi[z[o + 8]] | lo[z[o + 9]]) & mu;
            above[w] = x; if (w < 4) d[w] = y; else { m = d + 64; m[0] = y; m[1] = y; m[2] = y; m[3] = y; }
        }
        d[1] &= ~(d[0] & d[2] & ~d[3] & dark[v]);       /* white turns to blue */
      } }
    box(e);
    return bobs + ((u32)e << 8);
}
static u8 burn(const u8 *l) {                   /* once a picture: which way the ship leans, how much it burns */
    u8 j = Z(0xc000), full = j & 1 || Z(0xc011); s8 to = Z(0xc011) ? 0 : j & 8 ? 9 : j & 4 ? -9 : 0;
    if (lean < to) lean++; else if (lean > to) lean--;
    if (lean < to) lean++; else if (lean > to) lean--;
    fphase++;
    if (full) { if (fsize < 12) fsize += 2; } else if (j & 2) { if (fsize) fsize--; } else if (fsize > 4) fsize--; else if (fsize < 4) fsize++;
    flame[0] = fsize > 1 ? l[0] + 13 : 220; flame[1] = l[1]; flame[2] = 0xff; flame[3] = 0;
    return 1;
}
static u8 *flamebob(void) {
    u16 z = fsize >> 1, v = fphase >> 1 & 3, e = 200 + 4 * z + v, r, len = 2 * z + (v & 1 ? 1 : v == 2 ? 2 : 0), n; u16 *d = (u16 *)(bobs + ((u32)e << 8)); u32 key = 0x40000000 | e;
    if (bobkey[e] == key) return (u8 *)d;
    bobkey[e] = key; if (gmode < 2) bwait();        /* AGA: nothing that is in the queue uses this place */
    for (r = 0; r < 128; r++) d[r] = 0;
    for (r = 0; r < len && r < 16; r++, d += 4) {       /* white, yellow, red, dark red from the middle and the nozzle outwards */
        u16 left = len - r, wide = left > 6 ? 3 : left > 2 ? 2 : 1, o = 0, in = 0, core = 0;
        for (n = 8 - wide; n < 8 + wide; n++) o |= 0x8000 >> n;
        if (wide > 1) for (n = 9 - wide; n < 7 + wide; n++) in |= 0x8000 >> n;
        if (3 * r < len) core = 0x0180;
        if (left <= 2 || (v & 1 && left == 5)) { d[3] = o; o = 0; in = 0; core = 0; }        /* 8 */
        d[0] = o & ~in | core; d[1] = in | core; d[2] = in | core;                          /* 1, 6, 7 */
        d[64] = d[65] = d[66] = d[67] = d[0] | d[1] | d[3];
    }
    box(e);
    return bobs + ((u32)e << 8);
}
static void shapes(void) {
    u16 y, x; u8 *s = vram + 320L * VL; u32 *d = pats;
    for (y = 0; y < 64; y++, s += VL, d += 32) if (patline[y]) {
        patline[y] = 0;
        for (x = 0; x < 32; x++) { u32 v = p2c[s[x + 96]]; v += v; v |= p2c[s[x + 64]]; v += v; v |= p2c[s[x + 32]]; v += v; d[x] = v | p2c[s[x]]; }
    }
    patdirty = 0; for (y = 0; y < NBOB; y++) bobkey[y] = akey[y] = 0;       /* and the painted copies: they carry the same keys */
}
static u16 lineof[256];                         /* row * BL as u16 pairs is too big: kept / 32 */
/* one 16 x 16 shape; shadows use only its outline */
/* most objects look as they did in the last picture, at the same place of the list */
static struct { u16 a, b; u32 key; u8 *im; u8 e, blink, pair, z; } memo[100] LATE;
static inline u8 *bobof(u16 j, const u8 *l, u8 pair) {
    u16 a = *(const u16 *)(l + 2), b = pair ? *(const u16 *)(l + 6) : 0; u32 key;
    if (memo[j].a == a && memo[j].b == b && memo[j].pair == pair && memo[j].blink == blink && memo[j].key && bobkey[memo[j].e] == memo[j].key) { bobused[memo[j].e] = bobnow; return memo[j].im; }
    key = 0x80000000 | (u32)(blink & 3) << 24 | (u32)l[2] << 6 | l[3];
    if (pair) key |= (u32)(((l[6] & 0xfc) << 2 | (l[7] & 15)) + 1) << 14;
    if (pair > 1) key ^= 0x80000000 | (u32)(pair - 17) << 26;      /* 17 to 47: never the key of a flame or of the ship */
    memo[j].pair = pair; memo[j].a = a; memo[j].b = b; memo[j].blink = blink; memo[j].key = key; memo[j].im = bob(key, l, pair); memo[j].e = (u32)(memo[j].im - bobs) >> 8;
    return memo[j].im;
}
static const u32 *chk;                          /* every other pixel, on each row the ones between: for the shadows */
static struct old *blit(struct old *o, u8 *d, u8 *im, u16 row, u16 x, u16 op) {
    u16 xb = x >> 4 << 1, sh = x << 12, n = 16, n1; u32 t, e = (u32)(im - bobs) >> 8;
    if (e < NBOB) { u16 a = boxtop[e]; n = boxlen[e]; if (!n) return o; im += a << 3; row = row + a & 255; }      /* the others are at xbobs, behind these */
    n1 = row + n > 256 ? 256 - row : n; t = (u32)d + ((u32)lineof[row] << 5) + 4 + xb;
    bwait();
    HW(0x40) = sh | op; HW(0x42) = op == 0x0fca ? sh : 0;
    HWL(0x50) = (u32)im + 128; HWL(0x4c) = op == 0x0fca ? (u32)im : (u32)(chk + 4 * (row & 1)); HWL(0x48) = t; HWL(0x54) = t; HW(0x58) = n1 << 8 | 2;
    KEEP(o, row, xb, n1);
    if (n1 < n) {
        t = (u32)d + 4 + xb;
        bwait(); HWL(0x48) = t; HWL(0x54) = t; HW(0x58) = (n - n1) << 8 | 2;      /* sources carry on */
        KEEP(o, 0, xb, n - n1);
    }
    return o;
}
/* rows from..from+n of a shape, for the MSX picture */
/* the two loops with the most to do are in glue.s */
struct item { u8 *im; u16 row, x, size, len; };
struct old *drawbobs(const struct item *list, const struct item *end, struct old *o, u8 *d4); void putback(const struct old *o, const struct old *end, const u8 *from, u8 *d4);
static struct old *blitrows(struct old *o, u8 *d, u8 *im, u16 row, u16 x, u16 from, u16 n) {
    u16 xb = x >> 4 << 1, sh = x << 12, n1; u32 t;
    im += 8 * from; row = (u8)(row + from); n1 = row + n > 256 ? 256 - row : n; t = (u32)d + ((u32)lineof[row] << 5) + 4 + xb;
    bwait(); HW(0x40) = sh | 0x0fca; HW(0x42) = sh; HWL(0x50) = (u32)im + 128; HWL(0x4c) = (u32)im; HWL(0x48) = t; HWL(0x54) = t; HW(0x58) = n1 << 8 | 2;
    KEEP(o, row, xb, n1);
    if (n1 < n) { t = (u32)d + 4 + xb; bwait(); HWL(0x48) = t; HWL(0x54) = t; HW(0x58) = (n - n1) << 8 | 2; KEEP(o, 0, xb, n - n1); }
    return o;
}
/* The MSX2 shows eight sprites on a line, the first of the list; if there are more it says so, and the game then takes its
   objects in turn from the front and from the back. Only the MSX picture does this. seen: which rows of each sprite show */
u8 over; static u16 LATE seen[32]; static u8 online[272] LATE __attribute__((aligned(4)));
static u8 crowd(const u8 *l, u16 n, u8 scroll) {
    u32 *q = (u32 *)online; u16 i, r, any = 0; const u8 *s = l; static u8 LATE top[32];
    for (i = 0; i < 68; i += 4) { *q++ = 0; *q++ = 0; *q++ = 0; *q++ = 0; }
    for (i = 0; i < n; i++, s += 4) {
        u8 y = s[0] + ((u8)(s[0] + scroll) != 0xd8), *c = online + y; top[i] = y;
#define ONE (*c++)++;
        ONE ONE ONE ONE ONE ONE ONE ONE ONE ONE ONE ONE ONE ONE ONE ONE
    }
    for (q = (u32 *)(online + 16), i = 0; i < 49; i++) if (*q++ + 0x77777777 & 0x80808080) { any = 1; break; }
    if (!any) return 0;
    for (q = (u32 *)online, i = 0; i < 68; i++) *q++ = 0;
    for (i = 0; i < n; i++) { u8 *c = online + top[i]; u16 m = 0; for (r = 16; r; r--, c++) m = m << 1 | ((*c)++ < 8); seen[i] = m; }
    return 1;
}
void render(void) {
#ifdef PROF
    pstep++; gtime(0);
#endif
    if (stale) { stale = 0; return; }
    if (tshown) { tshown = 0; tn = 0; back = 0; }          /* the title's copy of its picture is still on show */
    bobnow++; if (gmode >= 2) { arender(); return; } bsync();
#ifdef PROF
    gstat();
#endif
    { u8 b = back, *d = buf[b], scroll = Z(0xc088); u16 i, n = Z(0xc079) >> 2; struct old *o = olds[b];
    static const u8 LATE *order[33 + NEXTRA]; static u8 LATE two[33 + NEXTRA]; const u8 *l = &Z(0xc300); u16 k = 0; const u8 *ship = 0;
    blink = Z(0xc01a) & 0x40 ? vr[6] : (u8)(Z(0xc07a) + 1) >> 3;      /* the game itself moves on just after this */
    if (patdirty) shapes();
    /* what changed in the background, then the background under the old sprites */
    if (dfull[b]) { dfull[b] = 0; dtail[b] = dhead; blitrect(d, 0, 256, 0, 32); nold[b] = 0; }
    while (dtail[b] != dhead) { struct rect *r = &dirty[dtail[b]++]; blitrect(d, r->y, r->h, r->xb, r->wb); }
    bwait();
    HWL(0x40) = 0x09f00000; HWL(0x44) = 0xffffffff; HW(0x64) = 28; HW(0x66) = 36;
    putback(o, o + nold[b], vram, d + 4);

#ifdef PROF
    gtime(4);
#endif
    if (n > 32) n = 32;
    over = !gmode && n > 8 && crowd(l, n, scroll);
    for (i = 0; i < n; i++, l += 4) {           /* pairs with the "combine colours" bit become one bob */
        order[k] = l; two[k] = 0;
        if (i + 1 < n && l[7] >= 0x10 && l[7] < 0x20 && l[4] == l[0] && l[5] == l[1]) { two[k] = 1; i++; l += 4; }
        else if (i + 1 < n && l[7] >= 0x10 && l[7] < 0x20 && l[4] == l[0] && (u8)(l[5] - l[1] + 15) < 31) two[k] = 32 + l[5] - l[1];
        if (gmode && two[k] == 1 && !order[k][2] && order[k][6] == 4 && (u8)(order[k][1] + 8) == Z(0xc402)) ship = order[k];
        k++;
    }
    ne = 0;
    if (ship && burn(ship)) ne = 1;
    if (gmode) events();

#ifdef PROF
    gtime(5);
#endif
    o = olds[b];
    { static u8 *im[33 + NEXTRA]; static struct item LATE list[33 + NEXTRA]; struct item *q = list; u16 j, sha = 0;
      for (j = 0; j < ne && k < 33 + NEXTRA; j++) { two[k] = 0; order[k++] = extra[j]; }      /* last: under everything else */
      for (j = 0; j < k; j++) {
        l = order[j]; im[j] = 0;
        if (l >= extra[0] && l < extra[NEXTRA]) { if (l[0] < 211) im[j] = l == extra[0] ? flamebob() : xbobs + ((u32)l[2] << 8); else continue; }
        else if (l[0] >= 211 && l[0] < 240) continue;
        else if (l != ship) im[j] = bobof(j, l, two[j]);
        else im[j] = shipbob(0x80000000 | (u32)(blink & 3) << 24 | (u32)l[2] << 6 | l[3] | (u32)(((l[6] & 0xfc) << 2 | (l[7] & 15)) + 1) << 14, l);
        {   /* 0xd8 would end the list there: the game shows that one a line higher */
            u16 a = 0, n = 16; u32 e = (u32)(im[j] - bobs) >> 8; u8 row = scroll + l[0]; if (row != 0xd8) row++;
            if (e < NBOB) { a = boxtop[e]; n = boxlen[e]; if (!n) continue; }
            q->im = im[j] + (a << 3); q->row = (u8)(row + a); q->x = l[1]; q->size = n << 8 | 2; q->len = n; q++;
        }
      }
      
#ifdef PROF
    gtime(6);
#endif
bwait();
      HWL(0x44) = 0xffff0000; HWL(0x60) = 36L << 16 | (u16)-2; HWL(0x64) = (u32)(u16)-2 << 16 | 36;

#ifndef MAXSH
#define MAXSH 4
#endif
      if (gmode && MAXSH && !busy && k <= 18 && Z(0xc081) != 5) {   /* shadows on the ground, every other pixel */
        HW(0x62) = 0;
        for (j = k; j--; ) if (im[j] && two[j] == 1 && (order[j][2] < 0x40 || order[j][2] > 0x57) && order[j][0] < 190 && order[j][1] < 238) { o = blit(o, d, im[j], (u8)(scroll + order[j][0] + 14), order[j][1] + 9, 0x0f2a); if (++sha == MAXSH) break; }
        bwait(); HW(0x62) = -2;
      }
      
#ifdef PROF
    gtime(7);
#endif
if (!over) o = drawbobs(list, q, o, d + 4);
      else for (j = k; j--; ) if (im[j]) {
        u16 e = (u16)(order[j] - &Z(0xc300)) >> 2, m, m2, a, z, part; u8 row = scroll + order[j][0]; if (row != 0xd8) row++;      /* 0xd8 would end the list there: the game shows that one a line higher */
        if ((seen[e] == 0xffff && (two[j] != 1 || seen[e + 1] == 0xffff))) { o = blit(o, d, im[j], row, order[j][1], 0x0fca); continue; }
        m = seen[e]; m2 = two[j] == 1 ? seen[e + 1] : m;     /* a pair of which only the first still shows is a shape of its own */
        for (part = 0; part < 2; part++) {
            u16 v = part ? m & ~m2 : m & m2; u8 *pic = im[j]; if (!v) continue;
            if (part) { u32 key = 0x80000000 | (u32)(blink & 3) << 24 | (u32)order[j][2] << 6 | order[j][3]; pic = bob(key, order[j], 0); bwait(); HWL(0x44) = 0xffff0000; HWL(0x60) = 36L << 16 | (u16)-2; HWL(0x64) = (u32)(u16)-2 << 16 | 36; }
            for (a = 0; a < 16; a = z) { z = a + 1; if (!(v & 0x8000 >> a)) continue; while (z < 16 && v & 0x8000 >> z) z++; o = blitrows(o, d, pic, row, order[j][1], a, z - a); }
        }
      }
    }

#ifdef PROF
    gtime(8);
#endif
    nold[b] = o - olds[b];
    if (gmode) glist(1, d, BL - 32, 4, BL, scroll); else copper(1, d, BL - 32, 4, BL, scroll);
    back ^= 1;
#ifdef PROF
    gtime(9);
#endif
    }
}
/* ---- sound: three square waves and noise */
/* The keyboard sends nothing more until its last code has been acknowledged. After 1/7 second it loses its step, and codes of its own making and
   lost key-ups follow: a cursor key then stays down for good. So every wait for the next picture looks after it as well (wait50) */
static u8 kq[16], kr, kw, klost;
static void keypoll(void) {
    if (CIAA(13) & 8) {
        u8 k = ~CIAA(12); u16 d; k = k >> 1 | k << 7;     /* the key-up bit comes last */
        CIAA(14) |= 0x40; for (d = 0; d < 3; ) { u8 l = HW(6) >> 8; while ((HW(6) >> 8 & 255) == l) ; d++; } CIAA(14) &= ~0x40;
        if (k > 0xf8 || (u8)(kw - kr) > 15) klost = 1; else kq[kw++ & 15] = k;        /* out of step, or too many: nobody knows what is down */
    }
}
static void nokeys(void) { u16 i; keypoll(); kr = kw; klost = 0; for (i = 0; i < 12; i++) keys[i] = 255; }
static u8 wide; static void nosprites(void); static u8 pressed(void);   /* wide: the sprites hold 64 pixels */
#include "music.c"
#include "bullets.c"
#include "enhance.c"
#include "aga.c"
static void wait50(void); static u8 pressed(void);
static u8 playw, demow;
#include "survive.c"
#include "cracktro.c"
static void input(void); static void remode(void);
#include "player.c"
static void gpal(u16 n) { gp[n] = grade(pal[n]); pdirty |= 1 << n; adirty[0] |= 1 << n; adirty[1] |= 1 << n; }
#ifdef DEBUGBAR
/* bottom line of the status bar, one cell a bit: frames of play (16), vertical blanks missed during them (16) */
static u8 unread;                               /* the game had not finished the previous frame */
static void debugbar(void) {
    static u8 last; static u16 good, late; u8 n = CIAA(8), d = n - last; u16 i; u8 *q = vram + 0x1e7L * VL; u32 *w = (u32 *)(vram + 0x1e0L * VL);
    last = n;
    if (!(vr[0] & 0x10) || Z(0xc400) != 0x81) return;
    for (i = 0; i < 7 * 32; i++) *w++ = 0;
    good++; late += (u8)(d - 1) + unread;
    for (i = 0; i < 32; i++) { u8 v = (i < 16 ? good >> (15 - i) : late >> (31 - i)) & 1 ? 0x7e : 0; q[i] = q[i + 32] = q[i + 64] = q[i + 96] = v; }
}
#endif
static const u8 kmap[128] = {                   /* row << 3 | bit, + 1 */
    [0x0a] = 1, [0x01] = 2, 3, 4, 5, 6, 7, 8, 9, 10,
    [0x33] = 3 * 8 + 1, [0x22] = 3 * 8 + 2, [0x21] = 5 * 8 + 1, [0x14] = 5 * 8 + 2, [0x31] = 5 * 8 + 8,
    [0x60] = 6 * 8 + 1, [0x61] = 6 * 8 + 1, [0x53] = 7 * 8 + 1,
    [0x45] = 7 * 8 + 3, [0x42] = 7 * 8 + 4, [0x19] = 7 * 8 + 5, [0x59] = 7 * 8 + 5, [0x41] = 7 * 8 + 6, [0x5f] = 7 * 8 + 7, [0x44] = 7 * 8 + 8, [0x43] = 7 * 8 + 8,
    [0x40] = 8 * 8 + 1, [0x46] = 8 * 8 + 4, [0x4f] = 8 * 8 + 5, [0x4c] = 8 * 8 + 6, [0x4e] = 8 * 8 + 8, [0x4d] = 8 * 8 + 7,
};
static u8 sfire, god, cheated, helpw, meltw;                  /* for tests: Ctrl with I, the ship cannot die; with N, on to the next area */
static void input(void) {
    static u8 ctrl, gflash;
    u16 j = HW(0x0c); u8 v = 0;
    keypoll(); if (klost) { nokeys(); ctrl = 0; }
    if (kr != kw) {
        u8 k = kq[kr++ & 15], u, m; u = k & 0x80; m = kmap[k & 127]; if (k == 0x50) amode = amode == 2 ? 0 : amode + 1; if (k == 0x51) gmode = gmode == gmax ? 0 : gmode + 1; if (k == 0x52) { bhell = bhell == 2 ? 0 : bhell + 1; }   /* F1 F2 F3 */
        if (k == 0x21 && !ctrl) meltw = 1; if (k == 0x37 && !ctrl) playw ^= 1; if (k == 0x22 && !ctrl) demow = !demow; if (k == 0x45) playw = demow = 0; if (k == 0x54) helpw ^= 1; if (k == 0x45 && helpw) { helpw = 0; m = 0; }       /* F5, ESC */
        else if (k == 0x45 && vr[0] & 0x10 && !(Z(0xc010) & 0x80)) { Z(0xc010) |= 2; sfire = 80; m = 0; }      /* ESC gives up: the end of the game, and a press of fire for its tune */
        if ((k & 127) == 0x63) ctrl = !u;
        if (ctrl && k == 0x17) { god ^= 1; gflash = 100; ask[1] = god ? 23 : 255; if (!god && Z(0xc405) & 0x80) Z(0xc416) = 1; }
        if ((ctrl || tr_skip) && k == 0x36 && Z(0xc400) == 0x81 && !(Z(0xc010) & 0x80)) { u8 a = Z(0xc081); if (a > 11) Z(0xc010) |= 0x28; else { Z(0xc082) = a + 1; Z(0xc010) |= 0x20; } cheated = 1; }      /* the mark of the game's own warp, which works in a base as well */

        if (m) { m--; if (u) keys[m >> 3] |= 1 << (m & 7); else keys[m >> 3] &= ~(1 << (m & 7)); }
    }
    if (((j >> 1) ^ j) & 0x100) v |= 1; if (((j >> 1) ^ j) & 1) v |= 2;
    if (j & 0x200) v |= 4; if (j & 2) v |= 8;
    if (v) keys[8] |= 0xf0;                     /* who uses the stick does not hold a cursor key */
    if (!(CIAA(0) & 0x80)) v |= 0x30;                    /* one button does both jobs, as SPACE does on the MSX */
    if (!(HW(0x16) & 0x4000)) v |= 0x20;
    if (sfire) { sfire--; if (sfire & 4) v |= 0x30; }       /* the page of the best times closes the game: on to the title */
    if (god && Z(0xc400) == 0x81 && !(Z(0xc010) & 0x80)) { Z(0xc405) |= 0x80; Z(0xc416) = 0x40; if (gflash) gflash--; else Z(0xc404) = 2; cheated = 1; }      /* as after a power chip, without end; it blinks for two seconds, then the game's own change of colour is made to end at the usual one */
    { static u8 arm, stop;                      /* fire ends the pause as well: it presses the key once more */
      if (stop) { if (!--stop) keys[7] |= 0x10; } else if (!halted()) arm = 0; else if (!(v & 0x30)) arm = 1; else if (arm) { arm = 0; stop = 6; keys[7] &= ~0x10; } }
    HW(0x34) = 0xff00;
    joy = v;
#ifdef AREA
    {   /* plays by itself from the given area with endless ships */
#ifdef PROF
        extern u16 rseed; if (!(vr[0] & 0x10)) { pstep = 0; rseed = 1; } u16 frames_ = pstep;
#define frames frames_
#endif
        static u32 r = 0x2345671; static u8 m;
#ifdef PROF
        if (!frames) r = 0x2345671;
#endif
        if (!(frames & 7)) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; m = "\0\1\2\4\10\5\11\6"[r >> 9 & 7]; }
        joy = Z(0xc400) == 0x81 ? m | (frames & 8 ? 0x30 : 0) : frames & 8 ? 0x30 : 0;
#ifdef PROF
#undef frames
        if (!(vr[0] & 0x10)) joy = frames & 8 ? 0x30 : 0;
#endif
        if (!(vr[0] & 0x10)) { Z(0xc04f) = 1; Z(0xc043) = AREA; } else if (bhell < 2) Z(0xc012) = 3;
    }
#endif
}
u16 psgread(u16 r) { r &= 15; return r == 14 ? (psg[15] & 0x40 ? 0xff : 0xff ^ joy) : psg[r]; }
u16 matrix(u16 r) { r &= 15; return r < 11 ? keys[r] : 255; }
/* before the game's own interrupt routine */
void vbl(void) {
#ifdef PROF
    gt0 = 0xffff; gtime(0);
#endif
    late = qon; if (late) qnext();
    beat = 0; { static u8 was; u8 now = Z(0xc021); if (vr[0] & 0x10 && now && (now > was || was == 255)) { if (now == 255) now = 1, Z(0xc021) = 1; if (++stuck > 500) crash(90, (u16 *)frame3); } else stuck = 0; was = now; }       /* ten seconds without a sign of life */
    if (vr[0] & 0x10) bar = 0;                  /* the game draws where the help below the title stands: it has to be written again */
    frames++; trainer(); surv(); sprites(); input(); demo(); if (playw && !demow) deck(); if (meltw) melt(); if (helpw) helppage(); remode(); newtune();
    if (Z(0xc021) && Z(0xf3e0) & 0x20 && vr[0] & 0x10) busy = ashow ? 12 : 40; else if (busy) busy--;      /* the game is behind: no extras for a while */
#ifdef DEBUGBAR
    unread = Z(0xc021) && Z(0xf3e0) & 0x20;
#endif
}
void vblend(void) {
    static u8 shown; if (qon && !(vr[0] & 0x10)) bsync();
    if (!(vr[0] & 0x10)) { if (stale) stale = 0; else { u8 *p = vram + ((u32)(vr[2] >> 5 & 1) << 15); if (gmode >= 2 && agatitle(p)) ; else if (gmode) titlepic(p); else copper(0, p, 96, 0, VL, vr[23]); } }
    else if ((Z(0xf3e0) & 0x40) != shown && !ashow) { cop[0][1] = cop[1][1] = gl[0][1] = gl[1][1] = Z(0xf3e0) & 0x40 ? 0x4200 : 0x0200; }
    if (gmode && !(vr[0] & 0x10)) twinkle();
    if (ashow == 1) aonoff();
    shown = Z(0xf3e0) & 0x40;
    sound();
#ifdef DEBUGBAR
    if (!(Z(0xf3e0) & 0x20)) debugbar();
#endif
}
extern const u16 intro_pic[], select_pic[]; extern const u32 slop_bin[], slop_end[];
#define SPLAT 34                                /* when the stamp hits the page */
#ifdef WEB                                      /* the processor sleeps while it waits: an emulator then has next to nothing to do */
void nap(void);
#else
#define nap()
#endif
static void wait50(void) { beat = 0; HW(0x9c) = 0x20; HW(0x9c) = 0x20; (void)HW(0x1e); nap(); while (!(HW(0x1e) & 0x20)) ; keypoll(); }
/* No sprites from now on, and the black list is on show. A sprite whose DMA stops in the middle stays, one line repeated all the way down, until its control word is
   written; writing its data starts it instead. On AGA the clouds are 64 pixels wide, and the processor reaches only the first 16 of them: the rest stays in the chip
   and comes out later, in other modes too. Only DMA as wide as that clears them: one picture with an empty sprite of one line in every channel */
static void unarm(void) { u16 i; HW(0x96) = 0x0020; HW(0x1fc) = 0; for (i = 0; i < 8; i++) HWL(0x140 + 8 * i) = 0; }
static void nosprites(void) {
    wait50(); HWL(0x80) = (u32)dark; unarm(); wait50(); unarm();
    if (wide) {
        u16 *c = cop[1], i; u32 *z = (u32 *)((u32)(cop[1] + 128) + 15 & ~15UL); wide = 0;
        for (i = 0; i < 12; i++) z[i] = 0; z[0] = 0x30400000; z[2] = 0x31000000;
        *c++ = 0x1fc; *c++ = 15; *c++ = 0x100; *c++ = 0x200; *c++ = 0x180; *c++ = 0; for (i = 0; i < 8; i++) { *c++ = 0x120 + 4 * i; *c++ = (u32)z >> 16; *c++ = 0x122 + 4 * i; *c++ = (u32)z; } *c++ = 0xffff; *c++ = 0xfffe;
        HWL(0x80) = (u32)cop[1]; wait50(); HW(0x96) = 0x8020; wait50(); wait50(); HWL(0x80) = (u32)dark; unarm(); wait50(); unarm();
    }
}
static u8 pressed(void) { return (CIAA(0) & 0xc0) != 0xc0; }        /* fire, or the left mouse button */
static void show(const u16 *p, u16 k) {         /* its colours, k sixteenths bright */
    u16 i; for (i = 0; i < 16; i++) { u16 c = p[i]; HW(0x180 + 2 * i) = mul(c >> 8, k) >> 4 << 8 | mul(c >> 4 & 15, k) >> 4 << 4 | mul(c & 15, k) >> 4; }
}
/* a full screen that fades in, stays until fire or for `stay` frames, and fades out. pick: colours 10-11 are the first choice, 14-15 the second */
static void screen(const u16 *pic, u16 stay, u8 pick) {
    u16 i, f, up = 0, col[16]; const u32 *s = (const u32 *)(pic + 16); u32 *d = (u32 *)vram;
    for (i = 0; i < 212 * VL / 4; i++) *d++ = *s++;
    if (!pick) {                                /* a wet noise, in the part of video memory that does not show */
        const u32 *q = slop_bin; u32 *e = (u32 *)(vram + 0x8000); while (q < slop_end) *e++ = *q++;
        for (i = 0; i < 32; i += 16) { HWL(0xa0 + i) = (u32)vram + 0x8000; HW(0xa4 + i) = (slop_end - slop_bin) * 2; HW(0xa6 + i) = 322; HW(0xa8 + i) = 64; }
    }
    Z(0xf3e0) |= 0x40; copper(0, vram, 96, 0, VL, 0); copper(0, vram, 96, 0, VL, 0);
    for (f = 0; f < stay + 64; f++) {
        for (i = 0; i < 16; i++) col[i] = pic[i];
        if (pick) {                             /* three switches and START; colours 9 11 13 6 names, 10|1 12|5 14|15 the two choices */
            static const u8 name[4] = {9, 11, 13, 6}, ch[3][2] = {{10, 1}, {12, 5}, {14, 15}}; static u8 cur = 3, held = 1;
            u16 j = HW(0x0c); u8 v = 0, k; u8 *sw[3]; sw[0] = &amode; sw[1] = &gmode; sw[2] = &bhell;
            if (((j >> 1) ^ j) & 0x100) v |= 1; if (((j >> 1) ^ j) & 1) v |= 2; if (j & 0x202) v |= 4; if (pressed()) v |= 8;
            k = v & ~held; held = v;
            if (k && f > 32 && f < stay) f = 33;
            if (k & 1 && cur) cur--; if (k & 2 && cur < 3) cur++;
            if (k & 12 && cur < 3) { if (cur == 1) gmode = gmode == gmax ? 0 : gmode + 1; else if (cur == 2) bhell = bhell == 2 ? 0 : bhell + 1; else amode = amode == 2 ? 0 : amode + 1; }
            for (i = 0; i < 4; i++) col[name[i]] = i == cur ? f & 8 ? 0xfd4 : 0xfa0 : 0xeee;
            for (i = 0; i < 3; i++) { u8 on = *sw[i] & 1; if (!i) { col[10] = amode ? 0x557 : 0x4ef; col[1] = amode == 1 ? 0x4ef : 0x557; continue; } if (i == 2) { col[14] = bhell ? 0x557 : 0x4ef; col[15] = bhell == 1 ? 0x4ef : 0x557; continue; } if (i == 1 && aga) { col[3] = 0x557; if (afast) col[2] = 0x557; if (gmode >= 2) { col[12] = col[5] = 0x557; col[gmode == 3 ? 2 : 3] = 0x4ef; continue; } } col[ch[i][on ^ 1]] = 0x557; col[ch[i][on]] = 0x4ef; }
            if (cur < 3) up = 0;
        }
        else {
            static const u8 jolt[8] = {0, 0x44, 0, 0x33, 0, 0x22, 0, 0x11};
            u16 k = f - SPLAT;
            if (f < SPLAT) { col[9] = 0x112; col[10] = 0x112; } else if (k < 12) { u16 w = 12 - k; col[10] = 0xf00 | (w > 4 ? w : 4) * 0x11; }
            HW(0x102) = k > 0 && k < 8 ? jolt[8 - k] : 0;
        }
        wait50(); if (!pick && f == SPLAT) HW(0x96) = 0x8203;
        if (!pick && f == SPLAT + 3) for (i = 0; i < 32; i += 16) { HWL(0xa0 + i) = (u32)vram + 0x7ffc; HW(0xa4 + i) = 1; }      /* and then silence */
        { u16 hold = col[15]; if (pick) col[15] = amode == 2 ? 0x4ef : 0x557;
        show(col, f < 32 ? f >> 1 : f >= stay + 32 ? (stay + 63 - f) >> 1 : 16); col[15] = hold; }
        if (f == 1) HW(0x96) = 0x8380;
        if (pick) {                             /* the third choice of the third line has the colour of one of the second */
            u16 c = bhell == 2 ? 0x4ef : 0x557, n = f < 32 ? f >> 1 : f >= stay + 32 ? (stay + 63 - f) >> 1 : 16; while (line() < TOP + 66) ;       /* and the third of the first line that of one of the third */
            HW(0x19e) = mul(col[15] >> 8, n) >> 4 << 8 | mul(col[15] >> 4 & 15, n) >> 4 << 4 | mul(col[15] & 15, n) >> 4; while (line() < TOP + 106) ;
            HW(0x198) = mul(c >> 8, n) >> 4 << 8 | mul(c >> 4 & 15, n) >> 4 << 4 | mul(c & 15, n) >> 4;
        }
        if (!pressed()) up = 1; else if (up && f > 32 && f < stay + 32) f = stay + 31;
    }
    Z(0xf3e0) &= ~0x40; HW(0x96) = 15; HW(0x102) = 0;
    if (!pick) for (d = (u32 *)(vram + 0x8000), s = slop_bin; s < slop_end; s++) *d++ = 0;
    for (d = (u32 *)vram, i = 0; i < 212 * VL / 4; i++) *d++ = 0;
    while (pressed()) wait50();
}
void init(u8 *chip, u8 *z) {
    u16 i; u32 r = 0x1234567;
    zz = z; vram = chip; buf[0] = chip + 0x10000; buf[1] = buf[0] + 256L * BL; bobs = buf[1] + 256L * BL;
    cop[0] = (u16 *)(bobs + NBOB * 256L); cop[1] = cop[0] + 256; xbobs = (u8 *)(cop[1] + 256); smp = (s8 *)(xbobs + 40 * 256);
    for (i = 0; i < 256; i++) { u16 p; lineof[i] = i * (BL / 32); c2p[i] = 0; for (p = 0; p < 4; p++) c2p[i] |= (u32)((i >> (4 + p) & 1) << 1 | (i >> p & 1)) << (8 * p); }
    for (i = 0; i < 16; i++) { pl01[i] = (i & 1 ? 0xffff0000 : 0) | (i & 2 ? 0xffff : 0); pl23[i] = (i & 4 ? 0xffff0000 : 0) | (i & 8 ? 0xffff : 0); }
    for (i = 0; i < 12; i++) keys[i] = 255;
    smp[0] = 100; smp[1] = -100;
    for (i = 4; i < 4100; i++) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; smp[i] = r & 0x100 ? 90 : -90; }
    dfull[0] = dfull[1] = 1; vr[14] = 0;
    HW(0x102) = 0; HW(0x104) = 0; disk(0);
    if (*(volatile u8 *)&crack) cracktro(); screen(intro_pic, 368, 0); speed(); if (aga) { gmax = 2; if (afast) gmax = 3; gmode = afast && rapid ? 3 : 2; } screen(aga ? (const u16 *)(aga + ((u32 *)aga)[afast ? 9 : 5]) : select_pic, 1500, 1);
    copper(0, vram, 96, 0, VL, 0); copper(0, vram, 96, 0, VL, 0); HW(0x88) = 0;
    { u32 *p = (u32 *)intro_pic; for (i = 0; i < 27168 / 4; i++) p[i] = 0; p = (u32 *)select_pic; for (i = 0; i < 27168 / 4; i++) p[i] = 0; asm volatile("" : : : "memory"); }      /* now the place of pats, turn and aold, and of what is LATE */
    turns(); sparks(); sound_init(); gfx_init((u32 *)(smp + 4100 + SOUNDROOM)); if (aga) aga_init(); HW(0x34) = 0xff00;
    CIAA(10) = 0; CIAA(9) = 0; CIAA(8) = 0;       /* start the 50 Hz clock */
    CIAA(13) = 0x7f; (void)CIAA(13); CIAA(14) &= ~0x40;
    HW(0x96) = 0x83e0;
}
