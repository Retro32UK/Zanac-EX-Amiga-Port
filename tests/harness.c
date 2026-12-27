/* Runs the same routine on a Z80 core (superzazu/z80) and, translated, on a 68000 core (Musashi) from the same random
   state, and compares registers, RAM and every access to the outside. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "z80.h"
#include "m68k.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#define BASE 0x100000u
#define BANKS 0x200000u
#define CTX 0x8000u
#define STK 0x7f00u
#define SENT 0x0010
u8 rom[8][0x4000];             /* bank images */
u8 low[0x20000 * 2];           /* 68000 code and context, 0..3FFFF */
u8 ram_z[0x4000], ram_m[0x4000];
u32 a_done; int main_bank = 6;
static int bank_z, done, invalid, fault; static u32 rz, rm;
static u32 logz[4096], logm[4096]; static int nz, nm; static char why[200];
static z80 Z;
static u32 rnd(u32 *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static void lg(u32 *l, int *n, u32 v) { if (*n < 4096) l[(*n)++] = v; }
/* ---- Z80 side */
static u8 zr(void *u, u16 a) {
    (void)u;
    if (a >= 0xC000) return ram_z[a - 0xC000];
    if (a >= 0x8000) return rom[bank_z][a - 0x8000];
    if (a >= 0x4000) return rom[7][a - 0x4000];
    return a == 6 || a == 7 ? 0x98 : 0xff;
}
static void zw(void *u, u16 a, u8 v) {
    (void)u;
    if (a >= 0xC000) ram_z[a - 0xC000] = v;
    else if (a == 0x7000 && zr(0, Z.pc - 3) == 0x32) bank_z = v & 7;
}
static u8 zin(z80 *z, u8 p) { (void)z; u8 v = rnd(&rz) >> 7; lg(logz, &nz, 0x20000 | p << 8 | v); return v; }
static void zout(z80 *z, u8 p, u8 v) { (void)z; lg(logz, &nz, 0x10000 | p << 8 | v); }
/* ---- 68000 side */
static u32 D(int n) { return m68k_get_reg(NULL, M68K_REG_D0 + n); }
static void setD(int n, u32 v, u32 mask) { m68k_set_reg(M68K_REG_D0 + n, (D(n) & ~mask) | (v & mask)); }
static int bank_m(void) { return ram_m[0x52] & 7; }
static int cyc_last;
/* Places where the hand-written 68000 code leaves other rubbish in registers than the original. With exact set, the Z80
   side gets the 68000's rubbish there, so everything after it can be compared strictly. */
int exact = 1; u8 dropaf[0x20000];
unsigned m68k_read_memory_8(unsigned a) {
    a &= 0xffffff;
    if (a < sizeof low) return low[a];
    if (a >= BASE - 0x40000 && a < BASE + 0x40000) {
        u16 z = a - BASE;
        if (z >= 0xF100 && z < 0xF300) invalid = 1;          /* where the Z80 stack is: not comparable */
        if (z >= 0xC000) return ram_m[z - 0xC000];
        if (z >= 0x8000) { if (m68k_get_reg(NULL, M68K_REG_A4) != BASE) { invalid = 1; } return rom[main_bank][z - 0x8000]; }
        if (z >= 0x4000) return rom[7][z - 0x4000];
        return z == 6 || z == 7 ? 0x98 : 0xff;
    }
    if (a >= BANKS && a < BANKS + 0x20000) return rom[(a - BANKS) >> 14][a & 0x3fff];
    if (!fault) { fault = 1; sprintf(why, "read8 %06x pc %06x", a, m68k_get_reg(NULL, M68K_REG_PPC)); m68k_end_timeslice(); }
    return 0;
}
unsigned m68k_read_memory_16(unsigned a) {
    a &= 0xffffff;
    if (a < sizeof low - 1 && !(a & 1)) return low[a] << 8 | low[a + 1];
    if (!fault) { fault = 1; sprintf(why, "read16 %06x pc %06x", a, m68k_get_reg(NULL, M68K_REG_PPC)); m68k_end_timeslice(); }
    return 0x4e71;
}
unsigned m68k_read_memory_32(unsigned a) { return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2); }
unsigned m68k_read_disassembler_16(unsigned a) { return m68k_read_memory_16(a); }
unsigned m68k_read_disassembler_32(unsigned a) { return m68k_read_memory_32(a); }
void m68k_write_memory_8(unsigned a, unsigned v) {
    a &= 0xffffff;
    if (a < 0x10000) { low[a] = v; return; }
    if (a >= BASE - 0x40000 && a < BASE + 0x40000) { u16 z = a - BASE; if (z >= 0xC000) ram_m[z - 0xC000] = v; return; }
    if (a >= BANKS && a < BANKS + 0x20000) return;
    if (!fault) { fault = 1; sprintf(why, "write8 %06x pc %06x", a, m68k_get_reg(NULL, M68K_REG_PPC)); m68k_end_timeslice(); }
}
static void bioslog(u32 *l, int *n, int f, u32 a, u32 bc, u32 de, u32 hl) {
    lg(l, n, 0x30000 | f); lg(l, n, (exact ? (a & 255) << 16 : 0) | (bc & 0xffff));
    if (f != 0x141 && f != 0x47 && f != 0x93) { lg(l, n, (de & 0xffff) << 16 | (hl & 0xffff)); }
}
static int biosret(int f) { return f == 0x141 || f == 0x138 || f == 0x13e || f == 0x96; }
void m68k_write_memory_16(unsigned a, unsigned v) {
    a &= 0xffffff; v &= 0xffff;
    if (a == 0xe00000) {
        u32 pc = D(1) & 255;
        switch (v) {
        case 1: done = 1; cyc_last = m68k_cycles_run(); m68k_end_timeslice(); return;
        case 2: invalid = 2; m68k_end_timeslice(); return;
        case 3: setD(0, rnd(&rm) >> 7, 255); return;
        case 4: lg(logm, &nm, 0x10000 | pc << 8 | (D(5) & 255)); return;
        case 5: { u8 b = m68k_read_memory_8((int)(int16_t)D(3) >= -16384 ? BASE + (int16_t)D(3) : m68k_get_reg(NULL, M68K_REG_A4) + (int16_t)D(3));
                  setD(3, D(3) + 1, 0xffff); setD(1, D(1) - 256, 0xffff); lg(logm, &nm, 0x10000 | pc << 8 | b); return; }
        case 6: { u8 b = rnd(&rm) >> 7; lg(logm, &nm, 0x20000 | pc << 8 | b); setD(5, b, 255); return; }
        }
        int f = v - 0x100;
        bioslog(logm, &nm, f, D(0), D(1), D(2), D(3));
        if (biosret(f)) setD(0, rnd(&rm) >> 7, 255);
        if (f == 0x147 - 0x100) ram_m[0x21] = 1;
        return;
    }
    if (a < 0x10000 && !(a & 1)) { low[a] = v >> 8; low[a + 1] = v; return; }
    if (!fault) { fault = 1; sprintf(why, "write16 %06x pc %06x", a, m68k_get_reg(NULL, M68K_REG_PPC)); m68k_end_timeslice(); }
}
void m68k_write_memory_32(unsigned a, unsigned v) { m68k_write_memory_16(a, v >> 16); m68k_write_memory_16(a + 2, v); }
u64 cyc_z, cyc_m; u64 tot_z, tot_m; char msg[4000];
static void put32(u32 a, u32 v) { low[a] = v >> 24; low[a + 1] = v >> 16; low[a + 2] = v >> 8; low[a + 3] = v; }

