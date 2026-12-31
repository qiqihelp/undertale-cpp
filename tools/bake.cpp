// tools/bake.cpp - server-side / build-time asset pre-renderer.
// Renders the static backdrop layers of every scene with the same software rasterizer
// the game uses, then writes them as RGB565 (ordered-dithered) into assets.bin.
// The browser never rasterizes these layers at runtime: it only blits the baked textures.
#include "../src/engine.h"
#include "../src/art.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <bit>
#include <array>

static const int BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : "assets.bin";
    FILE* f = fopen(out, "wb");
    if (!f) { fprintf(stderr, "bake: cannot open %s\n", out); return 1; }
    int cnt = artBakeCount();
    fwrite("UTB1", 1, 4, f);
    if constexpr (std::endian::native == std::endian::big) cnt = std::byteswap(cnt);
    fwrite(&cnt, 4, 1, f);
    static uint16_t row[SW];
    for (int id = 0; id < cnt; id++) {
        artBakeRender(id);
        int sz = SW * SH * 2;
        fwrite(&id, 4, 1, f);
        fwrite(&sz, 4, 1, f);
        for (int y = 0; y < SH; y++) {
            const uint32_t* src = FB + y * SW;
            for (int x = 0; x < SW; x++) {
                uint32_t c = src[x];
                int r = (int)(c & 255u), g = (int)((c >> 8) & 255u), b = (int)((c >> 16) & 255u);
                // ordered dithering masks the 5-6-5 quantization on smooth gradients
                int d = BAYER[y & 3][x & 3];
                int r5 = (r * 31 + 127 + d - 8) / 255, g6 = (g * 63 + 127 + d - 8) / 255, b5 = (b * 31 + 127 + d - 8) / 255;
                if (r5 < 0) r5 = 0; if (r5 > 31) r5 = 31;
                if (g6 < 0) g6 = 0; if (g6 > 63) g6 = 63;
                if (b5 < 0) b5 = 0; if (b5 > 31) b5 = 31;
                row[x] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
            }
            // C++23+: normalise to little-endian on any host endianness
            if constexpr (std::endian::native == std::endian::big) {
                for (int x = 0; x < SW; x++) row[x] = std::byteswap(row[x]);
            }
            fwrite(row, 2, SW, f);
        }
    }
    fclose(f);
    fprintf(stdout, "bake ok: %d layers -> %s\n", cnt, out);
    return 0;
}
