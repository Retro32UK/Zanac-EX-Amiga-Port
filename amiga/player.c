/* M on the title: a tape deck that plays the tunes of the game in any of the three styles. D: the demonstration, the game shows itself. */
#include "../build/tape.h"
extern void z_music(u32 what, u32 id);          /* the game's own music code: 0 silence, 1 begin this tune, 2 one picture further (glue.s) */
static const u16 deckpal[16] = {0x000, 0x9bd, 0xfff, 0x124, 0xf92, 0xfd4, 0x6af, 0x248, 0x357, 0x57a, 0x9bd, 0xb31, 0x4e6, 0x321, 0x643, 0xddc};
static void prect(u16 x, u16 y, u16 w, u16 h, u8 c) {
    u8 *d = buf[0] + mul(y, BL) + 4 + (x >> 3), a = 0xff >> (x & 7), z = 0xff << (7 - (x + w - 1 & 7)); u16 n = (x + w - 1 >> 3) - (x >> 3), i, p; if (!n) a &= z;
    for (; h; h--, d += BL - 160) for (p = 0; p < 4; p++, d += 40) {
        u8 f = c >> p & 1 ? 0xff : 0; d[0] = d[0] & ~a | f & a; for (i = 1; i < n; i++) d[i] = f; if (n) d[n] = d[n] & ~z | f & z;
    }
}
static void pageclear(void) { u32 *d = (u32 *)buf[0]; u16 i; for (i = 0; i < 212 * BL / 4; i++) *d++ = 0; }
static void pageopen(void) {                    /* a page of 16 colours in the first buffer, as for the help */
    u16 i, *c = cop[0];
    bsync(); wait50(); HWL(0x80) = (u32)dark; HW(0x96) = 0x0020; for (i = 0; i < 8; i++) HWL(0x144 + 8 * i) = 0; wait50();
    *c++ = 0x100; *c++ = 0x4200; *c++ = 0x102; *c++ = 0; *c++ = 0x108; *c++ = BL - 32; *c++ = 0x10a; *c++ = BL - 32; c = window(c, 0, 212);
    for (i = 0; i < 4; i++) { u32 a = (u32)buf[0] + 4 + 40 * i; *c++ = 0xe0 + 4 * i; *c++ = a >> 16; *c++ = 0xe2 + 4 * i; *c++ = a; }
    for (i = 1; i < 16; i++) { *c++ = 0x180 + 2 * i; *c++ = deckpal[i]; } *c++ = 0x180; *c++ = 0; *c++ = 0xffff; *c++ = 0xfffe;
}
static void pageclose(void) { helpw = 0; wait50(); HWL(0x80) = (u32)dark; HW(0x96) = 0x8020; modeshown = 99; joy = 0; }
static void deckmusic(void) { newtune(); z_music(2, 0); sound(); }
/* ---- the deck. The cassette stands at 16,24; its hubs turn about 96,81 and 160,81 */
static const struct { u8 id; const char *t; } tunes[] = {
    {7, "AREAS 1 AND 3"}, {29, "AREAS 2 AND 4"}, {32, "AREAS 5 7 11"}, {31, "AREAS 6 AND 9"}, {25, "AREAS 8 AND 10"}, {2, "AREA 12"}, {3, "THE TITLE"}, {26, "THE BASES"}, {33, "THE HIDDEN TUNE"}, {10, "THE ENDING"}};
