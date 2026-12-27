/* The Amiga build against the original: the MSX side of msx.h, and the real disk image contents on a 68000 with just enough of
   the custom chips (blitter, copper list, colours, audio registers) to know what the screen shows. Same joystick, same random
   numbers, one vertical blank each time the game waits. */
#include "msx.h"
u8 chip[0x200000], slow[0x80000], quick[0x80000]; u32 rgb[256]; int is_aga; u32 aga_at, fast_at; u16 hw[256]; u32 s_rnd, s_wait, s_zz, s_unreach; int joy2; long blits, blitw; static int vbreq, blitreq, blitena;
u8 *amy_ram; u16 colr[16]; int npoke; u32 cyc_vbl[200000], cyc_run[200000];
u32 pf[0x40000], prof_all[0x40000], prof_slow[0x40000]; int nslow; static u32 lastpc; static int waiting, invbl;
#define FAULT(t) do { if (!bad) { bad = 1; sprintf(msg, "68000 %s %06x pc %06x frame %d", t, a, (u32)m68k_get_reg(NULL, M68K_REG_PPC), frame_m); } } while (0)
/* the timers of the second CIA: A once a frame, B once after it is started; and a log of every sample started: frame, channel, address, period, volume */
u32 s_irq6; static int icr, ta_done, in6; static long tb_at; static u64 now; u32 alog[200000][5]; int nalog;
static u8 *mem(u32 a) { if (a < sizeof chip) return chip + a; if (a >= 0xc00000 && a < 0xc80000) return slow + a - 0xc00000; if (is_aga && a >= 0x400000 && a < 0x480000) return quick + a - 0x400000; return 0; }
/* 256 colours of 24 bits: r is the number of the register, con3 the bank and whether these are the lower halves */
static void setcol(int r, u16 v, u16 con3) { int n = (con3 >> 13) * 32 + r; u32 e = (v >> 8 & 15) << 16 | (v >> 4 & 15) << 8 | v & 15; rgb[n] = con3 & 0x200 ? rgb[n] & 0xf0f0f0 | e : e * 17; }
u16 cw(u32 a) { a &= is_aga ? 0x1ffffe : 0x7fffe; return chip[a] << 8 | chip[a + 1]; }
/* tests/soak.py: the blitter takes its time, the vertical blank comes when it comes, and memory is guarded */
long word_t, frame_t; u32 s_crash, lo_code, hi_code, hi_text, lo_data, hi_data, lo_stack, hi_stack, hi_chip, end_chip, min_sp = -1; long wild; static u64 busy_to; static int nowait_;
static void blit(u16 size) {
    int h = size >> 6, w = size & 63, x, y, i; if (!h) h = 1024; if (!w) w = 64;
    u32 p[4]; s16 m[4] = {hw[0x64 / 2], hw[0x62 / 2], hw[0x60 / 2], hw[0x66 / 2]};
    for (i = 0; i < 4; i++) { static const u8 o[4] = {0x50, 0x4c, 0x48, 0x54}; p[i] = hw[o[i] / 2] << 16 | hw[o[i] / 2 + 1]; }
    u16 c0 = hw[0x20], c1 = hw[0x21], pa = 0, pb = 0, d[3] = {hw[0x74 / 2], hw[0x72 / 2], hw[0x70 / 2]}; int sa = c0 >> 12, sb = c1 >> 12;
    blits++; blitw += (long)w * h;
    if (c1 & 0xfff) { bad = 1; sprintf(msg, "blitter mode %04x", c1); return; }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (c0 & 0x800) { d[0] = cw(p[0]); p[0] += 2; } if (c0 & 0x400) { d[1] = cw(p[1]); p[1] += 2; } if (c0 & 0x200) { d[2] = cw(p[2]); p[2] += 2; }
            u16 a = d[0], b = d[1], r = 0, A, B; if (x == 0) a &= hw[0x44 / 2]; if (x == w - 1) a &= hw[0x46 / 2];
            A = sa ? (pa << 16 | a) >> sa : a; B = sb ? (pb << 16 | b) >> sb : b; pa = a; pb = b;
            for (i = 0; i < 8; i++) if (c0 >> i & 1) r |= (i & 4 ? A : ~A) & (i & 2 ? B : ~B) & (i & 1 ? d[2] : ~d[2]);
            if (c0 & 0x100) { u32 q = p[3] & (is_aga ? 0x1ffffe : 0x7fffe); chip[q] = r >> 8; chip[q + 1] = r; p[3] += 2; }
        }
        for (i = 0; i < 4; i++) if (c0 & (0x800 >> i)) p[i] += m[i];
    }
    for (i = 0; i < 4; i++) { static const u8 o[4] = {0x50, 0x4c, 0x48, 0x54}; hw[o[i] / 2] = p[i] >> 16; hw[o[i] / 2 + 1] = p[i]; }
}
static u16 hwr(u32 r) {
    switch (r) {
    case 2: return hw[1] & ~0x4000 | (busy_to > now ? 0x4000 : 0);
    case 4: return 0; case 6: { static u16 v; return v += 0x100; }
    case 0x0c: { int u = joy2 & 1, d = joy2 >> 1 & 1, l = joy2 >> 2 & 1, ri = joy2 >> 3 & 1; return (l << 9) | ((l ^ u) << 8) | (ri << 1) | (ri ^ d); }
    case 0x1e: return (!frame_m || vbreq ? 0x20 : 0) | (blitreq ? 0x40 : 0);
    case 0x16: return joy2 & 0x20 ? 0 : 0x4000;
    }
    return 0;
}
unsigned m68k_read_memory_8(unsigned a) { a &= 0xffffff; u8 *p = mem(a);
    if (p) { if (a == s_zz - 0x4000 + 0x21 && !invbl && !*p && (u32)m68k_get_reg(NULL, M68K_REG_PPC) - s_wait < 24) waiting = 1; return *p; }
    if (a >= 0xdff000 && a < 0xdff200) return a & 1 ? hwr(a & 0x1fe) : hwr(a & 0x1fe) >> 8;
    if (a == 0xbfe001) return joy2 & 0x10 ? 0x7f : 0xff;
    if (a == 0xbfdd00) { int v = icr; icr = 0; return v; }
    if (a >= 0xbfd000 && a < 0xbff000) return 0;
    FAULT("read8"); return 0; }
