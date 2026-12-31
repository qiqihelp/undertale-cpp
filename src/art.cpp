#include "art.h"
#include <cmath>
#include <cstring>
#include <cstdlib>

static inline uint32_t OUTL() { return C(26, 18, 36); }

static void oEllipse(float cx, float cy, float rx, float ry, uint32_t fill, float ow = 2.2f, uint32_t ol = 0) {
    if (!ol) ol = OUTL();
    fillEllipse(cx, cy, rx + ow, ry + ow, ol);
    fillEllipse(cx, cy, rx, ry, fill);
}
static void oRoundRect(float x, float y, float w, float h, float r, uint32_t fill, float ow = 2.2f, uint32_t ol = 0) {
    if (!ol) ol = OUTL();
    fillRoundRect(x - ow, y - ow, w + 2 * ow, h + 2 * ow, r + ow, ol);
    fillRoundRect(x, y, w, h, r, fill);
}
static void oThickLine(float x1, float y1, float x2, float y2, float th, uint32_t fill, float ow = 2.2f, uint32_t ol = 0) {
    if (!ol) ol = OUTL();
    drawLine(x1, y1, x2, y2, th + 2 * ow, ol);
    drawLine(x1, y1, x2, y2, th, fill);
}
static void oPoly(const float* pts, int n, uint32_t fill, float ow = 2.2f, uint32_t ol = 0) {
    if (!ol) ol = OUTL();
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        drawLine(pts[i * 2], pts[i * 2 + 1], pts[j * 2], pts[j * 2 + 1], ow * 2.f, ol);
    }
    fillPoly(pts, n, fill);
}
static inline float hash01(uint32_t n) {
    n = (n << 13) ^ n;
    n = n * (n * n * 15731u + 789221u) + 1376312589u;
    return (float)(n & 0x7fffffffu) / 2147483647.f;
}

// ============================================================ baked static layers
// Static backdrops are pre-rendered on the build machine / server (tools/bake.cpp) into assets.bin.
// At runtime the browser only blits the baked layer and draws the small animated overlay on top.
bool gBakeMode = false;
static uint32_t* gBakeImg[16];
static int gBakeImages = 0;
bool artSetBaked(const void* data, int bytes) {
    const uint8_t* p = (const uint8_t*)data;
    if (!p || bytes < 8 || memcmp(p, "UTB1", 4) != 0) return false;
    int cnt = 0; memcpy(&cnt, p + 4, 4);
    p += 8; int remain = bytes - 8;
    for (int i = 0; i < cnt && i < 16; i++) {
        if (remain < 8) break;
        int id, sz; memcpy(&id, p, 4); memcpy(&sz, p + 4, 4); p += 8; remain -= 8;
        if (sz != SW * SH * 2 || id < 0 || id >= 16 || remain < sz) break;
        uint32_t* img = (uint32_t*)malloc((size_t)SW * SH * 4);
        if (!img) break;
        const uint16_t* s = (const uint16_t*)p;
        for (int k = 0; k < SW * SH; k++) {
            uint32_t v = s[k];
            uint32_t r = ((v >> 11) & 31) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, b = (v & 31) * 255 / 31;
            img[k] = r | (g << 8) | (b << 16) | 0xFF000000u;
        }
        if (!gBakeImg[id]) gBakeImages++;
        else free(gBakeImg[id]);
        gBakeImg[id] = img;
        p += sz; remain -= sz;
    }
    return gBakeImages > 0;
}
static bool blitBaked(int id) {
    if (gBakeMode || id < 0 || id >= 16 || !gBakeImg[id]) return false;
    memcpy(FB, gBakeImg[id], (size_t)SW * SH * 4);
    return true;
}

void drawShadow(float cx, float cy, float rx, float ry, float alpha) {
    fillEllipse(cx, cy, rx, ry, C(0, 0, 0, (int)(alpha * 255)));
}

// ============================================================ small bits
static const char* HEART_ROWS[7] = {
    "0110110",
    "1111111",
    "1111111",
    "1111111",
    "0111110",
    "0011100",
    "0001000",
};

void drawHeartPixel(float cx, float cy, float scale, uint32_t color, float alpha) {
    float ox = cx - 3.5f * scale, oy = cy - 3.5f * scale;
    uint32_t c = fadeC(color, alpha);
    uint32_t hi = fadeC(mixC(color, C(255, 255, 255), 0.55f), alpha);
    uint32_t lo = fadeC(mixC(color, C(0, 0, 0), 0.28f), alpha);
    for (int r = 0; r < 7; r++) {
        for (int cc = 0; cc < 7; cc++) {
            if (HEART_ROWS[r][cc] != '1') continue;
            uint32_t col = c;
            if (r == 1 && cc == 1) col = hi;
            else if (r >= 5) col = lo;
            fillRect(ox + cc * scale, oy + r * scale, scale, scale, col);
        }
    }
}
void drawHeartPixelRot(float cx, float cy, float scale, uint32_t color, float angle, float alpha) {
    float ca = cosf(angle), sa = sinf(angle);
    uint32_t c = fadeC(color, alpha);
    for (int r = 0; r < 7; r++) {
        for (int cc = 0; cc < 7; cc++) {
            if (HEART_ROWS[r][cc] != '1') continue;
            float lx = (cc - 3.f) * scale, ly = (r - 3.f) * scale;
            float x = cx + lx * ca - ly * sa, y = cy + lx * sa + ly * ca;
            fillRect(x - scale * 0.5f, y - scale * 0.5f, scale, scale, c);
        }
    }
}

void drawSoul(float cx, float cy, bool blue, float flash, float alpha) {
    uint32_t base = blue ? C(56, 150, 255) : C(240, 36, 44);
    if (flash > 0.f) base = mixC(base, C(255, 255, 255), clampf(flash, 0.f, 1.f));
    glowCircle(cx, cy, 20.f, fadeC(base, 0.35f * alpha), 0.6f);
    drawHeartPixel(cx, cy, 2.f, base, alpha);
}

// ============================================================ logo
void drawLogo(float cx, float y, float scale, float t, float alpha) {
    const char* word = "UNDERTALE";
    int n = 9;
    float lw = 8 * scale;
    float gap = scale * 0.36f;
    float total = n * lw + (n - 1) * gap;
    float x0 = cx - total * 0.5f;
    // shadow pass
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < n; i++) {
            unsigned char ch = (unsigned char)word[i];
            const uint32_t* bits = FONT_TITLE.bits + (ch - 32) * 8;
            float dx = x0 + i * (lw + gap);
            float dy = y + sinf(t * 1.8f + i * 0.55f) * scale * 0.14f + (1.f - alpha) * 10.f;
            for (int r = 0; r < 8; r++) {
                uint32_t v = bits[r];
                if (!v) continue;
                float rt = r / 7.f;
                uint32_t col;
                if (pass == 0) {
                    col = fadeC(C(64, 14, 36), alpha * 0.95f);
                    for (int c = 0; c < 8; c++)
                        if (v & (1u << c))
                            fillRect(dx + c * scale + scale * 0.10f, dy + r * scale + scale * 0.13f, scale + 0.6f, scale + 0.6f, col);
                } else {
                    // vertical gradient: cream -> yellow -> orange
                    if (rt < 0.45f) col = mixC(C(255, 246, 190), C(255, 214, 72), rt / 0.45f);
                    else col = mixC(C(255, 214, 72), C(248, 128, 42), (rt - 0.45f) / 0.55f);
                    col = fadeC(col, alpha);
                    for (int c = 0; c < 8; c++)
                        if (v & (1u << c))
                            fillRect(dx + c * scale, dy + r * scale, scale + 0.6f, scale + 0.6f, col);
                }
            }
        }
    }
}

// ============================================================ FLOWEY
void drawFloweyHead(float cx, float cy, float s, float t, int expr) {
    float R = 13.f * s;
    float ow = std::max(1.5f, 2.2f * s);
    // petals (two passes: outlines then fills)
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < 6; i++) {
            float a = i * (PI / 3.f) + 0.35f + sinf(t * 0.9f + i) * 0.05f;
            float px = cx + cosf(a) * 15.5f * s;
            float py = cy + sinf(a) * 15.5f * s;
            float rx = 9.6f * s, ry = 7.6f * s;
            if (pass == 0) fillEllipse(px, py, rx + ow, ry + ow, OUTL());
            else {
                fillEllipse(px, py, rx, ry, C(250, 247, 238));
                fillEllipse(px - 1.5f * s, py - 1.5f * s, rx * 0.55f, ry * 0.5f, C(255, 255, 255, 150));
            }
        }
    }
    // face
    fillCircle(cx, cy, R + ow, OUTL());
    fillCircle(cx, cy, R, C(247, 207, 62));
    fillEllipse(cx - 3.5f * s, cy - 4.5f * s, R * 0.62f, R * 0.5f, C(255, 236, 130, 170));
    fillEllipse(cx + 3.f * s, cy + 5.f * s, R * 0.8f, R * 0.5f, C(214, 150, 28, 90));
    float ex = 5.4f * s, ey = -2.4f * s;
    uint32_t ink = C(30, 22, 30);
    if (expr == 0) { // gentle smile
        for (int sd = -1; sd <= 1; sd += 2) {
            fillEllipse(cx + sd * ex, cy + ey, 2.4f * s, 3.4f * s, ink);
            fillCircle(cx + sd * ex - 0.7f * s, cy + ey - 1.2f * s, 0.95f * s, C(255, 255, 255));
        }
        ringArc(cx, cy + 3.4f * s, 5.0f * s, 4.4f * s, 2.0f * s, 0.25f, PI - 0.25f, ink);
    } else if (expr == 1) { // happy
        for (int sd = -1; sd <= 1; sd += 2)
            ringArc(cx + sd * ex, cy + ey + 1.5f * s, 2.9f * s, 2.8f * s, 1.9f * s, PI + 0.35f, 2 * PI - 0.35f, ink);
        fillEllipse(cx, cy + 5.2f * s, 5.6f * s, 3.6f * s, ink);
        fillEllipse(cx, cy + 6.8f * s, 3.0f * s, 1.5f * s, C(150, 48, 60));
    } else if (expr == 2) { // evil
        for (int sd = -1; sd <= 1; sd += 2) {
            fillEllipse(cx + sd * ex, cy + ey + 1.0f * s, 2.9f * s, 2.0f * s, ink);
            // slanted eyelid
            float p[6] = {cx + sd * 1.5f * s, cy - 4.6f * s, cx + sd * 9.5f * s, cy - 6.6f * s, cx + sd * 9.5f * s, cy - 2.2f * s};
            fillTriangle(p[0], p[1], p[2], p[3], p[4], p[5], C(247, 207, 62));
            drawLine(cx + sd * 9.5f * s, cy - 6.6f * s, cx + sd * 2.4f * s, cy - 4.0f * s, 2.0f * s, ink);
        }
        fillEllipse(cx, cy + 4.8f * s, 7.6f * s, 3.3f * s, ink);
        // teeth
        for (int i = -3; i <= 3; i++)
            fillRect(cx + i * 1.9f * s - 0.75f * s, cy + 2.2f * s, 1.5f * s, 1.9f * s, C(255, 252, 240));
        fillEllipse(cx, cy + 6.6f * s, 5.6f * s, 1.5f * s, C(60, 18, 28, 200));
    } else if (expr == 3) { // angry
        for (int sd = -1; sd <= 1; sd += 2) {
            fillEllipse(cx + sd * ex, cy + ey, 2.2f * s, 2.0f * s, ink);
            drawLine(cx + sd * 9.6f * s, cy - 6.0f * s, cx + sd * 2.0f * s, cy - 3.0f * s, 2.3f * s, ink);
        }
        float p[8] = {cx - 5.5f * s, cy + 5.0f * s, cx - 2.5f * s, cy + 3.2f * s, cx, cy + 5.0f * s, cx + 2.5f * s, cy + 3.2f * s};
        for (int i = 0; i < 3; i++) drawLine(p[i * 2], p[i * 2 + 1], p[i * 2 + 2], p[i * 2 + 3], 1.9f * s, ink);
        drawLine(p[6], p[7], cx + 5.5f * s, cy + 5.0f * s, 1.9f * s, ink);
    } else { // surprised
        for (int sd = -1; sd <= 1; sd += 2) {
            fillCircle(cx + sd * ex, cy + ey, 3.4f * s, C(255, 255, 255));
            ringEllipse(cx + sd * ex, cy + ey, 3.4f * s, 3.4f * s, 1.6f * s, ink);
            fillCircle(cx + sd * ex, cy + ey, 1.3f * s, ink);
        }
        fillCircle(cx, cy + 5.2f * s, 2.6f * s, ink);
    }
}

void drawFlowey(float cx, float baseY, float s, float t, int expr, float rise, float sway) {
    rise = clampf(rise, 0.f, 1.f);
    float swayX = sinf(t * 1.5f + cx * 0.01f) * 5.5f * s * sway;
    float headH = 60.f * s * (0.35f + 0.65f * rise);
    float hx = cx + swayX;
    float bendX = cx + swayX * 0.35f;
    float seedY = baseY - 34.f * s * (0.35f + 0.65f * rise);
    float headY = baseY - headH;
    // stem
    oThickLine(cx, baseY, bendX, seedY, 5.0f * s, C(70, 158, 74), 2.0f * s);
    oThickLine(bendX, seedY, hx, headY + 6.f * s, 5.0f * s, C(70, 158, 74), 2.0f * s);
    // leaves
    auto leaf = [&](float lx, float ly, float dir, float size) {
        float pts[8] = {lx, ly, lx + dir * size * 0.55f, ly - size * 0.42f, lx + dir * size, ly - size * 0.18f, lx + dir * size * 0.45f, ly + size * 0.22f};
        oPoly(pts, 4, C(84, 172, 82), 2.0f * s);
        drawLine(lx + dir * size * 0.1f, ly, lx + dir * size * 0.8f, ly - size * 0.16f, 1.3f * s, C(48, 120, 60));
    };
    leaf(cx, baseY - 24.f * s, -1.f, 26.f * s);
    leaf(cx, baseY - 16.f * s, 1.f, 22.f * s);
    drawFloweyHead(hx, headY, s, t, expr);
}