#define NTUNES (sizeof tunes / sizeof *tunes)
static void hubs(u8 a, u8 b) {
    const u32 *m = tape_disc; u32 *d = (u32 *)(buf[0] + mul(65, BL) + 4 + 10); u16 r, p; const u32 *x = tape_hub[a], *y = tape_hub[b];
    for (r = 0; r < 32; r++, m++, x++, y++) for (p = 0; p < 4; p++, d += 10) { d[0] = d[0] & ~*m | *x; d[2] = d[2] & ~*m | *y; }       /* plastic has the colour 15 */
}
static void packs(u8 l, u8 r) {                 /* the tape on both sides, by its radius */
    u16 k, i, y; for (k = 0; k < 28; k++) {
        i = k < 14 ? 13 - k : k - 14; y = 67 + k; prect(54, y, 148, 1, 0);
        { u16 h = tape_half[l - 14][i]; if (h) { prect(96 - h, y, 2 * h, 1, 13); if (h > 2) prect(98 - h, y, 2 * h - 4, 1, 14); } h = tape_half[r - 14][i]; if (h) { prect(160 - h, y, 2 * h, 1, 13); if (h > 2) prect(162 - h, y, 2 * h - 4, 1, 14); } }
    }
}
static u16 turnby(u16 r) { u32 q = 2600; __asm__("divu.w %1,%0" : "+d"(q) : "d"(r) : "cc"); return q; }
static void deck(void) {
    static const char *const about[3] = {"THE ORIGINAL SOUND OF 1986", "REWORKED FOR THE AMIGA", "MIDWEST HARDCORE METAL"}; static u8 cur;
    u8 m = amode, on = 0, held = 15, v, k, i, p, was = V(master(3), 0) && V(master(3), 26) == 3, style = 99, shown = 99, state = 99, left = 0, right = 0, lv[4], seen[4]; u16 a = 0, b = 0, t = 0, n; char s[8];
    if (!title() || vr[23] || !(Z(0xf3e0) & 0x40)) { playw = 0; return; }
    pageopen(); z_music(0, 0); deckmusic(); pageclear();
    text8("MUSIC PLAYER", -1, 4, 2, 5);
    for (n = 0; n < sizeof tape_rect / sizeof *tape_rect; n++) { const u8 *q = tape_rect[n]; prect(16 + q[0], 24 + q[1], q[2], q[3], q[4]); }
    text8("ZANAC EX", 40, 45, 1, 3);
    text8("LEFT RIGHT TUNE  UP DOWN SOUND", -1, 192, 1, 1); text8("FIRE PLAY OR STOP  F5 BACK", -1, 202, 1, 1);
    for (i = 0; i < 4; i++) lv[i] = 0, seen[i] = 99, hit[i] = 0;
    packs(40, 15); hubs(0, 0); on = 2;
    for (HWL(0x80) = (u32)cop[0]; playw && !helpw; ) {
        wait50(); input();
        v = (joy & 15) | (~keys[8] >> 5 & 1) | (~keys[8] >> 6 & 1) << 1 | (~keys[8] >> 4 & 1) << 2 | (~keys[8] >> 7 & 1) << 3 | (pressed() || !(keys[8] & 1)) << 4; k = v & ~held; held = v;
        if (k & 1) amode = amode ? amode - 1 : 2; if (k & 2) amode = amode == 2 ? 0 : amode + 1;
        if (k & 4) cur = cur ? cur - 1 : NTUNES - 1; if (k & 8) cur = cur == NTUNES - 1 ? 0 : cur + 1;
        if (k & 12 && on) on = 2; if (k & 16) on = on ? 0 : 2;
        if (on == 2) { z_music(0, 0); mid = 0; z_music(1, tunes[cur].id); on = 1; t = 0; left = 0; }
        else if (!on && state == 1) { z_music(0, 0); mid = 0; }
        deckmusic();
        if (on && t > 25 && !(V(0, 0) | V(1, 0) | V(2, 0) | V(3, 0))) on = 0;       /* it is over */
        if (cur != shown) { shown = cur; prect(40, 53, 176, 8, 15); text8(tunes[cur].t, 40, 53, 1, 11); }
        if (style != amode) {
            static const u8 x[3] = {32, 100, 168}; style = amode;
            for (i = 0; i < 3; i++) { u8 y = i == style; prect(x[i], 138, 56, 15, y ? 4 : 8); prect(x[i] + 1, 139, 54, 13, y ? 13 : 3); text8(snd[i], x[i] + (i ? 8 : 16), 142, 1, y ? 5 : 9); }
            prect(0, 178, 256, 8, 0); text8(about[style], -1, 178, 1, 6);
        }
        if (on) {                               /* each hub as fast as its pack lets it */
            u8 l, r; if (left != 1 + (n = t >> 8)) { left = 1 + n; while (n > 25) n -= 26; l = 40 - n; for (r = 15; mul(r, r) + mul(l, l) < 1825; r++) ; right = r; packs(l, r); }
            n = left - 1; while (n > 25) n -= 26; l = 40 - n; a += turnby(l); b += turnby(right); hubs(7 - (a >> 8 & 7), 7 - (b >> 8 & 7));
            if (t < 65000) t++;
        }
        if (state != on || !(t % (u16)50)) { u16 q = t / (u16)50, w = q / (u16)60; q -= mul(w, 60); s[0] = w > 9 ? '0' + w / (u16)10 : ' '; s[1] = '0' + w % (u16)10; s[2] = ':'; s[3] = '0' + q / (u16)10; s[4] = '0' + q % (u16)10; s[5] = 0; prect(176, 45, 40, 8, 15); text8(s, 176, 45, 1, on ? 3 : 9); state = on; }
        for (i = 0; i < 4; i++) {               /* how loud each channel is */
            if (!amode) { u8 l = 0; if (i < 3) l = psg[7] >> i & 1 ? 0 : loud[psg[8 + i] & 15]; else for (p = 0; p < 3; p++) if (!(psg[7] >> (3 + p) & 1) && loud[psg[8 + p] & 15] > l) l = loud[psg[8 + p] & 15]; if (l > lv[i]) lv[i] = l; }
            else if (hit[i]) { if (hit[i] > lv[i]) lv[i] = hit[i]; hit[i] = 0; }
            v = lv[i] + 7 >> 3; if (v > 8) v = 8; if (lv[i] > 2) lv[i] -= 3; else lv[i] = 0;
            if (v != seen[i]) { for (p = 0; p < 8; p++) if (seen[i] == 99 || (p < v) != (p < seen[i])) prect(26 + 52 * i + 6 * p, 160, 5, 11, p < v ? p > 6 ? 11 : p > 4 ? 5 : 12 : 3); seen[i] = v; }
        }
    }
    z_music(0, 0); mid = 0; amode = m; deckmusic(); if (was) z_music(1, 3); 
    while (pressed()) { wait50(); input(); amode = m; deckmusic(); }
    if (!amode) for (i = 0; i < 4; i++) HW(0xa8 + 16 * i) = 0;
    playw = 0; pageclose();
}
/* ---- the demonstration: pages and pieces of play by turns, until somebody presses fire */
static const struct { u8 page, y, z, c; const char *t; } dline[] = {
    {0, 24, 3, 4, "ZANAC EX"}, {0, 64, 2, 5, "THE DEMO"}, {0, 100, 1, 2, "THE MSX2 SHOOTER BY COMPILE"}, {0, 112, 1, 2, "NOW ON THE AMIGA"}, {0, 140, 1, 1, "SIT BACK, IT PLAYS BY ITSELF"}, {0, 192, 1, 6, "FIRE ENDS THE DEMO"},
    {1, 24, 3, 4, "1986"}, {1, 72, 1, 5, "FIRST THE ORIGINAL"}, {1, 96, 1, 2, "MSX GRAPHICS"}, {1, 108, 1, 2, "MSX SOUND"}, {1, 136, 1, 1, "JUST AS THE MSX2 SHOWED IT"},
    {2, 24, 3, 4, "AMIGA"}, {2, 72, 1, 5, "NOW WITH THE CUSTOM CHIPS"}, {2, 96, 1, 2, "SHADOWS, CLOUDS, EXPLOSIONS"}, {2, 108, 1, 2, "AND A NEW SOUNDTRACK"}, {2, 136, 1, 1, "ON A PLAIN A500 WITH 1 MB"}, {2, 164, 1, 6, "F1 MUSIC  F2 GRAPHICS"}, {2, 176, 1, 6, "CHANGE THEM WHILE YOU PLAY"},
    {3, 24, 3, 4, "AGA"}, {3, 72, 1, 5, "FOR THE A1200 AND A4000"}, {3, 96, 1, 2, "REDRAWN IN 256 COLOURS"}, {3, 108, 1, 2, "SMOOTH SHADOWS AND CLOUDS"}, {3, 120, 1, 2, "MORE COLOURS IN THE SKY"},
    {4, 24, 3, 4, "AGA+"}, {4, 72, 1, 5, "FOR A 68030 OR BETTER"}, {4, 96, 1, 2, "LIGHTS, GLOW AND SPARKS"}, {4, 108, 1, 2, "ON EVERYTHING THAT BURNS"},
    {11, 148, 1, 4, "PREVIEW NOT AVAILABLE"}, {11, 166, 1, 5, "YOU NEED A BETTER MACHINE ;)"},
    {5, 24, 3, 4, "METAL"}, {5, 72, 1, 5, "THE THIRD SOUNDTRACK"}, {5, 96, 1, 2, "MIDWEST HARDCORE"}, {5, 120, 1, 1, "EVERY GUITAR IS COMPUTED"}, {5, 132, 1, 1, "NOT ONE WAS RECORDED"}, {5, 164, 1, 6, "M ON THE TITLE"}, {5, 176, 1, 6, "ALL TUNES ON THE TAPE DECK"},
    {6, 24, 2, 4, "BULLET HELL"}, {6, 64, 1, 5, "IF ZANAC IS TOO EASY FOR YOU"}, {6, 88, 1, 2, "MANY MORE BULLETS"}, {6, 100, 1, 2, "OR SURVIVAL AGAINST THE CLOCK"}, {6, 128, 1, 1, "BEST TIMES GO TO THE DISK"}, {6, 164, 1, 6, "F3 WHILE YOU PLAY"},
    {7, 16, 2, 4, "HOW IT WORKS"}, {7, 48, 1, 5, "THE GAME IS THE REAL ONE"}, {7, 62, 1, 2, "ITS Z80 CODE WAS TRANSLATED"}, {7, 74, 1, 2, "TO 68000 BY A PROGRAM"}, {7, 86, 1, 2, "THERE IS NO EMULATOR INSIDE"},
    {7, 110, 1, 5, "THE CHIPS DO THE REST"}, {7, 124, 1, 2, "BLITTER AND COPPER STAND IN"}, {7, 136, 1, 2, "FOR THE MSX VIDEO CHIP"}, {7, 148, 1, 2, "PAULA FOR ITS SOUND CHIP"}, {7, 172, 1, 1, "ONE DISK FOR EVERY PAL AMIGA"}, {7, 184, 1, 1, "FROM THE A500 TO THE 060"},
    {8, 16, 2, 4, "HOW WE TESTED"}, {8, 48, 1, 5, "SIDE BY SIDE"}, {8, 62, 1, 2, "THE ORIGINAL ROM AND THE PORT"}, {8, 74, 1, 2, "RAN NEXT TO EACH OTHER"}, {8, 86, 1, 2, "AND THE PICTURES WERE COMPARED"},
    {8, 110, 1, 5, "ON REAL MACHINES"}, {8, 124, 1, 2, "PLUS PHOTOS OF EVERY GLITCH"}, {8, 136, 1, 2, "ON A REAL A500 AND A1200"}, {8, 160, 1, 1, "IT EVEN CURES A CRASH THAT WAS"}, {8, 172, 1, 1, "IN THE GAME SINCE 1986"},
    {9, 16, 2, 4, "A CONFESSION"}, {9, 52, 2, 5, "KARL"}, {9, 74, 1, 5, "@ RETRO32.COM"}, {9, 96, 1, 2, "IS NOT A REAL AMIGA DEVELOPER"}, {9, 116, 2, 4, "HE WISHES! :D"}, {9, 146, 1, 1, "PORTED WITH CLAUDE CODE"}, {9, 172, 1, 6, "SUPPORT PROPER AMIGA DEVS"}, {9, 184, 1, 6, "BUY THEIR GAMES"},
    {10, 16, 2, 4, "RETRO32 BBS"}, {10, 48, 2, 5, "BBS.RETRO32.COM"}, {10, 72, 2, 5, "PORT 1137"}, {10, 112, 1, 2, "GREETS TO TTE, FUZION, SPAG"}, {10, 124, 1, 2, "AND ALL REAL AMIGA DEVELOPERS"}, {10, 150, 1, 1, "ORIGINAL GAME BY COMPILE 1986"}, {10, 192, 1, 6, "ONCE MORE FROM THE START"},
};
/* a page: 128 + number, seconds; or play: the look (9: the best there is), the sound, bullet hell, area, weapon, seconds */
static const struct { u8 what, need, snd, hell, area, weapon, secs; } dplan[] = {
    {128, 0, .secs = 7}, {129, 0, .secs = 6}, {0, 0, 0, 0, 1, 2, 14}, {130, 0, .secs = 8}, {1, 0, 1, 0, 1, 7, 16}, {131, 0, .secs = 7}, {2, 2, 1, 0, 1, 5, 14}, {132, 0, .secs = 7}, {3, 3, 1, 0, 1, 7, 14},
    {135, 0, .secs = 11}, {9, 0, 1, 0, 3, 1, 16}, {133, 0, .secs = 8}, {9, 0, 2, 0, 5, 3, 22}, {134, 0, .secs = 8}, {9, 0, 2, 1, 8, 6, 18}, {136, 0, .secs = 11}, {9, 0, 1, 0, 10, 7, 28}, {137, 0, .secs = 10}, {138, 0, .secs = 9}};