unsigned m68k_read_memory_16(unsigned a) { a &= 0xffffff; u8 *p = mem(a); if (p && (is_aga || !(a & 1))) return p[0] << 8 | p[1]; if (a >= 0xdff000 && a < 0xdff200) return hwr(a & 0x1fe); FAULT("read16"); return 0x4e71; }
unsigned m68k_read_memory_32(unsigned a) { return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2); }
unsigned m68k_read_disassembler_16(unsigned a) { return m68k_read_memory_16(a); }
unsigned m68k_read_disassembler_32(unsigned a) { return m68k_read_memory_32(a); }
void m68k_write_memory_8(unsigned a, unsigned v) { a &= 0xffffff; u8 *p = mem(a); if (hi_code && a < 0xd00000 && (a >= lo_code && a < hi_text || a >= 0xc00000 && a < 0xc80000 && (a < lo_data || a >= hi_data) || a < 0x200000 && (a >= hi_chip || a >= end_chip && a < aga_at) || a >= 0x400000 && a < 0x480000 && a >= 0x410000)) FAULT("wild write8"); if (p) { *p = v; return; } if (a == 0xbfdf00 && v & 1) tb_at = now + 4400; if (a >= 0xbfd000 && a < 0xbff000) return; FAULT("write8"); }
void m68k_write_memory_16(unsigned a, unsigned v) { a &= 0xffffff; v &= 0xffff; u8 *p = mem(a);
    if (hi_code && (a >= lo_code && a < hi_text || a >= 0xc00000 && a < 0xc80000 && (a < lo_data || a >= hi_data) || a < 0x200000 && (a >= hi_chip || a >= end_chip && a < aga_at) || a >= 0x400000 && a < 0x480000 && a >= 0x410000)) FAULT("wild write16");
    if (p && (is_aga || !(a & 1))) { p[0] = v >> 8; p[1] = v; return; }
    if (a >= 0xdff000 && a < 0xdff200) { u32 r = a & 0x1fe; hw[r / 2] = v; if (r >= 0x180 && r < 0x1c0) setcol(r - 0x180 >> 1, v, is_aga ? hw[0x83] : 0); if (r >= 0x40 && r < 0x76 && busy_to > now) FAULT("blitter touched while busy"); if (r == 0x58) { blit(v); if (word_t) busy_to = now + (long)((v >> 6 ? v >> 6 : 1024) * (v & 63 ? v & 63 : 64)) * word_t; else if (is_aga) blitreq = 1; } if (r == 0x9a && v & 0x40) blitena = v >> 15; if (r == 0x9c && v & 0x40 && !(v & 0x8000)) blitreq = 0; if (r == 0x9c && (v == 0x20 || v == 0x2000)) { m68k_set_irq(0); if (v == 0x20) vbreq = 0; }
        if (r == 0x96 && v & 0x8000) for (int i = 0; i < 4; i++) if (v >> i & 1 && nalog < 200000) { u32 *q = alog[nalog++]; q[0] = frame_m; q[1] = i; q[2] = hw[0x50 + 8 * i] << 16 | hw[0x51 + 8 * i]; q[3] = hw[0x53 + 8 * i]; q[4] = hw[0x54 + 8 * i]; }
        return; }
    FAULT("write16"); }