// ============================================================ TORIEL
void drawTorielHead(float cx, float cy, float s, float t, int expr) {
    float ow = std::max(1.5f, 2.3f * s);
    uint32_t fur = C(245, 239, 228);
    uint32_t furShade = C(206, 196, 208);
    // horn-like ears / small horns
    oThickLine(cx - 12.f * s, cy - 16.f * s, cx - 18.f * s, cy - 28.f * s, 5.2f * s, C(240, 224, 196), ow);
    oThickLine(cx + 12.f * s, cy - 16.f * s, cx + 18.f * s, cy - 28.f * s, 5.2f * s, C(240, 224, 196), ow);
    // droopy ears (behind head)
    for (int sd = -1; sd <= 1; sd += 2) {
        float p1x = cx + sd * 21.f * s, p1y = cy - 2.f * s;
        float p2x = cx + sd * 31.f * s, p2y = cy + 13.f * s;
        float p3x = cx + sd * 34.f * s, p3y = cy + 31.f * s;
        oThickLine(p1x, p1y, p2x, p2y, 8.5f * s, fur, ow);
        oThickLine(p2x, p2y, p3x, p3y, 7.0f * s, fur, ow);
        drawLine(p2x, p2y + 2.f * s, p3x, p3y + 1.f * s, 2.2f * s, C(226, 190, 196, 200));
    }
    // head
    oEllipse(cx, cy - 1.f * s, 22.5f * s, 21.f * s, fur, ow);
    fillEllipse(cx + 6.f * s, cy + 6.f * s, 16.f * s, 13.f * s, C(196, 184, 200, 70));
    // snout
    oEllipse(cx, cy + 10.5f * s, 12.8f * s, 9.0f * s, C(252, 247, 238), ow);
    fillEllipse(cx, cy + 15.f * s, 8.f * s, 3.4f * s, C(212, 200, 212, 80));
    // nostril dots
    fillEllipse(cx - 3.8f * s, cy + 9.f * s, 1.4f * s, 1.0f * s, C(78, 62, 86));
    fillEllipse(cx + 3.8f * s, cy + 9.f * s, 1.4f * s, 1.0f * s, C(78, 62, 86));
    // blush
    fillEllipse(cx - 15.f * s, cy + 5.f * s, 4.2f * s, 2.6f * s, C(236, 150, 160, 90));
    fillEllipse(cx + 15.f * s, cy + 5.f * s, 4.2f * s, 2.6f * s, C(236, 150, 160, 90));
    uint32_t ink = C(38, 28, 46);
    float eyesX = 9.6f * s, eyesY = cy - 3.4f * s;
    float blink = (fmodf(t + cx * 0.013f, 4.3f) < 0.12f) ? 0.15f : 1.f;
    auto brow = [&](int sd, float x1, float y1, float x2, float y2) {
        drawLine(cx + sd * x1 * s, cy + y1 * s, cx + sd * x2 * s, cy + y2 * s, 2.0f * s, C(116, 96, 132));
    };
    if (expr == 1) {
        for (int sd = -1; sd <= 1; sd += 2)
            ringArc(cx + sd * eyesX, eyesY + 1.4f * s, 3.4f * s, 2.9f * s, 1.9f * s, 0.25f, PI - 0.25f, ink);
    } else if (expr == 4) {
        for (int sd = -1; sd <= 1; sd += 2) {
            drawLine(cx + sd * 12.2f * s, eyesY - 2.2f * s, cx + sd * 7.4f * s, eyesY, 1.9f * s, ink);
            drawLine(cx + sd * 7.4f * s, eyesY, cx + sd * 12.2f * s, eyesY + 2.2f * s, 1.9f * s, ink);
        }
    } else {
        for (int sd = -1; sd <= 1; sd += 2) {
            float ry = (expr == 3 ? 3.0f : 3.7f) * s * blink;
            float px = cx + sd * eyesX + (expr == 2 ? 0.f : 0.2f * s);
            float py = eyesY + (expr == 2 ? 1.0f * s : 0.f);
            fillEllipse(px, py, 2.7f * s, ry, ink);
            fillCircle(px - 0.8f * s, py - 1.1f * s, 0.9f * s * blink, C(255, 255, 255));
        }
        if (expr == 2) {
            brow(-1, 15.5f, -10.5f, 6.0f, -13.5f);
            brow(1, 15.5f, -10.5f, 6.0f, -13.5f);
        } else if (expr == 3) {
            brow(-1, 16.0f, -11.5f, 5.5f, -8.0f);
            brow(1, 16.0f, -11.5f, 5.5f, -8.0f);
        } else if (expr == 0) {
            // gentle lids
            drawLine(cx - 12.6f * s, eyesY - 4.3f * s, cx - 6.2f * s, eyesY - 4.6f * s, 1.5f * s, C(150, 126, 166));
            drawLine(cx + 12.6f * s, eyesY - 4.3f * s, cx + 6.2f * s, eyesY - 4.6f * s, 1.5f * s, C(150, 126, 166));
        }
    }
    // mouth
    if (expr == 0 || expr == 1) {
        ringArc(cx, cy + 11.0f * s, 4.6f * s, 3.6f * s, 1.8f * s, 0.35f, PI - 0.35f, ink);
    } else if (expr == 2) {
        ringArc(cx, cy + 16.5f * s, 4.2f * s, 2.8f * s, 1.8f * s, PI + 0.5f, 2 * PI - 0.5f, ink);
    } else if (expr == 3) {
        drawLine(cx - 4.2f * s, cy + 14.2f * s, cx + 4.2f * s, cy + 14.2f * s, 1.9f * s, ink);
    } else {
        fillEllipse(cx, cy + 14.5f * s, 3.2f * s, 2.2f * s, ink);
    }
}

void drawToriel(float cx, float footY, float s, float t, int expr, int pose) {
    float ow = std::max(1.6f, 2.4f * s);
    auto X = [&](float lx) { return cx + lx * s; };
    auto Y = [&](float ly) { return footY + ly * s; };
    float breathe = sinf(t * 1.7f) * 1.2f * s;
    drawShadow(cx, footY + 2.f * s, 46.f * s, 9.f * s, 0.30f);
    // slippers
    oEllipse(X(-17), Y(0), 12.f * s, 5.2f * s, C(240, 232, 220), ow);
    oEllipse(X(17), Y(0), 12.f * s, 5.2f * s, C(240, 232, 220), ow);
    // robe
    float pts[14] = {X(-21), Y(-113), X(21), Y(-113), X(30), Y(-66), X(45), Y(-8), X(38), Y(2), X(-38), Y(2), X(-45), Y(-8)};
    // reuse first two points at end? polygon needs closing edge from (-45,-8) to (-21,-113)
    oPoly(pts, 7, C(88, 60, 150), ow);
    // robe inner front panel
    float panel[8] = {X(-9), Y(-109), X(9), Y(-109), X(17), Y(-6), X(-17), Y(-6)};
    fillPoly(panel, 4, C(104, 74, 172, 190));
    // robe shading on the right
    float shade[8] = {X(14), Y(-108), X(21), Y(-113), X(30), Y(-66), X(43), Y(-8)};
    fillPoly(shade, 4, C(52, 34, 100, 70));
    // bottom trim
    float trim[8] = {X(-42), Y(-14), X(42), Y(-14), X(40), Y(-4), X(-40), Y(-4)};
    fillPoly(trim, 4, C(64, 42, 122));
    drawLine(X(-40), Y(-15.5f), X(40), Y(-15.5f), 2.0f * s, C(240, 206, 110));
    // delta rune emblem
    {
        float ex = X(0), ey = Y(-86) + breathe;
        fillCircle(ex, ey, 8.2f * s, OUTL());
        fillCircle(ex, ey, 6.6f * s, C(244, 240, 250));
        fillTriangle(ex - 17.f * s, ey - 1.f * s, ex - 6.f * s, ey - 7.f * s, ex - 6.f * s, ey + 2.f * s, C(244, 240, 250));
        fillTriangle(ex + 17.f * s, ey - 1.f * s, ex + 6.f * s, ey - 7.f * s, ex + 6.f * s, ey + 2.f * s, C(244, 240, 250));
        fillCircle(ex, ey, 2.0f * s, C(88, 60, 150));
    }
    // arms / sleeves
    if (pose == 0) {
        for (int sd = -1; sd <= 1; sd += 2) {
            float sx = X(sd * 23), sy = Y(-102) + breathe;
            float ex = X(sd * 31), ey = Y(-74) + breathe;
            float hx = X(sd * 27), hy = Y(-56);
            oThickLine(sx, sy, ex, ey, 13.f * s, C(244, 239, 230), ow);
            oThickLine(ex, ey, hx, hy, 11.f * s, C(244, 239, 230), ow);
            oEllipse(hx, hy + 3.f * s, 7.4f * s, 7.4f * s, C(250, 244, 234), ow);
        }
    } else {
        for (int sd = -1; sd <= 1; sd += 2) {
            float sx = X(sd * 23), sy = Y(-102) + breathe;
            float ex = X(sd * 44), ey = Y(-88) + sinf(t * 2.f + sd) * 2.f * s;
            float hx = X(sd * 54), hy = Y(-102) + sinf(t * 2.f + sd) * 2.f * s;
            oThickLine(sx, sy, ex, ey, 15.f * s, C(244, 239, 230), ow);
            oThickLine(ex, ey, hx, hy, 11.f * s, C(244, 239, 230), ow);
            oEllipse(hx, hy - 2.f * s, 8.f * s, 8.f * s, C(250, 244, 234), ow);
            // warm magic ember in hand
            glowCircle(hx, hy - 14.f * s, 16.f * s, C(255, 160, 60, 70), 1.f);
            fillCircle(hx + sinf(t * 9.f + sd) * 1.5f * s, hy - 13.f * s, 4.f * s, C(255, 170, 60));
            fillCircle(hx, hy - 14.f * s, 2.2f * s, C(255, 240, 180));
        }
    }
    // head
    drawTorielHead(X(0), Y(-134) + breathe, s, t, expr);
}

// ============================================================ PAPYRUS
void drawPapyrusHead(float cx, float cy, float s, float t, int expr, float dir) {
    float ow = std::max(1.5f, 2.3f * s);
    uint32_t bone = C(247, 245, 239);
    // jaw + cranium outlines first
    fillRoundRect(cx - 16.f * s - ow, cy + 8.f * s - ow, 32.f * s + 2 * ow, 17.f * s + 2 * ow, 6.f * s + ow, OUTL());
    fillEllipse(cx, cy - 3.f * s, 24.5f * s + ow, 21.f * s + ow, OUTL());
    fillEllipse(cx, cy - 3.f * s, 24.5f * s, 21.f * s, bone);
    fillRoundRect(cx - 16.f * s, cy + 8.f * s, 32.f * s, 17.f * s, 6.f * s, bone);
    fillEllipse(cx + 6.f * s, cy + 3.f * s, 15.f * s, 12.f * s, C(200, 196, 206, 70));
    // teeth lines
    for (int i = -1; i <= 1; i++)
        drawLine(cx + i * 7.5f * s, cy + 15.5f * s, cx + i * 7.5f * s, cy + 23.5f * s, 1.7f * s, C(116, 108, 130));
    // eye sockets
    uint32_t ink = C(24, 18, 30);
    float ex = 9.8f * s, ey = cy - 4.0f * s;
    float blink = (fmodf(t + 1.3f, 4.7f) < 0.1f) ? 0.1f : 1.f;
    if (expr == 2) { // shocked: tiny pupils, wide sockets
        for (int sd = -1; sd <= 1; sd += 2) {
            fillEllipse(cx + sd * ex, ey, 6.0f * s, 7.6f * s, ink);
            fillCircle(cx + sd * ex, ey, 1.2f * s, C(255, 255, 255));
        }
        // sweat
        float sx = cx + 21.f * s, sy = cy - 12.f * s;
        fillCircle(sx, sy, 3.0f * s, OUTL());
        fillTriangle(sx - 2.4f * s, sy - 1.5f * s, sx + 2.4f * s, sy - 1.5f * s, sx, sy - 7.f * s, OUTL());
        fillCircle(sx, sy, 2.0f * s, C(140, 210, 255));
        fillTriangle(sx - 1.4f * s, sy - 1.f * s, sx + 1.4f * s, sy - 1.f * s, sx, sy - 5.f * s, C(140, 210, 255));
    } else {
        for (int sd = -1; sd <= 1; sd += 2) {
            fillEllipse(cx + sd * ex, ey, 5.6f * s, 7.0f * s * (expr == 3 ? 0.8f : blink), ink);
            if (expr != 3) {
                fillCircle(cx + sd * ex + (0.8f + dir * 0.4f) * s, ey - 1.0f * s, 2.1f * s * blink, C(255, 255, 255));
            } else {
                fillCircle(cx + sd * ex, ey + 2.2f * s, 1.3f * s, C(255, 255, 255));
            }
        }
    }
    // brows
    if (expr == 0) {
        drawLine(cx - 16.f * s, cy - 15.5f * s, cx - 5.f * s, cy - 17.5f * s, 2.2f * s, ink);
        drawLine(cx + 16.f * s, cy - 15.5f * s, cx + 5.f * s, cy - 17.5f * s, 2.2f * s, ink);
    } else if (expr == 1) { // smug: one brow high
        drawLine(cx - 16.f * s, cy - 14.5f * s, cx - 5.f * s, cy - 16.5f * s, 2.2f * s, ink);
        drawLine(cx + 16.f * s, cy - 18.0f * s, cx + 5.f * s, cy - 18.5f * s, 2.2f * s, ink);
    } else if (expr == 2) {
        drawLine(cx - 16.f * s, cy - 18.f * s, cx - 5.f * s, cy - 19.f * s, 2.2f * s, ink);
        drawLine(cx + 16.f * s, cy - 18.f * s, cx + 5.f * s, cy - 19.f * s, 2.2f * s, ink);
    } else {
        drawLine(cx - 16.f * s, cy - 14.f * s, cx - 5.f * s, cy - 18.f * s, 2.2f * s, ink);
        drawLine(cx + 16.f * s, cy - 14.f * s, cx + 5.f * s, cy - 18.f * s, 2.2f * s, ink);
    }
    // nose
    {
        float p[6] = {cx - 2.6f * s, cy + 1.5f * s, cx + 2.6f * s, cy + 1.5f * s, cx, cy + 5.6f * s};
        fillTriangle(p[0], p[1], p[2], p[3], p[4], p[5], ink);
    }
}

