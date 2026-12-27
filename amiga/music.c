/* Sound. Three ways, chosen by sound():
   0  the original: the MSX sound chip played on Paula, three square waves and noise
   1  the same notes with a fatter wave (jingles and the odds and ends in Amiga mode)
   2  the Amiga soundtrack: tunes arranged by tools/mkmusic.py, played from a timer of their own (level 6) so that they keep
      time when the picture does not; the sound effects borrow channels 2 and 3
      The third soundtrack (amode 2, tools/mkmetal.py) goes the same way, with bars and patterns in place of rows, and a speed for each bar.
   In 1 and 2 the game's sound effects are samples of our own (tools/mksfx.py), see effects().
   On the AGA machines the drums and the effects are mixed by the processor and share channel 3, so that no effect ever takes a
   channel away from the tune, see mixer().
   The game's own music code always runs: it says which tune plays, when it is paused, fades or stops. */
#define CIAB(r) (*(volatile u8 *)(0xbfd000 + ((r) << 8)))
#define V(v, o) Z(0xc10c + 32 * (v) + (o))
struct cell { u8 ins, vol; u16 per; };
struct tune { u16 rows, loop; };
struct ins { s8 *p; u16 len; s8 *lp; u16 llen; } __attribute__((packed, aligned(2)));
extern const u32 music_bin[]; extern u16 samples_bin[]; extern u8 *aga;
static struct ins *ins;
u8 amode = 1;                                   /* 1: Amiga soundtrack, 2: metal */
static const struct tune *volatile mtune; static volatile u16 mrow; static volatile u8 mtick, mrun, mmute = 15, mfade = 16;
extern const u16 metal_bin[]; static u8 metal, mspeed = 6; static u16 mbar, mage;      /* the tune is one of the third soundtrack; its bar, and its age in ticks */
#define JINGLE 15
static u8 samples16;                            /* the number of the last instrument, from 0 */
static u8 trig, loopset, mid, cvol[4], cslide[4], hold; static u16 cper; static const struct ins *cins[4]; static volatile u8 hit[4];         /* how loud a note began, for the tape deck */
struct sfx { u32 at; u16 len, per, frames; u8 vol, prio; };
#include "../build/room2.h"
#define SOUNDROOM (aga ? ROOM2 : sfx_bin.room)          /* an AGA machine has the plain sounds not at all */
extern const struct { u32 room; struct { u16 n, z; struct sfx f[16]; } set[2]; } sfx_bin;
extern u8 bigbang;
static volatile u8 xtrig, xloop, xarm; static u8 xbusy, xleft[4], xprio[4], ask[2]; static s8 *sfxbase;
static inline u32 mul(u16 a, u16 b) { u32 r = a; __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(b) : "cc"); return r; }

/* The mixer. Channel 3 plays a ring of four pieces round and round at period 203; one piece is just what sounds between two ticks of
   the music's timer (71050 / 203 = 350 samples; both come from the same crystal), so each tick writes one, a little ahead of where the
   channel reads. Three voices: the drums (or, without a tune, the noise of the MSX) and two effects. */
