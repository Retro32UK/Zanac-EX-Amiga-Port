/* Bullet hell: whatever flies or stands around in the game also fires patterns of slow bullets. They are drawn with the eight
   hardware sprites, each used again and again down the screen, so that they cost the blitter nothing. Three sets of lists: one
   on show, one for the next picture, one to write.
   hell() runs once for every step of the game, before the game moves its own objects. */
#define PLUS (gmode == 3)                       /* the light and all: twice as many */
#define HP (PLUS && bhell < 2)                  /* survival is the same everywhere */
#define HT (turbo && bhell < 2)
#define NBUL 144
#define NTURBO (blong ? 96 : 72)                                 /* 40 of them on a plain 68000 */
u8 turbo;                                       /* a faster processor: more bullets, denser patterns */
#define PERCH 12                                /* bullets one sprite can show in a picture */
#define BLL (PERCH * 8 + 1)
static u32 *blist[3][8]; static const u32 *bimg; static u8 sbul, nbul, blong; u8 bhell
#ifdef HELL
 = HELL
#endif
;
static struct bul { s16 x, y, vx, vy; u16 kind; } bul[NBUL] LATE;     /* 1/64 pixels; always in order of y */
static const s8 sin32[40] = {0, 12, 24, 36, 45, 53, 59, 63, 64, 63, 59, 53, 45, 36, 24, 12, 0, -12, -24, -36, -45, -53, -59, -63, -64, -63, -59, -53, -45, -36, -24, -12, 0, 12, 24, 36, 45, 53, 59, 63};
/* what each type of object does: 0 nothing, 1 small enemies, 2 big ones and bases, 3 turrets */
static const u8 shooter[96] = {
    0,0,0,0,0,0,0,2,2,2,1,1,1,1,1,1, 0,0,0,0,0,0,1,1,0,0,1,1,1,1,1,1, 1,1,1,0,1,0,0,0,0,1,0,0,1,0,1,1,
    0,2,2,2,2,0,0,0,0,0,0,0,0,2,0,0, 0,1,1,1,0,0,0,0,0,2,2,2,2,2,2,2, 0,0,0,0,3,3,3,3,0,0,2 };
