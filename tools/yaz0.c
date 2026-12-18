// yaz0c: compresses stdin as Yaz0 (argument: the alignment stored in the header)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define N (64 << 20)
static unsigned char in[N], out[N + N / 8]; static int head[1 << 16], prev[N];
int main(int c, char** v) {
    int n = fread(in, 1, N - 4, stdin), p = 0, o = 16, flag = 0, bit = 0, al = c > 1 ? atoi(v[1]) : 0;
    memset(head, -1, sizeof head); memcpy(out, "Yaz0", 4);
    for (int i = 0; i < 4; i++) { out[4 + i] = n >> (24 - 8 * i); out[8 + i] = al >> (24 - 8 * i); }
    while (p < n) {
        if (!bit) { flag = o++; out[flag] = 0; bit = 0x80; }
        int best = 0, at = 0, h = (in[p] << 8 ^ in[p + 1] << 4 ^ in[p + 2]) & 0xffff, max = n - p < 0x111 ? n - p : 0x111;
        for (int s = head[h], k = 0; s >= 0 && p - s <= 0x1000 && k < 256 && best < max; s = prev[s], k++) {
            int l = 0; while (l < max && in[s + l] == in[p + l]) l++;
            if (l > best) best = l, at = s;
        }
        int len = best >= 3 ? best : 1;
        if (best >= 3) {
            int d = p - at - 1;
            if (best < 0x12) { out[o++] = (best - 2) << 4 | d >> 8; out[o++] = d; }
            else { out[o++] = d >> 8; out[o++] = d; out[o++] = best - 0x12; }
        } else { out[flag] |= bit; out[o++] = in[p]; }
        bit >>= 1;
        while (len--) { h = (in[p] << 8 ^ in[p + 1] << 4 ^ in[p + 2]) & 0xffff; prev[p] = head[h]; head[h] = p++; }
    }
    fwrite(out, 1, o, stdout); return 0;
}