#define PIECE 350
#define AHEAD 56
static struct { const s8 *p; u16 n, lvl; } vo[3];
static volatile u8 mixon;                       /* 1: begin at the next tick, 2: at work */
static s8 *ring; static s8 lv[17][256], clip3[768]; static u16 nstep, nlvl;
static void mixinit(void) {
    u16 l, i; for (l = 0; l < 17; l++) for (i = 0; i < 256; i++) lv[l][i] = (s16)((s8)i * (s16)l) >> 4;
    for (i = 0; i < 768; i++) { s16 v = (s16)i - 384; clip3[i] = v > 127 ? 127 : v < -127 ? -127 : v; }
}
static inline u32 four(const s8 *p, const s8 *t) {      /* four samples at their loudness; as they are at the full one */
    u32 q = *(const u32 *)p, r; if (t == lv[16]) return q;
    r = (u8)t[q >> 24]; r = r << 8 | (u8)t[q >> 16 & 255]; r = r << 8 | (u8)t[q >> 8 & 255]; return r << 8 | (u8)t[q & 255];
}
static u32 loudest(u32 a, u32 b) {              /* one of the four sums is too loud */
    const s8 *c = clip3 + 384; return (u32)(u8)c[(s8)(a >> 24) + (s8)(b >> 24)] << 24 | (u32)(u8)c[(s8)(a >> 16) + (s8)(b >> 16)] << 16 | (u16)((u8)c[(s8)(a >> 8) + (s8)(b >> 8)] << 8) | (u8)c[(s8)a + (s8)b];
}
static const u8 drumvol[8] = {16, 15, 8, 10, 9, 13, 14, 13}; static u8 dbase = 16;       /* the loudness, of 16, at which most of the notes of each drum are played (the last is the low tom) */
static void mixer(void) {
    static u16 piece; static u8 quiet; static u32 np; u16 at, left = PIECE, n, i, k, z; s8 *d;
    if (mixon == 1) {
        for (i = 0; i < PIECE; i++) ((u32 *)ring)[i] = 0;
        HWL(0xd0) = (u32)ring; HW(0xd4) = 2 * PIECE; HW(0xd6) = 203; HW(0xd8) = 64; HW(0x96) = 0x8208; mixon = 2; piece = 0; quiet = 0;
    }
    at = mul(piece, PIECE) + AHEAD; if (++piece == 4) piece = 0;
    if (!vo[0].n && !vo[1].n && !vo[2].n && !nlvl) { if (quiet == 4) return; quiet++; } else quiet = 0;
    while (left) {
        const s8 *p[3], *t[3]; u8 v = 0;
        n = 4 * PIECE - at; if (n > left) n = left; d = ring + at;
        for (i = 0; i < 3; i++) if (vo[i].n) { if (vo[i].n < n) n = vo[i].n; p[v] = vo[i].p; t[v] = lv[vo[i].lvl]; v++; vo[i].p += n; vo[i].n -= n; }
        k = n; left -= n; at += n; if (at == 4 * PIECE) at = 0;
        if (nlvl) {                             /* the noise, at a rate of its own; what else there is goes on top */
            const s8 *q = lv[nlvl], *c = clip3 + 384; if (!v) for (; k; k--) { np += nstep; z = np >> 6; *d++ = q[(u8)smp[4 + (z & 4095)]]; }
            else for (; k; k--) { s16 y; np += nstep; z = np >> 6; y = q[(u8)smp[4 + (z & 4095)]] + t[0][(u8)*p[0]++]; if (v > 1) y += t[1][(u8)*p[1]++]; *d++ = c[y]; }
        } else if (!v) { for (; k > 3; k -= 4, d += 4) *(u32 *)d = 0; for (; k; k--) *d++ = 0; }
        else {                                  /* four at a time: this memory is slow (only a 68020 or better comes here, addresses may be odd) */
            u32 *o = (u32 *)d; u16 l = k >> 2;
            if (l && t[v - 1] == lv[16] && v < 3) { const u32 *b = (const u32 *)p[v - 1]; k &= 3; d += 4 * l; p[v - 1] += 4 * l;       /* the last one is an effect: those are as loud as they should be */
                if (v == 1) { do *o++ = *b++; while (--l); }
                else { const s8 *a = p[0], *w = t[0]; p[0] += 4 * l; do { u32 x = four(a, w), z = *b++, y = x ^ z, s = ((x & 0x7f7f7f7f) + (z & 0x7f7f7f7f)) ^ (y & 0x80808080); a += 4;
                    if (~y & (x ^ s) & 0x80808080) s = loudest(x, z);
                    *o++ = s; } while (--l); }
            } else if (l && v == 1) { const s8 *a = p[0], *w = t[0]; p[0] += 4 * l; k &= 3; d += 4 * l; do { *o++ = four(a, w); a += 4; } while (--l); }
            for (; k > 3; k -= 4, d += 4) { u32 a = four(p[0], t[0]); p[0] += 4;
                for (i = 1; i < v; i++) { u32 b = four(p[i], t[i]), y = a ^ b, s = ((a & 0x7f7f7f7f) + (b & 0x7f7f7f7f)) ^ (y & 0x80808080); p[i] += 4;
                    if (~y & (a ^ s) & 0x80808080) s = loudest(a, b);
                    a = s; }
                *(u32 *)d = a; }
            for (; k; k--) { s16 y = 0; for (i = 0; i < v; i++) y += t[i][(u8)*p[i]++]; *d++ = clip3[384 + y]; }
        }
    }
}
static void notes(void);
void music6(void) {
    u8 why, m; HW(0x9c) = 0x2000; why = CIAB(13);       /* in this order none is lost; at worst there is one too many */

    if (why & 2) { m = xtrig; xtrig = 0; if (m) HW(0x96) = 0x8200 | m, xloop |= m; m = trig & ~mmute; if (m) HW(0x96) = 0x8200 | m; loopset = m; trig = 0; }
    if (!(why & 1)) return;
    if (++beat > 500) crash(91, (u16 *)frame6);
    notes();
#ifdef PROF
    { extern u32 mixl; u16 q = HWL(4) >> 8 & 511, e; if (mixon) mixer(); e = HWL(4) >> 8 & 511; { static u16 cnt; if (vr[0] & 0x10 && cnt < 1024) { cnt++; mixl += (u32)(e >= q ? e - q : e + 313 - q) << 5; } } }
#else
    if (mixon) mixer();
#endif
}
static void notes(void) {
    static const s8 vib[8] = {0, 2, 3, 2, 0, -2, -3, -2}; u8 m, c, x; volatile u16 *a;
    m = loopset & ~mmute; loopset = 0;
    if (xarm) { for (c = xarm, a = &HW(0xa0); c; c >>= 1, a += 8) if (c & 1) { *(volatile u32 *)a = (u32)sfxbase; a[2] = 1; } xarm = 0; }       /* after an effect: silence */
    if (xloop) xarm = xloop, xloop = 0;         /* a tick later, when the channel has surely begun */
    for (c = 0, a = &HW(0xa0); m; c++, m >>= 1, a += 8) if (m & 1) { *(volatile u32 *)a = (u32)cins[c]->lp; a[2] = cins[c]->llen; }
    if (!mrun) return;
    if (!mtick) {
        const struct tune *t = mtune; const struct cell *q; struct cell mc[4]; u8 off = 0;
        if (metal) {                            /* a song: bars, where it goes back to, then speed and four patterns for each bar */
            const u8 *b = (const u8 *)t + 4 + 6 * mbar, *pat = (const u8 *)metal_bin + metal_bin[36], *per = (const u8 *)metal_bin + metal_bin[37]; mspeed = b[0];
            for (c = 0; c < 4; c++) { const u8 *p = pat + 32 * b[1 + c] + 2 * mrow; mc[c].ins = p[0]; if (p[0] && p[0] != 255) { const u16 *e = (const u16 *)(per + 4 * p[1]); mc[c].per = e[0]; mc[c].vol = e[1]; } }
        } else {                                /* rows of four times instrument, number of period and loudness */
            const u8 *p = (const u8 *)(t + 1) + 8 * mrow, *per = (const u8 *)music_bin + music_bin[36];
            for (c = 0; c < 4; c++, p += 2) { mc[c].ins = p[0]; if (p[0] && p[0] != 255) { const u16 *e = (const u16 *)(per + 4 * p[1]); mc[c].per = e[0]; mc[c].vol = e[1]; } }
        }
        for (q = mc, c = 0, m = 1, a = &HW(0xa0); c < 4; c++, m <<= 1, q++, a += 8) {
            if (!q->ins) continue;
            if (q->ins == 255) { cslide[c] = 12; continue; }
            cins[c] = ins + q->ins - 1; cvol[c] = hit[c] = q->vol; cslide[c] = 0;
            if (!c) { hold = 0; cper = q->per; }
            if (mmute & m) continue;
            if (c == 3 && mixon) { u8 k = q->ins == 7 && q->per > 200 ? samples16 : q->ins - 1; dbase = k > samples16 ? 16 : drumvol[k < 7 ? k : 7]; vo[0].p = ins[k].p; vo[0].n = 2 * ins[k].len; continue; }      /* the low tom is the last of the bank */
            HW(0x96) = m; off |= m; *(volatile u32 *)a = (u32)cins[c]->p; a[2] = cins[c]->len; a[3] = q->per;
        }
        if (off) { trig = off; CIAB(6) = 440 & 255; CIAB(7) = 440 >> 8; CIAB(15) = 0x19; }    /* 0.6 ms for the channels to stop */
        if (metal) { if (++mrow == 16) { mrow = 0; if (++mbar >= t->rows) mbar = t->loop; } }
        else if (++mrow >= t->rows) mrow = t->loop;
    } else if (!metal && ++hold > 14 && !(mmute & 1)) HW(0xa6) = cper + ((s16)(vib[hold & 7] * (s16)(cper >> 3)) >> 6);
    if (++mtick >= mspeed) mtick = 0; mage++;
    for (c = 0, m = 1, a = &HW(0xa0); c < 4; c++, m <<= 1, a += 8) {
        x = cslide[c]; if (x) cvol[c] = cvol[c] > x ? cvol[c] - x : 0;
        if (mmute & m) continue;
        if (c == 3 && mixon) { u16 l = (mul(cvol[c], mfade) + 32) >> 6; if (l == dbase) l = 16; else { u32 q = (l << 4) + (dbase >> 1); __asm__("divu.w %1,%0" : "+d"(q) : "d"((u16)dbase) : "cc"); l = q; } vo[0].lvl = l > 16 ? 16 : l; } else a[4] = mul(cvol[c], mfade) >> 4;
    }
}
#define MINE(id) ((id) < 36 && music_bin[id])
static u8 master(u8 id) { return id == 7 || id == 10 ? 2 : 0; }
/* where the notes of each sound effect begin: a voice that points there is about to start it */
static const u16 sfxpos[36] = {[6] = 0xb176, [13] = 0xb3a6, [14] = 0xb3b6, [15] = 0xb3c8, [16] = 0xb3de, [17] = 0xb3f3, [18] = 0xb403, [19] = 0xb422, [20] = 0xb439, [21] = 0xb449, [22] = 0xb45c, [23] = 0xb46f, [24] = 0xb487, [34] = 0xb49c};
static void begin(u8 id) {                      /* its beginning, in the soundtrack that is chosen */
    mrun = 0; mid = id; metal = amode == 2; mtune = (const struct tune *)(metal ? (u8 *)metal_bin + metal_bin[id] : (u8 *)music_bin + music_bin[id]); mrow = mbar = mage = 0; mtick = 0; mspeed = 6; mrun = 1;
}
/* before the game's music code runs: has a tune just been asked for? */
static void newtune(void) {
    u8 v, id;
    for (v = 3; v < 5; v++) if (V(v, 0) & 3 && !V(v, 10) && V(v, 13) == 1 && (id = V(v, 26)) < 36 && (V(v, 7) | V(v, 8) << 8) == sfxpos[id]) ask[v - 3] = id;
    for (v = 0; v < 3; v += 2) {
        if (!V(v, 0) || V(v, 10) || V(v, 11) != 1 || V(v, 13) != 1) continue;
        id = V(v, 26); if (!MINE(id) || master(id) != v) continue;
        if (id == 1 && mid == 7 && mage < 240 && mage > 155) continue;      /* its own introduction leads into it */
        begin(id);
    }
}
enum { SHOT1 = 1, SHOT2, SHOT3, ZAP, WALL, KILL, GROUND, BIG, DEATH, BOMB, PING, SPIT, PLASMA, POWER, UP, DOWN };
static const u8 sfxof[36] = {[6] = ZAP, [13] = SHOT1, [14] = SHOT2, [15] = SHOT3, [16] = DEATH, [17] = KILL, [18] = GROUND, [19] = BOMB, [20] = PING, [21] = SPIT, [22] = PLASMA, [23] = POWER, [24] = WALL, [34] = WALL};
static void psgmute(u8 *dead) {                 /* the MSX channels whose sound we play ourselves */
    u8 v; *dead = 0; for (v = 3; v < 5; v++) if (V(v, 0) & 3 && V(v, 26) < 36 && sfxof[V(v, 26)]) *dead |= 1 << V(v, 6);
}
/* A held weapon asks for its sound every few pictures, which a sample cannot follow: here is how soon the same one may begin again, in pictures.
   The effects asked for since the last picture. One takes its voice's channel (2 or 3) if it matters as much as the one sounding there;
   a sound that is mostly over matters little, so shots are heard again over the end of an explosion. Returns the channels that ended. */
