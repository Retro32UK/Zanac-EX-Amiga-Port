/* The MSX2 side of play.c and amiga.c: Z80, video chip, BIOS calls. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "z80.h"
#include "m68k.h"
typedef int16_t s16; typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define BASE 0x100000u
#define BANKS 0x200000u
#define CTX 0x8000u
#define STK 0x7f00u
u8 rom[8][0x4000], low[0x40000];
typedef struct { u8 vram[0x20000], r[64], pal[32], psg[16]; int latch, have, addr, pi; u32 hash, rnd; long cmds; int phase, cx, cy, cn, nx0; } M;
M mz, mm; u8 ram_z[0x4000], ram_m[0x4000]; u8 joy; u8 keys[16];
u32 a_vec, a_start, a_irq, a_wait; char msg[4000];
static z80 Z; static int bank_z, in_isr_z, irq_m, in_isr_m, frame_m, frame_z, bad; 
u32 cyc_main[200000], cyc_isr[200000], cyc_z80[200000], cyc_zisr[200000]; u64 prof[0x20000]; u64 slowf[0x20000]; int prof_on; u8 seen[0x20000];
static u32 rn(u32 *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
/* ---- video chip, SCREEN 5 only, commands finish at once */
static u8 pget(M *m, int x, int y) { u8 b = m->vram[((y & 1023) * 128 + ((x & 255) >> 1)) & 0x1ffff]; return x & 1 ? b & 15 : b >> 4; }
static void pset(M *m, int x, int y, int c, int op) {
    u8 *p = &m->vram[((y & 1023) * 128 + ((x & 255) >> 1)) & 0x1ffff]; int d = x & 1 ? *p & 15 : *p >> 4;
    if (op & 8 && !c) return;
    switch (op & 7) { case 1: d &= c; break; case 2: d |= c; break; case 3: d ^= c; break; case 4: d = ~c & 15; break; default: d = c; }
    *p = x & 1 ? (*p & 0xf0) | d : (*p & 15) | d << 4;
}
static void cmdbyte(M *m, u8 v) {
    int c = m->r[46] >> 4, dx = m->r[45] & 4 ? -1 : 1, dy = m->r[45] & 8 ? -1 : 1;
    if (!m->phase) return;
    if (c == 15) { m->vram[(m->cy * 128 + (m->cx >> 1)) & 0x1ffff] = v; m->cx += 2 * dx; m->cn -= 2; }
    else { pset(m, m->cx, m->cy, v & 15, m->r[46] & 15); m->cx += dx; m->cn--; }
    if (m->cn <= 0) { m->cn = m->nx0; m->cx = m->r[36]; m->cy += dy; if (--m->phase == 0) return; }
}
static void cmd(M *m) {
    u8 *r = m->r; int c = r[46] >> 4, op = r[46] & 15, sx = r[32], sy = r[34] | (r[35] & 3) << 8, dx = r[36], dy = r[38] | (r[39] & 3) << 8;
    int nx = r[40] | (r[41] & 1) << 8, ny = r[42] | (r[43] & 3) << 8, ix = r[45] & 4 ? -1 : 1, iy = r[45] & 8 ? -1 : 1, x, y;
    if (!nx) nx = 256; if (!ny) ny = 1024;
    m->cmds++;
    if (c == 15 || c == 11) { m->cx = dx; m->cy = dy; m->cn = m->nx0 = nx; m->phase = ny; cmdbyte(m, r[44]); return; }
    m->phase = 0;
    if (c == 7) { int maj = nx, min = ny, e = 0; x = dx; y = dy; nx = r[40] | (r[41] & 3) << 8; ny = r[42] | (r[43] & 3) << 8;
        for (int i = 0; i <= nx; i++) { pset(m, x, y, r[44] & 15, op); if (r[45] & 1) y += iy; else x += ix; e += ny; if (e * 2 >= nx && nx) { e -= nx; if (r[45] & 1) x += ix; else y += iy; } } (void)maj; (void)min; return; }
    for (int j = 0; j < ny; j++) {
        y = dy + j * iy;
        if (c == 12) for (int i = 0; i < nx; i += 2) { x = dx + i * ix; if (x < 0 || x > 255) break; m->vram[((y & 1023) * 128 + (x >> 1)) & 0x1ffff] = r[44]; }
        else if (c == 13) for (int i = 0; i < nx; i += 2) { x = dx + i * ix; int s = sx + i * ix; if (x < 0 || x > 255 || s < 0 || s > 255) break; m->vram[((y & 1023) * 128 + (x >> 1)) & 0x1ffff] = m->vram[(((sy + j * iy) & 1023) * 128 + (s >> 1)) & 0x1ffff]; }
        else if (c == 14) for (x = dx; x >= 0 && x < 256; x += 2 * ix) m->vram[((y & 1023) * 128 + (x >> 1)) & 0x1ffff] = m->vram[(((sy + j * iy) & 1023) * 128 + (x >> 1)) & 0x1ffff];
        else if (c == 8) for (int i = 0; i < nx; i++) { x = dx + i * ix; if (x < 0 || x > 255) break; pset(m, x, y, r[44] & 15, op); }
        else if (c == 9) for (int i = 0; i < nx; i++) { x = dx + i * ix; int s = sx + i * ix; if (x < 0 || x > 255 || s < 0 || s > 255) break; pset(m, x, y, pget(m, s, sy + j * iy), op); }
    }
}
static void wreg(M *m, int n, u8 v) { n &= 63; m->r[n] = v; if (n == 16) m->pi = 0; if (n == 44) cmdbyte(m, v); if (n == 46) cmd(m); m->hash = m->hash * 16777619u ^ (n << 8 | v); }
static void out(M *m, int p, u8 v) {
    p &= 255;
    if (p == 0x98) { m->have = 0; m->vram[((m->r[14] & 7) << 14 | m->addr) & 0x1ffff] = v; if (++m->addr > 0x3fff) { m->addr = 0; m->r[14]++; } }
    else if (p == 0x99) { if (!m->have) { m->latch = v; m->have = 1; } else { m->have = 0; if (v & 128) wreg(m, v, m->latch); else m->addr = (v & 63) << 8 | m->latch; } }
    else if (p == 0x9a) { m->pal[(m->r[16] & 15) * 2 + m->pi] = v; if (m->pi ^= 1) ; else m->r[16] = (m->r[16] + 1) & 15; }
    else if (p == 0x9b) { int n = m->r[17] & 63; if (!(m->r[17] & 128)) m->r[17] = (n + 1) & 63; if (n != 17) wreg(m, n, v); }
    else { m->hash = m->hash * 16777619u ^ (p << 8 | v); if (p == 0xa0) m->latch = v; }
}
static u8 ovf; int crowds = 1;                                  /* status 0, bit 6: more than eight sprites on a line; tests/amiga.py only */
static u8 in(M *m, int p, int line) {
    if ((p & 255) == 0x99) { m->have = 0; switch (m->r[15] & 15) { case 0: { u8 v; if (line) return 0; v = 0x80 | ovf; ovf = 0; return v; }      /* the interrupt in line 16 comes before the sprites */ case 1: return line; case 2: return line ? 0x8c : 0xcc; } return 0xff; }
    return 0xff;
}
static int bios(M *m, u8 *ram, int f, u8 a, u16 bc, u16 de, u16 hl) {
    switch (f) {
    case 0x47: { int n = bc & 255; wreg(m, n, bc >> 8); m->have = 0; if (n < 8) ram[0x33df + n] = bc >> 8; else if (n < 24) ram[0x3fe7 + n - 8] = bc >> 8; return -1; }
    case 0x53: m->have = 0; m->addr = hl & 0x3fff; m->r[14] = 0; return -1;
    case 0x93: m->psg[a & 15] = de; m->hash = m->hash * 16777619u ^ (a << 8 | (de & 255)); return -1;
    case 0x96: return (a & 15) == 14 ? (m->psg[15] & 0x40 ? 0xff : 0xff ^ joy) : m->psg[a & 15];
    case 0x138: return 0;
    case 0x13e: return 0x80;
    case 0x141: return keys[a & 15];
    }
    return -1;
}
/* ---- Z80 side */
static const u8 isr[] = {0xE5,0xD5,0xC5,0xF5,0xD9,0x08,0xE5,0xD5,0xC5,0xF5,0xFD,0xE5,0xDD,0xE5,0xCD,0x9A,0xFD};
static u8 zr(void *u, u16 a) { (void)u;
    if (a >= 0xC000) return ram_z[a - 0xC000]; if (a >= 0x8000) return rom[bank_z][a - 0x8000]; if (a >= 0x4000) return rom[7][a - 0x4000];
    if (a >= 0x3000 && a < 0x3000 + sizeof isr) return isr[a - 0x3000];
    return a == 6 || a == 7 ? 0x98 : a == 0 ? 0xf3 : a == 1 ? 0xc3 : 0xff; }   /* the start of the BIOS: 6:587A reads it */
