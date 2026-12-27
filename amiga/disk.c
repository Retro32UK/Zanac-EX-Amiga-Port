/* The best survival times on the disk. The system is gone, so this drives the disk hardware itself. The last cylinder holds the
   table twice, once on each side; they are written in turn, so that one is still whole if the power goes in the middle of it.
   All 11 sectors of a side are the same, in the format of AmigaDOS, so that disk copiers and ADF tools understand them.
   Nothing is ever written unless the same cylinder has just been read and holds such a table: another disk may be in the drive. */
#define DCYL 79
#define DREAD 6656                              /* words: a bit more than one turn */
#define DGAP 250                                /* longs before the first sector; the end of the track runs over its beginning */
static const u32 dmagic[4] = {0x5a414e41, 0x43204558, 0x20424553, 0x54203031};          /* "ZANAC EX BEST 01" */
static u16 *glint; static u8 prb; static u32 dgen[2];                                  /* 0: that side holds no table */
static void dtick(void) {                       /* the music plays on */
    static u8 n; if (!(HW(0x1e) & 0x20)) return;
    HW(0x9c) = 0x20; if (glint) { *glint = ++n & 16 ? 0xfe4 : 0xff9; sound(); }
}
static void dwait(u16 n) { beat = 0; u8 l = HW(6) >> 8; while (n) { u8 k = HW(6) >> 8; if (k != l) { l = k; n--; } dtick(); } }     /* lines of 64 us */
static void dport(u8 v) { prb = v; CIAB(1) = v; (void)CIAB(1); }
static void dstep(void) { dport(prb & ~1); dport(prb | 1); dwait(50); }
static u8 dseek(void) {                         /* motor on and to the last cylinder, by way of the first */
    u16 n; dport(0x7f); dport(0x77); dwait(8000);
    for (n = 0; CIAA(0) & 0x10; n++) { if (n > 88) return 0; dstep(); }
    dwait(300); dport(prb & ~2); for (n = 0; n < DCYL; n++) dstep();
    dwait(300); return 1;
}
static void doff(void) { dport(0xff); dport(0xf7); dport(0xff); HW(0x96) = 0x0010; }
static u8 ddma(u8 side, u16 adk, u16 len) {
    u16 n; u8 ok = 0; dport(side ? prb & ~4 : prb | 4); dwait(8);
    HW(0x24) = 0x4000; HW(0x9e) = 0x7f00; HW(0x9e) = adk; HW(0x7e) = 0x4489; HWL(0x20) = (u32)buf[1]; HW(0x9c) = 2; HW(0x96) = 0x8210;
    HW(0x24) = len; HW(0x24) = len;
    for (n = 0; n < 9000 && !ok; n++) { dwait(1); ok = HW(0x1e) >> 1 & 1; }
    HW(0x24) = 0x4000; HW(0x9c) = 2; dwait(50); return ok;             /* the erase heads are behind the others: no move before they are done */
}
static void dclear(void) { u32 *p = (u32 *)buf[1]; u16 n; for (n = 0; n < DREAD / 2; n++) *p++ = 0; }
#define M5 0x55555555
#define PAIR(q) (((q)[0] & M5) << 1 | ((q)[1] & M5))
static u8 enter(u32 t, const u8 *score, u8 area) {      /* into the table; returns the place, 5: none */
    u8 i, k, rank; for (rank = 0; rank < 5 && best[rank].t >= t; rank++) ;
    if (rank < 5) { for (i = 4; i > rank; i--) best[i] = best[i - 1]; best[rank].t = t; best[rank].area = area; for (k = 0; k < 4; k++) best[rank].score[k] = score[k]; }
    return rank;
}
static void dtable(const u32 *q) {              /* what the disk has and we have not */
    u16 i, k;
    for (i = 0; i < 5; i++, q += 3) {
        u32 t = q[0]; const u8 *s = (const u8 *)&q[1]; u8 a = q[2];
        if (!t || t > 299999) continue;
        for (k = 0; k < 5; k++) if (best[k].t == t && best[k].area == a && best[k].score[0] == s[0] && best[k].score[1] == s[1] && best[k].score[2] == s[2] && best[k].score[3] == s[3]) break;
        if (k == 5) enter(t, s, a);
    }
}
static u32 dread(u8 side, u8 merge) {           /* returns the table's number, 0: there is none */
    const u16 *p = (const u16 *)buf[1], *e = p + DREAD - 542; u16 i; u32 rec[20];
    dclear(); if (!ddma(side, 0x9500, 0x8000 | DREAD)) return 0;
    while (p < e) {
        const u32 *q; u32 c = 0;
        if (*p++ != 0x4489) continue;
        if (*p == 0x4489) p++;
        q = (const u32 *)p; for (i = 0; i < 10; i++) c ^= q[i];
        if ((c & M5) != PAIR(q + 10) || (PAIR(q) >> 16) != (0xff00 | (2 * DCYL + side))) continue;
        for (c = 0, i = 14; i < 270; i++) c ^= q[i];
        if ((c & M5) != PAIR(q + 12)) continue;
        for (i = 0; i < 20; i++) rec[i] = (q[14 + i] & M5) << 1 | (q[142 + i] & M5);
        for (i = 0; i < 4; i++) if (rec[i] != dmagic[i]) break;
        if (i < 4 || !rec[4]) continue;
        if (merge) dtable(rec + 5);
        return rec[4];
    }
    return 0;
}
static u32 *mfm(u32 *d, u32 v) { v &= M5; *d = v | (~(v << 1 | v >> 1 | d[-1] << 31) & 0xaaaaaaaa); return d + 1; }        /* with the clock bits */
static u8 dwrite(u8 side, u32 gen) {
#ifdef PROF
#define RL 128
#else
#define RL 20
#endif
    u32 rec[RL], *d = (u32 *)buf[1], c, *h; u16 s, i, k;
    for (i = 0; i < 4; i++) rec[i] = dmagic[i]; rec[4] = gen;
    for (i = 0; i < 5; i++) { u32 *r = rec + 5 + 3 * i; r[0] = best[i].t; for (r[1] = 0, k = 0; k < 4; k++) r[1] = r[1] << 8 | best[i].score[k]; r[2] = best[i].area;
#ifdef PROF
        r[2] = best[i].area2;
#endif
    }
    for (i = 0; i < DGAP; i++) *d++ = 0xaaaaaaaa;
    for (s = 0; s < 11; s++) {
#ifdef PROF
        extern u32 *plogp; for (i = 20; i < 128; i++) rec[i] = plogp[108 * s + i - 20];
#endif
        u32 v = 0xff000000 | (u32)(2 * DCYL + side) << 16 | s << 8 | (11 - s);
        d = mfm(d, 0); *d++ = 0x44894489; h = d; d = mfm(d, v >> 1); d = mfm(d, v); for (i = 0; i < 8; i++) d = mfm(d, 0);
        for (c = 0, i = 0; i < 10; i++) c ^= h[i]; c &= M5; d = mfm(d, c >> 1); d = mfm(d, c);
        for (c = 0, i = 0; i < RL; i++) c ^= rec[i] >> 1 ^ rec[i]; c &= M5; d = mfm(d, c >> 1); d = mfm(d, c);
        for (i = 0; i < 128; i++) d = mfm(d, i < RL ? rec[i] >> 1 : 0); for (i = 0; i < 128; i++) d = mfm(d, i < RL ? rec[i] : 0);
    }
    d = mfm(d, 0); *d++ = 0xaaaaaaaa;
    return ddma(side, 0xb100, 0xc000 | (u16)((d - (u32 *)buf[1]) * 2));
}
/* reads the table, and writes it back if save. 0: done, 1: write protected, 2: no disk of ours in the drive, 3: it does not work */
static u8 disk(u8 save) {
    u8 r = 2, side, n;
    if (dseek()) {
        for (side = 0; side < 2; side++) for (n = 0, dgen[side] = 0; n < 2 && !dgen[side]; n++) dgen[side] = dread(side, 1);
        if (dgen[0] | dgen[1]) {
            r = 0;
            if (save) {
                u32 g = dgen[0] > dgen[1] ? dgen[0] : dgen[1]; side = dgen[0] > dgen[1];        /* the older one goes */
                if (!(CIAA(0) & 8)) r = 1;
                else for (r = 3, n = 0; n < 3 && r; n++) if (dwrite(side, g + 1) && dread(side, 0) == g + 1) r = 0;
            }
        }
    }
    doff(); dclear(); return r;
}
