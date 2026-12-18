// adpcm_gain GAIN: makes one channel of Nintendo's DSP ADPCM louder or quieter. In: its 16 coefficients (s16), the number of
// samples (u32), the data. Out: the data, as long as before. The samples are decoded, scaled and encoded with the same coefficients.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int clamp(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }
int main(int argc, char** argv) {
    double gain = atof(argv[1]);
    int16_t c[16];
    uint32_t num;
    static uint8_t in[1 << 22], out[1 << 22];
    if (argc != 2 || fread(c, 2, 16, stdin) != 16 || fread(&num, 4, 1, stdin) != 1) return 1;
    size_t size = fread(in, 1, sizeof(in), stdin);
    if (size < num / 14 * 8 + (num % 14 ? 1 + (num % 14 + 1) / 2 : 0)) return 1;
    memcpy(out, in, size);
    int old1 = 0, old2 = 0, new1 = 0, new2 = 0;             // the last two samples, as decoded from each
    for (uint32_t at = 0, f = 0; at < num; at += 14, f += 8) {
        int n = num - at < 14 ? num - at : 14, want[14];
        for (int i = 0; i < n; i++) {
            int head = in[f], byte = in[f + 1 + i / 2], nibble = i & 1 ? byte & 15 : byte >> 4;
            if (nibble > 7) nibble -= 16;
            int v = clamp((nibble * (1 << (head & 15)) * 2048 + 1024 + c[(head >> 4) * 2] * old1 + c[(head >> 4) * 2 + 1] * old2) >> 11);
            old2 = old1, old1 = v;
            want[i] = clamp((int)(v * gain + (v < 0 ? -0.5 : 0.5)));
        }
        double best = 1e300;
        int b1 = 0, b2 = 0;
        for (int p = 0; p < 8; p++)
            for (int scale = 0; scale < 12; scale++) {
                int h1 = new1, h2 = new2, nibbles[14] = { 0 };
                double error = 0;
                for (int i = 0; i < n && error < best; i++) {
                    int guess = 1024 + c[p * 2] * h1 + c[p * 2 + 1] * h2, step = (1 << scale) * 2048;
                    double q = (want[i] * 2048.0 + 1024 - guess) / step;
                    int nibble = (int)(q + (q < 0 ? -0.5 : 0.5));
                    nibble = nibble < -8 ? -8 : nibble > 7 ? 7 : nibble;
                    int v = clamp((nibble * step + guess) >> 11);
                    error += (double)(v - want[i]) * (v - want[i]);
                    nibbles[i] = nibble & 15, h2 = h1, h1 = v;
                }
                if (error >= best) continue;
                best = error, b1 = h1, b2 = h2;
                out[f] = p << 4 | scale;
                for (int i = 0; i < n; i += 2) out[f + 1 + i / 2] = nibbles[i] << 4 | (i + 1 < n ? nibbles[i + 1] : 0);
            }
        if (n > 1) new1 = b1, new2 = b2;
    }
    return fwrite(out, 1, size, stdout) != size;
}