void drawPapyrus(float cx, float footY, float s, float t, int expr, int pose) {
    float ow = std::max(1.6f, 2.4f * s);
    auto X = [&](float lx) { return cx + lx * s; };
    auto Y = [&](float ly) { return footY + ly * s; };
    float bob = sinf(t * 2.1f) * 1.4f * s;
    uint32_t bone = C(247, 245, 239);
    uint32_t boneShade = C(208, 204, 214);
    uint32_t blue = C(46, 107, 214);
    uint32_t blueHi = C(92, 146, 240);
    drawShadow(cx, footY + 2.f * s, 44.f * s, 9.f * s, 0.30f);
    // legs
    for (int sd = -1; sd <= 1; sd += 2) {
        float lx = sd * 11.f * s;
        oRoundRect(X(lx - 4.5f), Y(-40), 9.f * s, 26.f * s, 4.f * s, bone, ow);
        fillCircle(X(lx), Y(-22), 6.2f * s, OUTL());
        fillCircle(X(lx), Y(-22), 4.2f * s, bone);
        oRoundRect(X(lx - 4.5f), Y(-24), 9.f * s, 14.f * s, 4.f * s, bone, ow);
        // boot
        oRoundRect(X(lx - 9.f), Y(-14), 18.f * s, 14.f * s, 5.f * s, blue, ow);
        fillRoundRect(X(lx - 9.f), Y(-14), 18.f * s, 4.5f * s, 2.f * s, blueHi);
        drawLine(X(lx - 6.f), Y(-3.5f), X(lx + 6.f), Y(-3.5f), 1.8f * s, C(28, 66, 140));
    }
    // briefs
    oRoundRect(X(-18), Y(-64), 36.f * s, 27.f * s, 8.f * s, blue, ow);
    fillRoundRect(X(-15), Y(-61), 30.f * s, 5.f * s, 2.f * s, blueHi);
    drawLine(X(-13), Y(-44), X(13), Y(-44), 1.6f * s, C(160, 190, 250, 130));
    // torso
    float torso[8] = {X(-27), Y(-132), X(27), Y(-132), X(17), Y(-62), X(-17), Y(-62)};
    oPoly(torso, 4, bone, ow);
    {
        float shade[8] = {X(10), Y(-128), X(26), Y(-129), X(16.5f), Y(-62), X(8), Y(-62)};
        fillPoly(shade, 4, C(190, 186, 200, 80));
        // gold trim
        drawLine(X(-24.5f), Y(-126), X(24.5f), Y(-126), 3.0f * s, C(238, 196, 84));
        drawLine(X(-16), Y(-65), X(16), Y(-65), 2.6f * s, C(238, 196, 84));
        // chest emblem (little star-bone)
        fillCircle(X(0), Y(-102) + bob, 6.6f * s, OUTL());
        fillCircle(X(0), Y(-102) + bob, 4.8f * s, C(238, 196, 84));
        fillCircle(X(-1.3f), Y(-103.5f) + bob, 1.5f * s, C(255, 240, 190));
    }
    // neck
    oRoundRect(X(-6.5f), Y(-146), 13.f * s, 18.f * s, 5.f * s, bone, ow);
    // arms
    auto arm = [&](int sd, float exl, float eyl, float hxl, float hyl, bool glove) {
        float sx = X(sd * 25), sy = Y(-124) + bob;
        float ex = X(sd * exl), ey = Y(eyl) + bob;
        float hx = X(sd * hxl), hy = Y(hyl) + bob;
        oThickLine(sx, sy, ex, ey, 9.5f * s, bone, ow);
        oThickLine(ex, ey, hx, hy, 8.5f * s, bone, ow);
        if (glove) {
            oEllipse(hx, hy, 7.6f * s, 7.6f * s, blue, ow);
            fillEllipse(hx - 1.8f * s, hy - 2.2f * s, 2.6f * s, 2.2f * s, blueHi);
        } else {
            fillCircle(hx, hy, 4.6f * s, bone);
        }
    };
    if (pose == 0) {
        arm(-1, 42, -102, 22, -80, true);
        arm(1, 42, -102, 22, -80, true);
    } else if (pose == 1) {
        arm(-1, 42, -102, 22, -80, true);
        arm(1, 46, -134, 50, -164, true);
    } else {
        arm(-1, 46, -114, 56, -136, true);
        arm(1, 46, -114, 56, -136, true);
    }
    // shoulder pads
    for (int sd = -1; sd <= 1; sd += 2) {
        float px = X(sd * 27), py = Y(-128) + bob;
        oEllipse(px, py, 10.5f * s, 9.5f * s, bone, ow);
        ringEllipse(px, py, 6.0f * s, 5.2f * s, 2.4f * s, C(238, 196, 84));
    }
    // scarf tails
    float sw = sinf(t * 2.4f) * 6.f * s;
    {
        float bx = X(-18), by = Y(-140) + bob;
        oThickLine(bx, by, X(-44) + sw * 0.5f, Y(-128) + sw * 0.3f, 10.f * s, C(226, 58, 58), ow);
        oThickLine(X(-44) + sw * 0.5f, Y(-128) + sw * 0.3f, X(-62) + sw, Y(-122) - sw * 0.2f, 8.f * s, C(226, 58, 58), ow);
        oThickLine(bx + 2.f * s, by + 7.f * s, X(-34) + sw * 0.4f, Y(-116) + sw * 0.2f, 8.f * s, C(196, 44, 48), ow);
    }
    // scarf wrap
    oRoundRect(X(-24), Y(-149) + bob, 48.f * s, 14.f * s, 7.f * s, C(230, 62, 62), ow);
    fillRoundRect(X(-20), Y(-147) + bob, 40.f * s, 4.f * s, 2.f * s, C(250, 110, 100, 180));
    drawLine(X(-10), Y(-140) + bob, X(-4), Y(-137) + bob, 2.4f * s, C(170, 34, 40));
    // head
    drawPapyrusHead(X(0), Y(-160) + bob, s, t, expr, 0.f);
}

// ============================================================ SANS
void drawSansHead(float cx, float cy, float s, float t, int expr, float sweat) {
    float ow = std::max(1.5f, 2.3f * s);
    uint32_t bone = C(247, 245, 239);
    uint32_t ink = C(20, 16, 26);
    // union outline: skull + jaw
    fillRoundRect(cx - 17.5f * s - ow, cy + 5.f * s - ow, 35.f * s + 2 * ow, 17.f * s + 2 * ow, 7.f * s + ow, OUTL());
    fillEllipse(cx, cy, 23.5f * s + ow, 21.f * s + ow, OUTL());
    fillRoundRect(cx - 17.5f * s, cy + 5.f * s, 35.f * s, 17.f * s, 7.f * s, bone);
    fillEllipse(cx, cy, 23.5f * s, 21.f * s, bone);
    fillEllipse(cx + 5.f * s, cy + 8.f * s, 15.f * s, 10.f * s, C(204, 200, 210, 70));
    // eye sockets
    float ex = 8.6f * s, ey = cy - 2.4f * s;
    float blink = (fmodf(t + 2.1f, 5.1f) < 0.11f) ? 0.12f : 1.f;
    bool rightClosed = (expr == 2);
    for (int sd = -1; sd <= 1; sd += 2) {
        if (sd == 1 && rightClosed) continue;
        fillEllipse(cx + sd * ex, ey, 5.8f * s, 6.8f * s * (expr == 2 ? blink : blink), ink);
    }
    if (expr == 2) {
        ringArc(cx + ex, ey + 1.f * s, 4.0f * s, 3.2f * s, 2.0f * s, PI + 0.25f, 2 * PI - 0.25f, ink);
    }
    if (expr == 0 || expr == 2 || expr == 3) {
        // white pupils
        float pr = (expr == 3 ? 1.5f : 2.2f) * s * blink;
        fillCircle(cx - ex + 0.6f * s, ey + (expr == 3 ? 1.5f : 0.3f) * s, pr, C(255, 255, 255));
        if (!rightClosed) fillCircle(cx + ex + 0.6f * s, ey + (expr == 3 ? 1.5f : 0.3f) * s, pr, C(255, 255, 255));
    }
    if (expr == 1) {
        // glowing left eye (on our right)
        float gx = cx + ex, gy = ey + 0.2f * s;
        float fl = sinf(t * 21.f) * 0.5f + 0.5f;
        glowCircle(gx, gy, 16.f * s, C(70, 200, 255, 110), 1.f);
        fillEllipse(gx, gy, 3.2f * s, 4.2f * s + fl * 1.2f * s, C(90, 214, 255));
        fillEllipse(gx, gy, 1.5f * s, 2.1f * s + fl * 0.5f * s, C(235, 252, 255));
        // small pupil on other eye
        fillCircle(cx - ex + 0.6f * s, ey + 0.3f * s, 1.5f * s * blink, C(255, 255, 255));
    }
    // nose
    {
        float p[6] = {cx - 2.9f * s, cy + 3.2f * s, cx + 2.9f * s, cy + 3.2f * s, cx, cy + 7.4f * s};
        fillTriangle(p[0], p[1], p[2], p[3], p[4], p[5], ink);
    }
    // grin
    ringArc(cx, cy + 3.8f * s, 13.2f * s, 9.2f * s, 2.3f * s, 0.12f, PI - 0.12f, ink);
    for (int i = -2; i <= 2; i++) {
        float dx = i * 4.1f * s;
        float u = dx / (13.2f * s);
        float yy = cy + 3.8f * s + 9.2f * s * sqrtf(std::max(0.f, 1.f - u * u));
        drawLine(cx + dx, yy - 0.6f * s, cx + dx, yy + 1.8f * s, 1.35f * s, ink);
    }
    // sweat drop
    if (sweat > 0.f) {
        float sx = cx + 18.5f * s, sy = cy - 14.f * s + sweat * 7.f * s;
        fillCircle(sx, sy, 3.2f * s, OUTL());
        fillTriangle(sx - 2.6f * s, sy - 1.4f * s, sx + 2.6f * s, sy - 1.4f * s, sx, sy - 7.4f * s, OUTL());
        fillCircle(sx, sy, 2.1f * s, C(150, 216, 255));
        fillTriangle(sx - 1.5f * s, sy - 1.f * s, sx + 1.5f * s, sy - 1.f * s, sx, sy - 5.2f * s, C(150, 216, 255));
    }
}

