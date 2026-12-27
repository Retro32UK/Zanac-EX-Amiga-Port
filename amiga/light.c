/* Light on the ground, for the 68030 and later (compiled for them): explosions, engines, shots and bullets add up in a map of
   one cell for 4 x 4 pixels, kept in fast memory; from that and the backdrop the two planes that choose how bright the ground is
   are made anew for every picture. */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long u32; typedef signed char s8; typedef short s16;
#define W 64
#define H 53
struct fast { u8 map[(H + 1) * W]; u32 pat[8][4][64]; u32 back[256][16]; };       /* pat: for each line, column and level four pixels of plane 5 in the upper half, of plane 6 in the lower, already in their place; back: 32 pixels at a time of both planes, first 5, then 6 */
void light_init(struct fast *f) {
    static const u8 bayer[64] = {0, 32, 8, 40, 2, 34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26, 12, 44, 4, 36, 14, 46, 6, 38, 60, 28, 52, 20, 62, 30, 54, 22,
        3, 35, 11, 43, 1, 33, 9, 41, 51, 19, 59, 27, 49, 17, 57, 25, 15, 47, 7, 39, 13, 45, 5, 37, 63, 31, 55, 23, 61, 29, 53, 21};
    int y, v, x;
    for (y = 0; y < 8; y++) for (v = 0; v < 64; v++) for (x = 0; x < 8; x++) {
        int l = ((v > 45 ? 45 : v) * 3 * 64 / 63 + bayer[8 * y + x]) >> 6; u32 m = 0x8000 >> x, *q = &f->pat[y][x >> 2][v];
        if (l > 3) l = 3;
        if (!(x & 3)) *q = q[128] = 0;
        if (l & 1) { *q |= m << 16; q[128] |= m << 8; } if (l & 2) { *q |= m; q[128] |= m >> 8; }
    }
}
void light_back(struct fast *f, const u8 *pic, int mist) {        /* from chip memory, 240 bytes a line; mist: its brightest parts would look like the light of a fire */
    int y, x; for (y = 0; y < 256; y++, pic += 240) for (x = 0; x < 8; x++) { f->back[y][x] = ((const u32 *)(pic + 4))[x]; f->back[y][x + 8] = ((const u32 *)(pic + 44))[x]; if (mist) { f->back[y][x] |= f->back[y][x + 8]; f->back[y][x + 8] = 0; } }
}
void light_clear(struct fast *f, u32 level) { u32 *p = (u32 *)f->map; int n = sizeof f->map / 16; level *= 0x01010101; do { *p++ = level; *p++ = level; *p++ = level; *p++ = level; } while (--n); }
void light_add(struct fast *f, int x, int y, int r, int power) {        /* pixels; r in cells */
    int cx = x >> 2, cy = y >> 2, r2 = r * r, k = (power << 12) / r2, dy, x0 = cx - r + 1, x1 = cx + r - 1, y0 = cy - r + 1, y1 = cy + r - 1;
    if (x0 < 0) x0 = 0; if (x1 > W - 1) x1 = W - 1; if (y0 < 0) y0 = 0; if (y1 > H - 1) y1 = H - 1;
    if (x1 < x0) return;
    for (dy = y0; dy <= y1; dy++) {                     /* power * (1 - distance^2 / r^2), by adding up differences: no multiplying in the loop */
        u8 *p = f->map + dy * W + x0; int e = x0 - cx, v = (r2 - (dy - cy) * (dy - cy) - e * e) * k, s = (2 * e + 1) * k, n = x1 - x0;
        do { if (v > 0) { int o = *p + (v >> 12); if (o > 63) o = 63; *p = o; } p++; v -= s; s += 2 * k; } while (--n >= 0);
    }
}
void light_ring(struct fast *f, int x, int y, int r, int power) {       /* a wave of light, r cells from the middle */
    int cx = x >> 2, cy = y >> 2, r2 = r * r, band = 6 * r + 9, k = (power << 12) / band, dy, dx, x0 = cx - r - 4, x1 = cx + r + 4, y0 = cy - r - 4, y1 = cy + r + 4;       /* wide and soft: a hard edge would show the cells */
    if (x0 < 0) x0 = 0; if (x1 > W - 1) x1 = W - 1; if (y0 < 0) y0 = 0; if (y1 > H - 1) y1 = H - 1;
    for (dy = y0; dy <= y1; dy++) {
        u8 *p = f->map + dy * W + x0; int v = (dy - cy) * (dy - cy) - r2, e;
        for (dx = x0; dx <= x1; dx++, p++) { e = v + (dx - cx) * (dx - cx); if (e < 0) e = -e; if (e < band) { e = *p + ((band - e) * k >> 12); *p = e > 63 ? 63 : e; } }
    }
}
void light_dot(struct fast *f, int x, int y, int power) {      /* the same with r = 3, for the many bullets */
    int cx = x >> 2, cy = y >> 2, k = (power << 12) / 9, i, n; u8 *p, v[3], w[3];
    if (cx < 2 || cx > W - 3 || cy < 2 || cy > H - 3) { light_add(f, x, y, 3, power); return; }
    v[0] = 9 * k >> 12; v[1] = 8 * k >> 12; v[2] = 5 * k >> 12; w[0] = v[1]; w[1] = 7 * k >> 12; w[2] = 4 * k >> 12;
    p = f->map + cy * W + cx;
#define ADD(o, a) { i = p[o] + (a); if (i > 63) i = 63; p[o] = i; }
#define ROW(o, a, b, c) ADD((o) - 2, c) ADD((o) - 1, b) ADD(o, a) ADD((o) + 1, b) ADD((o) + 2, c)
    ROW(0, v[0], v[1], v[2]) ROW(-W, w[0], w[1], w[2]) ROW(W, w[0], w[1], w[2])
    n = k >> 12; x = 5 * k >> 12; y = 4 * k >> 12;
    ROW(-2 * W, x, y, n) ROW(2 * W, x, y, n)
}
void light_draw(struct fast *f, u32 *d, int back) {     /* d: 240 bytes a line, the two planes 40 apart, 16 pixels in */
    int cy, r, i; const u8 *m = f->map; int y = 0;
    for (cy = 0; cy < H; cy++, m += W) {
        u32 any = 0; const u32 *a = (const u32 *)m; for (i = 0; i < W / 4; i++) any |= *a++;
        for (r = 0; r < 4; r++, y++, d += 60) {
            const u32 *b = f->back[(back + y) & 255]; u32 *e = d;
            if (!any) { for (i = 0; i < 8; i++, e++) { e[0] = b[i]; e[10] = b[i + 8]; } continue; }
            { const u32 *t = f->pat[y & 7][0]; const u8 *c = m; i = 7;
              do {
                u32 v, w;
                if (!(((const u32 *)c)[0] | ((const u32 *)c)[1])) { c += 8; e[10] = b[8]; *e++ = *b++; continue; }      /* dark here */
                v = t[*c++]; v |= t[64 + *c++]; v |= t[128 + *c++]; v |= t[192 + *c++];
                w = t[*c++]; w |= t[64 + *c++]; w |= t[128 + *c++]; w |= t[192 + *c++];
                e[10] = v << 16 | (w & 0xffff) | b[8]; *e++ = (v & 0xffff0000) | w >> 16 | *b++;
              } while (--i >= 0); }
        }
    }
}
