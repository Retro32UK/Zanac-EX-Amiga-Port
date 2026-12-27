/* pack IN OUT: LZ77 in whole bytes, unpacked by amiga/boot.s. A block: a byte with the number of bytes to take as they are
   (upper four bits) and the length of the repeat less 4 (lower four; 15: bytes to add follow, up to one that is not 255),
   the bytes, how far back the repeat is (two bytes, 0: the end). The parse is the best there is for that format. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char in[1 << 20], out[1 << 21]; static int head[1 << 16], prev[1 << 20], cost[(1 << 20) + 1], len[1 << 20], off[1 << 20];
static int ext(int v) { return v < 15 ? 0 : 1 + (v - 15) / 255; }
int main(int c, char **v) {
    FILE *f = fopen(v[1], "rb"); int n = fread(in, 1, sizeof in, f), i, j, o = 0, k; fclose(f); (void)c;
    memset(head, -1, sizeof head);
    for (i = 0; i + 4 <= n; i++) { int h = (in[i] | in[i + 1] << 8 | in[i + 2] << 16) * 2654435761u >> 16; prev[i] = head[h]; head[h] = i; }
    cost[n] = 0;
    for (i = n - 1; i >= 0; i--) {
        int best = 0, tries = 3000; cost[i] = cost[i + 1] + 1; len[i] = 1;
        if (i + 4 <= n) for (j = prev[i]; j >= 0 && i - j < 65536 && tries--; j = prev[j]) {
            if (i + best < n && in[j + best] != in[i + best]) continue;
            for (k = 0; i + k < n && in[i + k] == in[j + k]; k++) ;
            if (k > best) { int m; for (m = best < 4 ? 4 : best + 1; m <= k; m++) { int z = 3 + ext(m - 4) + cost[i + m]; if (z < cost[i] || (z == cost[i] && len[i] == 1)) { cost[i] = z; len[i] = m; off[i] = i - j; } } best = k; }
            if (best > 4000) break;
        }
    }
    for (i = 0; i <= n; ) {
        int s = i, l, m; while (i < n && len[i] == 1) i++;
        l = i - s; m = i < n ? len[i] - 4 : 0;
        out[o++] = (l < 15 ? l : 15) << 4 | (m < 15 ? m : 15);
        if (l >= 15) { k = l - 15; while (k >= 255) { out[o++] = 255; k -= 255; } out[o++] = k; }
        memcpy(out + o, in + s, l); o += l;
        if (i == n) { out[o++] = 0; out[o++] = 0; break; }
        out[o++] = off[i] >> 8; out[o++] = off[i];
        if (m >= 15) { k = m - 15; while (k >= 255) { out[o++] = 255; k -= 255; } out[o++] = k; }
        i += len[i];
    }
    f = fopen(v[2], "wb"); fwrite(out, 1, o, f); fclose(f);
    {   /* back again, to be sure */
        static unsigned char t[1 << 20]; int p = 0, q = 0;
        for (;;) { int b = out[p++], l = b >> 4, m = b & 15, d; if (l == 15) do l += k = out[p++]; while (k == 255); while (l--) t[q++] = out[p++];
            d = out[p] << 8 | out[p + 1]; p += 2; if (!d) break; if (m == 15) do m += k = out[p++]; while (k == 255); m += 4; while (m--) { t[q] = t[q - d]; q++; } }
        if (p != o || q != n || memcmp(t, in, n)) { fprintf(stderr, "pack: does not come back\n"); return 1; }
    }
    printf("%s: %d -> %d\n", v[1], n, o); return 0;
}
