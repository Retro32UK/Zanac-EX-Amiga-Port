/* Amiga mode, the picture: richer colours, shading down the screen done by the copper, stars in the hardware sprites, and
   light and shadow on the game's own sprites. Nothing here changes what the game does or which pixels it draws. */
#define NS 54                                   /* heights at which colours change; also where the playfield's ring may wrap */
#define CB 8                                    /* bands of cloud in a sprite on the title, the help is the last */
#define SW 470                                  /* longs in a strip of stars */
extern const u16 gfx_bin[];
static u16 *gl[2], *tl, *tlown; static u32 *star, *cloud; static u16 *dark; static u16 gwait[NS], gcol[NS], gptr[NS], gs, gset, gp[16], pdirty; static s16 gpk[2] = {-1, -1};
static u8 gn, gver = 1, glv[2], gsplit[2] = {99, 99}, gkey, sstate; static u16 gidx[3];
static const u8 scenery[14][3] = {              /* the colours the ground is made of, for each area */
    {11, 10, 9}, {11, 10, 9}, {12, 3, 2}, {14, 12, 3}, {14, 15, 13}, {11, 10, 9}, {12, 11, 10}, {11, 9, 10}, {12, 4, 3}, {11, 10, 9}, {2, 11, 10}, {11, 10, 12}, {11, 10, 12}, {11, 10, 12} };

/* the game often gives a second or third number the very colour of the ground, now and then or always, so that the tiles of a base merge with it: such a number must get
   the same shades, or they stand out as squares. It takes the place of the last of the three that has another colour. The backdrop's own number is seen to in aga.c */