void m68k_write_memory_32(unsigned a, unsigned v) { m68k_write_memory_16(a, v >> 16); m68k_write_memory_16(a + 2, v); }
/* follows the copper list: colour numbers of the 256 x 212 picture */
u16 rowpal[212][16];                            /* what the copper makes of the colours on each row */
void picture(u8 *out) {
    u16 cur[16]; memcpy(cur, hw + 0xc0, 32);
    u32 c = hw[0x40] << 16 | hw[0x41], bp[4] = {0}; u16 b0 = 0; s16 m1 = 0, m2 = 0; int far = 0, row = 0, n = 0, wide = 0;
    memset(out, 0, 256 * 212);
    while (row < 212 && n++ < 1200) {
        u16 a = cw(c), b = cw(c + 2); c += 4;
        int to = -1;
        if (a & 1) { if (a == 0xffff) to = 212; else if (a == 0xffdf) { far = 1; continue; } else to = (a >> 8) + (far ? 256 : 0) - 0x42 + ((a & 0xff) > 0x40); }
        else { if (a >= 0x180 && a < 0x1a0) cur[(a - 0x180) >> 1] = b; if (a == 0x100) b0 = b; else if (a == 0x92) wide = b == 0x38; else if (a == 0x108) m1 = b; else if (a == 0x10a) m2 = b; else if (a >= 0xe0 && a < 0xf0) { int i = (a - 0xe0) >> 2; if (a & 2) bp[i] = (bp[i] & 0xffff0000) | b; else bp[i] = (bp[i] & 0xffff) | b << 16; } continue; }
        for (; row < to && row < 212; row++) { memcpy(rowpal[row], cur, 32); for (int p = 0; p < (b0 >> 12 & 7); p++) {
            for (int x = 0; x < 256; x++) if (chip[(bp[p] + (x >> 3) + (wide ? 4 : 0)) & (is_aga ? 0x1fffff : 0x7ffff)] >> (7 - (x & 7)) & 1) out[row * 256 + x] |= 1 << p;
            bp[p] += (wide ? 40 : 32) + (p & 1 ? m2 : m1);
        } }
    }
}
/* what a screen shows, for all chips: 320 pixels from column 0x81 on, two dots each, 236 rows; and the colour number of each pixel before the sprites */
void screen_rgb(u8 *out, u8 *idx) {
    static u8 spr[236][640]; u32 c = hw[0x40] << 16 | hw[0x41], bp[8] = {0}, sp[8] = {0}; u16 con0 = 0, con1 = 0, con3 = is_aga ? hw[0x83] : 0, con4 = 0x11, fm = 0, ds = 0x38, de = 0xd0, ws = 0, we = 0, ve = 236; s16 m1 = 0, m2 = 0; int far = 0, row = 0, n = 0, i, x, sdone = 0;
    memset(out, 0, 640 * 236 * 3); memset(idx, 0, 320 * 236);
    while (row < 236 && n++ < 20000) {
        u16 a = cw(c), b = cw(c + 2); c += 4; int to = -1;
        if (a & 1) { if (a == 0xffff) to = 236; else if (a == 0xffdf) { far = 1; continue; } else if (a == 1) continue; else to = (a >> 8) + (far && a >> 8 < 128 ? 256 : 0) - 0x42 + ((a & 0xff) > 0x40); if ((a >> 8) == 255 && (a & 255) > 0xd0) far = 1; else if (a >> 8 < 0x42 - 1) far = 1, to = (a >> 8) + 256 - 0x42 + ((a & 0xff) > 0x40); }
        else switch (a) {
            case 0x100: con0 = b; break; case 0x102: con1 = b; break; case 0x106: con3 = b; break; case 0x10c: con4 = b; break; case 0x108: m1 = b; break; case 0x10a: m2 = b; break; case 0x1fc: fm = b; break;
            case 0x92: ds = b; break; case 0x94: de = b; break; case 0x8e: ws = b & 255; break; case 0x90: we = (b & 255) + 256; ve = (b >> 8) + (b >> 8 < 128 ? 256 : 0) - 0x42; break;
            default: if (a >= 0x180 && a < 0x1c0) setcol(a - 0x180 >> 1, b, is_aga ? con3 : 0);
                else if (a >= 0xe0 && a < 0x100) { i = a - 0xe0 >> 2; bp[i] = a & 2 ? bp[i] & 0xffff0000 | b : bp[i] & 0xffff | b << 16; }
                else if (a >= 0x120 && a < 0x140) { i = a - 0x120 >> 2; sp[i] = a & 2 ? sp[i] & 0xffff0000 | b : sp[i] & 0xffff | b << 16; } }
        for (; row < to && row < 236; row++) {
            if (!sdone) { sdone = 1; memset(spr, 0, sizeof spr);       /* the sprites, once their pointers are there */
                int big = fm & 12 ? 1 : 0, w = big ? 64 : 16, st = big ? 16 : 4, hi = is_aga && (con3 >> 6 & 3) == 2;
                for (i = 7; i >= 0; i--) { u32 p = sp[i]; int low = -999; for (int k = 0; k < 40 && p; k++) { u16 pos = cw(p), ctl = cw(p + st / 2); if (!pos && !ctl) break;
                    int y0 = (pos >> 8) + (ctl & 4 ? 256 : 0) - 0x42, y1 = (ctl >> 8) + (ctl & 2 ? 256 : 0) - 0x42, h = ((pos & 255) * 2 + (ctl & 1) - 0x80) * 2; p += st; if (y0 < low) break; if (y1 > low) low = y1;       /* the beam does not go back */
                    for (int y = y0; y < y1; y++, p += st) for (x = 0; x < w; x++) { int v = (cw(p + (x >> 4) * 2) >> (15 - (x & 15)) & 1) | (cw(p + st / 2 + (x >> 4) * 2) >> (15 - (x & 15)) & 1) << 1; if (!v || y < 0 || y >= 236) continue;
                        for (int q = 0; q < (hi ? 1 : 2); q++) { int X = h + (hi ? x : 2 * x + q); if (X >= 0 && X < 640) spr[y][X] = 1 + (i >> 1) * 4 + v; } } } } }
            int bpu = con0 >> 12 & 7 | (is_aga && con0 & 16 ? 8 : 0), unit = fm & 3 ? 8 : 2, step = fm & 3 ? 32 : 8, bytes = ((de - ds) / step + 1) * unit, org = 2 * ds + 0x11 - 0x81, d1 = con1 & 15, d2 = con1 >> 4 & 15; if (is_aga) d1 |= (con1 >> 10 & 3) << 4, d2 |= (con1 >> 14 & 3) << 4;
            for (x = 0; x < 320; x++) { int v = 0, p; if (row >= ve || x + 0x81 < ws || x + 0x81 >= we) { continue; }
                for (p = 0; p < bpu; p++) { int q = x - org - (p & 1 ? d2 : d1); if (q < 0 || q >= bytes * 8) continue; u32 at = (fm & 3 ? bp[p] & ~7u : bp[p]) + (q >> 3); if (chip[at & 0x1fffff] >> (7 - (q & 7)) & 1) v |= 1 << p; }
                int e = v; if (con0 & 0x400) { int o = v & 1 | v >> 1 & 2 | v >> 2 & 4 | v >> 3 & 8, w = v >> 1 & 1 | v >> 2 & 2 | v >> 3 & 4 | v >> 4 & 8; e = o ? o : w ? w + 16 : 0; } else if (is_aga) e ^= con4 >> 8;
                idx[row * 320 + x] = e; for (int q = 0; q < 2; q++) { int s = spr[row][2 * x + q]; u32 v24 = rgb[s ? ((is_aga && fm ? con4 >> 4 & 15 : 1) << 4) + s - 1 : e]; if (s && con0 & 0x400 && 0) ; u8 *o = out + (row * 640 + 2 * x + q) * 3; o[0] = v24 >> 16; o[1] = v24 >> 8; o[2] = v24; } }
            for (int p = 0; p < bpu; p++) bp[p] += bytes + (p & 1 ? m2 : m1);
        }
    }
}
/* the same from the snapshot of the MSX video chip */
int nosprites;
void reference(u8 *out) {
    M *m = &snap; int split = m->r[0] & 16, sc = split ? snap_scroll : m->r[23], pg = split ? 0 : m->r[2] >> 5 & 1, x, y, s;
    if (!(m->r[1] & 64)) { memset(out, 0, 256 * 212); return; }
    for (y = 0; y < 212; y++) for (x = 0; x < 256; x++) out[y * 256 + x] = pget(split && y < 16 ? &mz : m, x, split && y < 16 ? 256 + ((y + 0xd8) & 255) : pg * 256 + ((y + sc) & 255));
    if (!split || nosprites) return;
    int last = 0; u8 *at = m->vram + 0xfe00, *co = m->vram + 0xfc00, *pt = m->vram + ((m->r[6] & 63) << 11);
    while (last < 32 && at[4 * last] != 0xd8) last++;
    for (y = 16; y < 212; y++) { u8 line[256]; memset(line, 0, 256); u8 got[256]; memset(got, 0, 256); int k = 0;
        for (s = 0; s < last; s++) {
            int r = (y + sc - 1 - at[4 * s]) & 255; if (r > 15) continue; if (++k > 8) break;
            u8 c = co[16 * s + r], *g = pt + 8 * (at[4 * s + 2] & 0xfc) + r; u16 bits = g[0] << 8 | g[16];
            for (x = 0; x < 16; x++) if (bits >> (15 - x) & 1 && (c & 15)) { int X = at[4 * s + 1] + x; if (X > 255) continue;
                if (!got[X]) { line[X] = c & 15; got[X] = 1 + s; } else if (c & 0x40 && got[X] == s) line[X] |= c & 15; }
        }
        for (x = 0; x < 256; x++) if (got[x]) out[y * 256 + x] = line[x]; }
}
void colours(u8 *rgb_a, u8 *rgb_m) { for (int i = 0; i < 16; i++) { u16 v = hw[0xc0 + i]; rgb_a[3 * i] = v >> 8 & 15; rgb_a[3 * i + 1] = v >> 4 & 15; rgb_a[3 * i + 2] = v & 15;
    static const u8 k[8] = {0, 2, 4, 6, 9, 11, 13, 15}; rgb_m[3 * i] = k[mz.pal[2 * i] >> 4 & 7]; rgb_m[3 * i + 1] = k[mz.pal[2 * i + 1] & 7]; rgb_m[3 * i + 2] = k[mz.pal[2 * i] & 7]; } }