void drawSans(float cx, float footY, float s, float t, int expr, int pose, float glow) {
    float ow = std::max(1.6f, 2.4f * s);
    auto X = [&](float lx) { return cx + lx * s + pose * 0.f; };
    auto Y = [&](float ly) { return footY + ly * s; };
    float bob = sinf(t * 1.9f) * 1.1f * s;
    uint32_t bone = C(247, 245, 239);
    uint32_t blue = C(58, 121, 208);
    uint32_t blueDk = C(40, 92, 172);
    drawShadow(cx, footY + 2.f * s, 31.f * s, 6.5f * s, 0.32f);
    // slippers
    for (int sd = -1; sd <= 1; sd += 2) {
        oEllipse(X(sd * 11.5f), Y(-4.5f), 11.2f * s, 5.4f * s, C(238, 158, 180), ow);
        fillEllipse(X(sd * 11.5f) - 2.f * s, Y(-6.f), 5.5f * s, 2.0f * s, C(255, 200, 214, 180));
        drawLine(X(sd * 11.5f - 8), Y(-1.6f), X(sd * 11.5f + 8), Y(-1.6f), 1.8f * s, C(196, 110, 140));
    }
    // leg bones
    for (int sd = -1; sd <= 1; sd += 2) oRoundRect(X(sd * 10.f - 3.f), Y(-24), 6.f * s, 14.f * s, 2.5f * s, bone, ow);
    // shorts
    oRoundRect(X(-18), Y(-27), 36.f * s, 21.f * s, 6.f * s, C(36, 36, 50), ow);
    fillRect(X(-17), Y(-25.5f), 3.4f * s, 18.f * s, C(240, 240, 246, 200));
    fillRect(X(13.6f), Y(-25.5f), 3.4f * s, 18.f * s, C(240, 240, 246, 200));
    // torso hoodie
    oRoundRect(X(-22), Y(-73), 44.f * s, 51.f * s, 12.f * s, blue, ow);
    // shading on right
    fillRoundRect(X(9), Y(-68), 11.f * s, 41.f * s, 6.f * s, C(28, 70, 150, 90));
    // white shirt stripe
    fillRoundRect(X(-8.5f), Y(-73), 17.f * s, 45.f * s, 4.f * s, C(243, 240, 233));
    drawLine(X(-8.8f), Y(-60), X(-8.8f), Y(-28), 1.8f * s, blueDk);
    drawLine(X(8.8f), Y(-60), X(8.8f), Y(-28), 1.8f * s, blueDk);
    // hood collar
    for (int sd = -1; sd <= 1; sd += 2) {
        oRoundRect(X(sd * 19.f - 6.5f), Y(-79), 13.f * s, 14.f * s, 5.f * s, blueDk, ow);
    }
    // arms
    auto armPocket = [&](int sd) {
        float sx = X(sd * 21), sy = Y(-64) + bob;
        float ex = X(sd * 27), ey = Y(-49) + bob;
        float hx = X(sd * 19), hy = Y(-34) + bob;
        oThickLine(sx, sy, ex, ey, 10.f * s, blue, ow);
        oThickLine(ex, ey, hx, hy, 9.f * s, blue, ow);
        drawLine(hx - 3.f * s, hy, hx + 3.f * s, hy + 2.f * s, 2.0f * s, blueDk);
    };
    auto boneHand = [&](float hx, float hy) {
        oEllipse(hx, hy, 6.2f * s, 6.2f * s, bone, ow);
        drawLine(hx + 2.f * s, hy - 5.f * s, hx + 6.5f * s, hy - 8.f * s, 3.6f * s, OUTL());
        drawLine(hx + 2.f * s, hy - 5.f * s, hx + 6.5f * s, hy - 8.f * s, 1.8f * s, bone);
    };
    if (pose == 0) {
        armPocket(-1);
        armPocket(1);
    } else if (pose == 1) {
        armPocket(-1);
        float sx = X(21), sy = Y(-64) + bob, ex = X(34), ey = Y(-53) + bob, hx = X(39), hy = Y(-63) + bob;
        oThickLine(sx, sy, ex, ey, 10.f * s, blue, ow);
        oThickLine(ex, ey, hx, hy, 9.f * s, blue, ow);
        boneHand(hx, hy);
    } else {
        armPocket(-1);
        float sx = X(21), sy = Y(-62) + bob, ex = X(35), ey = Y(-56) + bob, hx = X(46), hy = Y(-60) + bob;
        oThickLine(sx, sy, ex, ey, 10.f * s, blue, ow);
        oThickLine(ex, ey, hx, hy, 9.f * s, blue, ow);
        boneHand(hx, hy);
    }
    // zipper pull
    fillRect(X(-1.2f), Y(-60), 2.4f * s, 4.5f * s, C(226, 226, 236));
    // head
    drawSansHead(X(0), Y(-88) + bob, s, t, expr, expr == 3 ? 0.5f + 0.5f * sinf(t * 2.f) : 0.f);
    if ((expr == 1) && glow > 0.f) {
        float gx = X(8.6f), gy = Y(-90.4f) + bob;
        glowCircle(gx, gy, 30.f * s * glow, C(70, 200, 255, 70), 0.8f);
    }
}

// ============================================================ FRISK
void drawFriskHead(float cx, float cy, float s, float t, int expr, float dir) {
    float ow = std::max(1.4f, 2.0f * s);
    float d = dir >= 0 ? 1.f : -1.f;
    uint32_t hair = C(84, 54, 34);
    uint32_t skin = C(247, 208, 158);
    // back hair
    oEllipse(cx - 3.2f * d * s, cy - 4.2f * s, 14.3f * s, 12.4f * s, hair, ow);
    // face
    oEllipse(cx + 1.6f * d * s, cy + 1.6f * s, 10.8f * s, 11.2f * s, skin, ow);
    // blush
    fillEllipse(cx + 5.8f * d * s, cy + 5.2f * s, 3.0f * s, 1.8f * s, C(236, 140, 140, 100));
    // fringe
    oEllipse(cx + 4.2f * d * s, cy - 7.6f * s, 10.2f * s, 5.4f * s, hair, ow);
    // sideburn
    oEllipse(cx - 8.4f * d * s, cy - 1.0f * s, 3.6f * s, 7.4f * s, hair, ow);
    // hair shine
    drawLine(cx - 6.f * d * s, cy - 11.5f * s, cx + 2.f * d * s, cy - 13.f * s, 1.9f * s, C(126, 86, 58));
    uint32_t ink = C(30, 22, 28);
    float ex = cx + 7.0f * d * s, ey = cy + 0.8f * s;
    if (expr == 0) { // closed calm
        drawLine(ex - 2.4f * s * d, ey, ex + 2.2f * s * d, ey, 1.8f * s, ink);
    } else if (expr == 3) {
        drawLine(ex - 2.2f * d * s, ey - 2.2f * s, ex, ey, 1.8f * s, ink);
        drawLine(ex, ey, ex - 2.2f * d * s, ey + 2.2f * s, 1.8f * s, ink);
    } else {
        float r = expr == 2 ? 2.9f : 2.2f;
        fillEllipse(ex, ey, r * s, (r + 0.5f) * s, ink);
        fillCircle(ex - 0.6f * s, ey - 0.9f * s, 0.8f * s, C(255, 255, 255, 220));
    }
    if (expr == 2) fillEllipse(cx + 5.6f * d * s, cy + 6.6f * s, 1.7f * s, 2.1f * s, ink);
    else if (expr == 1) ringArc(cx + 5.6f * d * s, cy + 5.2f * s, 2.6f * s, 2.2f * s, 1.5f * s, 0.3f, PI - 0.3f, ink);
    else drawLine(cx + 4.2f * d * s, cy + 6.6f * s, cx + 7.4f * d * s, cy + 6.4f * s, 1.6f * s, ink);
}

void drawFrisk(float cx, float footY, float s, float t, float phase, float dir, int expr, float moving) {
    float ow = std::max(1.4f, 2.1f * s);
    float d = dir >= 0 ? 1.f : -1.f;
    auto X = [&](float lx) { return cx + lx * s; };
    auto Y = [&](float ly) { return footY + ly * s; };
    float bob = moving > 0.05f ? -fabsf(sinf(phase)) * 1.7f * s * moving : sinf(t * 2.2f) * 0.7f * s;
    float swing = sinf(phase) * 4.6f * moving;
    drawShadow(cx, footY + 1.f * s, 12.f * s, 3.2f * s, 0.30f);
    uint32_t skin = C(247, 208, 158);
    uint32_t blue = C(62, 98, 204);
    uint32_t blueDk = C(42, 70, 160);
    // legs + shoes
    for (int sd = -1; sd <= 1; sd += 2) {
        float lx = sd * 4.8f * s + d * swing * (sd > 0 ? 1.f : -1.f) * 0.55f * s;
        float lift = std::max(0.f, sinf(phase + (sd > 0 ? 0.f : PI))) * 2.2f * s * moving;
        oRoundRect(X(lx - 3.6f), Y(-19) - lift + bob * 0.4f, 7.2f * s, 16.f * s, 3.f * s, C(44, 68, 158), ow);
        // shoe
        oRoundRect(X(lx - 4.6f) + (sd > 0 ? d * 1.6f * s : -d * 0.6f * s), Y(-5.4f) - lift + bob * 0.2f, 9.6f * s, 5.6f * s, 2.6f * s, C(92, 58, 38), ow);
    }
    // shorts
    oRoundRect(X(-10.2f), Y(-31) + bob, 20.4f * s, 15.f * s, 4.2f * s, blue, ow);
    // torso
    oRoundRect(X(-11.5f), Y(-46) + bob, 23.f * s, 19.f * s, 6.f * s, blue, ow);
    fillRoundRect(X(-9.6f), Y(-42.6f) + bob, 19.2f * s, 3.4f * s, 1.2f * s, C(216, 84, 164));
    fillRoundRect(X(-9.6f), Y(-36.6f) + bob, 19.2f * s, 3.4f * s, 1.2f * s, C(216, 84, 164));
    // far arm
    {
        float sx = X(-10.4f), sy = Y(-42) + bob;
        float hx = X(-11.8f) - d * swing * 0.55f * s, hy = Y(-29) + bob;
        oThickLine(sx, sy, hx, hy, 4.2f * s, C(240, 198, 150), std::max(1.2f, ow * 0.85f));
        fillCircle(hx, hy, 3.1f * s, skin);
    }
    // near arm
    {
        float sx = X(10.4f), sy = Y(-42) + bob;
        float hx = X(12.2f) + d * swing * 0.65f * s, hy = Y(-29) + bob;
        oThickLine(sx, sy, hx, hy, 4.2f * s, C(240, 198, 150), std::max(1.2f, ow * 0.85f));
        fillCircle(hx, hy, 3.1f * s, skin);
    }
    // head
    drawFriskHead(X(0.5f * d), Y(-57) + bob, s, t, expr, d);
}

// ============================================================ the Real Knife
// Red-bladed knife.  angle = rotation in radians (0 = blade points up), origin at the guard.
void drawKnife(float cx, float cy, float s, float angle, float alpha) {
    if (alpha <= 0.01f) return;
    float ca = cosf(angle), sa = sinf(angle);
    auto T = [&](float lx, float ly, float& ox, float& oy) { ox = cx + (lx * ca - ly * sa) * s; oy = cy + (lx * sa + ly * ca) * s; };
    auto set = [&](float* arr, int i, float lx, float ly) { T(lx, ly, arr[i * 2], arr[i * 2 + 1]); };
    uint32_t outl = fadeC(C(18, 10, 22), alpha);
    uint32_t steelDk = fadeC(C(108, 20, 30), alpha);
    uint32_t steel = fadeC(C(198, 38, 48), alpha);
    uint32_t edge = fadeC(C(255, 124, 108), alpha);
    uint32_t shine = fadeC(C(255, 236, 226), alpha);
    uint32_t handle = fadeC(C(42, 28, 46), alpha);
    uint32_t handleHi = fadeC(C(88, 64, 96), alpha);
    uint32_t guardC = fadeC(C(206, 172, 100), alpha);

    // blade
    float bp[10];
    set(bp, 0, -3.4f, -4.f); set(bp, 1, -4.4f, -32.f); set(bp, 2, -1.2f, -54.f); set(bp, 3, 4.4f, -51.f); set(bp, 4, 4.0f, -4.f);
    oPoly(bp, 5, steel, 2.0f, outl);
    // dark spine half
    float dp[8];
    set(dp, 0, -3.0f, -6.f); set(dp, 1, -3.7f, -31.f); set(dp, 2, -1.1f, -50.f); set(dp, 3, 0.4f, -50.f);
    fillPoly(dp, 4, steelDk);
    // cutting edge highlight (right side)
    {
        float x1, y1, x2, y2, x3, y3;
        T(3.4f, -8.f, x1, y1); T(3.7f, -46.f, x2, y2); T(1.0f, -50.f, x3, y3);
        drawLine(x1, y1, x2, y2, 1.5f * s, edge);
        drawLine(x2, y2, x3, y3, 1.2f * s, edge);
    }
    // glint on the flat
    {
        float x1, y1, x2, y2;
        T(-1.4f, -26.f, x1, y1); T(1.2f, -40.f, x2, y2);
        drawLine(x1, y1, x2, y2, 1.4f * s, shine);
    }
    // guard
    float gp[8];
    set(gp, 0, -8.4f, -5.2f); set(gp, 1, 8.4f, -5.2f); set(gp, 2, 7.4f, -0.6f); set(gp, 3, -7.4f, -0.6f);
    oPoly(gp, 4, guardC, 1.8f, outl);
    // handle
    float hp[8];
    set(hp, 0, -3.2f, 0.f); set(hp, 1, 3.2f, 0.f); set(hp, 2, 2.7f, 17.f); set(hp, 3, -2.7f, 17.f);
    oPoly(hp, 4, handle, 1.8f, outl);
    {
        float x1, y1, x2, y2;
        T(-1.2f, 2.5f, x1, y1); T(-1.0f, 14.5f, x2, y2);
        drawLine(x1, y1, x2, y2, 1.4f * s, handleHi);
    }
    // pommel
    {
        float px, py;
        T(0.f, 19.5f, px, py);
        oEllipse(px, py, 3.0f * s, 3.0f * s, handle, 1.6f * s, outl);
        fillCircle(px - 0.8f * s, py - 0.8f * s, 1.0f * s, handleHi);
    }
}