static u8 slot(u16 a, u16 i) {
    static const u8 all[8] = {13, 12, 11, 2, 9, 10, 14, 15}; const u8 *s = scenery[a]; u16 m = pal[s[0]], k; u8 n;
    if (!i || !m || pal[s[i]] == m) return s[i];
    n = i == 1 && pal[s[2]] != m;               /* how many to pass over */
    for (k = 0; k < 8; k++) { u8 d = all[k]; if (pal[d] == m && d != s[0] && d != s[1] && d != s[2] && !(a == 1 && gmode >= 2 && d == 13)) { if (!n) return d; n--; } }
    return s[i];
}
static u16 adirty[2];
static u16 grade(u16 c) {                       /* the MSX has 512 colours, all of them a bit raw */
    u16 r = c >> 8, g = c >> 4 & 15, b = c & 15;
    if (b > 2 * (r + g)) { g += b >> 2; b -= b >> 3; r -= r >> 2; } else if (r > g + b + 3) g += r >> 3;
    return r << 8 | g << 4 | b;
}
static u8 hold;                                 /* colours that the title's list, still on show, needs until the next picture */
static void colours(void) {
    if (ashow) return;                          /* the AGA lists load all colours themselves */
    { u16 i, own = gset | hold | (gkey > 1 && gkey < 99 ? 0x81 : 0); const u16 *p = gmode ? gp : pal;     /* own: set by the list, 0 and 7 change below the score */
    if (aga) HW(0x106) = 0x0c00;                /* an AGA list may have left it at other colours */
    for (i = 1; i < 16; i++) if (!(own >> i & 1)) HW(0x180 + 2 * i) = p[i];
    if (!(own & 1)) HW(0x180) = gmode >= 2 && !(Z(0xf3e0) & 0x40) ? 0 : vr[8] & 0x20 ? p[0] : p[vr[7] & 15]; }
}
static u8 recolour;
static u8 title(void) { return !(vr[0] & 0x10) && pal[5] == 0x20f && pal[6] == 0xbb0; }
static void gcolours(u16 *c) {                  /* the colour moves of a list */
    u16 k, i; const u16 *t = gfx_bin;
    if (gkey == 1) {
        const u16 *a = gfx_bin + NS * 48, *b = a + NS;
        for (k = 0; k < NS; k++) { u16 *q = c + gcol[k]; q[1] = *a++; q[3] = *b++; }
    } else if (gkey) {
        u16 r[3], g[3], b[3];
        for (i = 0; i < 3; i++) { u16 v = gp[gidx[i]]; if (gkey >= 8 && gkey <= 10) { if (v < 0xe00) v += 0x100; if ((v & 0xf0) < 0xe0) v += 0x10; if ((v & 15) < 13) v += 3; }   /* the dark areas 6 to 8: a little moonlight */
            r[i] = v >> 8; g[i] = 16 + (v >> 4 & 15); b[i] = 32 + (v & 15); }
        for (k = 0; k < NS; k++, t += 48) { u16 *q = c + gcol[k]; q[1] = t[r[0]] | t[g[0]] | t[b[0]]; q[3] = t[r[1]] | t[g[1]] | t[b[1]]; q[5] = t[r[2]] | t[g[2]] | t[b[2]]; }
    }
    for (k = 0; k < NS; k++) { u16 *q = c + gcol[k]; for (i = 0; i < 3; i++) q[2 * i] = gkey && gidx[i] ? 0x180 + 2 * gidx[i] : 0x1fe; }
    for (i = 0; i < 6; i++) c[22 + i] = c[gcol[0] + i];
    if (gkey > 1 && gkey < 99) {                /* a panel for the score */
        static const u16 bar[4] = {0x016, 0x138, 0x125, 0x012}, txt[4] = {0xfff, 0x9df, 0xfff, 0x7bf};
        for (k = 0; k < 4; k++) { u16 *q = c + gcol[k]; q[0] = 0x180; q[1] = bar[k]; q[2] = 0x18e; q[3] = txt[k]; q[4] = 0x1fe; }
        c[gs + 22] = 0x180; c[gs + 23] = vr[8] & 0x20 ? gp[0] : gp[vr[7] & 15]; c[gs + 24] = 0x18e; c[gs + 25] = gp[7];
    } else { c[gs + 22] = 0x1fe; c[gs + 24] = 0x1fe; }
}
/* like copper(), but the list is already there and only little of it changes from frame to frame */
static void glist(u8 split, u8 *page, u16 mod, u16 off, u16 line, u16 scroll) {
    u16 *c = gl[gn], *q, w = (256 - scroll) & 255, i; s16 k = gpk[gn]; u8 key;
    if (k >= 0) { u16 l = TOP + (k < 4 ? 1 + 4 * k : 1 + 4 * k); if (k == 47) l = 254; c[gwait[k]] = (l & 255) << 8 | 0xd1; q = c + gptr[k]; for (i = 0; i < 8; i++) q[2 * i] = 0x1fe; gpk[gn] = -1; }
    if (split != gsplit[gn]) { gsplit[gn] = split; q = c + gs; q[0] = split ? (TOP + 15) << 8 | 0xdf : 1; /* no wait for the panel where there is none: a seam just above it would come too late */ q[2] = split ? 0x108 : 0x1fe; q[4] = split ? 0x10a : 0x1fe; if (!split) for (i = 0; i < 8; i++) q[6 + 2 * i] = 0x1fe; }
    c[1] = Z(0xf3e0) & 0x40 ? 0x4200 : 0x0200;
    if (split) {
        c[3] = c[5] = 96; ptrs(c + 6, (u32)vram + (u32)0x1d8 * VL);
        q = c + gs; q[3] = q[5] = mod; ptrs(q + 6, (u32)page + (u32)((scroll + 16) & 255) * line + off);
        if (w <= 16) w = 0;
    } else { c[3] = c[5] = mod; ptrs(c + 6, (u32)page + (u32)scroll * line + off); }
    if (w && w < 212) {
        u16 r = w - 1, l = TOP + r; k = (r + 2) >> 2; if (l == 255) k = 48;
        c[gwait[k]] = l == 255 ? 1 : (l & 255) << 8 | 0xd1; ptrs(c + gptr[k], (u32)page + off); gpk[gn] = k;
    }
    key = split ? 2 + (Z(0xc081) > 13 ? 13 : Z(0xc081)) : title();
    if (key > 1 && key == gkey && pdirty) for (i = 1; i < 3; i++) if (gidx[i] != slot(key - 2, i)) gkey = 0;
    if (key != gkey || pdirty & (gset | 0x81)) {
        if (key != gkey) {
            recolour = 2;                       /* the list on show still puts its own in for the rest of this picture */
            gkey = key; gset = 0; gidx[0] = 5; gidx[1] = 6; gidx[2] = 0;
            for (i = 0; i < 3; i++) { if (key > 1) gidx[i] = slot(key - 2, i); if (key && gidx[i]) gset |= 1 << gidx[i]; }
            colours();
        }
        gver++;
    }
    pdirty = 0;
    if (glv[gn] != gver) { glv[gn] = gver; gcolours(c); }
    HWL(0x80) = split || Z(0xf3e0) & 0x40 ? (u32)c : (u32)dark; gn ^= 1; SWAPPED();
}
/* light from the upper left: edges of a 16 x 16 shape get a neighbouring colour out of those that are the same in every area:
   shadow white -> cyan, yellow -> red, red -> dark red; light cyan -> white, yellow -> white */