u8 trail[0x20000], cover[0x20000]; u64 max_m;
static int bk0(u16 pc) { return pc < 0x8000 ? 7 : bank_z; }
static u8 r_bcd(u32 r) { r >>= 9; return (r % 10) << 4 | (r >> 8) % 10; }
/* mode bits: 1 compare flags C Z   2 compare S   4 game-like RAM   8 do not compare registers   16 BCD state
   returns 0 equal, 1 different, 2 skipped (did not finish), 3 skipped (left the known world) */
int one(int bank, int za, u32 ma, u32 seed, int mode, long budget) {
    u32 s = seed * 2654435761u + 12345; if (!s) s = 1;
    for (int i = 0; i < 8; i++) rnd(&s);
    if (!(mode & 20)) for (int i = 0; i < 0x1000; i++) { u32 r = rnd(&s); memcpy(ram_z + 4 * i, &r, 4); }
    else for (int i = 0; i < 0x4000; i++) { u32 r = rnd(&s) >> 9; ram_z[i] = (mode & 16) ? (r % 10) << 4 | (r >> 8) % 10 : (mode & 4) && (r & 0x300) ? (r & 15) : r; }
    if (mode & 4) {
        for (int i = 0; i < 26; i++) { u8 *o = ram_z + 0x400 + 32 * i; u32 r = rnd(&s) >> 5; o[0] = (r & 3) ? 1 + (r >> 4) % 0x5a | (r >> 12 & 128) : 0; o[1] = 32 + (r >> 13) % 160; o[2] = 32 + (r >> 20) % 190; }
        for (int i = 0; i < 4; i++) ram_z[0xbf8 + i] = (r_bcd(rnd(&s)));
        for (int i = 0; i < 2; i++) { ram_z[0xbf6 + i] = r_bcd(rnd(&s)); ram_z[0xb8 + i] = r_bcd(rnd(&s)); }
        ram_z[0x78] &= 0x7c; ram_z[0x79] &= 0x7c; ram_z[0x3c] &= 7; ram_z[0x40] %= 6; ram_z[0x81] = 1 + (ram_z[0x81] & 7);
    }
    ram_z[0x52] = bank == 7 ? main_bank : bank;
    memset(&Z, 0, sizeof Z); z80_init(&Z); Z.read_byte = zr; Z.write_byte = zw; Z.port_in = zin; Z.port_out = zout;
    bank_z = ram_z[0x52];
    u32 r[8]; for (int i = 0; i < 8; i++) r[i] = rnd(&s) >> 3;
    if (rnd(&s) & 1) r[0] = "\0\1\x7f\x80\xff\x10\x99\x0f"[r[0] & 7];
    if (rnd(&s) & 1) r[1] = "\0\1\x7f\x80\xff\x10\x99\x0f"[r[1] & 7] << 8 | (r[1] & 255);
    if (rnd(&s) & 1) r[3] = 0xC000 | (r[3] & 0xfff);
    if (rnd(&s) & 1) r[2] = 0xC000 | (r[2] & 0xfff);
    if (mode & 4) { r[4] = 0xC400 + 32 * (r[4] % 26); r[5] = 0xC400 + 32 * (r[5] % 26); }
    else { r[4] = 0xC080 + (r[4] & 0x2fff) ; r[5] = 0xC080 + (r[5] & 0x2fff); /* clear of the stack */
        if (r[4] > 0xEF00) r[4] -= 0x1000; if (r[5] > 0xEF00) r[5] -= 0x1000; }
    Z.a = r[0]; Z.b = r[1] >> 8; Z.c = r[1]; Z.d = r[2] >> 8; Z.e = r[2]; Z.h = r[3] >> 8; Z.l = r[3]; Z.ix = r[4]; Z.iy = r[5];
    Z.cf = r[6] & 1; Z.zf = r[6] >> 1 & 1; Z.sf = r[6] >> 2 & 1;
    Z.a_ = 0x5a; Z.b_ = 0x11; Z.c_ = 0x22; Z.d_ = 0x33; Z.e_ = 0x44; Z.h_ = 0xC5; Z.l_ = 0x66; Z.f_ = 0x41;
    Z.sp = 0xF2C0; for (int i = 0; i < 16; i++) { ram_z[0x32C0 + 2 * i] = SENT; ram_z[0x32C1 + 2 * i] = 0; }
    memcpy(ram_m, ram_z, 0x4000);
    Z.pc = za; rz = rm = rnd(&s) | 1; nz = nm = 0;
    memset(trail, 0, sizeof trail);
    long n = 0; static u16 sv[6];
    while (Z.pc != SENT) {
        if (++n > budget) return 2;
        if (Z.pc < 0x4000) {
            int f = Z.pc;
            if (f != 0x24 && f != 0x47 && f != 0x53 && f != 0x93 && f != 0x96 && f != 0x138 && f != 0x13e && f != 0x141) return 3;
            bioslog(logz, &nz, f, Z.a, Z.b << 8 | Z.c, Z.d << 8 | Z.e, Z.h << 8 | Z.l);
            if (biosret(f)) Z.a = rnd(&rz) >> 7;
            if (f == 0x47) ram_z[0x21] = 1;
            Z.pc = zr(0, Z.sp) | zr(0, Z.sp + 1) << 8; Z.sp += 2;
            continue;
        }
        if (Z.pc >= 0xC000) return 3;
        { u8 o = zr(0, Z.pc), v = 0; int c = 0;              /* decimal sums only mean something on decimal digits */
          if ((o == 0x86 || o == 0x8e) && zr(0, Z.pc + 1) == 0x27) { v = zr(0, Z.h << 8 | Z.l); c = 1; }
          if (o == 0xC6 && zr(0, Z.pc + 2) == 0x27) { v = zr(0, Z.pc + 1); c = 1; }
          if (c && ((v & 15) > 9 || v > 0x99 || (Z.a & 15) > 9 || Z.a > 0x99)) return 3; }
        trail[bk0(Z.pc) << 14 | (Z.pc & 0x3fff)] = 1;
        int isr = zr(0, Z.pc) == 0xED && zr(0, Z.pc + 1) == 0x5F;
        if (zr(0, Z.pc) == 0xFF) { Z.pc++; continue; }     /* rst 38h: nothing happens */
        u16 pc0 = Z.pc; int bk = pc0 < 0x8000 ? 7 : bank_z; u8 a0 = Z.a; u16 bc0 = Z.b << 8 | Z.c, de0 = Z.d << 8 | Z.e, hl0 = Z.h << 8 | Z.l;
        if (exact && bk == 0 && pc0 == 0xa978) { sv[4] = bc0; sv[5] = hl0; }
        z80_step(&Z);
        if (exact) {
            if (dropaf[bk << 14 | (pc0 & 0x3fff)] == 1) { Z.a = a0; }
            if (dropaf[bk << 14 | (pc0 & 0x3fff)] == 2) { Z.b = bc0 >> 8; Z.c = bc0; }
            if (dropaf[bk << 14 | (pc0 & 0x3fff)] == 3) { Z.h = hl0 >> 8; Z.l = hl0; }
            if (bk == 0 && pc0 == 0xa983) { Z.b = sv[4] >> 8; Z.c = sv[4]; Z.h = sv[5] >> 8; Z.l = sv[5]; }
        }
        if (isr) { Z.a = rnd(&rz) >> 7; Z.zf = !Z.a; Z.sf = Z.a >> 7; }
    }
    cyc_z = Z.cyc;
    /* 68000 */
    for (int b = 0; b < 8; b++) put32(CTX + 18 + 4 * b, b == main_bank ? BASE : BANKS + b * 0x4000 + 0x8000);
    put32(CTX, STK);
    low[CTX + 8] = 0x11; low[CTX + 9] = 0x22; low[CTX + 10] = 0x33; low[CTX + 11] = 0x44; low[CTX + 12] = 0xC5; low[CTX + 13] = 0x66;
    low[CTX + 14] = 0; low[CTX + 15] = 0x5a; low[CTX + 16] = 0; low[CTX + 17] = 5;
    extern u32 a_vec; int b0 = ram_m[0x52] & 7;
    u32 vt = a_vec ? (low[a_vec + 4 * b0] << 24 | low[a_vec + 4 * b0 + 1] << 16 | low[a_vec + 4 * b0 + 2] << 8 | low[a_vec + 4 * b0 + 3]) : 0;
    put32(CTX + 4, vt);
    for (int i = 0; i < 40; i++) put32(STK - 160 + 4 * i, a_done);
    done = invalid = fault = 0; why[0] = 0;
    m68k_set_reg(M68K_REG_SR, 0x2700); m68k_set_reg(M68K_REG_SP, STK - 80); m68k_set_reg(M68K_REG_PC, ma);
    for (int i = 0; i < 8; i++) m68k_set_reg(M68K_REG_D0 + i, 0xA5A50000u + i * 0x1111);
    setD(0, r[0], 255); setD(1, r[1], 0xffff); setD(2, r[2], 0xffff); setD(3, r[3], 0xffff);
    setD(6, (r[6] & 1) | (r[6] >> 1 & 1) << 2 | (r[6] >> 2 & 1) << 3, 0xffff);
    m68k_set_reg(M68K_REG_A2, BASE + (int16_t)r[4]); m68k_set_reg(M68K_REG_A3, BASE + (int16_t)r[5]);
    m68k_set_reg(M68K_REG_A4, b0 == main_bank ? BASE : BANKS + b0 * 0x4000 + 0x8000); m68k_set_reg(M68K_REG_A5, BASE); m68k_set_reg(M68K_REG_A6, CTX);
    cyc_m = 0; long lim = budget * 60 + 4000;
    while (!done && !invalid && !fault && (long)cyc_m < lim) { int c = m68k_execute(2000); cyc_m += done ? cyc_last : c; }
    if (invalid) return 3;
    if (fault) { sprintf(msg, "fault %s", why); return 1; }
    if (!done) { sprintf(msg, "68000 did not finish"); return 1; }
    tot_z += cyc_z; tot_m += cyc_m;
    char *p = msg; *p = 0; int bad = 0;
    u32 f = D(6), zz[6] = {Z.a, Z.b << 8 | Z.c, Z.d << 8 | Z.e, Z.h << 8 | Z.l, Z.ix, Z.iy};
    u32 mm[6] = {D(0) & 255, D(1) & 0xffff, D(2) & 0xffff, D(3) & 0xffff, (m68k_get_reg(NULL, M68K_REG_A2) - BASE) & 0xffff, (m68k_get_reg(NULL, M68K_REG_A3) - BASE) & 0xffff};
    static const char *nn[] = {"A", "BC", "DE", "HL", "IX", "IY"};
    if (!(mode & 8)) for (int i = 0; i < 6; i++) if (zz[i] != mm[i]) { p += sprintf(p, "%s %x/%x ", nn[i], zz[i], mm[i]); bad = 1; }
    if (mode & 1 && ((f & 1) != Z.cf || (f >> 2 & 1) != Z.zf)) { p += sprintf(p, "CZ %d%d/%d%d ", Z.cf, Z.zf, f & 1, f >> 2 & 1); bad = 1; }
    if (mode & 2 && (f >> 3 & 1) != Z.sf) { p += sprintf(p, "S %d/%d ", Z.sf, f >> 3 & 1); bad = 1; }
    int k = 0;
    if (memcmp(ram_z, ram_m, 0x3100) || memcmp(ram_z + 0x3300, ram_m + 0x3300, 0xd00)) for (int i = 0; i < 0x4000; i++) if (ram_z[i] != ram_m[i] && !(i >= 0x3100 && i < 0x3300)) { if (k++ < 6) p += sprintf(p, "[%04X] %02x/%02x ", i + 0xC000, ram_z[i], ram_m[i]); bad = 1; }
    if (nz != nm || memcmp(logz, logm, 4 * nz)) { int i = 0; while (i < nz && i < nm && logz[i] == logm[i]) i++; p += sprintf(p, "io #%d/%d,%d %x/%x ", i, nz, nm, i < nz ? logz[i] : 0, i < nm ? logm[i] : 0); bad = 1; }
    if (bad) p += sprintf(p, "| in A %02x BC %04x DE %04x HL %04x IX %04x IY %04x CZS %x bank %d", r[0] & 255, r[1] & 0xffff, r[2] & 0xffff, r[3] & 0xffff, r[4] & 0xffff, r[5] & 0xffff, r[6] & 7, ram_z[0x52]);
    if (!bad) for (int i = 0; i < 0x20000; i++) cover[i] |= trail[i];
    if (cyc_m > max_m) max_m = cyc_m;
    return bad;
}
u32 a_vec;
void setup(void) { m68k_init(); m68k_set_cpu_type(M68K_CPU_TYPE_68000); memset(low, 0, 8); m68k_pulse_reset(); }
/* seeds first..first+n-1; counts[r]++ ; stops at the first difference */
u32 many(int bank, int za, u32 ma, u32 first, int n, int mode, long budget, int *counts) {
    for (int i = 0; i < n; i++) { int r = one(bank, za, ma, first + i, mode, budget); counts[r]++; if (r == 1) return first + i; }
    return 0xffffffff;
}