// four-point sparkle used for the buried knife and pickup moments
void drawKnifeGlint(float cx, float cy, float t, float size, float alpha) {
    if (alpha <= 0.01f) return;
    float pu = 0.55f + 0.45f * sinf(t * 3.4f);
    float L = size * (0.75f + 0.35f * pu);
    glowCircle(cx, cy, L * 2.6f, fadeC(C(255, 90, 84), 0.30f * alpha), 1.f);
    uint32_t c = fadeC(C(255, 244, 236), alpha * (0.65f + 0.35f * pu));
    drawLine(cx - L, cy, cx + L, cy, 1.6f, c);
    drawLine(cx, cy - L, cx, cy + L, 1.6f, c);
    drawLine(cx - L * 0.42f, cy - L * 0.42f, cx + L * 0.42f, cy + L * 0.42f, 1.2f, fadeC(C(255, 150, 140), alpha * pu * 0.8f));
    drawLine(cx - L * 0.42f, cy + L * 0.42f, cx + L * 0.42f, cy - L * 0.42f, 1.2f, fadeC(C(255, 150, 140), alpha * pu * 0.8f));
    fillCircle(cx, cy, 1.8f, fadeC(C(255, 255, 255), alpha));
}

// ============================================================ portraits
void drawPortrait(int id, float cx, float cy, float s, float t, int expr) {
    switch (id) {
        case 1: drawFloweyHead(cx, cy, 1.25f * s, t, expr); break;
        case 2: drawTorielHead(cx, cy + 8.f * s, 0.80f * s, t, expr); break;
        case 3: drawPapyrusHead(cx, cy, 0.95f * s, t, expr, 0.f); break;
        case 4: drawSansHead(cx, cy, 1.08f * s, t, expr, 0.f); break;
        case 5: drawFriskHead(cx, cy + 4.f * s, 1.35f * s, t, expr, 1.f); break;
        default: break;
    }
}

// ============================================================ bullets
void drawBoneV(float cx, float top, float h, float w, uint32_t body, uint32_t outline) {
    if (h <= 0.5f) return;
    float kr = w * 0.30f;
    float kcx = w * 0.21f;
    float sw = w * 0.40f;
    float ol = std::min(2.4f, w * 0.11f + 1.0f);
    // outline pass
    for (int pass = 0; pass < 2; pass++) {
        float grow = pass == 0 ? ol : 0.f;
        uint32_t col = pass == 0 ? outline : body;
        for (int sx = -1; sx <= 1; sx += 2) {
            fillCircle(cx + sx * kcx, top + kr, kr + grow, col);
            fillCircle(cx + sx * kcx, top + h - kr, kr + grow, col);
        }
        fillRoundRect(cx - sw * 0.5f - grow, top + kr * 0.7f - grow, sw + 2 * grow, h - kr * 1.4f + 2 * grow, 1.5f, col);
    }
    // subtle shading
    fillRoundRect(cx - sw * 0.5f, top + kr, sw * 0.32f, std::max(0.f, h - 2 * kr), 1.f, C(0, 0, 0, 22));
}
void drawBoneH(float left, float cy, float w, float h, uint32_t body, uint32_t outline) {
    if (w <= 0.5f) return;
    float kr = h * 0.30f;
    float kcy = h * 0.21f;
    float sh = h * 0.40f;
    float ol = std::min(2.4f, h * 0.11f + 1.0f);
    for (int pass = 0; pass < 2; pass++) {
        float grow = pass == 0 ? ol : 0.f;
        uint32_t col = pass == 0 ? outline : body;
        for (int sy = -1; sy <= 1; sy += 2) {
            fillCircle(left + kr, cy + sy * kcy, kr + grow, col);
            fillCircle(left + w - kr, cy + sy * kcy, kr + grow, col);
        }
        fillRoundRect(left + kr * 0.7f - grow, cy - sh * 0.5f - grow, w - kr * 1.4f + 2 * grow, sh + 2 * grow, 1.5f, col);
    }
    fillRoundRect(left + kr, cy - sh * 0.5f, std::max(0.f, w - 2 * kr), sh * 0.3f, 1.f, C(0, 0, 0, 22));
}

static void drawBlasterImpl(float cx, float cy, float angle, float s, float charge, float fire, float t, float beamHalfW, bool drawBeamPart, bool drawHeadPart) {
    float ca = cosf(angle), sa = sinf(angle);
    auto TX = [&](float lx, float ly) { return cx + (lx * ca - ly * sa) * s; };
    auto TY = [&](float lx, float ly) { return cy + (lx * sa + ly * ca) * s; };
    auto tri = [&](float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c) {
        fillTriangle(TX(x1, y1), TY(x1, y1), TX(x2, y2), TY(x2, y2), TX(x3, y3), TY(x3, y3), c);
    };
    uint32_t bone = C(243, 241, 234);
    uint32_t boneShade = C(190, 188, 204);
    // beam
    if (drawBeamPart && fire > 0.f) {
        float flick = 0.86f + 0.14f * sinf(t * 70.f);
        float mx = TX(30, 0), my = TY(30, 0);
        float len = 1000.f;
        float ex = mx + ca * len, ey = my + sa * len;
        float bw = beamHalfW * std::min(1.f, fire * 6.f) * flick;
        glowCircle(mx, my, 70.f, C(120, 200, 255, 90), 1.f);
        drawLine(mx, my, ex, ey, bw * 5.0f, C(70, 150, 255, 70));
        drawLine(mx, my, ex, ey, bw * 3.0f, C(90, 190, 255, 150));
        drawLine(mx, my, ex, ey, bw * 1.9f, C(210, 240, 255, 230));
        drawLine(mx, my, ex, ey, bw * 1.05f, C(255, 255, 255));
    }
    if (!drawHeadPart) return;
    // horns (behind head)
    {
        float h1[6] = {-14, -12, -36, -32, -18, -4};
        float h2[6] = {-14, 12, -36, 32, -18, 4};
        for (int pass = 0; pass < 2; pass++) {
            float grow = pass == 0 ? 3.0f : 0.f;
            uint32_t col = pass == 0 ? OUTL() : C(232, 228, 224);
            if (pass == 0) {
                drawLine(TX(h1[0], h1[1]), TY(h1[0], h1[1]), TX(h1[2], h1[3]), TY(h1[2], h1[3]), 9.f * s, col);
                drawLine(TX(h1[2], h1[3]), TY(h1[2], h1[3]), TX(h1[4], h1[5]), TY(h1[4], h1[5]), 8.f * s, col);
                drawLine(TX(h2[0], h2[1]), TY(h2[0], h2[1]), TX(h2[2], h2[3]), TY(h2[2], h2[3]), 9.f * s, col);
                drawLine(TX(h2[2], h2[3]), TY(h2[2], h2[3]), TX(h2[4], h2[5]), TY(h2[4], h2[5]), 8.f * s, col);
            } else {
                drawLine(TX(h1[0], h1[1]), TY(h1[0], h1[1]), TX(h1[2], h1[3]), TY(h1[2], h1[3]), 5.f * s, col);
                drawLine(TX(h1[2], h1[3]), TY(h1[2], h1[3]), TX(h1[4], h1[5]), TY(h1[4], h1[5]), 4.2f * s, col);
                drawLine(TX(h2[0], h2[1]), TY(h2[0], h2[1]), TX(h2[2], h2[3]), TY(h2[2], h2[3]), 5.f * s, col);
                drawLine(TX(h2[2], h2[3]), TY(h2[2], h2[3]), TX(h2[4], h2[5]), TY(h2[4], h2[5]), 4.2f * s, col);
            }
        }
    }
    // skull silhouette
    float sk[26] = {-26, -7, -22, -17, -8, -20, 8, -16, 24, -11, 38, -7, 42, 0, 38, 7, 24, 11, 8, 16, -8, 20, -22, 17, -26, 7};
    int n = 13;
    // outline via thick lines between consecutive transformed points
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        drawLine(TX(sk[i * 2], sk[i * 2 + 1]), TY(sk[i * 2], sk[i * 2 + 1]), TX(sk[j * 2], sk[j * 2 + 1]), TY(sk[j * 2], sk[j * 2 + 1]), 5.2f * s + 2.0f, OUTL());
    }
    float p[26];
    for (int i = 0; i < n; i++) { p[i * 2] = TX(sk[i * 2], sk[i * 2 + 1]); p[i * 2 + 1] = TY(sk[i * 2], sk[i * 2 + 1]); }
    fillPoly(p, n, bone);
    // lower shading
    float sh[8] = {-14, 8, 20, 7, 36, 3, 30, 10};
    {
        float q[8] = {TX(sh[0], sh[1]), TY(sh[0], sh[1]), TX(sh[2], sh[3]), TY(sh[2], sh[3]), TX(sh[4], sh[5]), TY(sh[4], sh[5]), TX(sh[6], sh[7]), TY(sh[6], sh[7])};
        fillPoly(q, 4, C(180, 178, 200, 120));
    }
    // eye sockets
    float e1x = TX(2, -9), e1y = TY(2, -9), e2x = TX(2, 9), e2y = TY(2, 9);
    fillEllipse(e1x, e1y, 7.2f * s, 6.2f * s, OUTL());
    fillEllipse(e2x, e2y, 7.2f * s, 6.2f * s, OUTL());
    // nose
    tri(20, 0, 27, -2.4f, 27, 2.4f, OUTL());
    // teeth marks
    for (int i = 0; i < 3; i++) {
        float lx = 27.f + i * 4.2f;
        drawLine(TX(lx, 4.2f), TY(lx, 4.2f), TX(lx + 1.f, 9.f), TY(lx + 1.f, 9.f), 1.7f * s, OUTL());
    }
    // glowing eyes
    float gl = clampf(charge, 0.f, 1.f);
    if (gl > 0.02f || fire > 0.f) {
        uint32_t ec = fire > 0.f ? C(255, 255, 255) : mixC(C(80, 180, 255), C(180, 245, 255), gl);
        glowCircle(e1x, e1y, 15.f * s, fadeC(C(70, 200, 255), 0.5f * std::max(gl, fire)), 1.f);
        glowCircle(e2x, e2y, 15.f * s, fadeC(C(70, 200, 255), 0.5f * std::max(gl, fire)), 1.f);
        fillEllipse(e1x, e1y, 3.6f * s * (0.5f + 0.5f * std::max(gl, fire)), 3.0f * s, ec);
        fillEllipse(e2x, e2y, 3.6f * s * (0.5f + 0.5f * std::max(gl, fire)), 3.0f * s, ec);
    }
    // charge ring
    if (charge > 0.f && charge < 1.f) {
        float rr = 40.f * s;
        ringArc(cx, cy, rr, rr, 3.2f, -PI * 0.5f, -PI * 0.5f + 2 * PI * charge, C(110, 220, 255, 220));
        ringEllipse(cx, cy, rr, rr, 1.6f, C(110, 220, 255, 60));
    }
    if (fire > 0.f) glowCircle(TX(30, 0), TY(30, 0), 46.f * s, C(160, 230, 255, 130), 1.f);
}

void drawBlasterBeam(float cx, float cy, float angle, float s, float charge, float fire, float t, float beamHalfW) {
    drawBlasterImpl(cx, cy, angle, s, charge, fire, t, beamHalfW, true, false);
}
void drawBlasterHead(float cx, float cy, float angle, float s, float charge, float fire, float t, float beamHalfW) {
    drawBlasterImpl(cx, cy, angle, s, charge, fire, t, beamHalfW, false, true);
}
void drawBlaster(float cx, float cy, float angle, float s, float charge, float fire, float t, float beamHalfW) {
    drawBlasterImpl(cx, cy, angle, s, charge, fire, t, beamHalfW, true, true);
}

// fireball
void drawFireball(float cx, float cy, float r, float t, float seed, bool hot) {
    // outer glow
    glowCircle(cx, cy, r * 2.6f, hot ? C(90, 170, 255, 70) : C(255, 140, 40, 80), 1.f);
    // flame tongues
    for (int i = 0; i < 6; i++) {
        float a = i * (PI / 3.f) + t * 2.4f + seed;
        float wob = 1.f + 0.18f * sinf(t * 13.f + i * 1.7f + seed);
        float rr = r * (0.78f + 0.16f * wob);
        float px = cx + cosf(a) * r * 0.62f, py = cy + sinf(a) * r * 0.62f;
        fillCircle(px, py, rr * 0.72f, hot ? C(90, 165, 255, 235) : C(255, 110, 34, 240));
    }
    fillCircle(cx, cy, r * 0.86f, hot ? C(140, 200, 255) : C(255, 168, 56));
    fillCircle(cx, cy, r * 0.60f, hot ? C(190, 228, 255) : C(255, 224, 120));
    fillCircle(cx, cy, r * 0.32f, C(255, 252, 236));
}

// ============================================================ environments
void drawLightShaft(float xTop, float wTop, float xBottom, float wBottom, float yBottom, uint32_t col, float alpha) {
    float pts[8] = {xTop - wTop * 0.5f, -10, xTop + wTop * 0.5f, -10, xBottom + wBottom * 0.5f, yBottom, xBottom - wBottom * 0.5f, yBottom};
    fillPoly(pts, 4, fadeC(col, alpha));
    float pts2[8] = {xTop - wTop * 0.25f, -10, xTop + wTop * 0.25f, -10, xBottom + wBottom * 0.25f, yBottom, xBottom - wBottom * 0.25f, yBottom};
    fillPoly(pts2, 4, fadeC(col, alpha * 0.8f));
}

void drawDustMotes(float t, int count, uint32_t col, float alpha) {
    for (int i = 0; i < count; i++) {
        float bx = hash01(i * 7 + 11) * SW;
        float by = hash01(i * 13 + 5) * SH;
        float sp = 6.f + hash01(i * 17 + 3) * 14.f;
        float x = bx + sinf(t * 0.5f + i * 1.3f) * 22.f;
        float y = fmodf(by - t * sp + 1000.f, SH);
        float tw = 0.4f + 0.6f * (0.5f + 0.5f * sinf(t * 1.8f + i * 2.1f));
        float r = 1.0f + hash01(i * 23 + 9) * 1.6f;
        glowCircle(x, y, r * 4.5f, fadeC(col, alpha * 0.35f * tw), 1.f);
        fillCircle(x, y, r, fadeC(mixC(col, C(255, 255, 255), 0.5f), alpha * tw));
    }
}