/* light() is in glue.s; the same in C:
static void light(u32 *im) {
    u16 up = 0, r, n = 0; u32 *m = im + 32;
    for (r = 0; r < 32; r += 2) if ((u16)m[r]) n++;
    if (n < 9) return;                          (shots stay as they are)
    for (r = 0; r < 32; r += 2) {
        u16 a = m[r], dn = r < 30 ? m[r + 2] : 0, e, h, *p = (u16 *)(im + r), p0 = p[0], p1 = p[1], p2 = p[2], p3 = ~p[3], x7, x6, x1, x5;
        if (a) {
            e = a & ~(dn & a << 1) & a >> 1 & a >> 2; h = a & ~(up & a >> 1) & ~e;
            x7 = p0 & p1 & p2 & p3 & e; x6 = ~p0 & p1 & p2 & p3; x1 = p0 & ~p1 & ~p2 & p3 & e; x5 = p0 & ~p1 & p2 & p3 & h;
            p[0] = (p0 | x6) & ~x1; p[1] = (p1 & ~x7 & ~(x6 & e)) | x5; p[2] = p2 & ~(x6 & e); p[3] = ~p3 | x1;
            if (x6 & ~(e | h)) p[0] &= ~(x6 & ~(e | h));
        }
        up = a;
    }
}
*/
/* title with clouds: sprites can only pass behind the picture where that has colour 0, so the picture is copied with its blue
   (colour 5) and its black (0) changed over: first all of it, over eight frames, then what changes in it */
