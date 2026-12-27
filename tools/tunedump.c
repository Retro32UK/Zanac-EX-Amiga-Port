/* Runs the game's own Z80 music code for one sound and prints what the voices do, one line a frame.
   tunedump rom sound frames */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "z80.h"
static uint8_t m[65536];
static uint8_t rd(void *u, uint16_t a) { (void)u; return m[a]; }
static void wr(void *u, uint16_t a, uint8_t v) { (void)u; m[a] = v; }
static uint8_t in(z80 *z, uint8_t p) { (void)z; (void)p; return 0xff; }
static void out(z80 *z, uint8_t p, uint8_t v) { (void)z; (void)p; (void)v; }
static void call(z80 *z, uint16_t a, uint8_t acc) {
    z->sp = 0xf000; m[0xf000] = 0xf0; m[0xf001] = 0xff; z->pc = a; z->a = acc;
    for (long n = 0; z->pc != 0xfff0; n++) { z80_step(z); if (n > 1000000) { fprintf(stderr, "stuck\n"); exit(1); } }
}
int main(int c, char **v) {
    z80 z; FILE *f = fopen(v[1], "rb"); int s = atoi(v[2]), n = atoi(v[3]); (void)c;
    if (!f || fread(m + 0x8000, 1, 0x4000, f) != 0x4000) return 1;
    m[0x93] = 0xc9; z80_init(&z); z.read_byte = rd; z.write_byte = wr; z.port_in = in; z.port_out = out;
    call(&z, 0xabc5, 0); call(&z, 0xabe5, s);
    for (int i = 0; i < n; i++) {
        call(&z, 0xa87a, 0);
        for (int k = 0; k < 6; k++) { uint8_t *q = m + 0xc10c + 32 * k;
            /* flags note transpose volume envelope step length speed channel position heard-volume period noise */
            printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d%s", q[0], q[12], (int8_t)q[4], q[1], q[2], q[10], q[11], q[5], q[6], q[7] | q[8] << 8, q[15], q[20] | q[21] << 8, q[28], q[13], k < 5 ? " " : "\n"); }
    }
    return 0;
}