static u8 aim(s16 dx, s16 dy) {                 /* direction 0-31: 0 right, 8 down */
    static const u8 at[17] = {0, 0, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4};
    u16 ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, a;
    if (!ax && !ay) return 8;
    a = ax >= ay ? at[(u16)(ay << 4) / ax] : 8 - at[(u16)(ax << 4) / ay];
    if (dx < 0) a = 16 - a;
    return dy < 0 ? 32 - a & 31 : a;
}
static void shoot(u8 x, u8 y, u8 a, u8 sp, u8 kind) {
    struct bul *b; s16 yy = y << 6; u16 i = nbul;
    if (nbul >= (HP ? NBUL : HT ? NTURBO : 40)) return;
    nbul++;
    for (b = bul + i; i && b[-1].y > yy; i--, b--) *b = b[-1];
    a &= 31; b->x = x << 6; b->y = yy; b->vx = (s16)(sin32[a + 8] * (s16)sp) >> 6; b->vy = (s16)(sin32[a] * (s16)sp) >> 6; b->kind = kind;
}
static const u8 third[12] = {0, 3, 5, 8, 11, 13, 16, 19, 21, 24, 27, 29};
static u16 line(void) { u32 v = HWL(4); return v >> 8 & 511; }
static void speed(void) {                       /* 1500 multiplications: some 200 lines of the picture on a 68000 */
    u16 a, i, v = 3; while (line() != 20) ; a = line(); for (i = 0; i < 1500; i++) v = mul(v, 0x5555) + i;
    psg[15] = v; psg[15] = 0; a = line() - a; turbo = a < 90; rapid = a < 36;
}
static u16 survive(void); static u16 dodged;
void hell(void) {
    static u16 tick; u16 faster; static u8 spin; u8 back = sbul == 2 ? 0 : sbul + 1, sx = Z(0xc402), sy = Z(0xc401), n = 0, ch = 0, i, hit = 0, area = Z(0xc081), sp;
    u32 *p[8]; u16 end[8]; u8 cnt[8]; struct bul *b, *e;
    u8 perch = blong ? 25 : PERCH, n5 = HP ? 7 : HT ? 5 : 3, shield = Z(0xc03f) & 1 && Z(0xc480) == 0x83;
    tick++; faster = bhell == 2 ? survive() : 0;
    if (Z(0xc400) != 0x81 || Z(0xc011)) nbul = 0;     /* no ship, or it is just coming in: a clear sky */
    else {
        const u8 *o = &Z(0xc4a0) + ((u16)(tick % 21) << 5); u8 k = o[0] & 0x80 && (o[0] & 127) < 96 ? shooter[o[0] & 127] : 0, x = o[2], y = o[1];
        s16 dx = sx - x, dy = sy - y; u16 round = tick / 21;
        sp = 58 + faster + 3 * (area < 12 ? area : 12);
        if (k && y > 24 && y < 168 && x > 6 && x < 250 && (dx > 44 || dx < -44 || dy > 44 || dy < -44)) {
            u8 a = aim(dx, dy), q = o[0] + (tick % 21) & 3;
            if (k == 2) {                       /* spirals and rings */
                if (round & 1) { spin += 3; if (HP) for (i = 0; i < 8; i++) shoot(x, y, spin + 4 * i, sp, 1); else if (HT) for (i = 0; i < 6; i++) shoot(x, y, spin + third[2 * i], sp, 1); else for (i = 0; i < 4; i++) shoot(x, y, spin + 8 * i, sp, 1); }
                else if (!(round & 7) && HP) for (i = 0; i < 24; i++) shoot(x, y, a + (u16)(i * 4) / (u16)3, sp - 10, i & 1); else if (!(round & 7) && HT) for (i = 0; i < 16; i++) shoot(x, y, a + 2 * i, sp - 10, 0);
                else if (!(round & 7)) for (i = 0; i < 12; i++) shoot(x, y, a + third[i], sp - 10, 0);
                else for (i = 0; i < n5; i++) shoot(x, y, a + 2 * i - n5 + 1, sp + 14, 0);
            } else if (!((round + q) & (k == 3 ? 3 : 1))) {
                if (q == 0) for (i = 0; i < n5; i++) shoot(x, y, a + 2 * i - n5 + 1, sp, 0);
                else if (q == 1) for (i = 0; i < 6; i++) shoot(x, y, spin + third[2 * i], sp - 12, 1);
                else if (q == 2) { spin += 5; shoot(x, y, spin, sp, 1); shoot(x, y, spin + 16, sp, 1); shoot(x, y, a, sp + 10, 0); }
                else for (i = 0; i < n5 + 2; i++) shoot(x, y, a + 3 * i - (HT ? 9 : 6), sp - 6, 0);
            }
        }
    }
    for (i = 0; i < 8; i++) { p[i] = blist[back][i]; end[i] = 0; cnt[i] = 0; }
    for (b = e = bul, i = nbul; i; i--, b++) {
        s16 x = b->x + b->vx, y = b->y + b->vy; u16 px, py; struct bul *w, v;
        if (x < 4 << 6 || x > 252 << 6 || y < 20 << 6 || y > 208 << 6) { dodged++; continue; }
        px = x >> 6; py = y >> 6;
        if ((u16)(px - sx + 2) < 5 && (u16)(py - sy + 2) < 5) hit = 1;
        if (shield && px >= Z(0xc497) && px <= Z(0xc498) && py >= Z(0xc499) && py <= Z(0xc49a)) continue;
        v = *b; v.x = x; v.y = y;
        for (w = e; w > bul && w[-1].y > y; w--) *w = w[-1];
        *w = v; e++; n++;
    }
    nbul = n;
    for (b = bul, i = n; i; i--, b++) {
        u16 x = (b->x >> 6) + 0xa0 - 3, y = (b->y >> 6) + TOP - 3, t, y1 = y + 7;
        for (t = 0; t < 8; t++) { ch = ch + 1 & 7; if (end[ch] < y && cnt[ch] < perch) break; }
        if (t < 8) {
            u32 *q = p[ch]; const u32 *s = bimg + (b->kind ? 7 : 0);
            ((u16 *)q)[0] = y << 8 | x >> 1; ((u16 *)q)[1] = y1 << 8 | (y >> 8) << 2 | (y1 >> 8) << 1 | x & 1; q++;
            *q++ = *s++; *q++ = *s++; *q++ = *s++; *q++ = *s++; *q++ = *s++; *q++ = *s++; *q++ = *s++;
            p[ch] = q; end[ch] = y1; cnt[ch]++;
        }
    }
    for (i = 0; i < 8; i++) *p[i] = 0;
    sbul = back;
    if (hit && !(Z(0xc405) & 0x80) && !Z(0xc010 + 1)) { Z(0xc400) = 0x3c; nbul = 0; }
}