void drawSnowfall(float t, float density, float alpha) {
    int count = (int)(70 * density);
    for (int i = 0; i < count; i++) {
        float bx = hash01(i * 3 + 101);
        float sp = 26.f + hash01(i * 5 + 7) * 58.f;
        float size = 1.0f + hash01(i * 9 + 13) * 2.4f;
        float depth = hash01(i * 11 + 17);
        float y = fmodf(hash01(i * 7 + 19) * (SH + 20) + t * sp, SH + 20) - 10.f;
        float x = fmodf(bx * SW + sinf(t * (0.6f + depth) + i) * (14.f + 22.f * depth), SW + 20.f) - 10.f;
        uint32_t c = C(255, 255, 255, (int)(alpha * (120 + 120 * depth) * (0.6f + 0.4f * sinf(t * 2.f + i))));
        fillCircle(x, y, size, c);
    }
}

void drawLeaves(float t, int count, float alpha) {
    for (int i = 0; i < count; i++) {
        float sp = 18.f + hash01(i * 5 + 31) * 26.f;
        float y = fmodf(hash01(i * 9 + 3) * (SH + 40) + t * sp, SH + 40) - 20.f;
        float x = fmodf(hash01(i * 13 + 7) * (SW + 80) + t * (10.f + hash01(i + 50) * 22.f) + sinf(t * 1.4f + i) * 26.f, SW + 80.f) - 40.f;
        float size = 2.6f + hash01(i * 17 + 9) * 2.4f;
        float a = t * 2.f + i;
        uint32_t col = (i % 3 == 0) ? C(214, 144, 46) : (i % 3 == 1 ? C(240, 186, 66) : C(190, 110, 44));
        fillEllipse(x, y, size * (0.65f + 0.35f * fabsf(cosf(a))), size * 0.55f, fadeC(col, alpha * 0.9f));
    }
}

static void pineTree(float x, float baseY, float h, float w, uint32_t col, uint32_t snowCol, float snowAlpha) {
    fillRect(x - w * 0.06f, baseY - h * 0.16f, w * 0.12f, h * 0.2f, mixC(col, C(0, 0, 0), 0.3f));
    for (int layer = 0; layer < 4; layer++) {
        float ly0 = baseY - h * (0.12f + layer * 0.2f);
        float halfW = w * (0.5f - layer * 0.085f);
        float topY = ly0 - h * 0.34f;
        fillTriangle(x, topY, x - halfW, ly0, x + halfW, ly0, col);
        if (snowAlpha > 0.01f) {
            float sh = h * 0.085f;
            fillPolyInit({x, topY, x - halfW * 0.42f, topY + sh * 1.5f, x - halfW * 0.22f, topY + sh * 1.1f, x, topY + sh * 1.9f, x + halfW * 0.22f, topY + sh * 1.1f, x + halfW * 0.42f, topY + sh * 1.5f}, fadeC(snowCol, snowAlpha));
        }
    }
}

static void drawGoldenFlower(float x, float baseY, float size, float t, float phase) {
    float sway = sinf(t * 1.3f + phase) * 2.6f * size;
    float topX = x + sway, topY = baseY - 18.f * size;
    drawLine(x, baseY, topX, topY, 2.0f * size, C(52, 110, 56));
    fillEllipse(x - 4.5f * size, baseY - 7.f * size, 5.0f * size, 2.0f * size, C(64, 132, 62));
    fillEllipse(x + 4.0f * size, baseY - 10.f * size, 4.2f * size, 1.8f * size, C(76, 146, 68));
    // petals
    for (int i = 0; i < 6; i++) {
        float a = i * (PI / 3.f) + 0.2f;
        fillEllipse(topX + cosf(a) * 5.0f * size, topY + sinf(a) * 5.0f * size, 3.4f * size, 3.0f * size, (i % 2) ? C(244, 188, 44) : C(250, 206, 66));
    }
    fillCircle(topX, topY, 3.0f * size, C(215, 126, 24));
    fillCircle(topX - 0.7f * size, topY - 0.8f * size, 1.2f * size, C(255, 226, 130));
}

static void titleStatic() {
    // sky gradient
    for (int y = 0; y < SH; y += 2) {
        float v = y / (float)SH;
        uint32_t c;
        if (v < 0.55f) c = mixC(C(7, 6, 22), C(28, 16, 54), v / 0.55f);
        else if (v < 0.82f) c = mixC(C(28, 16, 54), C(78, 34, 82), (v - 0.55f) / 0.27f);
        else c = mixC(C(78, 34, 82), C(30, 14, 44), (v - 0.82f) / 0.18f);
        fillRect(0, (float)y, (float)SW, 2.f, c);
    }
    // moon
    {
        float mx = 512, my = 98, mr = 44;
        glowCircle(mx, my, 150.f, C(255, 236, 200, 38), 1.f);
        glowCircle(mx, my, 88.f, C(255, 236, 200, 46), 1.f);
        fillCircle(mx, my, mr, C(250, 240, 214));
        fillCircle(mx - 12, my - 8, 9, C(232, 220, 194, 150));
        fillCircle(mx + 12, my + 10, 12, C(232, 220, 194, 130));
        fillCircle(mx - 4, my + 18, 5, C(232, 220, 194, 120));
        fillCircle(mx + 18, my - 16, 4, C(232, 220, 194, 120));
    }
    // far mountains
    {
        float m1[] = {0, 360, 60, 330, 120, 342, 200, 288, 260, 312, 330, 252, 372, 262, 420, 318, 500, 300, 570, 336, 640, 318, 640, 480, 0, 480};
        fillPoly(m1, 12, C(24, 16, 48));
        float cap[] = {312, 272, 330, 252, 352, 262, 344, 270, 334, 264, 326, 274, 320, 268};
        fillPoly(cap, 7, C(74, 62, 112, 180));
        float m2[] = {0, 392, 80, 362, 150, 382, 250, 348, 330, 380, 430, 352, 520, 384, 600, 360, 640, 374, 640, 480, 0, 480};
        fillPoly(m2, 11, C(16, 11, 36));
    }
    // fog
    fillRectGrad(0, 320, SW, 110, C(90, 50, 110, 0), C(90, 50, 110, 52));
    // foreground hills with golden flowers (dots only; the glow pulses are animated)
    fillEllipse(120, 500, 300, 96, C(11, 8, 26));
    fillEllipse(520, 510, 320, 100, C(11, 8, 26));
    fillRect(0, 440, SW, 40, C(11, 8, 26));
    for (int i = 0; i < 26; i++) {
        float fx = hash01(i * 5 + 77) * SW;
        float fy = 420.f + hash01(i * 3 + 21) * 52.f;
        fillCircle(fx, fy, 2.2f, C(250, 200, 60, 220));
        if (i % 3 == 0) fillCircle(fx + 6, fy + 5, 1.6f, C(230, 160, 40, 180));
    }
}
static void titleFlowerGlow() {
    // warm glow around the flowers at the bottom of the title screen (baked into the static layer)
    for (int i = 0; i < 26; i++) {
        float fx = hash01(i * 5 + 77) * SW;
        float fy = 420.f + hash01(i * 3 + 21) * 52.f;
        glowCircle(fx, fy, 12.f, C(255, 200, 70, 30), 1.f);
    }
}
static void titleDyn(float t) {
    // twinkling stars
    for (int i = 0; i < 130; i++) {
        float x = hash01(i * 3 + 1) * SW;
        float y = hash01(i * 7 + 4) * 330.f;
        float tw = 0.35f + 0.65f * (0.5f + 0.5f * sinf(t * (1.2f + hash01(i) * 2.f) + i * 1.7f));
        float r = 0.8f + hash01(i * 11) * 1.5f;
        uint32_t col = (i % 7 == 0) ? C(255, 230, 180) : (i % 5 == 0 ? C(180, 210, 255) : C(255, 255, 255));
        fillCircle(x, y, r, fadeC(col, 0.85f * tw));
        if (r > 1.8f) glowCircle(x, y, r * 5.f, fadeC(col, 0.25f * tw), 1.f);
    }
    // shooting star occasional
    {
        float cyc = fmodf(t, 9.f);
        if (cyc < 0.6f) {
            float p = cyc / 0.6f;
            float sx = 120 + p * 260, sy = 60 + p * 100;
            drawLine(sx, sy, sx - 46, sy - 18, 2.4f, C(255, 250, 230, (int)(200 * (1.f - p))));
            glowCircle(sx, sy, 16.f, C(255, 250, 230, (int)(90 * (1.f - p))), 1.f);
        }
    }
}
void drawTitleBG(float t, float dim) {
    if (!gBakeMode && blitBaked(BK_TITLE)) {
        titleDyn(t);
    } else {
        titleStatic();
        titleFlowerGlow();
        if (!gBakeMode) titleDyn(t);
    }
    if (dim > 0.f && !gBakeMode) fillRect(0, 0, SW, SH, C(0, 0, 0, (int)(dim * 255 * 0.62f)));
}

static void meadowStatic() {
    for (int y = 0; y < SH; y += 2) {
        float v = y / (float)SH;
        uint32_t c;
        if (v < 0.42f) c = mixC(C(15, 32, 32), C(46, 88, 54), v / 0.42f);
        else if (v < 0.74f) c = mixC(C(46, 88, 54), C(112, 142, 66), (v - 0.42f) / 0.32f);
        else c = mixC(C(96, 132, 58), C(32, 64, 34), (v - 0.74f) / 0.26f);
        fillRect(0, (float)y, SW, 2.f, c);
    }
    // cave mouth rock silhouette top
    fillPolyInit({0, 0, 640, 0, 640, 46, 560, 78, 500, 40, 420, 88, 360, 34, 270, 74, 190, 30, 110, 70, 40, 34, 0, 80}, C(12, 24, 28));
    // distant boulders
    fillEllipse(90, 350, 120, 60, C(28, 56, 44));
    fillEllipse(560, 356, 140, 64, C(26, 52, 44));
    // light shafts
    drawLightShaft(210, 50, 300, 300, 380, C(255, 242, 180), 0.11f);
    drawLightShaft(390, 40, 420, 260, 380, C(255, 242, 180), 0.09f);
    drawLightShaft(520, 24, 560, 160, 360, C(255, 242, 180), 0.06f);
    // ground haze
    fillRectGrad(0, 356, SW, 60, C(28, 58, 34, 0), C(26, 54, 32, 110));
}
static void meadowDyn(float t) {
    // background flowers
    for (int i = 0; i < 34; i++) {
        float x = hash01(i * 3 + 31) * (SW + 40) - 20;
        float y = 322.f + hash01(i * 7 + 9) * 62.f;
        float sz = 0.55f + hash01(i * 5 + 2) * 0.45f + (y - 322.f) / 160.f * 0.5f;
        drawGoldenFlower(x, y, sz, t, i * 1.3f);
    }
    // mid flowers
    for (int i = 0; i < 18; i++) {
        float x = hash01(i * 11 + 5) * (SW + 60) - 30;
        float y = 392.f + hash01(i * 13 + 2) * 48.f;
        float sz = 0.95f + hash01(i * 17 + 4) * 0.5f;
        drawShadow(x, y + 2.f, 9.f * sz, 2.4f * sz, 0.18f);
        drawGoldenFlower(x, y, sz, t, i * 2.1f);
    }
    // front flowers (large, framing)
    for (int i = 0; i < 8; i++) {
        float x = 30.f + i * 84.f + (hash01(i * 5 + 41) - 0.5f) * 30.f;
        float y = 478.f + hash01(i * 3 + 19) * 14.f;
        drawGoldenFlower(x, y, 1.75f, t, i * 1.9f + 0.5f);
    }
    // foreground dark grass blades
    for (int i = 0; i < 40; i++) {
        float x = hash01(i * 7 + 61) * SW;
        float h = 14.f + hash01(i * 3 + 9) * 26.f;
        float sw = sinf(t * 1.5f + i) * 5.f;
        fillTriangle(x - 3, 480, x + 3, 480, x + sw, 480 - h, C(18, 40, 26));
    }
}
void drawMeadowBG(float t, float dim) {
    if (!gBakeMode && blitBaked(BK_MEADOW)) {
        meadowDyn(t);
    } else {
        meadowStatic();
        if (!gBakeMode) meadowDyn(t);
    }
    if (dim > 0.f && !gBakeMode) fillRect(0, 0, SW, SH, C(0, 0, 0, (int)(dim * 255 * 0.62f)));
}