static void zw(void *u, u16 a, u8 v) { (void)u; if (a >= 0xC000) ram_z[a - 0xC000] = v; else if (a == 0x7000) bank_z = v & 7; }
static int line_z, line_m;
static u8 zin(z80 *z, u8 p) { (void)z; return in(&mz, p, line_z); }
static void zout(z80 *z, u8 p, u8 v) { (void)z; out(&mz, p, v); }
M snap; int snap_on, snap_scroll;                       /* the screen as it is before the background moves on */
static int zpend; static u16 isr_sp;
static void zirq(int line) { line_z = line; isr_sp = Z.sp; Z.sp -= 2; zw(0, Z.sp, Z.pc); zw(0, Z.sp + 1, Z.pc >> 8); Z.pc = 0x3000; in_isr_z = 1; }
/* runs up to the next wait for a frame */
static int zframe(void) {
    u64 c0 = Z.cyc, ci = 0, t0 = 0; long n = 0;
    if (frame_z) { zpend = (ram_z[0x33df] & 16) != 0; t0 = Z.cyc; zirq(0); }
    for (;;) {
        if (++n > 20000000) { sprintf(msg, "Z80 never waits, pc %04x", Z.pc); return 1; }
        if (in_isr_z && Z.sp == isr_sp) { in_isr_z = 0; if (zpend) { zpend = 0; zirq(1); } else ci = Z.cyc - t0; }
        u16 pc = Z.pc;
        if (pc < 0x3000) {
            if (pc != 0x24 && pc != 0x47 && pc != 0x53 && pc != 0x93 && pc != 0x96 && pc != 0x138 && pc != 0x13e && pc != 0x141) { sprintf(msg, "Z80 lost at %04x", pc); return 1; }
            int r = bios(&mz, ram_z, pc, Z.a, Z.b << 8 | Z.c, Z.d << 8 | Z.e, Z.h << 8 | Z.l); if (r >= 0) Z.a = r;
            Z.pc = zr(0, Z.sp) | zr(0, Z.sp + 1) << 8; Z.sp += 2; continue;
        }
        if (pc >= 0xC000 && pc != 0xfd9a) { sprintf(msg, "Z80 runs RAM at %04x", pc); return 1; }
        if (pc >= 0x4000 && pc < 0xC000) seen[(pc < 0x8000 ? 7 : bank_z) << 14 | (pc & 0x3fff)] = 1;
        if (zr(0, pc) == 0xFF) { Z.pc++; continue; }        /* rst 38h, from the bug at 6:90F1: an interrupt with nothing to do */
        if (pc == 0x4e0e && snap_on) { snap = mz; snap_scroll = ram_z[0x88]; ovf = 0;
            if (crowds && mz.r[0] & 16) for (int y = 16; y < 212; y++) { int k = 0; for (int s = 0; s < 32 && mz.vram[0xfe00 + 4 * s] != 0xd8; s++) k += ((y + snap_scroll - 1 - mz.vram[0xfe00 + 4 * s]) & 255) < 16; if (k > 8) ovf = 0x40; } }
        int isr_ = zr(0, pc) == 0xED && zr(0, pc + 1) == 0x5F, wait = !in_isr_z && zr(0, pc) == 0x3A && zr(0, pc + 1) == 0x21 && zr(0, pc + 2) == 0xC0;
        z80_step(&Z);
        if (isr_) { Z.a = rn(&mz.rnd) >> 7; Z.zf = !Z.a; Z.sf = Z.a >> 7; }
        if (wait && Z.a == 0) { cyc_zisr[frame_z] = ci; cyc_z80[frame_z++] = Z.cyc - c0 - ci; return 0; }
    }
}