static void swapcopy(const u8 *page, u16 y, u16 h, u16 x, u16 n) {     /* x and n in longs */
    const u32 *s = (const u32 *)(page + ((u32)y << 7)) + x; u32 *d = (u32 *)(buf[1] + 4 + ((u32)lineof[y] << 5)) + x; u16 i;
    if (y >= 212) return;
    if (y + h > 212) h = 212 - y;
    for (; h; h--, s += 32 - n, d += 40 - n) for (i = n; i; i--) {
        u32 a = s[0], b = s[8], c = s[16], e = s[24], t = ~(b | e | (a ^ c));
        d[0] = a ^ t; d[10] = b; d[20] = c ^ t; d[30] = e; s++; d++;
    }
}
static void twoff(u8 forget);
/* the title rises into the picture: rows of nothing stand above it in memory, in the other buffer */
static u8 bar;                                  /* the help below the title stands there, for these settings */
static void helpbar(void);
static u16 slide(void) { u16 s = 256 - vr[23] & 255; return s > 211 ? 211 : s; }
static void titlecopy(const u8 *page) {
    static u8 seen; u16 i;
    if (!tn) { tn = 1; return; }                /* the buffer may still be on show from the game */
    if (tn == 1) { bar = 0; bwait(); HW(0x40) = 0x0100; HW(0x42) = 0; HW(0x66) = 0; HWL(0x54) = (u32)buf[0] + 44 * BL; HW(0x58) = 212 << 6 | 40; }
    if (tn == 5) { bwait(); HW(0x40) = 0x0100; HW(0x42) = 0; HW(0x66) = 0; HWL(0x54) = (u32)buf[0] + 150 * BL; HW(0x58) = 212 << 6 | 40; }
    if (tn < 9) twoff(1); else if (seen != dhead) twoff(0);
    if (tn == 1) { u32 *d = (u32 *)buf[1]; seen = dhead; for (i = 0; i < 212 * 4; i++, d += 10) d[0] = d[9] = 0; if (gmode >= 2) for (i = 0; i < 44 * BL / 4; i++) *d++ = 0; }        /* on AGA the sea goes on below: nothing of the game may be left there */
    if (tn < 9) { swapcopy(page, (tn - 1) * 27, 27, 0, 8); tn++; }
    else while (seen != dhead) { struct rect *r = &dirty[seen++]; i = r->xb >> 2; swapcopy(page, r->y, r->h, i, ((r->xb + r->wb + 3) >> 2) - i); }
    dfull[0] = dfull[1] = 1; dtail[0] = dtail[1] = dhead;       /* nobody else needs them now; also keeps mark() from adding to those just done */
}
static void titlepic(u8 *page) {
    if (!title()) { tn = 0; tshown = 0; glist(0, page, 96, 0, VL, vr[23]); return; }
    titlecopy(page);
    if (tn < 9 || gmode >= 2) { if (vr[23]) { HWL(0x80) = (u32)dark; return; } glist(0, page, 96, 0, VL, 0); return; }
    if (gkey != 99) { gkey = 99; gset = 0x6f; gver++; colours(); }
    { u32 a = (u32)buf[1] - (u32)slide() * BL; u16 i; for (i = 0; i < 4; i++, a += 40) { tl[7 + 4 * i] = a >> 16; tl[9 + 4 * i] = a; } }
    helpbar(); for (u16 i = 0; i < 3; i++) tlown[2 * i] = pal[i + 1];
    HWL(0x80) = Z(0xf3e0) & 0x40 ? (u32)tl : (u32)dark; tshown = 1;
}
static const struct { u16 off, y0, y1; u8 n; u16 speed; } band[CB - 1] = {     /* offset in longs, rows, clouds side by side, 1/256 pixels a frame */
    {0, 2, 20, 8, 20}, {19, 24, 36, 8, 56}, {32, 40, 60, 4, 110}, {53, 64, 90, 4, 176}, {80, 94, 128, 2, 260}, {115, 132, 170, 2, 400}, {154, 174, 210, 2, 660} };