static void ruinsStatic() {
    // wall gradient
    for (int y = 0; y < 370; y += 2) {
        float v = y / 370.f;
        fillRect(0, (float)y, SW, 2.f, mixC(C(46, 28, 74), C(24, 14, 42), v));
    }
    // bricks
    for (int row = 0; row < 15; row++) {
        float y = 8.f + row * 26.f;
        if (y > 360) break;
        fillRect(0, y, SW, 2.f, C(10, 4, 22, 32));
        fillRect(0, y + 2, SW, 1.f, C(160, 120, 220, 10));
        int off = (row % 2) ? 0 : 34;
        for (int x = off; x < SW; x += 68) fillRect((float)x, y, 2.f, 26.f, C(10, 4, 22, 26));
    }
    // right exit archway (bright warm light)
    {
        float ax = 566, ay = 200;
        glowCircle(ax, ay + 30, 170.f, C(255, 228, 170, 46), 1.f);
        fillRect(ax - 52, ay, 104, 166, C(255, 236, 190));
        fillEllipse(ax, ay, 52, 58, C(255, 236, 190));
        fillRect(ax - 34, ay + 16, 68, 150, C(255, 248, 222, 190));
        // arch frame
        ringArc(ax, ay, 60, 66, 12, PI, 2 * PI, C(62, 42, 98));
        fillRect(ax - 66, ay, 14, 170, C(62, 42, 98));
        fillRect(ax + 52, ay, 14, 170, C(62, 42, 98));
        fillRect(ax - 66, ay - 2, 14, 170, C(88, 62, 128, 90));
        // door vines
        drawLine(ax - 50, ay + 6, ax - 44, ay + 62, 3.f, C(52, 120, 70));
        drawLine(ax + 46, ay + 2, ax + 38, ay + 48, 3.f, C(52, 120, 70));
        fillEllipse(ax - 42, ay + 40, 8, 4, C(64, 140, 78));
        fillEllipse(ax + 40, ay + 30, 8, 4, C(58, 130, 72));
    }
    // tall window left
    {
        float wx = 108, wy = 176;
        glowCircle(wx, wy, 130.f, C(200, 170, 255, 26), 1.f);
        fillRect(wx - 26, wy - 76, 52, 144, C(186, 160, 255, 110));
        fillEllipse(wx, wy - 76, 26, 30, C(186, 160, 255, 110));
        ringArc(wx, wy - 76, 30, 34, 8, PI, 2 * PI, C(70, 48, 108));
        fillRect(wx - 30, wy - 77, 8, 145, C(70, 48, 108));
        fillRect(wx + 22, wy - 77, 8, 145, C(70, 48, 108));
        fillRect(wx - 30, wy + 66, 60, 8, C(70, 48, 108));
        // mullions
        fillRect(wx - 1.5f, wy - 72, 3, 140, C(70, 48, 108, 210));
        fillRect(wx - 26, wy - 20, 52, 3, C(70, 48, 108, 210));
        fillRect(wx - 26, wy + 24, 52, 3, C(70, 48, 108, 210));
    }
    // second small window
    {
        float wx = 300, wy = 120;
        fillRect(wx - 20, wy - 30, 40, 84, C(186, 160, 255, 70));
        fillEllipse(wx, wy - 30, 20, 24, C(186, 160, 255, 70));
        ringArc(wx, wy - 30, 24, 28, 7, PI, 2 * PI, C(66, 44, 102));
        fillRect(wx - 25, wy - 31, 7, 85, C(66, 44, 102));
        fillRect(wx + 18, wy - 31, 7, 85, C(66, 44, 102));
        fillRect(wx - 25, wy + 47, 50, 7, C(66, 44, 102));
        fillRect(wx - 1.5f, wy - 28, 3, 78, C(66, 44, 102, 200));
    }
    // pillars
    auto pillar = [&](float px, float top, float bot, float w) {
        fillRect(px - w * 0.5f, top, w, bot - top, C(58, 38, 94));
        fillRect(px - w * 0.5f, top, w * 0.26f, bot - top, C(82, 58, 126, 160));
        fillRect(px + w * 0.24f, top, w * 0.26f, bot - top, C(30, 18, 56, 150));
        fillRect(px - w * 0.68f, top - 14, w * 1.36f, 16, C(70, 48, 108));
        fillRect(px - w * 0.68f, top - 14, w * 1.36f, 5, C(104, 78, 148, 170));
        fillRect(px - w * 0.64f, bot - 14, w * 1.28f, 22, C(70, 48, 108));
        // flutes
        for (int i = -1; i <= 1; i++) fillRect(px + i * w * 0.24f - 1, top + 6, 2, bot - top - 22, C(30, 18, 56, 46));
        // cracks
        drawLine(px + w * 0.1f, top + 70, px + w * 0.26f, top + 96, 1.6f, C(30, 18, 56, 120));
        drawLine(px + w * 0.26f, top + 96, px + w * 0.12f, top + 118, 1.6f, C(30, 18, 56, 120));
    };
    pillar(44, 74, 368, 44);
    pillar(232, 60, 368, 38);
    pillar(438, 50, 368, 40);
    // ceiling border
    fillRect(0, 0, SW, 26, C(16, 8, 32));
    for (int x = 0; x < SW; x += 32) fillTriangle(x, 26, x + 16, 38, x + 32, 26, C(16, 8, 32));
    // floor
    for (int y = 368; y < SH; y += 2) {
        float v = (y - 368) / 112.f;
        fillRect(0, (float)y, SW, 2.f, mixC(C(60, 38, 98), C(34, 20, 62), v));
    }
    fillRect(0, 366, SW, 4, C(92, 66, 138, 180));
    fillRect(0, 370, SW, 3, C(16, 8, 32, 140));
    // floor tile perspective
    for (int i = -8; i <= 8; i++) {
        float xb = 320 + i * 78.f;
        float xt = 320 + i * 78.f * (1.f / 3.2f);
        drawLine(xt, 372, xb, 480, 2.0f, C(14, 6, 28, 70));
    }
    for (int i = 0; i < 5; i++) {
        float y = 372.f + (i * i * 3.2f + i * 12.f) + 8.f;
        fillRect(0, y, SW, 2, C(14, 6, 28, 56));
    }
    // light pools on floor
    fillEllipse(108, 424, 124, 30, C(200, 170, 255, 26));
    fillEllipse(566, 420, 118, 38, C(255, 226, 160, 62));
    // light shaft from window
    drawLightShaft(108, 52, 150, 190, 430, C(200, 170, 255), 0.07f);
    // scattered golden leaves
    for (int i = 0; i < 14; i++) {
        float lx = hash01(i * 5 + 3) * SW;
        float ly = 392.f + hash01(i * 7 + 11) * 80.f;
        float rot = hash01(i * 3 + 5) * PI;
        fillEllipse(lx, ly, 6.5f, 3.2f * (0.5f + 0.5f * fabsf(cosf(rot))), C(214, 146, 48, 220));
        drawLine(lx - 5 * cosf(rot), ly - 2.2f * sinf(rot), lx + 5 * cosf(rot), ly + 2.2f * sinf(rot), 1.0f, C(120, 74, 26, 200));
    }
}
static void ruinsDyn(float t) {
    // vines from ceiling
    for (int i = 0; i < 7; i++) {
        float vx = 30 + i * 92.f + hash01(i * 3 + 4) * 40.f;
        float len = 40.f + hash01(i * 7 + 2) * 70.f;
        float sw = sinf(t * 0.9f + i * 1.4f) * 7.f;
        drawLine(vx, -4, vx + sw * 0.5f, len * 0.5f, 3.f, C(44, 104, 66));
        drawLine(vx + sw * 0.5f, len * 0.5f, vx + sw, len, 2.6f, C(50, 114, 72));
        fillEllipse(vx + sw * 0.5f - 6, len * 0.42f, 7, 4, C(58, 128, 78));
        fillEllipse(vx + sw * 0.6f + 6, len * 0.62f, 7, 3.6f, C(52, 118, 72));
        fillEllipse(vx + sw, len + 2, 6, 4.6f, C(60, 130, 80));
    }
    drawLeaves(t, 16, 0.85f);
    drawDustMotes(t, 26, C(255, 226, 180), 0.6f);
}
void drawRuinsBG(float t, float scroll, float dim) {
    if (!gBakeMode && scroll == 0.f && blitBaked(BK_RUINS)) {
        ruinsDyn(t);
    } else {
        ruinsStatic();
        if (!gBakeMode) ruinsDyn(t);
    }
    if (dim > 0.f && !gBakeMode) fillRect(0, 0, SW, SH, C(0, 0, 0, (int)(dim * 255 * 0.62f)));
}

static void snowdinStatic() {
    // sky
    for (int y = 0; y < 380; y += 2) {
        float v = y / 380.f;
        uint32_t c;
        if (v < 0.6f) c = mixC(C(8, 14, 36), C(24, 42, 78), v / 0.6f);
        else c = mixC(C(24, 42, 78), C(86, 116, 148), (v - 0.6f) / 0.4f);
        fillRect(0, (float)y, SW, 2.f, c);
    }
    // moon
    glowCircle(515, 82, 110.f, C(230, 240, 255, 36), 1.f);
    fillCircle(515, 82, 34, C(240, 244, 252));
    fillCircle(505, 74, 7, C(222, 230, 244, 150));
    fillCircle(524, 92, 8, C(222, 230, 244, 130));
    // far mountains
    fillPolyInit({0, 350, 70, 300, 150, 336, 240, 286, 330, 330, 420, 292, 520, 340, 600, 310, 640, 330, 640, 400, 0, 400}, C(34, 52, 86));
    fillPolyInit({240, 286, 264, 300, 250, 304, 240, 298, 230, 304, 220, 298}, C(150, 170, 200, 130));
    // far pines
    for (int i = 0; i < 12; i++) {
        float x = 20 + i * 56.f + hash01(i * 5 + 3) * 30.f;
        pineTree(x, 372, 110.f + hash01(i * 7 + 4) * 46.f, 46.f, C(24, 46, 64), C(190, 214, 238), 0.45f);
    }
    // mid pines
    for (int i = 0; i < 7; i++) {
        float x = 30 + i * 102.f + hash01(i * 9 + 13) * 40.f;
        pineTree(x, 388, 150.f + hash01(i * 3 + 7) * 60.f, 70.f, C(18, 38, 50), C(214, 232, 248), 0.75f);
    }
    // snow ground
    fillRectGrad(0, 372, SW, 108, C(214, 228, 244), C(150, 176, 212));
    fillEllipse(160, 388, 300, 30, C(228, 238, 250));
    fillEllipse(520, 396, 280, 34, C(220, 232, 246));
    // blue shadows / snow drifts
    fillEllipse(80, 440, 130, 22, C(150, 178, 216, 90));
    fillEllipse(420, 462, 180, 24, C(140, 168, 208, 80));
    fillEllipse(600, 430, 90, 18, C(150, 178, 216, 80));
    // signpost
    {
        float sx = 214;
        fillRect(sx - 4, 330, 8, 68, C(78, 54, 38));
        fillRect(sx - 4, 330, 3, 68, C(110, 80, 56, 180));
        fillRoundRect(sx - 46, 314, 92, 36, 4, OUTL());
        fillRoundRect(sx - 44, 316, 88, 32, 3, C(122, 86, 56));
        fillRoundRect(sx - 42, 318, 84, 8, 2, C(154, 112, 74, 150));
        fillRoundRect(sx - 44, 306, 88, 12, 5, OUTL());
        fillRoundRect(sx - 43, 307, 86, 10, 4, C(240, 246, 252));
        drawText(F_TITLE, "SNOWDIN", sx, 325, C(250, 240, 220), 1.f, -1, 1);
    }
    // foreground pines framing
    pineTree(18, 470, 280, 150, C(10, 24, 32), C(226, 240, 252), 0.85f);
    pineTree(626, 476, 300, 160, C(10, 24, 32), C(226, 240, 252), 0.85f);
    // soft cold haze
    fillRectGrad(0, 300, SW, 100, C(200, 220, 244, 0), C(200, 220, 244, 26));
    // snowman? tiny distant snow dots
}
static void snowdinDyn(float t) {
    // stars
    for (int i = 0; i < 70; i++) {
        float x = hash01(i * 3 + 9) * SW;
        float y = hash01(i * 7 + 2) * 200.f;
        float tw = 0.3f + 0.7f * (0.5f + 0.5f * sinf(t * 1.3f + i * 1.3f));
        fillCircle(x, y, 0.9f + hash01(i * 5) * 1.0f, C(255, 255, 255, (int)(180 * tw)));
    }
    // aurora
    for (int i = 0; i < 5; i++) {
        float y = 40.f + i * 20.f + sinf(t * 0.5f + i) * 10.f;
        fillEllipse(300 + sinf(t * 0.3f + i * 0.7f) * 60, y, 280.f - i * 30, 8.f, C(120, 220, 210, 10 + i * 2));
    }
    // snow sparkles
    for (int i = 0; i < 26; i++) {
        float x = hash01(i * 7 + 15) * SW;
        float y = 388.f + hash01(i * 5 + 9) * 84.f;
        float tw = 0.5f + 0.5f * sinf(t * 2.2f + i * 1.7f);
        if (tw > 0.72f) {
            fillCircle(x, y, 1.6f, C(255, 255, 255, (int)(220 * tw)));
            fillCircle(x, y, 3.6f, C(255, 255, 255, 30));
        }
    }
    drawSnowfall(t, 1.0f, 0.95f);
}
void drawSnowdinBG(float t, float scroll, bool footprints, float walkDist, float dim) {
    if (!gBakeMode && scroll == 0.f && !footprints && walkDist == 0.f && blitBaked(BK_SNOWDIN)) {
        snowdinDyn(t);
    } else {
        snowdinStatic();
        if (!gBakeMode) snowdinDyn(t);
    }
    if (dim > 0.f && !gBakeMode) fillRect(0, 0, SW, SH, C(0, 0, 0, (int)(dim * 255 * 0.62f)));
}

