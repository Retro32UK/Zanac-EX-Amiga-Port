/* Survival: bullet hell with one ship and a clock. The same bullets on every machine, and the clock counts steps of the game, not
   time, so that a slow machine is no advantage and times can be compared. Then a page with the five best, which disk.c keeps on
   the disk, made to be photographed. And, further down, the stars that twinkle on the logo of the title. */
#include "../build/font8.h"                     /* glyph8[][8], the game's own letters */
#include "../build/font.h"                      /* glyph[][5], in the order of FONT */
static u8 god, cheated, helpw, meltw; static u8 tr_skip, tr_ammo, tr_area; static void input(void); static u32 stime; static u16 dodged; static u8 running, sdead, sres, sfire;
static struct { u32 t; u8 score[4]; u8 area;
#ifdef PROF
    u32 area2;
#endif
} best[5];
static u16 gl_of(u8 c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 16 : c >= '0' && c <= '9' ? c - '0' + 1 : c == ':' ? 11 : c == '.' ? 12 : c == '-' ? 13 : c == '!' ? 14 : c == '+' ? 15 : c == '@' ? 42 : c == '/' ? 43 : c == ',' ? 44 : c == '(' ? 45 : c == ')' ? 46 : c == ';' ? 47 : 0; }
static void clock(u8 *s, u32 t) {               /* 01:23.4 */
    u16 n = 0, m = 0, sec; if (!t) { const u8 *z = (const u8 *)"--:--.-"; while (n < 7) s[n++] = *z++; s[7] = 0; return; }
    while (t >= 3000 && m < 99) { t -= 3000; m++; } if (t > 2999) t = 2999; n = t; sec = n / (u16)50; n -= (u16)(sec * 50);
    s[0] = '0' + m / (u16)10; s[1] = '0' + m % (u16)10; s[2] = ':'; s[3] = '0' + sec / (u16)10; s[4] = '0' + sec % (u16)10; s[5] = '.'; s[6] = '0' + n / (u16)5; s[7] = 0;
}
static void panel(void) {                       /* below the score, over the ships that are left: there are none */
    static u8 was[21], base, again; u8 s[24], i, y, p, b = Z(0xc0c0) == 2 && (Z(0xc0c7) & 31) < 16;
    if (b != base || stime < 7) { base = b; again = 30; } else if (again) again--;      /* the game writes and wipes its TIME by itself: draw everything for a while */
    if (b) {                                    /* a base: the game's TIME stands where the clock was, so the clock takes the place of the best time */
        const u8 *t = (const u8 *)"   TIME      "; u8 n = Z(0xc0c4); for (i = 0; i < 13; i++) s[i] = t[i];
        s[9] = '0' + n % (u16)10; n = n / (u16)10; if (n) { s[8] = '0' + n % (u16)10; n = n / (u16)10; if (n) s[7] = '0' + n; }
        clock(s + 13, stime);
    } else { clock(s, stime); s[7] = ' '; s[8] = 'B'; s[9] = 'E'; s[10] = 'S'; s[11] = 'T'; s[12] = ' '; clock(s + 13, best[0].t); }
    if (stime < 7 || sdead) for (was[0] = 0, y = 0; y < 7; y++) for (p = 0; p < 4; p++) { u8 *d = vram + (u32)(0x1d8 + 8 + y) * VL + 10 + 32 * p; d[0] = d[1] = 0; }
    for (i = 0; i < 20; i++) {
        const u8 *g = glyph8[gl_of(s[i])]; u8 *d = vram + (u32)(0x1d8 + 8) * VL + 12 + i, c = (b ? i > 6 : i < 7) ? 4 : 7;
        if (was[i] == s[i] && !again) continue; was[i] = s[i];
        for (y = 0; y < 8; y++, d += VL) for (p = 0; p < 4; p++) d[p * 32] = c >> p & 1 ? g[y] : 0;
    }
}
static u16 survive(void) {                      /* one step; returns how much faster the bullets are */
    static u16 wait; u16 k, x;
    if (Z(0xc010) & 0x80) return 0;             /* the demonstration */
    if (Z(0xc400) == 0x81 && !Z(0xc011)) {
        if (!running) { running = 1; cheated = god | tr_skip | tr_ammo | (tr_area > 1); stime = 0; dodged = 0; sdead = 0; wait = 150; }
        stime++; Z(0xc012) = 0; k = stime > 15000 ? 300 : (u16)stime / (u16)50;     /* seconds */
        if (stime == 1 || !((u16)stime % (u16)5)) panel();
        if (!--wait) {                          /* bullets out of nowhere, more and more often */
            u8 a; wait = k > 150 ? 12 : 54 - (u16)(k * 72) / (u16)256; x = 12 + (u16)(prand() & 0xe7);
            a = aim(Z(0xc402) + 8 - x, Z(0xc401) - 22); shoot(x, 22, a, 62 + (k >> 2), 0);
            if (k > 40) { shoot(x, 22, a + 3, 56 + (k >> 2), 1); shoot(x, 22, a - 3, 56 + (k >> 2), 1); }
            if (k > 90) { shoot(6, 40 + (prand() & 63), 0, 70, 1); shoot(248, 40 + (prand() & 63), 16, 70, 1); }
        }
        return k > 200 ? 50 : k >> 2;
    }
    if (running && (Z(0xc400) & 127) == 0x3c && !(Z(0xc405) & 0x80) && !sdead) { sdead = 1; panel(); }
    if (sdead) { panel(); Z(0xc012) = 0; }      /* the game now has -1 ships: it would send another one, but this was the only one */
    if (sdead && sdead < 110 && ++sdead == 110) { sres = 1; running = 0; }
    return 0;
}
static u8 *tbase, tdark = 3;                    /* where text() writes, if not to the first buffer; the colour of its shadow */
static void text(const u8 *s, s16 x, s16 y, u16 z, u8 c) {     /* z times as large; in the middle if x < 0; with a shadow */
    u16 n = 0, sh, r, b, q, w; while (s[n]) n++;
    if (x < 0) x = 128 - ((u16)mul(n * 6, z) >> 1);
    for (sh = 2; sh--; ) for (n = 0; s[n]; n++) {
        const u8 *g = glyph[gl_of(s[n])]; u8 col = sh ? tdark : c;
        for (r = 0; r < 5; r++) for (b = 0; b < 5; b++) if (g[r] >> (4 - b) & 1) {
            u16 px = x + (u16)mul(6 * n + b, z) + (sh ? (z + 1) >> 1 : 0), py = y + (u16)mul(r, z) + (sh ? (z + 1) >> 1 : 0);
            for (q = 0; q < z; q++) for (w = 0; w < z; w++) {
                u16 X = px + w; u8 *d = (tbase ? tbase : buf[0]) + mul(py + q, BL) + 4 + (X >> 3), m = 0x80 >> (X & 7), p; if (X > 255) continue;
                for (p = 0; p < 4; p++, d += 40) if (col >> p & 1) *d |= m; else *d &= ~m;
            }
        }
    }
}
static void put8(const u8 *g, s16 x, s16 y, u8 c) {
    u8 *d = (tbase ? tbase : buf[0]) + mul(y, BL) + 4 + (x >> 3), r, p, k = x & 7;
    for (r = 0; r < 8; r++, d += BL) { u16 m = (u16)(g[r] << 8) >> k; u8 *q = d; for (p = 0; p < 4; p++, q += 40) { if (c >> p & 1) { q[0] |= m >> 8; q[1] |= m; } else { q[0] &= ~(m >> 8); q[1] &= ~m; } } }
}
static void text8(const char *t, s16 x, s16 y, u16 z, u8 c) {       /* in the middle if x < 0 */
    const u8 *s = (const u8 *)t; u16 n = 0, r, b, i, j; while (s[n]) n++;
    if (x < 0) x = 128 - (u16)mul(n, 4 * z) & ~7;
    for (; *s; s++, x += 8 * z) {
        const u8 *g = glyph8[gl_of(*s)]; if (z == 1) { if (tbase) put8(g, x + 1, y + 1, tdark); put8(g, x, y, c); continue; }
        for (r = 0; r < 8; r++) for (b = 0; b < 8; b++) if (g[r] >> (7 - b) & 1) for (j = 0; j < z; j++) for (i = 0; i < z; i++) {
            u16 X = x + (u16)mul(b, z) + i; u8 *d = buf[0] + mul(y + (u16)mul(r, z) + j, BL) + 4 + (X >> 3), m = 0x80 >> (X & 7), p; for (p = 0; p < 4; p++, d += 40) if (c >> p & 1) *d |= m; else *d &= ~m; }
    }
}
static const char *const snd[3] = {"MSX", "AMIGA", "METAL"};
/* a mode was changed during the game: for a moment it stands at the top left, where SCORE and AREA are, which never change */
static u8 halted(void) { return vr[0] & 0x10 && Z(0xc01a) & 0x40 && Z(0xc100) & 6; }       /* the game's own pause, P or F10 */
static void notice(void) {
    static u8 last[3], left, halt; static u32 keep[16][4]; static u16 keep2[16][4]; static const char *l, *v; u8 now[3], n, r, p, i, h = halted(); u8 *d = vram + 0x1d8L * VL;
    static const char *const g[4] = {"MSX", "AMIGA", "AGA", "AGA+"}, *const hh[3] = {"OFF", "ON", "TIMED"}; const char *l0 = 0, *v0 = 0;
    now[0] = amode; now[1] = gmode; now[2] = bhell;
    if (!(vr[0] & 0x10)) { for (i = 0; i < 3; i++) last[i] = now[i]; halt = 0; if (!left) return; left = 1; }
    for (n = 0; n < 3; n++) if (now[n] != last[n]) { last[n] = now[n]; l0 = n == 0 ? "SOUND" : n == 1 ? "GFX" : "HELL"; v0 = n == 2 ? hh[now[2]] : n ? g[now[n]] : snd[now[0]]; }
    if (h && !l0 && (!halt || left < 9)) { l0 = "PAUSED"; v0 = "FIRE"; }        /* the game itself shows nothing, and looks as if it had crashed */
    if (halt && !h) left = 1;
    halt = h;
    if (l0) {
        if (!left) for (r = 0; r < 16; r++) for (p = 0; p < 4; p++) { const u8 *q = d + r * VL + 32 * p; keep[r][p] = *(const u32 *)q; keep2[r][p] = *(const u16 *)(q + 4); }
        l = l0; v = v0; left = 129;
    }
    if (!left) return;
    left--;
    if (!left) { for (r = 0; r < 16; r++) for (p = 0; p < 4; p++) { u8 *q = d + r * VL + 32 * p; *(u32 *)q = keep[r][p]; *(u16 *)(q + 4) = keep2[r][p]; } return; }
    if (left & 7) return;                       /* the second word blinks */
    for (n = 0; n < 2; n++) {
        const char *s = n ? v : l; u8 c = n ? left & 8 ? 7 : 4 : 7;
        for (i = 0; i < 6; i++) { const u8 *g = glyph8[*s ? gl_of(*s++) : 0]; u8 *q = d + n * 8 * VL + i; for (r = 0; r < 8; r++, q += VL) for (p = 0; p < 4; p++) q[32 * p] = c >> p & 1 ? g[r] : 0; }
    }
}
#define VERSION "V16"
/* below the title: the keys in two columns, as things stand now */
static void helpbar(void) {
    static u8 last; u8 now = 0x80 | amode | gmode << 2 | bhell << 4; u32 *d = (u32 *)(buf[1] + 212 * BL); u16 n; static const char *g[4] = {"MSX", "AMIGA", "AGA", "AGA+"}, *h[3] = {"OFF", "ON", "SURVIVAL"};
    if (bar && now == last) return;
    bar = 1; last = now; for (n = 0; n < 44 * BL / 4; n++) *d++ = 0;
    tbase = buf[1] + 212 * BL; tdark = 3;
#define T(s, x, y, c) text8(s, 8 * (x), y, 1, c)
    T("F1", 0, 1, 2); T("MUSIC", 3, 1, 1); T(snd[amode], 9, 1, 2); T("F3", 16, 1, 2); T("HELL", 19, 1, 1); T(h[bhell], 24, 1, 2);
    T("F2", 0, 9, 2); T("GFX", 3, 9, 1); T(g[gmode], 9, 9, 2); T("F5", 16, 9, 2); T("HELP", 19, 9, 1); T(VERSION, 29, 17, 1);
    T("M", 0, 17, 2); T("MUSIC PLAYER", 3, 17, 1); T("D", 16, 17, 2); T("DEMO", 19, 17, 1);
    tbase = 0;
}
#ifdef PROF
u32 *plogp = plog;
#endif
#include "disk.c"
#ifdef PROF
static void psave(void) {                       /* the figures go to the disk, where the best times are */
    u16 i; for (i = 0; i < 5; i++) { best[i].t = pstat[3 * i]; for (u16 k = 0; k < 4; k++) best[i].score[k] = pstat[3 * i + 1] >> (24 - 8 * k); best[i].area2 = pstat[3 * i + 2]; }
    if (!dseek()) return; dwrite(0, 99); dwrite(1, 98); doff(); for (;;) HW(0x180) = 0x0f0;
}
#endif
static void status(const char *s) {             /* the line below the table */
    u32 *d = (u32 *)(buf[0] + mul(191, BL)); u16 n; for (n = 0; n < 8 * BL / 4; n++) *d++ = 0; text8(s, -1, 192, 1, 2);
}
static void results(void) {
    u8 s[40], i, rank, up = 0; u16 f; u32 *d; u16 *c = cop[0]; const u8 *z = &Z(0xcbf8);
    bsync(); rank = cheated ? 5 : enter(stime, z, Z(0xc081));      /* with the test keys it does not count */
    nosprites();     /* nobody needs to see it being drawn */
    bsync(); for (d = (u32 *)buf[0], f = 0; f < 212 * BL / 4; f++) *d++ = 0;
    text8("SURVIVAL", -1, 8, 2, 4); text8("YOU LASTED", -1, 34, 1, 2);
    clock(s, stime); text8((char *)s, -1, 48, 3, 5);
    { u8 *q = s; const u8 *t = (const u8 *)""; u8 a = Z(0xc081); u16 v = dodged; while (*t) *q++ = *t++;
      for (i = 1; i < 4; i++) { *q++ = '0' + (z[i] >> 4); *q++ = '0' + (z[i] & 15); } *q++ = '0';
      t = (const u8 *)" AREA "; while (*t) *q++ = *t++; if (a > 9) *q++ = '1'; *q++ = '0' + a % (u16)10;
      t = (const u8 *)" DODGED "; while (*t) *q++ = *t++; { u16 p = 10000; u8 on = 0; for (; p; p = p / (u16)10) { u8 g = v / p; v -= (u16)mul(g, p); if (g || on || p == 1) { *q++ = '0' + g; on = 1; } } } *q = 0; text8((char *)s, -1, 82, 1, 2); }
    if (!rank) text8("NEW BEST TIME!", -1, 104, 1, 6); else text8("BEST TIMES", -1, 104, 1, 4);
    for (i = 0; i < 5; i++) {
        u8 *q = s, n; *q++ = '1' + i; *q++ = ' '; clock(q, best[i].t); q += 7; *q++ = ' ';
        for (n = 1; n < 4; n++) { *q++ = '0' + (best[i].score[n] >> 4); *q++ = '0' + (best[i].score[n] & 15); } *q++ = '0'; *q = 0;
        if (!best[i].t) s[9] = 0; text8((char *)s, 48, 120 + 13 * i, 1, i == rank ? 6 : 2);
    }
    text8("POST A PHOTO OF YOUR TIME!", -1, 202, 1, 1);
    wait50(); HW(0x96) = 0x0020; if (!amode) for (i = 0; i < 4; i++) HW(0xa8 + 16 * i) = 0;
    *c++ = 0x100; *c++ = 0x4200; *c++ = 0x102; *c++ = 0; *c++ = 0x108; *c++ = BL - 32; *c++ = 0x10a; *c++ = BL - 32; c = window(c, 0, 212);
    for (i = 0; i < 4; i++) { u32 a = (u32)buf[0] + 4 + 40 * i; *c++ = 0xe0 + 4 * i; *c++ = a >> 16; *c++ = 0xe2 + 4 * i; *c++ = a; }
    *c++ = 0x182; *c++ = 0x6af; *c++ = 0x184; *c++ = 0xfff; *c++ = 0x188; *c++ = 0xf92; *c++ = 0x18a; *c++ = 0xf92; *c++ = 0x18c; glint = c; *c++ = 0xfe4; *c++ = 0x180; *c++ = 0;
    *c++ = 0xffff; *c++ = 0xfffe;
    wait50(); HWL(0x80) = (u32)cop[0]; wait50();
    if (rank < 5) {
        static const char *const msg[4] = {"SAVED TO DISK", "NOT SAVED, WRITE PROTECTED", "NOT SAVED, NO ZANAC DISK IN DF0", "NOT SAVED, DISK ERROR"};
        status("SAVING, PLEASE WAIT"); status(msg[disk(1)]);
    } else if (cheated) status("TEST MODE, TIME NOT KEPT");
    for (f = 0; f < 3000; f++) {
        wait50(); sound(); *glint = f & 16 ? 0xfe4 : 0xff9;
        if (!pressed()) up = 1; else if (up && f > 40) break;
        while (kr != kw) { u8 k = kq[kr++ & 15]; if (k == 0x40 || k == 0x44 || k == 0x45 || k == 0x60 || k == 0x61) f = 3000; }      /* SPACE, RETURN, ESC and SHIFT as well */
    }
    while (pressed()) wait50();
    nokeys(); glint = 0; wait50(); HWL(0x80) = (u32)dark; HW(0x96) = 0x8020; dfull[0] = dfull[1] = 1; stale = 0; sfire = 80; recolour = 2; gver++; if (!amode) sound();
}
/* F5: the game waits while two pages tell about the modes (tools/font8.py). Fire turns the page; F5 or ESC leads back at once. */
static void remode(void);
/* The game has come to grief: instead of a dead machine a page that says where, to be photographed. n: 2 to 11 the number of the processor's error, 12 an unknown
   instruction of the 68060, 90 the game hangs, 91 the picture hangs, 99 a place that the translation holds for impossible; f: what the processor left on the stack */