#define HELP 191
#define CLEN 215
static void clouds(void) {
    static u32 at[CB - 1]; u16 b, g, k;
    for (b = 0; b < CB - 1; b++) {
        u16 n = band[b].n, m = n == 8 ? 1 : n == 4 ? 2 : 4, w = 16 * m, per = 352 + w, x, step = (u16)per / (u16)n; u32 *p = cloud + band[b].off;
        u16 y0 = TOP + band[b].y0, y1 = TOP + band[b].y1, hi = (y0 & 255) << 8, lo = (y1 & 255) << 8 | (y0 >> 8) << 2 | (y1 >> 8) << 1;
        at[b] += band[b].speed; if (at[b] >= (u32)per << 8) at[b] -= (u32)per << 8;
        x = at[b] >> 8;
        for (g = 0; g < n; g++) {
            u16 h = 0xa0 - 48 - w + x;
            for (k = 0; k < m; k++, h += 16, p += CLEN) { ((u16 *)p)[0] = hi | h >> 1; ((u16 *)p)[1] = lo | h & 1; }
            x += step; if (x >= per) x -= per;
        }
    }
}
static void noblist(void) { u16 i; for (i = 0; i < 8; i++) *blist[0][i] = *blist[1][i] = *blist[2][i] = 0; }      /* no old bullets next time */
static void aspritecolours(u16 a, u16 b, u16 c);
static void spritecolours(u16 a, u16 b, u16 c) { if (ashow) { aspritecolours(a, b, c); return; } u16 i; for (i = 0; i < 32; i += 8) { HW(0x1a2 + i) = a; HW(0x1a4 + i) = b; HW(0x1a6 + i) = c; } }
static const u16 cloudc[11][3] = { {0}, {0x79d, 0x9be, 0xcef}, {0x9ab, 0xbcd, 0xeef}, {0x7a8, 0x9ca, 0xced}, {0xba8, 0xdca, 0xfed}, {0}, {0}, {0}, {0}, {0x87c, 0xa9d, 0xcbf}, {0x8ac, 0xace, 0xdef} };
static u32 *wisp;                               /* two clouds of four sprites, 64 lines, a long before and one after each */
static void wisps(void) {
    static u16 at[2] = {17 << 4, 150 << 4}, wx[2] = {30, 170}; static u32 *kp[8], keep[8]; static u16 r = 77; u16 g, i;
    for (i = 0; i < 8; i++) if (kp[i]) { *kp[i] = keep[i]; kp[i] = 0; }
    for (g = 0; g < 2; g++) {
        s16 y; u16 skip = 0, y0, y1;
        at[g] += g ? 38 : 21; if (at[g] >= (212 + 64 + 90) << 4) { at[g] = 0; r = r * 25173 + 13849; wx[g] = (r >> 6 & 255) - 24 & 255; }
        y = (at[g] >> 4) - 64 + 17; if (y < 17) { skip = 17 - y; y = 17; }
        y0 = TOP + y; y1 = y0 + 64 - skip; if (y1 > TOP + 212) y1 = TOP + 212;
        for (i = 0; i < 4; i++) {
            u16 n = 4 * g + i, h = 0xa0 + wx[g] + 16 * i; u32 *p = wisp + mul(n, 66) + skip;
            if (skip >= 64 || y >= 211 || h >= 0x1b8) { sp[n] = (u32)gl[1] - 8; continue; }
            kp[n] = p; keep[n] = *p; *p = (u32)((y0 & 255) << 8 | h >> 1) << 16 | (y1 & 255) << 8 | (y0 >> 8) << 2 | (y1 >> 8) << 1 | h & 1; sp[n] = (u32)p;
        }
    }
}
static void apointer(u16 i, u32 a);
static void setsprites(void) {
    u16 i, l = HW(6) >> 8; u8 intime = l < 22 && !(HW(4) & 1);
    for (i = 0; i < 8; i++) {
        u16 h = sp[i] >> 16, o = sp[i], *a = gl[0] + 29 + 4 * i, *b = gl[1] + 29 + 4 * i, *e = cop[0] + 3 + 4 * i, *g = cop[1] + 3 + 4 * i;
        e[0] = h; e[2] = o; g[0] = h; g[2] = o; if (aga) apointer(i, sp[i]); a[0] = h; a[2] = o; b[0] = h; b[2] = o; if (intime) HWL(0x120 + 4 * i) = sp[i];
    }
}
/* sprites: their pointers have to be given again before every picture */
static void place(void);
static void sprites(void) { place(); setsprites(); }
static void aplace(void); static void ashake(u16 v); static void afmode(u16 v);
static u16 veilc, veilg, veilh;
static void place(void) {
    static u32 keep[6], *kp[6]; u16 i; u8 want = 0;
    if (recolour) { if (!--recolour) hold = 0; colours(); }
    for (i = 0; i < 6; i++) if (kp[i]) { *kp[i] = keep[i]; kp[i] = 0; }
    if (ashow && !(vr[0] & 0x10 && bhell)) { if (sstate == 3) noblist(); sstate = 98; aplace(); return; }
    if (Z(0xf3e0) & 0x40) {
        if (vr[0] & 0x10) { if (bhell) want = 3; else if (gmode && Z(0xc081) == 5) want = 2; else if (gmode && Z(0xc081) <= 10 && cloudc[Z(0xc081)][0]) want = 5; }
        else if (title()) want = gmode && tshown ? 4 : 0;
    }
    if (want != sstate) {
        if (sstate == 3) noblist();
        sstate = want;
        if (want == 2) for (i = 0; i < 4; i++) { static const u16 c[4] = {0x99b, 0x668, 0x446, 0x335}; HW(0x1a2 + 8 * i) = c[i]; HW(0x1a4 + 8 * i) = c[i]; HW(0x1a6 + 8 * i) = c[i]; }
        HW(0x104) = want == 3 || want == 5 ? 0x24 : 0;
        if (want == 5) veilc = 0xffff;
    }
    if (want == 5 && (veilc != (gp[7] & 15) || veilg != gp[gidx[0]])) { static u16 c[3]; u16 k, n, v, f, h, a; veilc = gp[7] & 15; veilg = gp[gidx[0]];       /* a faint veil, which fades with everything else */
        v = ((veilg >> 8) + (veilg >> 4 & 15) * 2 + (veilg & 15)) >> 2;
        for (h = 0, n = 0; n < 12; n += 4) h |= ((veilg >> n & 15) * 3 + v + 2) >> 2 << n;
        veilh = h;
        for (k = 0; k < 3; k++) { v = cloudc[Z(0xc081)][k]; f = mul(3 + 2 * k, veilc); c[k] = 0; for (n = 0; n < 12; n += 4) { a = mul(v >> n & 15, f) >> 8; h = (veilh >> n & 15) + k; if (h > 15) h = 15; if (a < h) a = h; c[k] |= a << n; } } spritecolours(c[0], c[1], c[2]); }
    if (want == 3) { u16 c; if (shake) shake--; if (ashow) { ashake(shake & 1 ? 0x22 : 0); afmode(3); } else HW(0x102) = shake & 1 ? 0x22 : 0; c = frames & 4 ? 0xf5b : 0xf28; { u16 e = frames & 4 ? 0x3cf : 0x5ef; spritecolours(0xfff, c, e); for (i = 0; i < 8; i++) sp[i] = (u32)blist[sbul][i]; } return; }
    { static const u8 sh[8] = {0, 0x22, 0x11, 0x33, 0, 0x11, 0x22, 0}; if (want == 4) shake = 0; if (shake) shake--; HW(0x102) = shake ? sh[shake & 7] : 0; }
    
#ifndef NOWISP
    if (want == 5) { wisps(); return; }
#endif
   
    if (want == 4) { u32 *p = cloud; for (i = 0; i < 8; i++, p += CLEN) sp[i] = (u32)p; clouds(); return; }
    for (i = 0; i < 8; i++) {
        if (want == 2 && i < 6) {
            u16 o = 255 - (frames >> (i >> 1) & 255), x = 0xa0 + 10 + 41 * i; u32 *p = star + mul(i, SW) + o;
            kp[i] = p; keep[i] = *p; *p = (u32)((TOP + 17) << 8 | x >> 1) << 16 | (TOP + 212 & 255) << 8 | 2 | x & 1; sp[i] = (u32)p;
        } else sp[i] = (u32)gl[1] - 8;
    }
}
static u8 modeshown = 99;                       /* 99: everything has to be shown afresh */
static void remode(void) {                      /* after a change of mode */
    u16 i;
    if (gmode == modeshown) return;
    bsync(); if (wide && gmode < 2) { nosprites(); HW(0x96) = 0x8020; }
    modeshown = gmode; bar = 0; hold = tshown ? 0x60 : 0; ashow = 0; dfull[0] = dfull[1] = 1; recolour = 2; gkey = 0; gset = 0; tn = 0; tshown = 0; gver++; colours();
    for (i = 0; i < NBOB; i++) bobkey[i] = 0;
}
static u32 *gfx_init(u32 *d) {                  /* builds everything in chip memory from d on; returns what is left */
    u16 n, k, i; u32 r = 0x7654321; const u16 *s = gfx_bin + NS * 50; const u32 *v;
    for (n = 0; n < 2; n++) {
        u16 *c = gl[n] = (u16 *)d, *q = c;
        *q++ = 0x100; *q++ = 0x200; *q++ = 0x108; *q++ = 96; *q++ = 0x10a; *q++ = 96; q = ptrs(q, (u32)vram); for (i = 0; i < 3; i++) { *q++ = 0x1fe; *q++ = 0; }
        q = spritemoves(q); q = window(q, 0, 212);
        for (k = 0; k < NS; k++) {
            u16 l = TOP + 1 + 4 * k;
            if (k == 4) { gs = q - c; *q++ = (TOP + 15) << 8 | 0xdf; *q++ = 0xfffe; for (i = 0; i < 12; i++) { *q++ = 0x1fe; *q++ = 0; } }
            gwait[k] = q - c; *q++ = (k == 47 ? 254 : l & 255) << 8 | (k < 4 ? 0xdf : 0xd1); *q++ = 0xfffe;
            if (k == 47) { gptr[k] = q - c; for (i = 0; i < 8; i++) { *q++ = 0x1fe; *q++ = 0; } *q++ = 0xffdf; *q++ = 0xfffe; }     /* nothing may stand between two waits on line 255: the second would come too late and wait for ever */
            gcol[k] = q - c; for (i = 0; i < 3; i++) { *q++ = 0x1fe; *q++ = 0; }
            if (k != 47) { gptr[k] = q - c; for (i = 0; i < 8; i++) { *q++ = 0x1fe; *q++ = 0; } }
        }
        *q++ = 0xffff; *q++ = 0xfffe; *q++ = 0; *q++ = 0; *q++ = 0; *q++ = 0; d = (u32 *)q;   /* the zeros after the first list are the empty sprite */
    }
    n = *s++; tl = (u16 *)d; for (i = 0; i < n; i++) tl[i] = s[i];
    for (i = 0; i < 4; i++) { u32 a = (u32)buf[1] + 40 * i; tl[7 + 4 * i] = a >> 16; tl[9 + 4 * i] = a; }
    for (i = 0; tl[i] != 0x182; i += 2) ; tlown = tl + i + 1;
    for (; tl[i] != 0x100; i += 2) ; for (k = 0; k < 2; k++) { u32 a = (u32)buf[1] + 212 * BL + 40 * k; tl[i + 3 + 4 * k] = a >> 16; tl[i + 5 + 4 * k] = a; }
    d += (n + 1) >> 1; s += n;
    dark = (u16 *)d; dark[0] = 0x106; dark[1] = 0x0c00; dark[2] = 0x100; dark[3] = 0x200; dark[4] = 0x180; dark[5] = 0; dark[6] = 0xffff; dark[7] = 0xfffe; d += 4;
    cloud = d; for (n = 0; n < 8; n++) { u32 a = (u32)(d + (u16)mul(n, CLEN)); tl[29 + 4 * n] = a >> 16; tl[31 + 4 * n] = a; } for (n = 0; n < 8; n++) for (i = 0; i < CLEN; i++, s += 2) *d++ = (u32)s[0] << 16 | s[1];
    for (n = 0; n < 8; n++) cloud[(u16)mul(n, CLEN) + HELP] = 0;      /* the sprites end above the help: they had an empty part beside it, in its yellow */
    chk = d; for (n = 0; n < 18; n++) for (i = 0; i < 4; i++) *d++ = n & 1 ? 0x55555555 : 0xaaaaaaaa;
    v = (const u32 *)s; bimg = v;
    for (n = 0; n < 3; n++) for (i = 0; i < 8; i++) { blist[n][i] = d; *d = 0; d += BLL; }
    { const u16 *z = (const u16 *)(bimg + 14); wisp = d; for (i = 0; i < 8 * 66; i++, z += 2) *d++ = (u32)z[0] << 16 | z[1]; }
    star = d;
    for (i = 0; i < 6 * SW; i++) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; *d = 0; if (!(r >> 8 & 15)) { u16 b = 1 << (r >> 20 & 15); *d = (u32)b << 16 | b; } d++; }
    return d;
}