static struct { u16 wait; u8 at, warp, arm, end, run, g, a, h, god; u16 t; u8 x, y, hold; } de;
static u8 dpage(u8 n, u16 secs) {               /* 1: somebody wants to end it */
    u16 f, i; u8 q = 0; pageopen(); pageclear(); for (i = 0; i < sizeof dline / sizeof *dline; i++) if (dline[i].page == n || (dline[i].page == 11 && ((n == 3 && gmax < 2) || (n == 4 && gmax < 3)))) text8(dline[i].t, -1, dline[i].y, dline[i].z, dline[i].c);
    prect(16, 5, 224, 2, 7); prect(16, 206, 224, 2, 7);
    for (HWL(0x80) = (u32)cop[0], f = mul(secs, 50); f && !q; f--) {
        u8 a = amode, g = gmode, h = bhell; wait50(); input(); amode = a; gmode = g; bhell = h; deckmusic(); if (!pressed()) de.arm = 1; else if (de.arm) q = 1; if (helpw || !demow) q = 1;
    }
    pageclose(); return q;
}
static void demoend(void) { demow = 0; de.run = 0; de.end = 1; gmode = de.g; amode = de.a; bhell = de.h; god = de.god; helpw = 0; }
static void demonext(void) {                    /* pages, up to the next piece of play */
    for (;;) {
        if (++de.at >= sizeof dplan / sizeof *dplan) de.at = 0;
        if (dplan[de.at].need > gmax) continue;
        if (dplan[de.at].what < 128) break;
        if (dpage(dplan[de.at].what & 127, dplan[de.at].secs)) { demoend(); return; }
    }
    { u8 w = dplan[de.at].what; gmode = w == 9 ? de.g ? de.g : gmax > 2 ? 3 : gmax ? gmax : 1 : w; amode = dplan[de.at].snd; bhell = dplan[de.at].hell; de.warp = 1; de.t = 0; }
}
static void demo(void) {                        /* every picture, after input() */
    u8 play = vr[0] & 0x10;
    if (de.end) {                               /* the game's own demonstration goes back to the title when fire is pressed */
        if (play) { Z(0xc010) |= 0x80; joy = 0x30; } else { joy = 0; if (!pressed()) de.end = 0; }
        demow = 0; return;
    }
    if (!demow) { if (de.run) demoend(); return; }
    if (demow == 1) {
        if (!title() || vr[23] || !(Z(0xf3e0) & 0x40)) { demow = 0; return; }
        demow = 2; de.run = 1; de.g = gmode; de.a = amode; de.h = bhell; de.god = god; de.at = 255; de.arm = 0; de.hold = 0; demonext(); return;
    }
    if (!pressed()) de.arm = 1; else if (de.arm) { demoend(); return; }
    if (helpw) { demoend(); return; }
    god = 1; joy = 0;
    if (!play) { joy = frames & 16 ? 0x30 : 0; return; }
    if (Z(0xc400) != 0x81 || Z(0xc011) || Z(0xc010) & 0xb0) return;
    if (de.warp) { de.warp = 0; de.t = 0; if (Z(0xc081) != dplan[de.at].area) {
        if (Z(0xc0c0) & 3 && ++de.wait < 900) { de.warp = 1; if (Z(0xc0c0) & 2) Z(0xc0c4) = Z(0xc0c3) = 1; return; }       /* a base: its time is up */
        Z(0xc082) = dplan[de.at].area; Z(0xc010) |= Z(0xc0c0) & 3 ? 0x20 : 0x10; cheated = 1; de.wait = 0; return; } }
    Z(0xc012) = 3; de.t++;
    if (de.t == 60 || de.t == 460) { u8 *o = &Z(0xc720), i; for (i = 0; i < 32; i++) o[i] = 0; o[0] = 0x53; o[1] = Z(0xc401); o[2] = Z(0xc402); o[5] = 1; o[22] = dplan[de.at].weapon; if (Z(0xc013) < 3) Z(0xc013) = 3; }
    if (de.t > mul(dplan[de.at].secs, 50)) { demonext(); return; }
    /* flies from one place to another, always firing */
    if (!de.hold || --de.hold == 0) { de.hold = 25 + (prand() & 31); de.x = 40 + (prand() & 127) + (prand() & 31); de.y = 90 + (prand() & 63) + (prand() & 15); }
    { u8 x = Z(0xc402), y = Z(0xc401); if (x + 4 < de.x) joy |= 8; else if (x > de.x + 4) joy |= 4; if (y + 4 < de.y) joy |= 2; else if (y > de.y + 4) joy |= 1; if (frames & 8) joy |= 0x30; }
}
