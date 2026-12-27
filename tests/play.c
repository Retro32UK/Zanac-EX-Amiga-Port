/* Plays the whole game on both processors side by side: a Z80 with the original ROM and a 68000 with the translation, each
   with its own MSX2 video chip, the same joystick script and the same random numbers. After every game frame RAM, video
   memory, video registers and the sound chip writes must be equal.
   The frame interrupts arrive while the game waits for one, so both sides get them at the same point of the program. */
#include "msx.h"
/* ---- 68000 side */
static u32 D(int n) { return m68k_get_reg(NULL, M68K_REG_D0 + n); }
static void setD(int n, u32 v, u32 k) { m68k_set_reg(M68K_REG_D0 + n, (D(n) & ~k) | (v & k)); }
static u32 PC(void) { return m68k_get_reg(NULL, M68K_REG_PPC); }
static int waiting; int late_window;
#define FAULT(t) do { if (!bad) { bad = 1; sprintf(msg, "68000 %s %06x pc %06x frame %d", t, a, PC(), frame_m); } } while (0)
unsigned m68k_read_memory_8(unsigned a) { a &= 0xffffff;
    if (a < sizeof low) return low[a];
    if (a >= BASE - 0x40000 && a < BASE + 0x40000) { u16 z = a - BASE;
        if (z == 0xC021 && !in_isr_m && !ram_m[0x21] && m68k_get_reg(NULL, M68K_REG_PPC) - a_wait < 24) waiting = 1;
        if (z >= 0xC000) return ram_m[z - 0xC000];
        if (z >= 0x8000) { if (m68k_get_reg(NULL, M68K_REG_A4) != BASE) FAULT("reads the wrong bank"); return rom[6][z - 0x8000]; }
        if (z >= 0x4000) return rom[7][z - 0x4000];
        return z == 6 || z == 7 ? 0x98 : z == 0 ? 0xf3 : z == 1 ? 0xc3 : 0xff; }
    if (a >= BANKS && a < BANKS + 0x20000) return rom[(a - BANKS) >> 14][a & 0x3fff];
    FAULT("read8"); return 0; }
unsigned m68k_read_memory_16(unsigned a) { a &= 0xffffff; if (a < sizeof low - 1 && !(a & 1)) return low[a] << 8 | low[a + 1]; FAULT("read16"); return 0x4e71; }
unsigned m68k_read_memory_32(unsigned a) { return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2); }
unsigned m68k_read_disassembler_16(unsigned a) { return m68k_read_memory_16(a); }
unsigned m68k_read_disassembler_32(unsigned a) { return m68k_read_memory_32(a); }
void m68k_write_memory_8(unsigned a, unsigned v) { a &= 0xffffff;
    if (a < 0x10000) { low[a] = v; return; }
    if (a >= BASE - 0x40000 && a < BASE + 0x40000) { u16 z = a - BASE; if (z >= 0xC000) ram_m[z - 0xC000] = v; return; }
    if (a >= BANKS && a < BANKS + 0x20000) return;
    FAULT("write8"); }
void m68k_write_memory_16(unsigned a, unsigned v) { a &= 0xffffff; v &= 0xffff;
    if (a == 0xe00000) { u32 p = D(1) & 255;
        switch (v) {
        case 1: case 2: FAULT(v == 1 ? "returned" : "unreachable"); return;
        case 3: setD(0, rn(&mm.rnd) >> 7, 255); return;
        case 4: out(&mm, p, D(5)); return;
        case 5: { int16_t h = D(3); u8 b = m68k_read_memory_8(h >= -16384 && h < 0 ? BASE + h : h >= 0 ? BASE + h : m68k_get_reg(NULL, M68K_REG_A4) + h); setD(3, D(3) + 1, 0xffff); setD(1, D(1) - 256, 0xffff); out(&mm, p, b); return; }
        case 6: setD(5, in(&mm, p, line_m), 255); return;
        case 10: if (irq_m == 1) { irq_m = 2; line_m = 1; m68k_set_irq(3); } else in_isr_m = 0; return;
        }
        int r = bios(&mm, ram_m, v - 0x100, D(0), D(1), D(2), D(3)); if (r >= 0) setD(0, r, 255); return; }
    if (a < 0x10000 && !(a & 1)) { low[a] = v >> 8; low[a + 1] = v; return; }
    FAULT("write16"); }