static u8 effects(void) {
    static u8 xid[4], since[4]; u8 i, id, c, b, done = 0; const struct sfx *f;
    for (c = 2, b = 4; c < 4; c++, b <<= 1) { if (since[c] < 255) since[c]++; if (!(xbusy & b)) continue;
        if (!--xleft[c]) { xbusy &= ~b; done |= b; } else if (xleft[c] < 8 || (xprio[c] < 6 && xleft[c] < 14)) xprio[c] = 0;
    }
    for (i = 0; i < 2; i++) {
        id = ask[i]; ask[i] = 0; id = id == 255 ? DOWN : id < 36 ? sfxof[id] : 0; if (!id) continue;
        c = i + 2; b = 1 << c;
        if (mid == 3) { if (id == WALL) id = UP; if (id == GROUND) id = DOWN; }         /* the menu */
        if (bigbang && (id == KILL || id == GROUND)) { id = BIG; c = 3; b = 8; }
        f = &sfx_bin.set[aga != 0].f[id - 1]; if ((xbusy & b && xprio[c] > f->prio) || (id == xid[c] && since[c] < (id == ZAP ? 8 : 5))) continue;
        xid[c] = id; since[c] = 0;
        xprio[c] = f->prio; xleft[c] = f->frames; xbusy |= b; done &= ~b;
        if (mixon) { c--; vo[c].n = 0; asm volatile("" : : : "memory"); vo[c].p = sfxbase + f->at; vo[c].lvl = 16; asm volatile("" : : : "memory"); vo[c].n = 2 * f->len; continue; }
        mmute |= b;
        HW(0x96) = b; HWL(0xa0 + 16 * c) = (u32)(sfxbase + f->at); HW(0xa4 + 16 * c) = f->len; HW(0xa6 + 16 * c) = f->per; HW(0xa8 + 16 * c) = f->vol;
        xloop &= ~b; xarm &= ~b; CIAB(6) = 440 & 255; CIAB(7) = 440 >> 8; CIAB(15) = 0x19; xtrig |= b;
    }
    bigbang = 0; return done;
}
static const u8 loud[16] = {0, 1, 1, 1, 2, 2, 3, 4, 6, 8, 11, 16, 23, 32, 45, 64};
static void psgplay(u8 fat) {
    u16 c, nv = 0, r7 = psg[7]; u8 dead = 0; if (fat) psgmute(&dead);
    for (c = 0; c < 3; c++) {
        u16 t = psg[2 * c] | (psg[2 * c + 1] & 15) << 8, v = psg[8 + c] & 15;
        volatile u16 *a = &HW(0xa0 + 16 * c);
        if (dead >> c & 1) v = 0;
        if (!(r7 >> (3 + c) & 1) && v > nv) nv = v;
        if (!mixon && xbusy >> c & 1) continue;
        if (r7 >> c & 1 || t < (fat ? 32 : 8)) v = 0; else a[3] = fat ? mul(t, 4059) >> 10 : mul(t, 16235) >> 10;
        a[4] = loud[v];
    }
    if (mixon || !(xbusy & 8)) { u16 p = psg[6] & 31; p = p < 4 ? 124 : (u16)mul(p, 317) / 10; if (mixon) { { u32 q = 12992; __asm__("divu.w %1,%0" : "+d"(q) : "d"(p) : "cc"); nstep = q; } nlvl = loud[nv] >> 2; } else { HW(0xd6) = p; HW(0xd8) = loud[nv]; } }
}
static void wave(u8 c, u8 kind) {               /* 0 square, 1 fat, 2 noise */
    HWL(0xa0 + 16 * c) = (u32)(kind == 2 ? smp + 4 : kind ? ins[JINGLE].p : smp);
    HW(0xa4 + 16 * c) = kind == 2 ? 2048 : kind ? ins[JINGLE].len : 1;
}
static void sound(void) {
    static u8 cur = 99, fresh; u8 v, want = 0, alive, jingle = 0, c, b, done;
    alive = mid && ((V(master(mid), 0) && V(master(mid), 26) == mid) || (mid == 7 && V(0, 0) && V(0, 26) == 1));
    if (!alive) mid = 0; else if (amode && metal != (amode == 2)) begin(mid);       /* F1: the other one, from its beginning */
    mrun = alive && !(Z(0xc100) & 6);
    if (alive) { u8 q = master(mid); if (mid == 7 && V(2, 26) != 7) q = 0; mfade = V(q, 9) & 0x20 ? (V(q, 1) & 15) + 1 : 16; }
    for (v = 2; v < 5; v++) if (V(v, 0) & 0x40 && !MINE(V(v, 26))) jingle = 1;
    if (amode) want = mrun && !jingle ? 2 : 1;
    if (!want) { if (xbusy) xbusy = xloop = xarm = 0, cur = 99; ask[0] = ask[1] = bigbang = 0; done = 0; } else done = effects();
    if (aga && (want > 0) != (cur == 1 || cur == 2)) {      /* the mixer comes or goes, and with it channel 3 */
        mixon = 0; vo[0].n = vo[1].n = vo[2].n = 0; nlvl = 0; HW(0x96) = 8; HW(0xd8) = 0; xbusy = xloop = xarm = 0; done = 0; cur = 99;
    }
    if (mixon && want == 2) nlvl = 0;
    if (want != cur) {                          /* a channel needs a moment without DMA before it takes up another sample */
        u8 on = aga && want; if (on) { vo[0].n = 0; done = 0; }
        mmute = 15; HW(0x96) = on ? cur == 99 ? 15 : 7 : 15 & ~xbusy;
        for (c = 0, b = 1; c < (on ? 3 : 4); c++, b <<= 1) if (on || !(xbusy & b)) { HW(0xa8 + 16 * c) = 0; if (want < 2) wave(c, c == 3 ? 2 : want); }
        if (on && cur == 99) mixon = 1;
        cur = want; fresh = on ? 7 : 15;
        if (want == 2) mmute = on ? 0 : xbusy;
        return;
    }
    if (want < 2) {
        if (fresh) { HW(0x96) = 0x8200 | (mixon ? fresh : fresh & ~xbusy); fresh = 0; }
        if (!mixon) for (c = 2, b = 4; c < 4; c++, b <<= 1) if (done & b) { HW(0x96) = b; wave(c, c == 3 ? 2 : want); fresh |= b; }
        psgplay(want); return;
    }
    if (done && !mixon) { HW(0x96) = done; for (c = 2; c < 4; c++) if (done >> c & 1) HW(0xa8 + 16 * c) = 0; mmute &= ~done; }
}
static void scalesfx(void) {                    /* each effect has one loudness, and a drum nearly always, so the mixer need not look it up for every sample */
    u16 i, j, n = sfx_bin.set[1].n; const struct sfx *f = sfx_bin.set[1].f;
    for (i = 0; i < n; i++) {
        s8 *d = (s8 *)sfxbase + f[i].at; const s8 *t = lv[(f[i].vol + 2) >> 2]; for (j = 0; j < i && f[j].at != f[i].at; j++) ;
        if (j == i) for (j = 2 * f[i].len; j; j--, d++) *d = t[(u8)*d];
    }
    for (i = 0; i < 8; i++) { const struct ins *k = &ins[i < 7 ? i : samples16]; s8 *d = (s8 *)k->p; const s8 *t = lv[drumvol[i]]; for (j = 2 * k->len; j; j--, d++) *d = t[(u8)*d]; }
}
static void sound_init(void) {
    u16 i, n = samples_bin[0], *samples; s8 *base = smp + 4100;
    ins = (struct ins *)(samples_bin + 2);
    if (aga) { samples = (u16 *)(aga + ((u32 *)aga)[14]); n = samples[0]; samples16 = JINGLE + 1; ins = (struct ins *)(samples + 2); base = (s8 *)((u32)(ins + n) + 3 & ~3UL); }     /* better ones for the AGA machines, already in their place; the plain ones are unpacked to smp + 4100 by the boot block */
    for (i = 0; i < n; i++) { ins[i].p += (u32)base; ins[i].lp += (u32)base; }
    sfxbase = smp + 4100 + (aga ? 0 : (u32)samples_bin[1] * 4);
    if (aga) { ring = smp + 4100 + ((ROOM2 - 1400) & ~3UL); mixinit(); scalesfx(); }
    HW(0x9e) = 0x00ff;
    CIAB(13) = 0x7f; (void)CIAB(13); CIAB(14) = 0; CIAB(15) = 8;
    CIAB(4) = 14209 & 255; CIAB(5) = 14209 >> 8;                /* one PAL frame: 313 lines */
    CIAB(13) = 0x83; CIAB(14) = 0x11;
}