__attribute__((noipa, noreturn)) void crash(u32 n, u16 *f) {
    extern u8 _start[], stack[]; u8 s[40], *q, i, k; u16 *c = cop[0], w; u32 *d = (u32 *)buf[0], v[12]; const u8 *t;
    asm volatile("move.w #0x2700,%%sr" : : : "cc"); HW(0x9a) = 0x7fff; HW(0x96) = 0x03ff; HW(0x9c) = 0x7fff;
    if (!aga && (n == 2 || n == 3)) f += 4;        /* the first processor says more */
    v[0] = n; v[1] = (u32)f[1] << 16 | f[2]; if (n == 99) v[1] = *(u32 *)f; v[2] = f[0]; v[3] = (u32)stack - (u32)f; v[4] = (u32)_start; { u32 *at = (u32 *)0xfc; asm("" : "+a"(at)); v[5] = *at; } v[6] = (u32)aga; v[7] = (u32)afast; v[8] = f[3];
    v[9] = (u32)gmode << 16 | bhell << 8 | (god | amode << 4); v[10] = (u32)Z(0xc081) << 24 | (u32)Z(0xc03c) << 16 | frames; v[11] = (u32)(qon | late << 4) << 16 | HW(2);
    v[1] -= v[4];
    for (w = 0; w < 212 * BL / 4; w++) *d++ = 0;
    tbase = 0; text((const u8 *)"ZANAC HAS STOPPED", -1, 8, 2, 2); text((const u8 *)"PLEASE TAKE A PHOTO OF THIS PAGE", -1, 26, 1, 1);
    for (i = 0; i < 12; i++) {
        static const char name[12][10] = {"ERROR", "PLACE", "STATUS", "STACK", "PROGRAM", "CPU", "AGA", "FAST", "FRAME", "MODE", "AREA", "BLITTER"};
        q = s; t = (const u8 *)name[i]; for (k = 0; k < 9; k++) *q++ = *t ? *t++ : ' '; for (k = 0; k < 8; k++) *q++ = "0123456789ABCDEF"[v[i] >> (28 - 4 * k) & 15]; *q = 0; text(s, i & 1 ? 134 : 8, 42 + 12 * (i >> 1), 1, 1);
    }
    { u32 *z = (u32 *)f; for (i = 0; i < 24 && (u32)z + 4 < (u32)stack; i++, z = (u32 *)((u16 *)z + 2)) { u32 x = *z; q = s; for (k = 0; k < 8; k++) *q++ = "0123456789ABCDEF"[x >> (28 - 4 * k) & 15]; *q = 0; text(s, 8 + 60 * (i & 3), 122 + 12 * (i >> 2), 1, 2); } }
    HW(0x1fc) = 0; HW(0x106) = 0x0c00; HW(0x10c) = 0x11; HW(0x104) = 0;
    *c++ = 0x1fc; *c++ = 0; *c++ = 0x106; *c++ = 0x0c00; *c++ = 0x100; *c++ = 0x4200; *c++ = 0x102; *c++ = 0; *c++ = 0x108; *c++ = BL - 32; *c++ = 0x10a; *c++ = BL - 32; c = window(c, 0, 212);
    for (i = 0; i < 4; i++) { u32 a = (u32)buf[0] + 4 + 40 * i; *c++ = 0xe0 + 4 * i; *c++ = a >> 16; *c++ = 0xe2 + 4 * i; *c++ = a; }
    *c++ = 0x180; *c++ = 0x300; *c++ = 0x182; *c++ = 0xfff; *c++ = 0x184; *c++ = 0xfd4; *c++ = 0x186; *c++ = 0x100; *c++ = 0xffff; *c++ = 0xfffe;
    HWL(0x80) = (u32)cop[0]; HW(0x88) = 0; HW(0x96) = 0x8380; for (;;) ;
}
static const struct { u8 page, x, y, c; const char *t; } hline[] = {        /* column, 255: in the middle; row; colour */
    {0, 255, 8, 4, "HELP"},
    {0, 1, 26, 4, "F1"}, {0, 4, 26, 6, "MUSIC"}, {0, 2, 37, 2, "MSX"}, {0, 11, 37, 1, "THE ORIGINAL SOUND"}, {0, 2, 47, 2, "AMIGA"}, {0, 11, 47, 1, "NEW MUSIC AND SOUND"}, {0, 2, 57, 2, "METAL"}, {0, 11, 57, 1, "MIDWEST HARDCORE"},
    {0, 1, 68, 4, "F2"}, {0, 4, 68, 6, "GRAPHICS"}, {0, 2, 79, 2, "MSX"}, {0, 11, 79, 1, "THE ORIGINAL LOOK"}, {0, 2, 89, 2, "AMIGA"}, {0, 11, 89, 1, "SHADOWS AND CLOUDS"},
    {0, 2, 99, 2, "AGA"}, {0, 11, 99, 1, "REDRAWN, 256 COLOURS"}, {0, 2, 109, 2, "AGA+"}, {0, 11, 109, 1, "LIGHTS AND GLOW"},
    {0, 1, 125, 4, "F3"}, {0, 4, 125, 6, "BULLET HELL"}, {0, 2, 136, 2, "ON"}, {0, 11, 136, 1, "MANY MORE BULLETS"}, {0, 2, 146, 2, "SURVIVAL"}, {0, 11, 146, 1, "BEAT THE CLOCK"},
    {0, 1, 160, 4, "M"}, {0, 4, 160, 6, "MUSIC PLAYER"}, {0, 17, 160, 2, "ON THE TITLE"}, {0, 1, 171, 4, "D"}, {0, 4, 171, 6, "DEMO"}, {0, 17, 171, 2, "ON THE TITLE"}, {0, 1, 184, 4, "FIRE"}, {0, 6, 184, 2, "NEXT PAGE"}, {0, 17, 184, 4, "ESC"}, {0, 21, 184, 2, "QUIT GAME"}, {0, 1, 196, 4, "F5"}, {0, 6, 196, 2, "BACK TO THE GAME"},
    {1, 255, 8, 4, "ABOUT ZANAC " VERSION},
    {1, 1, 26, 6, "WHAT YOU NEED"}, {1, 1, 37, 2, "MSX,AMIGA"}, {1, 12, 37, 1, "ANY PAL AMIGA, 1 MB"}, {1, 1, 47, 2, "AGA"}, {1, 12, 47, 1, "A1200 OR A4000"}, {1, 1, 57, 2, "AGA+"}, {1, 12, 57, 1, "68030 AND FAST RAM"},
    {1, 1, 67, 2, "KICKSTART"}, {1, 12, 67, 1, "1.3 OR NEWER"}, {1, 1, 77, 2, "JOYSTICK"}, {1, 12, 77, 1, "PORT 2, OR KEYBOARD"},
    {1, 255, 98, 6, "ORIGINAL SLOP PORT BY"}, {1, 255, 110, 4, "KARL @ RETRO32"}, {1, 255, 124, 2, "USING CLAUDE OPUS 5.6"},
    {1, 255, 142, 1, "NO CODING SKILLS"}, {1, 255, 152, 1, "JUST A LITTLE CREATIVITY"}, {1, 255, 162, 1, "AND A LOT OF TESTING"}, {1, 255, 172, 1, "AND BUG FIXING"},
    {1, 1, 196, 4, "F5"}, {1, 6, 196, 2, "BACK TO THE GAME"},
};
static void helpdraw(u8 page) {
    u32 *d = (u32 *)buf[0]; u16 i; bsync(); for (i = 0; i < 212 * BL / 4; i++) *d++ = 0;
    for (i = 0; i < sizeof hline / sizeof *hline; i++) if (hline[i].page == page) text8(hline[i].t, hline[i].x == 255 ? -1 : 8 * hline[i].x, hline[i].y, 1, hline[i].c);
}
static void helppage(void) {
    u16 i; u16 *c = cop[0]; u8 m = amode, page, up;
    bsync(); nosprites();
    if (!amode) for (i = 0; i < 4; i++) HW(0xa8 + 16 * i) = 0;
    *c++ = 0x100; *c++ = 0x4200; *c++ = 0x102; *c++ = 0; *c++ = 0x108; *c++ = BL - 32; *c++ = 0x10a; *c++ = BL - 32; c = window(c, 0, 212);
    for (i = 0; i < 4; i++) { u32 a = (u32)buf[0] + 4 + 40 * i; *c++ = 0xe0 + 4 * i; *c++ = a >> 16; *c++ = 0xe2 + 4 * i; *c++ = a; }
    *c++ = 0x182; *c++ = 0xaac; *c++ = 0x184; *c++ = 0xfff; *c++ = 0x188; *c++ = 0xf92; *c++ = 0x18c; *c++ = 0x6af; *c++ = 0x180; *c++ = 0;
    *c++ = 0xffff; *c++ = 0xfffe;
    for (page = 0; page < 2 && helpw; page++) {
        HWL(0x80) = (u32)dark; wait50(); helpdraw(page); wait50(); HWL(0x80) = (u32)cop[0];
        for (up = 0; helpw; ) { wait50(); input(); amode = m; if (!pressed()) up = 1; else if (up) break; }
    }
    while (pressed()) { wait50(); input(); }
    helpw = 0; wait50(); HWL(0x80) = (u32)dark; HW(0x96) = 0x8020; modeshown = 99; joy = 0;
}
/* S on the title: it melts, and a message comes up. The title stands in the second buffer, in front of the sky; the look of the MSX gets a copy there. Fire, S or time ends it */
static void drip(u16 k, u16 off, u16 n, u8 bg) {        /* column k, 8 pixels wide, of which `off` rows are already empty, runs down n rows */
    u8 *b = buf[1] + 4 + (k & ~1); u16 m = k & 1 ? 0x00ff : 0xff00, h = 212 - off; if (n > h) n = h;
    bwait(); HW(0x44) = m; HW(0x46) = m; HW(0x74) = 0xffff; HW(0x60) = HW(0x62) = HW(0x66) = 38;
    if (h > n) {                                /* from the last row upwards: inside the column what stands n rows higher, outside what is there */
        u8 *e = b + mul(211, BL) + 120; HW(0x40) = 0x07ca; HW(0x42) = 2; HWL(0x4c) = (u32)(e - (u16)mul(n, BL)); HWL(0x48) = (u32)e; HWL(0x54) = (u32)e; HW(0x58) = (h - n) << 8 | 1; bwait();
    }
    b += mul(off, BL); HW(0x42) = 0; HW(0x40) = 0x030a; HWL(0x48) = (u32)b; HWL(0x54) = (u32)b; HW(0x58) = n << 8 | 1;
    if (bg) for (k = 0; k < 2; k++, b += 80) { bwait(); HW(0x40) = 0x03fa; HW(0x60) = HW(0x66) = BL - 2; HWL(0x48) = (u32)b; HWL(0x54) = (u32)b; HW(0x58) = n << 6 | 1; }
}
static void rows(u16 from, u16 to, u16 n) {     /* n rows of the first buffer to the second */
    bwait(); HW(0x40) = 0x09f0; HW(0x42) = 0; HWL(0x44) = 0xffffffff; HWL(0x64) = 0; HWL(0x50) = (u32)buf[0] + (u32)mul(from, BL); HWL(0x54) = (u32)buf[1] + (u32)mul(to, BL); HW(0x58) = n << 8 | 20;
}
static void melt(void) {
    u8 at[32], wait[32], m = amode, g = gmode, h = bhell, bg = g ? 0 : 5, up = 0, t, last, dt, i, p, busy = 1, said = 0; u16 f = 0, x; u32 *d;
    meltw = 0; if (!title() || vr[23] || !(Z(0xf3e0) & 0x40) || (g && tn < 9)) return;
    bsync(); twoff(0);
    if (!g) {
        const u32 *s = (const u32 *)(vram + ((u32)(vr[2] >> 5 & 1) << 15)); d = (u32 *)buf[1]; for (x = 0; x < 212 * 4; x++) { d++; for (i = 0; i < 8; i++) *d++ = *s++; d++; }
        wait50(); copper(0, buf[1] + 4, BL - 32, 0, BL, 0);
    }
    for (d = (u32 *)buf[0], x = 0; x < 212; x++) for (p = 0; p < 4; p++) for (i = 0; i < 10; i++) *d++ = bg >> p & 1 ? 0xffffffff : 0;
    tbase = buf[0]; tdark = g ? 5 : 0;
    text8("AI SLOP", 46, 61, 3, tdark); text8("AI SLOP", 44, 58, 3, 7); text8("DETECTED", 34, 91, 3, tdark); text8("DETECTED", 32, 88, 3, 7);
    text8("SUPPORT PROPER AMIGA DEVS", 28, 126, 1, 7); text8("BUY GAMES", 58, 142, 2, tdark); text8("BUY GAMES", 56, 140, 2, 4);
    tbase = 0; tdark = 3;
    if (!m) for (i = 0; i < 4; i++) HW(0xa8 + 16 * i) = 0; else ask[1] = 255;
    x = 24; for (i = 0; i < 32; i++) { x += (prand() & 15); x = x > 7 ? x - 7 : 0; if (x > 60) x = 60; wait[i] = x; at[i] = 0; }     /* neighbours start at about the same time */
    for (i = 0, p = 60; i < 32; i++) if (wait[i] < p) p = wait[i]; for (i = 0; i < 32; i++) wait[i] -= p;
    last = CIAA(8);
    while (f < 900) {
        wait50(); sprites(); if (g > 1) shine(); input(); amode = m; gmode = g; bhell = h; if (m) sound();
        t = CIAA(8); dt = t - last; last = t; if (dt > 4) dt = 4; if (!dt) dt = 1; f += dt;
        if (busy) {
            for (busy = 0, i = 0; i < 32; i++) if (at[i] < 212) {
                u8 n = dt; busy = 1; if (wait[i] >= dt) { wait[i] -= dt; continue; } wait[i] = 0;
                n = dt * (1 + (at[i] >> 5) + (i * 5 >> 1 & 1)); drip(i, at[i], n, bg); at[i] = at[i] + n > 212 ? 212 : at[i] + n;
            }
            if (!m) { u8 v = busy ? 24 : 0; HW(0xa6) = 220 + 5 * f; HW(0xa8) = v; HW(0xd6) = 160 + 3 * f; HW(0xd8) = v >> 1; }        /* a tone and a hiss that sink */
            if (!busy) { f = 0; said = 99; if (m) { bigbang = 1; ask[1] = 17; } rows(124, 124, 36); }
        } else if ((f >> 4 & 1) != said) { said = f >> 4 & 1; if (said) rows(170, 58, 58 - 16); else rows(58, 58, 58); if (said) rows(170, 100, 16); }
        if (!pressed()) up = 1; else if (up) break;
        if (meltw || helpw) break;
    }
    while (pressed()) { wait50(); input(); amode = m; gmode = g; bhell = h; }
    if (!m) for (i = 0; i < 4; i++) HW(0xa8 + 16 * i) = 0;
    bwait(); meltw = 0; stale = 0; joy = 0; wait50(); HWL(0x80) = (u32)dark; modeshown = 99;
}
static void surv(void) {
    static u8 area; if (vr[0] & 0x10 && Z(0xc081) != area) { area = Z(0xc081); if (bhell != 2 && !Z(0xc0c0)) for (u8 y = 0, p; y < 8; y++) for (p = 0; p < 4; p++) { u8 *d = vram + (0x1e0L + y) * VL + 15 + 32 * p, i; for (i = 0; i < 7; i++) d[i] = 0; } }     /* out of a base by a test key: its TIME would stay */
    notice();                        /* every picture */
    if (!(vr[0] & 0x10)) { running = 0; sdead = 0; sfire = 0; } else if (bhell != 2) { running = 0; sdead = 0; }
    if (sres) { sres = 0; results(); }
}
/* ---- stars that twinkle on the logo, drawn into the copy of the title's picture; what was there is kept */
#define NTW 5
static struct { u8 *p; u8 age, sh, save[56]; } tw[NTW];
static void twput(u16 i, u8 z) {                /* size 0: put back what was there */
    static const u8 shape[5][7] = {{0}, {0, 0, 0, 8, 0, 0, 0}, {0, 0, 8, 28, 8, 0, 0}, {0, 8, 8, 62, 8, 8, 0}, {8, 8, 28, 127, 28, 8, 8}};
    u8 *d = tw[i].p, y, p, c = brightest(); const u8 *s = tw[i].save;
    for (y = 0; y < 7; y++, d += BL - 160) { u16 m = (u16)(shape[z][y] << 9) >> tw[i].sh; for (p = 0; p < 4; p++, d += 40, s += 2) {
        if (c >> p & 1) { d[0] = s[0] | m >> 8; d[1] = s[1] | m; } else { d[0] = s[0] & ~(m >> 8); d[1] = s[1] & ~m; } } }
}
static void twoff(u8 forget) { u16 i; for (i = 0; i < NTW; i++) if (tw[i].age) { if (!forget) twput(i, 0); tw[i].age = 0; } }
static void twinkle(void) {
    static const u8 size[10] = {1, 2, 3, 4, 4, 3, 2, 1, 0, 0}; static u8 n; u16 i;
    if (tn < 9 || (!tshown && ashow != 2)) return;
    if (++n >= 3 * NTW) n = 0; if (n % (u16)3) { return; } i = n / (u16)3;             /* one star every third picture */
    if (tw[i].age) { twput(i, size[tw[i].age - 1]); if (++tw[i].age > 9) tw[i].age = 0; return; }
    if (!(prand() & 1)) {
        u16 x = 40 + (prand() & 127) + (prand() & 31), y = 24 + (prand() & 63), k; u8 *d = buf[1] + mul(y + 3, BL) + 4 + ((x + 3) >> 3), b = 7 - (x + 3 & 7), p, v = 0;
        for (p = 0; p < 4; p++) v |= (d[40 * p] >> b & 1) << p;
        if (v != 6) return;                     /* only on the metal */
        d = tw[i].p = buf[1] + mul(y, BL) + 4 + (x >> 3); tw[i].sh = x & 7; tw[i].age = 1;
        for (k = 0; k < 28; k++) { u8 *e = d + mul(k >> 2, BL) + 40 * (k & 3); tw[i].save[2 * k] = e[0]; tw[i].save[2 * k + 1] = e[1]; }
    }
}