u16 audio(int r) { return hw[r / 2]; }
static int aframe(void) {
    u64 c = 0, cv = 0, start = now; ta_done = !frame_m; waiting = 0; invbl = 0;
    if (frame_m) { m68k_set_irq(3); invbl = 1; vbreq = 1; }
    for (long n = 0; !waiting; n++) {
        if (bad) return 1; if (n > 60000000) { sprintf(msg, "68000 never waits, pc %06x", m68k_get_reg(NULL, M68K_REG_PC)); return 1; }
        u32 pc = m68k_get_reg(NULL, M68K_REG_PC); static u32 tr[16]; static int ti; if (!mem(pc)) { char *q = msg + sprintf(msg, "68000 ran away to %06x frame %d:", pc, frame_m); for (int i = 0; i < 16; i++) q += sprintf(q, " %x", tr[(ti + i) & 15]); return 1; } tr[ti++ & 15] = pc; lastpc = pc;
        if (pc == s_unreach) { sprintf(msg, "68000 unreachable, from %06x", m68k_read_memory_32(m68k_get_reg(NULL, M68K_REG_SP))); return 1; }
        if (pc == s_rnd) { u32 v = rn(&mm.rnd) >> 7 & 255, sp = m68k_get_reg(NULL, M68K_REG_SP), sr = m68k_get_reg(NULL, M68K_REG_SR);
            m68k_set_reg(M68K_REG_D0, (m68k_get_reg(NULL, M68K_REG_D0) & ~255) | v); m68k_set_reg(M68K_REG_SR, (sr & ~15) | (v ? 0 : 4) | (v & 128 ? 8 : 0));
            m68k_set_reg(M68K_REG_PC, m68k_read_memory_32(sp)); m68k_set_reg(M68K_REG_SP, sp + 4); continue; }
        if (!ta_done && now - start > 9000) { ta_done = 1; icr |= 0x81; m68k_set_irq(6); }
        if (tb_at && now > tb_at) { tb_at = 0; icr |= 0x82; m68k_set_irq(6); }
        if (is_aga && !invbl && !in6 && blitreq && blitena) { m68k_set_irq(3); invbl = 1; } else if (is_aga && !vbreq && !blitreq && invbl) m68k_set_irq(0);
        if (pc - s_irq6 < 8) in6 = 1;
        int rte = (invbl || in6) && m68k_read_memory_16(pc) == 0x4e73, k = m68k_execute(1); now += k;
        if (pc >= 0xc00000 && pc < 0xc80000) pf[(pc - 0xc00000) >> 1] += k;
        if (invbl) cv += k; else c += k; if (rte) { if (in6) in6 = 0; else invbl = 0; }
    }
    { int sl = c + cv > 130000 && frame_m > 300; nslow += sl; for (int i = 0; i < 0x20000; i++) if (pf[i]) { prof_all[i] += pf[i]; if (sl) prof_slow[i] += pf[i]; pf[i] = 0; } }
    cyc_vbl[frame_m] = cv; cyc_run[frame_m++] = c; return bad;
}
void start_amiga(u32 seed, u32 pc, u32 chipbase) {
    memset(ram_z, 0, sizeof ram_z); ram_z[0x33e0] = 0x60; memset(&mz, 0, sizeof mz); mz.rnd = seed; mm.rnd = seed; memset(keys, 255, sizeof keys); joy = 0;
    memset(&Z, 0, sizeof Z); z80_init(&Z); Z.read_byte = zr; Z.write_byte = zw; Z.port_in = zin; Z.port_out = zout; Z.pc = 0x4100; Z.sp = 0xF380; bank_z = 0;
    frame_m = frame_z = bad = in_isr_z = 0; snap_on = 1; amy_ram = slow + s_zz - 0xc00000 - 0x4000;
    memset(hw, 0, sizeof hw); m68k_init(); m68k_set_cpu_type(is_aga ? M68K_CPU_TYPE_68EC020 : M68K_CPU_TYPE_68000); chip[4] = pc >> 24; chip[5] = pc >> 16; chip[6] = pc >> 8; chip[7] = pc; chip[1] = 7; m68k_pulse_reset(); m68k_execute(1);
    m68k_set_reg(M68K_REG_PC, pc); m68k_set_reg(M68K_REG_SR, 0x2700); m68k_set_reg(M68K_REG_A0, chipbase); m68k_set_reg(M68K_REG_D0, is_aga ? aga_at : 0); m68k_set_reg(M68K_REG_D1, is_aga ? fast_at : 0);
}
/* one frame of real time: interrupts as they come, also in the middle of the game's own work */
int soak_frame(int j) {
    static int first = 1; static int level; u64 end = now + frame_t; joy2 = j; static u64 bdone; static int st[8], sn;
    if (!frame_m) { frame_t = 0; if (aframe()) return 1; vbreq = 0; first = 1; return 0; }
    vbreq = 1; ta_done = 0; u64 start = now;
    while (now < end) {
        if (bad) return 1; u32 pc = m68k_get_reg(NULL, M68K_REG_PC), sp = m68k_get_reg(NULL, M68K_REG_SP);
        if (!mem(pc) || hi_code && (pc < lo_code || pc >= hi_code)) { sprintf(msg, "ran away to %06x from %06x", pc, lastpc); return 1; } lastpc = pc;
        if (sp < min_sp && hi_stack) min_sp = sp; if (hi_stack && (sp < lo_stack || sp > hi_stack)) { sprintf(msg, "stack at %06x pc %06x", sp, pc); return 1; }
        if (pc == s_crash) { u32 f = m68k_read_memory_32(sp + 8); sprintf(msg, "crash %d at %06x", m68k_read_memory_32(sp + 4), m68k_read_memory_32(f + 2)); return 1; }
        if (pc == s_unreach) { sprintf(msg, "unreachable, from %06x", m68k_read_memory_32(sp)); return 1; }
        if (busy_to && busy_to <= now) { busy_to = 0; blitreq = 1; }
        if (!ta_done && now - start > 9000) { ta_done = 1; icr |= 0x81; } if (tb_at && now > tb_at) { tb_at = 0; icr |= 0x82; }
        m68k_set_irq(icr ? 6 : vbreq || blitreq && blitena ? 3 : 0);
        now += m68k_execute(1);
    }
    frame_m++; return bad;
}
int amiga_frame(void) {
    joy2 = joy; if (zframe() || aframe()) return 1;
    char *p = msg; int k = 0; *p = 0;
    for (int i = 0; i < 0xd00; i++) if (ram_z[i] != amy_ram[i] && i != 0x50 && i != 0x51) if (k++ < 8) p += sprintf(p, "[%04X] %02x/%02x ", i + 0xC000, ram_z[i], amy_ram[i]);
    if (mz.rnd != mm.rnd) { p += sprintf(p, "random count "); k++; }
    return k ? 2 : 0;
}