void m68k_write_memory_32(unsigned a, unsigned v) { m68k_write_memory_16(a, v >> 16); m68k_write_memory_16(a + 2, v); }
static void put32(u32 a, u32 v) { low[a] = v >> 24; low[a + 1] = v >> 16; low[a + 2] = v >> 8; low[a + 3] = v; }
static int ack(int l) { (void)l; m68k_set_irq(0); return M68K_INT_ACK_AUTOVECTOR; }
static int mframe(void) {
    u64 c = 0, ci = 0; waiting = 0;
    if (frame_m) { irq_m = (ram_m[0x33df] & 16) ? 1 : 2; in_isr_m = 1; line_m = 0; m68k_set_irq(3); }
    for (long n = 0; !waiting; n++) {
        if (bad) return 1;
        if (n > 40000000) { sprintf(msg, "68000 never waits, pc %06x", PC()); return 1; }
        u32 pc = m68k_get_reg(NULL, M68K_REG_PC); int i = in_isr_m, k = m68k_execute(1);
        if (i) ci += k; else c += k;
        if (prof_on && pc < 0x40000) prof[pc >> 1] += k;
    }
    cyc_isr[frame_m] = ci; cyc_main[frame_m++] = c; return bad;
}
void start(u32 seed) {
    memset(ram_z, 0, sizeof ram_z); memset(ram_z + 0x33df, 0, 8); ram_z[0x33e0] = 0x60; memcpy(ram_m, ram_z, sizeof ram_m);
    memset(&mz, 0, sizeof mz); mz.rnd = seed; mm = mz; memset(keys, 255, sizeof keys); joy = 0;
    memset(&Z, 0, sizeof Z); z80_init(&Z); Z.read_byte = zr; Z.write_byte = zw; Z.port_in = zin; Z.port_out = zout; Z.pc = 0x4100; Z.sp = 0xF380; bank_z = 0;
    in_isr_z = in_isr_m = frame_m = frame_z = bad = 0;
    for (int b = 0; b < 8; b++) put32(CTX + 18 + 4 * b, b == 6 ? BASE : BANKS + b * 0x4000 + 0x8000);
    put32(CTX, STK); memset(low + CTX + 4, 0, 14); put32(0, STK); put32(4, a_start); put32(27 * 4, a_irq);
    m68k_init(); m68k_set_cpu_type(M68K_CPU_TYPE_68000); m68k_set_int_ack_callback(ack); m68k_pulse_reset(); m68k_execute(1);
    m68k_set_reg(M68K_REG_PC, a_start); m68k_set_reg(M68K_REG_SP, STK); m68k_set_reg(M68K_REG_SR, 0x2000);
    m68k_set_reg(M68K_REG_A5, BASE); m68k_set_reg(M68K_REG_A6, CTX); m68k_set_reg(M68K_REG_A4, BANKS + 0x8000);
    m68k_set_reg(M68K_REG_A2, BASE); m68k_set_reg(M68K_REG_A3, BASE);
}
int frame(void) {
    if (zframe() || mframe()) return 1;
    char *p = msg; int k = 0; *p = 0;
    for (int i = 0; i < 0x4000; i++) if (ram_z[i] != ram_m[i] && !(i >= 0x3000 && i < 0x3380)) { if (k++ < 8) p += sprintf(p, "[%04X] %02x/%02x ", i + 0xC000, ram_z[i], ram_m[i]); }
    if (memcmp(mz.vram, mm.vram, sizeof mz.vram)) { int i = 0; while (mz.vram[i] == mm.vram[i]) i++; p += sprintf(p, "vram %05x ", i); k++; }
    if (mz.hash != mm.hash || memcmp(mz.r, mm.r, 64) || memcmp(mz.pal, mm.pal, 32)) { p += sprintf(p, "video/sound writes "); k++; }
    if (mz.rnd != mm.rnd) { p += sprintf(p, "random count "); k++; }
    return k ? 2 : 0;
}