static void hallStatic() {
    // backdrop
    for (int y = 0; y < 370; y += 2) {
        float v = y / 370.f;
        fillRect(0, (float)y, SW, 2.f, mixC(C(13, 9, 24), C(34, 23, 54), v));
    }
    // back wall subtle arches and windows
    for (int bay = 0; bay < 5; bay++) {
        float cx = 24 + bay * 134.f;
        // window
        float wx = cx + 46, wy = 170;
        fillRect(wx - 26, wy - 66, 52, 150, C(238, 170, 70, 210));
        fillEllipse(wx, wy - 66, 26, 30, C(238, 170, 70, 210));
        // inner gradient glow
        fillRect(wx - 16, wy - 50, 32, 130, C(255, 214, 120, 160));
        fillEllipse(wx, wy - 60, 16, 20, C(255, 214, 120, 160));
        // window frame
        ringArc(wx, wy - 66, 30, 34, 8, PI, 2 * PI, C(46, 32, 70));
        fillRect(wx - 30, wy - 67, 8, 152, C(46, 32, 70));
        fillRect(wx + 22, wy - 67, 8, 152, C(46, 32, 70));
        fillRect(wx - 30, wy + 80, 60, 8, C(46, 32, 70));
        // mullions
        fillRect(wx - 2, wy - 62, 4, 142, C(46, 32, 70, 220));
        fillRect(wx - 26, wy - 36, 52, 4, C(46, 32, 70, 220));
        fillRect(wx - 26, wy + 14, 52, 4, C(46, 32, 70, 220));
        fillRect(wx - 26, wy + 52, 52, 4, C(46, 32, 70, 220));
        // pillar between bays
        float px = cx + 112;
        fillRect(px - 18, 40, 36, 330, C(30, 21, 46));
        fillRect(px - 18, 40, 10, 330, C(52, 37, 78, 190));
        fillRect(px + 9, 40, 9, 330, C(14, 9, 26, 170));
        fillRect(px - 26, 28, 52, 18, C(40, 28, 62));
        fillRect(px - 26, 28, 52, 5, C(72, 52, 100, 180));
        fillRect(px - 26, 356, 52, 16, C(40, 28, 62));
        for (int i = -1; i <= 1; i++) fillRect(px + i * 9 - 1, 48, 2, 304, C(14, 9, 26, 60));
        // banner
        if (bay == 1 || bay == 3) {
            float bx = cx + 112, by = 72;
            float bw = 30, bh = 74;
            fillPolyInit({bx - bw / 2, by, bx + bw / 2, by, bx + bw / 2, by + bh, bx, by + bh - 12, bx - bw / 2, by + bh}, C(52, 34, 96));
            fillPolyInit({bx - bw / 2, by, bx, by, bx, by + bh - 12, bx - bw / 2, by + bh}, C(66, 46, 118, 150));
            fillCircle(bx, by + 30, 7, C(236, 204, 120));
            fillTriangle(bx - 14, by + 34, bx - 5, by + 26, bx - 5, by + 38, C(236, 204, 120));
            fillTriangle(bx + 14, by + 34, bx + 5, by + 26, bx + 5, by + 38, C(236, 204, 120));
            fillRect(bx - 20, by - 4, 40, 6, C(70, 50, 40));
        }
    }
    // light shafts from windows
    for (int bay = 0; bay < 5; bay++) {
        float wx = 24 + bay * 134.f + 46;
        drawLightShaft(wx, 46, wx + 26, 150, 430, C(255, 200, 110), 0.075f);
    }
    // floor
    for (int y = 370; y < SH; y += 2) {
        float v = (y - 370) / 110.f;
        fillRect(0, (float)y, SW, 2.f, mixC(C(40, 28, 64), C(18, 12, 32), v));
    }
    fillRect(0, 366, SW, 4, C(74, 54, 108, 180));
    fillRect(0, 370, SW, 3, C(8, 5, 18, 170));
    // floor checker perspective
    for (int i = -7; i <= 7; i++) {
        float xb = 320 + i * 96.f;
        float xt = 320 + i * 96.f * 0.3f;
        drawLine(xt, 373, xb, 480, 2.f, C(8, 5, 18, 90));
    }
    for (int i = 0; i < 5; i++) {
        float y = 386.f + i * i * 4.2f + i * 8.f;
        fillRect(0, y, SW, 2, C(8, 5, 18, 80));
    }
    // golden reflections on floor
    for (int bay = 0; bay < 5; bay++) {
        float wx = 24 + bay * 134.f + 46;
        fillEllipse(wx + 10, 424, 70, 34, C(255, 190, 90, 22));
    }
    // dust
}
static void hallDyn(float t) {
    for (int bay = 0; bay < 5; bay++) {
        float wx = 24 + bay * 134.f + 46;
        float glowPulse = 1.f + 0.05f * sinf(t * 0.8f + bay);
        glowCircle(wx, 170 - 30, 120.f * glowPulse, C(255, 180, 70, 26), 1.f);
    }
    drawDustMotes(t, 36, C(255, 226, 170), 0.55f);
}
void drawHallBG(float t, float scroll, float bright, float dim) {
    if (!gBakeMode && scroll == 0.f && blitBaked(BK_HALL)) {
        hallDyn(t);
    } else {
        hallStatic();
        if (!gBakeMode) hallDyn(t);
    }
    if (!gBakeMode && bright > 0.f) {
        glowCircle(600, 300, 320.f * bright, C(255, 236, 190, 60), 1.f);
        fillRect(0, 0, SW, SH, C(255, 236, 200, (int)(38 * bright)));
    }
    if (dim > 0.f && !gBakeMode) fillRect(0, 0, SW, SH, C(0, 0, 0, (int)(dim * 255 * 0.62f)));
}

static void battleStatic(int theme) {
    if (theme == 1) { // ruins
        for (int y = 0; y < SH; y += 2) {
            float v = y / (float)SH;
            fillRect(0, (float)y, SW, 2.f, mixC(C(40, 24, 66), C(16, 9, 32), v));
        }
        for (int row = 0; row < 18; row++) {
            float y = row * 28.f;
            fillRect(0, y, SW, 2, C(10, 4, 22, 30));
            int off = (row % 2) ? 0 : 36;
            for (int x = off; x < SW; x += 72) fillRect((float)x, y, 2, 28, C(10, 4, 22, 24));
        }
        // pillars silhouettes
        for (int i = 0; i < 4; i++) {
            float px = 40 + i * 188.f;
            fillRect(px, 0, 54, SH, C(26, 14, 48, 150));
            fillRect(px, 0, 14, SH, C(64, 42, 104, 100));
            fillRect(px + 40, 0, 14, SH, C(10, 4, 22, 140));
        }
        // warm arch glow right
        glowCircle(600, 250, 210, C(255, 190, 100, 36), 1.f);
        drawLightShaft(160, 70, 220, 280, SH, C(255, 210, 140), 0.05f);
        drawLightShaft(470, 50, 500, 220, SH, C(255, 210, 140), 0.05f);
    } else if (theme == 2) { // snow
        for (int y = 0; y < SH; y += 2) {
            float v = y / (float)SH;
            fillRect(0, (float)y, SW, 2.f, mixC(C(12, 22, 48), C(46, 70, 104), std::min(1.f, v * 1.5f)));
        }
        for (int i = 0; i < 9; i++) {
            float x = 20 + i * 76.f + hash01(i * 5 + 3) * 20.f;
            pineTree(x, 470, 260.f + hash01(i * 7 + 4) * 80.f, 120.f, C(16, 34, 48), C(220, 236, 250), 0.4f);
        }
        fillRectGrad(0, 390, SW, 90, C(190, 210, 232, 34), C(190, 210, 232, 100));
    } else { // hall
        for (int y = 0; y < SH; y += 2) {
            float v = y / (float)SH;
            fillRect(0, (float)y, SW, 2.f, mixC(C(11, 7, 20), C(28, 18, 46), v));
        }
        for (int bay = 0; bay < 4; bay++) {
            float wx = 78 + bay * 160.f;
            glowCircle(wx, 200, 150.f, C(255, 170, 60, 34), 1.f);
            fillRect(wx - 34, 110, 68, 190, C(206, 140, 56, 150));
            fillEllipse(wx, 110, 34, 38, C(206, 140, 56, 150));
            fillRect(wx - 3, 104, 6, 196, C(22, 14, 36, 220));
            fillRect(wx - 34, 160, 68, 4, C(22, 14, 36, 220));
            fillRect(wx - 34, 226, 68, 4, C(22, 14, 36, 220));
            float px = wx - 78;
            fillRect(px - 20, 0, 40, SH, C(22, 14, 38));
            fillRect(px - 20, 0, 11, SH, C(46, 32, 70, 150));
            drawLightShaft(wx, 60, wx + 20, 190, SH, C(255, 196, 110), 0.06f);
        }
    }
    // constant colour grade + floor gradient are baked into the static layer now
    // (they used to be two full-screen fills every single frame)
    if (theme == 1) fillRect(0, 0, SW, SH, C(6, 3, 16, 46));
    else if (theme == 2) fillRect(0, 0, SW, SH, C(4, 10, 24, 36));
    else fillRect(0, 0, SW, SH, C(4, 2, 10, 40));
    fillRectGrad(0, 340, SW, 140, C(0, 0, 0, 0), C(0, 0, 0, 140));
}
static void battleDyn(int theme, float t) {
    if (theme == 1) drawDustMotes(t, 24, C(255, 226, 180), 0.5f);
    else if (theme == 2) drawSnowfall(t, 0.8f, 0.85f);
    else drawDustMotes(t, 30, C(255, 226, 170), 0.55f);
}
void drawBattleBG(int theme, float t) {
    if (theme == 0) { // flowey meadow
        drawMeadowBG(t, 0.35f);
        if (!gBakeMode) fillRect(0, 0, SW, SH, C(8, 22, 18, 40));
        return;
    }
    int bid = theme == 1 ? BK_BATTLE1 : (theme == 2 ? BK_BATTLE2 : BK_BATTLE3);
    if (!gBakeMode && blitBaked(bid)) {
        battleDyn(theme, t);
    } else {
        battleStatic(theme);
        if (!gBakeMode) battleDyn(theme, t);
    }
}

void drawEndingBG(float t, float f) {
    f = clampf(f, 0.f, 1.f);
    // dawn sky
    for (int y = 0; y < 400; y += 2) {
        float v = y / 400.f;
        uint32_t c;
        if (v < 0.4f) c = mixC(C(36, 30, 78), C(126, 74, 116), v / 0.4f);
        else if (v < 0.72f) c = mixC(C(126, 74, 116), C(248, 150, 96), (v - 0.4f) / 0.32f);
        else c = mixC(C(248, 150, 96), C(255, 212, 128), (v - 0.72f) / 0.28f);
        fillRect(0, (float)y, SW, 2.f, c);
    }
    // sun rising
    float sy = 372.f - f * 70.f;
    glowCircle(320, sy, 240.f, C(255, 226, 150, 90), 1.f);
    glowCircle(320, sy, 110.f, C(255, 240, 190, 130), 1.f);
    fillCircle(320, sy, 46, C(255, 244, 206));
    // clouds
    for (int i = 0; i < 6; i++) {
        float cx = fmodf(hash01(i * 5 + 3) * 760 + t * (3.f + i) - 60, 760.f) - 60;
        float cy = 60.f + i * 34.f + sinf(t * 0.3f + i) * 5.f;
        fillEllipse(cx, cy, 90 + i * 12, 12 + i, C(255, 190, 150, 40));
        fillEllipse(cx + 40, cy + 6, 70 + i * 8, 9 + i, C(255, 220, 170, 34));
    }
    // mountains
    fillPolyInit({0, 360, 80, 320, 160, 350, 260, 300, 340, 336, 440, 308, 540, 348, 620, 322, 640, 336, 640, 430, 0, 430}, C(60, 36, 74, 220));
    // meadow
    for (int y = 380; y < SH; y += 2) {
        float v = (y - 380) / 100.f;
        fillRect(0, (float)y, SW, 2.f, mixC(C(126, 152, 86), C(44, 82, 48), v));
    }
    fillEllipse(160, 400, 280, 34, C(150, 170, 88));
    fillEllipse(500, 412, 280, 36, C(140, 164, 84));
    // flowers
    for (int i = 0; i < 30; i++) {
        float x = hash01(i * 7 + 23) * SW;
        float y = 400.f + hash01(i * 5 + 3) * 70.f;
        drawGoldenFlower(x, y, 0.7f + (y - 400.f) / 110.f, t, i * 1.7f);
    }
    for (int i = 0; i < 9; i++) {
        float x = 20 + i * 76.f + (hash01(i * 3 + 9) - 0.5f) * 30.f;
        drawGoldenFlower(x, 480, 1.6f, t, i * 2.3f);
    }
    drawDustMotes(t, 24, C(255, 236, 180), 0.6f);
}

// ============================================================ server-side bake entry points
// ids: 0 title, 1 meadow, 2 ruins, 3 snowdin, 4 hall, 5 battle ruins, 6 battle snow, 7 battle hall
int artBakeCount() { return 8; }
void artBakeRender(int id) {
    gBakeMode = true;
    fbClear(C(0, 0, 0));
    switch (id) {
        case BK_TITLE: titleStatic(); titleFlowerGlow(); break;
        case BK_MEADOW: meadowStatic(); break;
        case BK_RUINS: ruinsStatic(); break;
        case BK_SNOWDIN: snowdinStatic(); break;
        case BK_HALL: hallStatic(); break;
        case BK_BATTLE1: battleStatic(1); break;
        case BK_BATTLE2: battleStatic(2); break;
        case BK_BATTLE3: battleStatic(3); break;
    }
    gBakeMode = false;
}
