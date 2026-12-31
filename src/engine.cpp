#include "engine.h"
#include <cstring>

uint32_t FB[SW * SH];
float gT = 0.f;
bool gKey[K_COUNT];
bool gHit[K_COUNT];
bool gInputLock = false;
bool gPostInShader = false;

const Font F_TITLE{&FONT_TITLE};
const Font F_BODY{&FONT_BODY};
const Font F_SMALL{&FONT_SMALL};
const Font F_BIG{&FONT_PIXEL};

int gClipX0 = 0, gClipY0 = 0, gClipX1 = SW, gClipY1 = SH;
bool gClipOn = false;
void gfxSetClip(int x, int y, int w, int h) {
    gClipX0 = std::max(0, x); gClipY0 = std::max(0, y);
    gClipX1 = std::min(SW, x + w); gClipY1 = std::min(SH, y + h);
    gClipOn = true;
}
void gfxClearClip() { gClipOn = false; gClipX0 = 0; gClipY0 = 0; gClipX1 = SW; gClipY1 = SH; }
void fbShift(int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    static uint32_t tmp[SW * SH];
    for (int y = 0; y < SH; y++) {
        int sy = y - dy;
        for (int x = 0; x < SW; x++) {
            int sx = x - dx;
            if (sx < 0 || sx >= SW || sy < 0 || sy >= SH) tmp[y * SW + x] = 0xFF000000u;
            else tmp[y * SW + x] = FB[sy * SW + sx];
        }
    }
    memcpy(FB, tmp, sizeof(FB));
}

// ---------------- utilities ----------------
float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float smooth01(float t) { t = clampf(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }
float easeOut(float t) { t = clampf(t, 0.f, 1.f); return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }
float easeInOut(float t) { t = clampf(t, 0.f, 1.f); return t < 0.5f ? 4.f * t * t * t : 1.f - powf(-2.f * t + 2.f, 3.f) * 0.5f; }
float easeOutBack(float t) {
    t = clampf(t, 0.f, 1.f);
    const float c1 = 1.70158f, c3 = c1 + 1.f;
    return 1.f + c3 * powf(t - 1.f, 3.f) + c1 * powf(t - 1.f, 2.f);
}
float damp(float cur, float target, float rate, float dt) {
    return cur + (target - cur) * (1.f - expf(-rate * dt));
}
float dist2(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1, dy = y2 - y1;
    return sqrtf(dx * dx + dy * dy);
}
static uint32_t gRng = 0x1234567u;
void rngSeed(uint32_t s) { gRng = s ? s : 1u; }
uint32_t rngNext() { gRng ^= gRng << 13; gRng ^= gRng >> 17; gRng ^= gRng << 5; return gRng; }
float rnd() { return (rngNext() & 0xFFFFFF) / (float)0x1000000; }
float rndR(float a, float b) { return a + (b - a) * rnd(); }
int rndI(int a, int b) { if (b < a) std::swap(a, b); return a + (int)(rngNext() % (uint32_t)(b - a + 1)); }

void inputEndFrame() {
    for (int i = 0; i < K_COUNT; i++) gHit[i] = false;
}

// ---------------- framebuffer primitives ----------------
void fbClear(uint32_t c) {
    uint32_t v = c | 0xFF000000u;
    for (int i = 0; i < SW * SH; i++) FB[i] = v;
}

static uint8_t gVig[SW * SH];
static bool gVigInit = false;
void vignettePass(float strength) {
    if (!gVigInit) {
        for (int y = 0; y < SH; y++)
            for (int x = 0; x < SW; x++) {
                float dx = (x - SW * 0.5f) / (SW * 0.5f);
                float dy = (y - SH * 0.5f) / (SH * 0.5f);
                float d = sqrtf(dx * dx + dy * dy * 0.82f);
                float v = smooth01((d - 0.55f) / 0.75f);
                gVig[y * SW + x] = (uint8_t)(v * 150.f);
            }
        gVigInit = true;
    }
    for (int i = 0; i < SW * SH; i++) {
        int a = (int)(gVig[i] * strength);
        if (a <= 0) continue;
        uint32_t d = FB[i];
        uint32_t f = (uint32_t)(255 - a);
        uint32_t r = (((d & 255u) * f + 127u) * 257u) >> 16;
        uint32_t g = ((((d >> 8) & 255u) * f + 127u) * 257u) >> 16;
        uint32_t b = ((((d >> 16) & 255u) * f + 127u) * 257u) >> 16;
        FB[i] = r | (g << 8) | (b << 16) | 0xFF000000u;
    }
}
void scanlinePass(int strength) {
    if (strength <= 0) return;
    uint8_t lut[256];
    for (int i = 0; i < 256; i++) lut[i] = (uint8_t)((i * (255 - strength) + 127) / 255);
    for (int y = 1; y < SH; y += 2) {
        uint32_t* row = FB + y * SW;
        for (int x = 0; x < SW; x++) {
            uint32_t d = row[x];
            row[x] = (uint32_t)lut[d & 255u] | ((uint32_t)lut[(d >> 8) & 255u] << 8) | ((uint32_t)lut[(d >> 16) & 255u] << 16) | 0xFF000000u;
        }
    }
}

static inline float covAA(float dist) { // signed distance to shape boundary in px, <0 inside
    float c = 0.5f - dist;
    return c < 0.f ? 0.f : (c > 1.f ? 1.f : c);
}

// fast constant-alpha span blend (same integer blend as blendPx, no per-pixel clip/testing)
static inline void fillSpanOpaque(uint32_t* row, int x0, int x1, uint32_t v) {
    for (int x = x0; x < x1; x++) row[x] = v;
}
static inline void fillSpanAlpha(uint32_t* row, int x0, int x1, uint32_t sr, uint32_t sg, uint32_t sb, uint32_t ia) {
    for (int x = x0; x < x1; x++) {
        uint32_t d = row[x];
        uint32_t r = (((d & 255u) * ia + sr + 127u) * 257u) >> 16;
        uint32_t g = ((((d >> 8) & 255u) * ia + sg + 127u) * 257u) >> 16;
        uint32_t b = ((((d >> 16) & 255u) * ia + sb + 127u) * 257u) >> 16;
        row[x] = r | (g << 8) | (b << 16) | 0xFF000000u;
    }
}
static inline void clipSpan(int& x0, int& x1) {
    if (x0 < 0) x0 = 0;
    if (x1 > SW) x1 = SW;
    if (gClipOn) { x0 = std::max(x0, gClipX0); x1 = std::min(x1, gClipX1); }
}

void fillRect(float x, float y, float w, float h, uint32_t c) {
    int x0 = (int)floorf(x + 0.001f), y0 = (int)floorf(y + 0.001f);
    int x1 = (int)ceilf(x + w - 0.001f), y1 = (int)ceilf(y + h - 0.001f);
    if (x1 <= x0 || y1 <= y0) return;
    clipSpan(x0, x1);
    if (gClipOn) { y0 = std::max(y0, gClipY0); y1 = std::min(y1, gClipY1); }
    y0 = std::max(y0, 0); y1 = std::min(y1, SH);
    if (x1 <= x0 || y1 <= y0) return;
    int a = cA(c);
    if (a <= 0) return;
    if (a >= 255) {
        uint32_t v = c | 0xFF000000u;
        for (int yy = y0; yy < y1; yy++) fillSpanOpaque(FB + yy * SW, x0, x1, v);
    } else {
        uint32_t sa = (uint32_t)a, ia = (uint32_t)(255 - a), src = c;
        uint32_t sr = (src & 255u) * sa, sg = ((src >> 8) & 255u) * sa, sb = ((src >> 16) & 255u) * sa;
        for (int yy = y0; yy < y1; yy++) fillSpanAlpha(FB + yy * SW, x0, x1, sr, sg, sb, ia);
    }
}

void fillRectGrad(float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
    int x0 = (int)floorf(x), y0 = (int)floorf(y);
    int x1 = (int)ceilf(x + w), y1 = (int)ceilf(y + h);
    clipSpan(x0, x1);
    if (gClipOn) { y0 = std::max(y0, gClipY0); y1 = std::min(y1, gClipY1); }
    y0 = std::max(y0, 0); y1 = std::min(y1, SH);
    if (x1 <= x0 || y1 <= y0) return;
    for (int yy = y0; yy < y1; yy++) {
        float t = (h > 0.001f) ? clampf((yy + 0.5f - y) / h, 0.f, 1.f) : 0.f;
        uint32_t c = mixC(top, bottom, t);
        int a = cA(c);
        if (a <= 0) continue;
        if (a >= 255) fillSpanOpaque(FB + yy * SW, x0, x1, c | 0xFF000000u);
        else {
            uint32_t sa = (uint32_t)a, ia = (uint32_t)(255 - a);
            fillSpanAlpha(FB + yy * SW, x0, x1, (c & 255u) * sa, ((c >> 8) & 255u) * sa, ((c >> 16) & 255u) * sa, ia);
        }
    }
}

void fillRoundRect(float x, float y, float w, float h, float r, uint32_t c) {
    if (w <= 0 || h <= 0) return;
    int ca = cA(c);
    if (ca <= 0) return;
    r = std::min(r, std::min(w, h) * 0.5f);
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    float hw = w * 0.5f, hh = h * 0.5f;
    int x0 = std::max(0, (int)floorf(x - 1)), x1 = std::min(SW, (int)ceilf(x + w + 1));
    int y0 = std::max(0, (int)floorf(y - 1)), y1 = std::min(SH, (int)ceilf(y + h + 1));
    if (gClipOn) { x0 = std::max(x0, gClipX0); x1 = std::min(x1, gClipX1); y0 = std::max(y0, gClipY0); y1 = std::min(y1, gClipY1); }
    if (x1 <= x0 || y1 <= y0) return;
    bool opaque = ca >= 255;
    uint32_t vop = c | 0xFF000000u;
    uint32_t sa = (uint32_t)ca, ia = (uint32_t)(255 - ca);
    uint32_t sr = (c & 255u) * sa, sg = ((c >> 8) & 255u) * sa, sb = ((c >> 16) & 255u) * sa;
    bool degenerate = (r <= 0.001f);
    float irf = hh - r;
    for (int py = y0; py < y1; py++) {
        uint32_t* row = FB + py * SW;
        float pyc = py + 0.5f;
        float qy = fabsf(pyc - cy) - irf;
        if (degenerate) {
            for (int px = x0; px < x1; px++) {
                float qx = fabsf(px + 0.5f - cx) - (hw - r);
                float d;
                if (qx <= 0.f && qy <= 0.f) d = std::max(qx, qy) - r;
                else { float ax = std::max(qx, 0.f), ay = std::max(qy, 0.f); d = sqrtf(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.f) - r; }
                float cv = covAA(d);
                if (cv > 0.f) blendPx(px, py, c, cv);
            }
            continue;
        }
        if (qy <= 0.f) {
            // straight section: coverage only depends on horizontal distance to the side edge
            int il = (int)ceilf(cx - hw), ir = (int)floorf(cx + hw - 1.f) + 1; // full-coverage pixels [il, ir)
            int fl = std::max(il, x0), fr = std::min(ir, x1);
            if (fr > fl) {
                if (opaque) fillSpanOpaque(row, fl, fr, vop);
                else fillSpanAlpha(row, fl, fr, sr, sg, sb, ia);
            }
            int lb = std::max(x0, (int)floorf(cx - hw - 1.f)), le = std::min(x1, il);
            for (int px = lb; px < le; px++) {
                float cv = covAA(fabsf(px + 0.5f - cx) - hw);
                if (cv > 0.f) blendPx(px, py, c, cv);
            }
            int rb = std::max(x0, ir), re = std::min(x1, (int)ceilf(cx + hw + 1.f));
            for (int px = rb; px < re; px++) {
                float cv = covAA(fabsf(px + 0.5f - cx) - hw);
                if (cv > 0.f) blendPx(px, py, c, cv);
            }
        } else {
            // rounded corner rows: only the two corner caps need per-pixel SDF
            float rr = r * r - qy * qy;
            if (rr <= 0.f) continue;
            float halfW = (hw - r) + sqrtf(rr);
            int l = std::max(x0, (int)floorf(cx - halfW - 1.f));
            int rg = std::min(x1 - 1, (int)ceilf(cx + halfW + 1.f));
            float qyR = qy - r; // straight-inner pixels (qx <= 0) have d = qy - r
            for (int px = l; px <= rg; px++) {
                float qx = fabsf(px + 0.5f - cx) - (hw - r);
                float d;
                if (qx <= 0.f) d = qyR;
                else d = sqrtf(qx * qx + qy * qy) - r;
                float cv = covAA(d);
                if (cv > 0.f) blendPx(px, py, c, cv);
            }
        }
    }
}

void fillEllipse(float cx, float cy, float rx, float ry, uint32_t c) {
    if (rx <= 0 || ry <= 0) return;
    int ca = cA(c);
    if (ca <= 0) return;
    int x0 = std::max(0, (int)floorf(cx - rx - 1)), x1 = std::min(SW, (int)ceilf(cx + rx + 1));
    int y0 = std::max(0, (int)floorf(cy - ry - 1)), y1 = std::min(SH, (int)ceilf(cy + ry + 1));
    if (gClipOn) { x0 = std::max(x0, gClipX0); x1 = std::min(x1, gClipX1); y0 = std::max(y0, gClipY0); y1 = std::min(y1, gClipY1); }
    if (x1 <= x0 || y1 <= y0) return;
    float mn = std::min(rx, ry);
    bool opaque = ca >= 255;
    uint32_t vop = c | 0xFF000000u;
    uint32_t sa = (uint32_t)ca, ia = (uint32_t)(255 - ca);
    uint32_t sr = (c & 255u) * sa, sg = ((c >> 8) & 255u) * sa, sb = ((c >> 16) & 255u) * sa;
    bool tiny = (mn < 2.f || rx > SW * 2.f);
    float invRx = 1.f / rx, invRy = 1.f / ry;
    for (int py = y0; py < y1; py++) {
        uint32_t* row = FB + py * SW;
        float ny = (py + 0.5f - cy) * invRy;
        if (tiny) {
            for (int px = x0; px < x1; px++) {
                float nx = (px + 0.5f - cx) * invRx;
                float d = (sqrtf(nx * nx + ny * ny) - 1.f) * mn;
                float cv = covAA(d);
                if (cv > 0.f) blendPx(px, py, c, cv);
            }
            continue;
        }
        float k2 = 1.f - ny * ny;
        if (k2 <= 0.f) {
            float kout = 1.f + 0.5f / mn;
            float k2o = kout * kout - ny * ny;
            if (k2o <= 0.f) continue;
            float half = rx * sqrtf(k2o) + 1.f;
            int bl = std::max(x0, (int)floorf(cx - half)), br = std::min(x1 - 1, (int)ceilf(cx + half));
            for (int px = bl; px <= br; px++) {
                float nx = (px + 0.5f - cx) * invRx;
                float cv = covAA((sqrtf(nx * nx + ny * ny) - 1.f) * mn);
                if (cv > 0.f) blendPx(px, py, c, cv);
            }
            continue;
        }
        float half = rx * sqrtf(k2);
        // full-coverage interior span: SDF <= -0.5px  ->  k <= 1 - 0.5/mn
        int il = 1, ir = 0; // empty by default
        {
            float kin = 1.f - 0.5f / mn;
            float kk = kin * kin - ny * ny;
            if (kk > 0.f) {
                float halfIn = rx * sqrtf(kk);
                il = (int)ceilf(cx - halfIn - 0.5f);
                ir = (int)floorf(cx + halfIn - 0.5f) + 1;
                int fl = std::max(il, x0), fr = std::min(ir, x1);
                if (fr > fl) {
                    if (opaque) fillSpanOpaque(row, fl, fr, vop);
                    else fillSpanAlpha(row, fl, fr, sr, sg, sb, ia);
                }
            }
        }
        // AA boundary bands (~2px each side)
        int bandL0 = std::max(x0, (int)floorf(cx - half - 2.f)), bandL1 = std::min(x1, il);
        for (int px = bandL0; px < bandL1; px++) {
            float nx = (px + 0.5f - cx) * invRx;
            float cv = covAA((sqrtf(nx * nx + ny * ny) - 1.f) * mn);
            if (cv > 0.f) blendPx(px, py, c, cv);
        }
        int bandR0 = std::max(x0, ir), bandR1 = std::min(x1, (int)ceilf(cx + half + 2.f));
        for (int px = bandR0; px < bandR1; px++) {
            float nx = (px + 0.5f - cx) * invRx;
            float cv = covAA((sqrtf(nx * nx + ny * ny) - 1.f) * mn);
            if (cv > 0.f) blendPx(px, py, c, cv);
        }
    }
}
void fillCircle(float cx, float cy, float r, uint32_t c) { fillEllipse(cx, cy, r, r, c); }

// ellipse signed distance (approx)
static inline float ellipseDist(float px, float py, float cx, float cy, float rx, float ry) {
    float nx = (px - cx) / rx, ny = (py - cy) / ry;
    float k = sqrtf(nx * nx + ny * ny);
    return (k - 1.f) * std::min(rx, ry);
}

void ringEllipse(float cx, float cy, float rx, float ry, float thick, uint32_t c) {
    if (rx <= 0 || ry <= 0) return;
    int x0 = std::max(0, (int)floorf(cx - rx - thick - 1)), x1 = std::min(SW - 1, (int)ceilf(cx + rx + thick + 1));
    int y0 = std::max(0, (int)floorf(cy - ry - thick - 1)), y1 = std::min(SH - 1, (int)ceilf(cy + ry + thick + 1));
    for (int py = y0; py <= y1; py++) {
        for (int px = x0; px <= x1; px++) {
            float d = fabsf(ellipseDist(px + 0.5f, py + 0.5f, cx, cy, std::max(rx, 0.01f), std::max(ry, 0.01f))) - thick * 0.5f;
            float cv = covAA(d);
            if (cv > 0.f) blendPx(px, py, c, cv);
        }
    }
}

void ringArc(float cx, float cy, float rx, float ry, float thick, float a0, float a1, uint32_t c) {
    // angles in radians; draws elliptical arc band between a0 and a1
    int x0 = std::max(0, (int)floorf(cx - rx - thick - 1)), x1 = std::min(SW - 1, (int)ceilf(cx + rx + thick + 1));
    int y0 = std::max(0, (int)floorf(cy - ry - thick - 1)), y1 = std::min(SH - 1, (int)ceilf(cy + ry + thick + 1));
    for (int py = y0; py <= y1; py++) {
        for (int px = x0; px <= x1; px++) {
            float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            float ang = atan2f(dy / std::max(ry, 0.01f), dx / std::max(rx, 0.01f));
            float diff = ang - a0;
            while (diff < 0) diff += 2 * PI;
            float span = a1 - a0;
            while (span < 0) span += 2 * PI;
            if (span >= 2 * PI - 0.001f) span = 2 * PI;
            if (diff > span) continue;
            float d = fabsf(ellipseDist(px + 0.5f, py + 0.5f, cx, cy, std::max(rx, 0.01f), std::max(ry, 0.01f))) - thick * 0.5f;
            float cv = covAA(d);
            if (cv > 0.f) blendPx(px, py, c, cv);
        }
    }
}

void drawLine(float x1, float y1, float x2, float y2, float thick, uint32_t c) {
    int ca = cA(c);
    if (ca <= 0 || thick <= 0.f) return;
    float hw = thick * 0.5f;
    float vx = x2 - x1, vy = y2 - y1;
    float len2 = vx * vx + vy * vy;
    bool seg = len2 > 1e-6f;
    float L = sqrtf(len2);
    float invLen2 = seg ? 1.f / len2 : 0.f;
    float outR = hw + 0.5f, outR2 = outR * outR;
    float inR = hw - 0.5f, inR2 = inR > 0.f ? inR * inR : -1.f;
    float miny = std::min(y1, y2) - outR, maxy = std::max(y1, y2) + outR;
    int y0 = std::max(0, (int)floorf(miny)), y1i = std::min(SH - 1, (int)ceilf(maxy));
    if (gClipOn) { y0 = std::max(y0, gClipY0); y1i = std::min(y1i, gClipY1 - 1); }
    if (y1i < y0) return;
    bool opaque = ca >= 255;
    uint32_t vop = c | 0xFF000000u;
    bool steep = seg && fabsf(vy) > 0.001f;
    float ext = steep ? hw * L / fabsf(vy) + 1.f : 0.f;
    float segMinY = std::min(y1, y2), segMaxY = std::max(y1, y2);
    for (int py = y0; py <= y1i; py++) {
        float yc = py + 0.5f;
        float xa = 1e9f, xb = -1e9f;
        if (steep) {
            float yb = clampf(yc, segMinY, segMaxY);
            float xc = x1 + vx * ((yb - y1) / vy);
            xa = xc - ext; xb = xc + ext;
        } else if (fabsf(yc - y1) <= outR + 0.01f || (seg && yc >= segMinY && yc <= segMaxY)) {
            // horizontal-ish: the whole span between the endpoints
            xa = std::min(x1, x2) - hw - 1.f; xb = std::max(x1, x2) + hw + 1.f;
        }
        float dy1 = yc - y1;
        if (dy1 >= -outR && dy1 <= outR) {
            float w = sqrtf(outR2 - dy1 * dy1);
            xa = std::min(xa, x1 - w); xb = std::max(xb, x1 + w);
        }
        float dy2 = yc - y2;
        if (dy2 >= -outR && dy2 <= outR) {
            float w = sqrtf(outR2 - dy2 * dy2);
            xa = std::min(xa, x2 - w); xb = std::max(xb, x2 + w);
        }
        if (xa > xb) continue;
        int px0 = std::max(0, (int)floorf(xa - 0.5f)), px1 = std::min(SW - 1, (int)ceilf(xb + 0.5f));
        if (gClipOn) { px0 = std::max(px0, gClipX0); px1 = std::min(px1, gClipX1 - 1); }
        if (px1 < px0) continue;
        uint32_t* row = FB + py * SW;
        float wy = yc - y1;
        for (int px = px0; px <= px1; px++) {
            float wx = px + 0.5f - x1;
            float t = seg ? clampf((wx * vx + wy * vy) * invLen2, 0.f, 1.f) : 0.f;
            float dx = wx - vx * t, dyr = wy - vy * t;
            float d2 = dx * dx + dyr * dyr;
            if (d2 >= outR2) continue;
            if (d2 <= inR2) {
                if (opaque) row[px] = vop; else blendPx(px, py, c, 1.f);
                continue;
            }
            float cv = covAA(sqrtf(d2) - hw);
            if (cv <= 0.f) continue;
            if (cv >= 1.f && opaque) row[px] = vop; else blendPx(px, py, c, cv);
        }
    }
}

static bool pointInPoly(const float* pts, int n, float x, float y) {
    bool inside = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float xi = pts[i * 2], yi = pts[i * 2 + 1], xj = pts[j * 2], yj = pts[j * 2 + 1];
        if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi + 1e-12f) + xi)) inside = !inside;
    }
    return inside;
}
void fillPoly(const float* pts, int n, uint32_t c) {
    if (n < 3 || n > 500) return;
    float miny = pts[1], maxy = pts[1];
    for (int i = 1; i < n; i++) { miny = std::min(miny, pts[i * 2 + 1]); maxy = std::max(maxy, pts[i * 2 + 1]); }
    int y0 = std::max(0, (int)floorf(miny - 1)), y1 = std::min(SH - 1, (int)ceilf(maxy + 1));
    if (gClipOn) { y0 = std::max(y0, gClipY0); y1 = std::min(y1, gClipY1 - 1); }
    if (y1 < y0) return;
    // scanline even-odd fill: 2 vertical sub-samples per pixel row, analytic horizontal coverage
    static float xs[512];
    static float cover[SW + 2];
    for (int py = y0; py <= y1; py++) {
        int cx0 = SW, cx1 = -1;
        for (int s = 0; s < 2; s++) {
            float y = py + 0.25f + 0.5f * s;
            int m = 0;
            for (int i = 0, j = n - 1; i < n; j = i++) {
                float xi = pts[i * 2], yi = pts[i * 2 + 1], xj = pts[j * 2], yj = pts[j * 2 + 1];
                if (((yi > y) != (yj > y))) xs[m++] = (xj - xi) * (y - yi) / (yj - yi) + xi;
            }
            if (m < 2) continue;
            std::sort(xs, xs + m);
            if (m & 1) m--;
            for (int k = 0; k < m; k += 2) {
                float xa = std::max(0.f, xs[k]), xb = std::min((float)SW, xs[k + 1]);
                if (xb <= xa) continue;
                int ia = (int)floorf(xa), ib = (int)floorf(xb);
                if (ib >= SW) ib = SW - 1;
                if (ia == ib) {
                    if (cover[ia] == 0.f && ia < cx0) cx0 = ia;
                    cover[ia] += 0.5f * (xb - xa);
                    if (ia > cx1) cx1 = ia;
                } else {
                    if (cover[ia] == 0.f && ia < cx0) cx0 = ia;
                    cover[ia] += 0.5f * ((float)(ia + 1) - xa);
                    if (ia > cx1) cx1 = ia;
                    int pEnd = std::min(ib, SW - 1);
                    for (int p = ia + 1; p < pEnd; p++) {
                        if (cover[p] == 0.f && p < cx0) cx0 = p;
                        cover[p] += 0.5f;
                    }
                    if (ib > cx1) cx1 = ib;
                    if (xb < (float)(ib + 1) && ib < SW) cover[ib] += 0.5f * (xb - (float)ib);
                }
            }
        }
        if (cx1 >= cx0) {
            if (gClipOn) { cx0 = std::max(cx0, gClipX0); cx1 = std::min(cx1, gClipX1 - 1); }
            for (int px = cx0; px <= cx1; px++) {
                float cv = cover[px];
                cover[px] = 0.f;
                if (cv > 0.f) blendPx(px, py, c, cv > 1.f ? 1.f : cv);
            }
            for (int px = std::max(cx0, 0); px <= cx1; px++) cover[px] = 0.f;
        }
        // clear any residual cover outside the processed range (clip safety)
        if (cx1 >= cx0)
            for (int px = 0; px < SW; px++) if (cover[px] != 0.f) cover[px] = 0.f;
    }
}
void fillTriangle(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c) {
    float p[6] = {x1, y1, x2, y2, x3, y3};
    fillPoly(p, 3, c);
}
void glowCircle(float cx, float cy, float r, uint32_t c, float alpha) {
    if (r <= 0.5f || alpha <= 0.f) return;
    int ca = cA(c);
    if (ca <= 0) return;
    static float lut[257];
    static bool init = false;
    if (!init) {
        for (int i = 0; i <= 256; i++) { float d = 1.f - sqrtf((float)i / 256.f); lut[i] = d * d; }
        init = true;
    }
    int x0 = std::max(0, (int)floorf(cx - r)), x1 = std::min(SW - 1, (int)ceilf(cx + r));
    int y0 = std::max(0, (int)floorf(cy - r)), y1 = std::min(SH - 1, (int)ceilf(cy + r));
    if (gClipOn) {
        x0 = std::max(x0, gClipX0); x1 = std::min(x1, gClipX1 - 1);
        y0 = std::max(y0, gClipY0); y1 = std::min(y1, gClipY1 - 1);
    }
    if (x1 < x0 || y1 < y0) return;
    float inv = 1.f / (r * r);
    float amax = alpha * (ca / 255.f);
    uint32_t cr = c & 255u, cg = (c >> 8) & 255u, cb = (c >> 16) & 255u;
    static float dx2[SW];
    for (int px = x0; px <= x1; px++) { float dx = px + 0.5f - cx; dx2[px] = dx * dx * inv; }
    uint32_t vop = c | 0xFF000000u;
    for (int py = y0; py <= y1; py++) {
        float dy = py + 0.5f - cy;
        float dy2 = dy * dy * inv;
        uint32_t* row = FB + py * SW;
        for (int px = x0; px <= x1; px++) {
            float q = dx2[px] + dy2;
            if (q >= 1.f) continue;
            int a = (int)(lut[(int)(q * 256.f)] * amax * 255.f + 0.5f);
            if (a <= 0) continue;
            if (a >= 255) { row[px] = vop; continue; }
            uint32_t d = row[px], ia = (uint32_t)(255 - a);
            uint32_t rr = (((d & 255u) * ia + cr * (uint32_t)a + 127u) * 257u) >> 16;
            uint32_t gg = ((((d >> 8) & 255u) * ia + cg * (uint32_t)a + 127u) * 257u) >> 16;
            uint32_t bb = ((((d >> 16) & 255u) * ia + cb * (uint32_t)a + 127u) * 257u) >> 16;
            row[px] = rr | (gg << 8) | (bb << 16) | 0xFF000000u;
        }
    }
}
void fillHeart(float cx, float cy, float size, uint32_t c) {
    int x0 = std::max(0, (int)floorf(cx - size * 1.4f)), x1 = std::min(SW - 1, (int)ceilf(cx + size * 1.4f));
    int y0 = std::max(0, (int)floorf(cy - size * 1.45f)), y1 = std::min(SH - 1, (int)ceilf(cy + size * 1.4f));
    for (int py = y0; py <= y1; py++) {
        for (int px = x0; px <= x1; px++) {
            float u = (px + 0.5f - cx) / size;
            float v = -(py + 0.5f - cy) / size;
            v += 0.15f;
            float A = u * u + v * v - 1.f;
            float f = A * A * A - u * u * v * v * v;
            float du = 6.f * u * A * A - 2.f * u * v * v * v;
            float dv = 6.f * v * A * A - 3.f * u * u * v * v;
            float g = sqrtf(du * du + dv * dv) + 1e-5f;
            float d = f / g * size;
            float cv = covAA(d);
            if (cv > 0.f) blendPx(px, py, c, cv);
        }
    }
}

void drawSprite(const char* const* rows, int w, int h, float x, float y, int scale, const uint32_t* pal, bool flip) {
    int ox = (int)floorf(x + 0.5f), oy = (int)floorf(y + 0.5f);
    for (int r = 0; r < h; r++) {
        const char* row = rows[r];
        for (int c = 0; c < w; c++) {
            char ch = row[c];
            if (ch == '.' || ch == ' ' || ch == 0) continue;
            uint32_t col = pal[(unsigned char)ch];
            if ((col >> 24) == 0) continue;
            int cc = flip ? (w - 1 - c) : c;
            fillRect((float)(ox + cc * scale), (float)(oy + r * scale), (float)scale, (float)scale, col);
        }
    }
}

// ---------------- text ----------------
namespace {
struct CjkGlyph { uint32_t off[4]; };
static std::vector<uint8_t> gCjkData;
static std::unordered_map<uint32_t, CjkGlyph> gCjkMap;
static int gCjkSizes[4] = {16, 20, 24, 32};
static int gCjkCells[4] = {24, 28, 32, 44};
static int gCjkPad[4] = {4, 4, 4, 6};
static bool gCjkOk = false;

static inline uint32_t utf8Decode(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { i++; return c; }
    int n = 0; uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
    else { i++; return 0xFFFD; }
    if (i + (size_t)n >= s.size()) { i = s.size(); return 0xFFFD; }
    for (int k = 1; k <= n; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    i += (size_t)n + 1;
    return cp;
}
static inline void utf8Append(std::string& out, uint32_t cp) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
}
static inline int cjkSizeIdx(const Font& f, float scale) {
    const FontDef* d = f.d;
    if (d == &FONT_TITLE) {
        int s = (int)std::max(1.f, roundf(scale)) * 8;
        return s <= 16 ? 0 : (s <= 24 ? 2 : 3);
    }
    if (d == &FONT_BODY) return 1;
    if (d == &FONT_SMALL) return 0;
    return 2;
}
static inline int cjkYOff(const Font& f, int sz) {
    const FontDef* d = f.d;
    if (d == &FONT_TITLE) return 0;
    return std::max(0, (d->ascent - sz) / 2);
}
static void drawCjkGlyph(uint32_t cp, float gx, float gy, uint32_t col, float alpha, int si) {
    auto it = gCjkMap.find(cp);
    if (it == gCjkMap.end()) return;
    int sz = gCjkCells[si];
    int pad = gCjkPad[si];
    const uint8_t* bmp = &gCjkData[it->second.off[si]];
    // gx/gy address the em box (size gCjkSizes[si]); the bitmap is padded on every side
    int x0 = (int)floorf(gx + 0.5f) - pad, y0 = (int)floorf(gy + 0.5f) - pad;
    int a0 = cA(col);
    if (a0 <= 0 || alpha <= 0.01f) return;
    float am = (a0 / 255.f) * alpha;
    for (int r = 0; r < sz; r++) {
        const uint8_t* row = bmp + r * sz;
        int y = y0 + r;
        if ((unsigned)y >= (unsigned)SH) continue;
        if (gClipOn && (y < gClipY0 || y >= gClipY1)) continue;
        for (int c = 0; c < sz; c++) {
            uint8_t a = row[c];
            if (!a) continue;
            int x = x0 + c;
            if ((unsigned)x >= (unsigned)SW) continue;
            if (gClipOn && (x < gClipX0 || x >= gClipX1)) continue;
            blendPx(x, y, col, (a / 255.f) * am);
        }
    }
}
static bool isClosingPunct(uint32_t cp) {
    switch (cp) {
        case 0xFF0C: case 0x3002: case 0xFF01: case 0xFF1F: case 0xFF1B: case 0xFF1A:
        case 0x3001: case 0xFF09: case 0x300B: case 0x300D: case 0x300F: case 0x201D: case 0x2019:
        case 0x2026: case 0x2014: case 0xFF05: case 0x00B7: case 0x3003:
            return true;
    }
    return false;
}
static bool isOpeningPunct(uint32_t cp) {
    switch (cp) {
        case 0xFF08: case 0x300A: case 0x300C: case 0x300E: case 0x201C: case 0x2018:
            return true;
    }
    return false;
}
} // namespace

bool cjkLoad(const uint8_t* data, int bytes) {
    gCjkOk = false;
    if (!data || bytes < 44) return false;
    if (memcmp(data, "UTCJK2", 6) != 0) return false;
    uint32_t cnt = 0, sizes[4] = {0, 0, 0, 0}, cells[4] = {0, 0, 0, 0};
    memcpy(&cnt, data + 8, 4);
    memcpy(sizes, data + 12, 16);
    memcpy(cells, data + 28, 16);
    size_t walk = 44;
    for (uint32_t i = 0; i < cnt; i++) {
        walk += 4;
        for (int k = 0; k < 4; k++) walk += (size_t)cells[k] * cells[k];
    }
    if (walk > (size_t)bytes) return false;
    for (int k = 0; k < 4; k++) {
        if (cells[k] < sizes[k] || cells[k] > 96 || sizes[k] <= 0) return false;
        gCjkSizes[k] = (int)sizes[k];
        gCjkCells[k] = (int)cells[k];
        gCjkPad[k] = (int)((cells[k] - sizes[k]) / 2);
    }
    gCjkData.assign(data, data + bytes);
    gCjkMap.clear();
    gCjkMap.reserve(cnt * 2 + 16);
    size_t p = 44;
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t cp = 0;
        memcpy(&cp, &gCjkData[p], 4); p += 4;
        CjkGlyph gl;
        for (int k = 0; k < 4; k++) {
            gl.off[k] = (uint32_t)p;
            p += (size_t)gCjkCells[k] * gCjkCells[k];
        }
        gCjkMap[cp] = gl;
    }
    gCjkOk = true;
    return true;
}
bool cjkReady() { return gCjkOk; }

int textChars(const std::string& s) {
    int n = 0; size_t i = 0;
    while (i < s.size()) { utf8Decode(s, i); n++; }
    return n;
}

float textWidth(const Font& f, const std::string& s, float scale) {
    const std::string txt = (gLang == 1) ? T(s) : s;
    float best = 0.f, cur = 0.f;
    int si = cjkSizeIdx(f, scale);
    int sz = gCjkSizes[si];
    size_t i = 0;
    while (i < txt.size()) {
        uint32_t cp = utf8Decode(txt, i);
        if (cp == '\n') { best = std::max(best, cur); cur = 0.f; continue; }
        if (cp < 32 || cp == 127) continue;
        if (cp < 128) cur += f.d->adv[cp - 32] * scale;
        else if (gCjkMap.find(cp) != gCjkMap.end()) cur += sz + 1.f;
        else cur += f.d->adv['?' - 32] * scale;
    }
    return std::max(best, cur);
}

float drawText(const Font& f, const std::string& s, float x, float y, uint32_t color, float scale,
               int maxChars, int align, float alpha) {
    const FontDef* d = f.d;
    const std::string txt = (gLang == 1) ? T(s) : s;
    int lineH = d->lineH;
    float penY = y;
    int budget = maxChars < 0 ? 0x3FFFFFFF : maxChars;
    int si = cjkSizeIdx(f, scale);
    int sz = gCjkSizes[si];
    int yOff = cjkYOff(f, sz);
    int sc = (int)std::max(1.f, roundf(scale));
    uint32_t col = fadeC(color, alpha);
    size_t i0 = 0;
    while (true) {
        size_t nl = txt.find('\n', i0);
        bool last = (nl == std::string::npos);
        std::string line = txt.substr(i0, last ? std::string::npos : nl - i0);
        float w = textWidth(f, line, scale);
        float sx = x;
        if (align == 1) sx = x - w * 0.5f;
        else if (align == 2) sx = x - w;
        sx = floorf(sx + 0.5f);
        float px0 = sx;
        int gy = (int)floorf(penY + 0.5f);
        size_t i = 0;
        while (i < line.size() && budget > 0) {
            uint32_t cp = utf8Decode(line, i);
            if (cp < 32 || cp == 127) continue;
            if (cp < 128 || gCjkMap.find(cp) == gCjkMap.end()) {
                if (cp >= 128) cp = '?';
                int gi = (int)cp - 32;
                int adv = d->adv[gi];
                if (cp != ' ') {
                    const uint32_t* bits = d->bits + gi * lineH;
                    int gx = (int)px0;
                    int colA = cA(col);
                    uint32_t vop = col | 0xFF000000u;
                    for (int r = 0; r < lineH; r++) {
                        uint32_t v = bits[r];
                        if (!v) continue;
                        int y = gy + r * sc;
                        int cy0 = std::max(y, 0), cy1 = std::min(y + sc, SH);
                        if (gClipOn) { cy0 = std::max(cy0, gClipY0); cy1 = std::min(cy1, gClipY1); }
                        if (cy1 <= cy0) continue;
                        int c = 0;
                        while (c < adv) {
                            if (!(v & (1u << c))) { c++; continue; }
                            int c0 = c;
                            while (c < adv && (v & (1u << c))) c++;
                            int bx0 = gx + c0 * sc, bx1 = gx + c * sc;
                            int cx0 = std::max(bx0, 0), cx1 = std::min(bx1, SW);
                            if (gClipOn) { cx0 = std::max(cx0, gClipX0); cx1 = std::min(cx1, gClipX1); }
                            if (cx1 <= cx0) continue;
                            for (int yy = cy0; yy < cy1; yy++) {
                                uint32_t* r2 = FB + yy * SW;
                                if (colA >= 255) fillSpanOpaque(r2, cx0, cx1, vop);
                                else for (int xx = cx0; xx < cx1; xx++) blendPx(xx, yy, col, 1.f);
                            }
                        }
                    }
                }
                px0 += adv * scale;
            } else {
                drawCjkGlyph(cp, px0, penY + yOff, color, alpha, si);
                px0 += sz + 1.f;
            }
            budget--;
        }
        budget -= 1; // newline
        if (last) break;
        i0 = nl + 1;
        penY += lineH * scale * 0.92f;
    }
    return penY + lineH * scale;
}

float drawTextShadow(const Font& f, const std::string& s, float x, float y, uint32_t color, uint32_t shadow,
                     float scale, int maxChars, int align, float alpha, float off) {
    drawText(f, s, x + off, y + off, shadow, scale, maxChars, align, alpha * (cA(shadow) / 255.f));
    return drawText(f, s, x, y, color, scale, maxChars, align, alpha);
}

TextBlock makeText(const Font& f, const std::string& text, float maxW, float scale) {
    TextBlock tb;
    tb.font = &f;
    tb.scale = scale;
    const std::string src = (gLang == 1) ? T(text) : text;
    std::vector<std::string> paras;
    {
        std::string cur;
        for (char c : src) {
            if (c == '\r') continue;
            if (c == '\n') { paras.push_back(cur); cur.clear(); }
            else cur += c;
        }
        paras.push_back(cur);
    }
    auto fits = [&](const std::string& s) { return textWidth(f, s, scale) <= maxW + 0.01f; };
    for (const auto& para : paras) {
        if (para.empty()) { tb.lines.push_back(""); continue; }
        // Tokens are single CJK glyphs (with attached punctuation) or whole ASCII words.
        // A space is only kept where the source had one: Chinese text is laid out glyph by
        // glyph with no gaps, while English words keep their normal spacing.  This also keeps
        // the line's code-point count equal to the source, so typewriter reveals never stop
        // early and clip the tail of a dialogue line.
        struct Tok { std::string s; bool sp = false; };
        std::vector<Tok> toks;
        bool pendingSpace = false;
        std::string pendingOpen;
        bool openSp = false;
        size_t i = 0;
        while (i < para.size()) {
            uint32_t cp = utf8Decode(para, i);
            if (cp == ' ') { pendingSpace = true; continue; }
            if (cp < 128) {
                std::string w = pendingOpen;
                bool sp = pendingOpen.empty() ? (pendingSpace && !toks.empty()) : openSp;
                pendingOpen.clear(); openSp = false;
                utf8Append(w, cp);
                while (i < para.size() && (unsigned char)para[i] != ' ' && (unsigned char)para[i] < 0x80) {
                    uint32_t c2 = utf8Decode(para, i);
                    utf8Append(w, c2);
                }
                toks.push_back({w, sp});
                pendingSpace = false;
            } else {
                std::string w;
                utf8Append(w, cp);
                if (isClosingPunct(cp)) {
                    if (!pendingOpen.empty()) pendingOpen += w;
                    else if (!toks.empty() && !pendingSpace) toks.back().s += w;
                    else if (!toks.empty()) toks.push_back({w, true});
                    else toks.push_back({w, false});
                    pendingSpace = false;
                } else if (isOpeningPunct(cp)) {
                    if (pendingOpen.empty()) openSp = pendingSpace && !toks.empty();
                    pendingOpen += w;
                    pendingSpace = false;
                } else {
                    bool sp = pendingOpen.empty() ? (pendingSpace && !toks.empty()) : openSp;
                    if (!pendingOpen.empty()) { w = pendingOpen + w; pendingOpen.clear(); openSp = false; }
                    toks.push_back({w, sp});
                    pendingSpace = false;
                }
            }
        }
        if (!pendingOpen.empty()) {
            if (!toks.empty()) toks.back().s += pendingOpen;
            else toks.push_back({pendingOpen, false});
        }
        std::string line;
        for (auto& tk : toks) {
            std::string word = tk.s;
            std::string cand = line.empty() ? word : (line + (tk.sp ? " " : "") + word);
            if (fits(cand)) { line = cand; continue; }
            if (!line.empty()) { tb.lines.push_back(line); line.clear(); }
            if (fits(word)) { line = word; continue; }
            std::string cur;
            size_t k = 0;
            while (k < word.size()) {
                uint32_t cp = utf8Decode(word, k);
                std::string chs;
                utf8Append(chs, cp);
                if (!cur.empty() && !fits(cur + chs)) { tb.lines.push_back(cur); cur.clear(); }
                cur += chs;
            }
            line = cur;
        }
        if (!line.empty()) tb.lines.push_back(line);
    }
    tb.totalChars = 0;
    for (size_t i = 0; i < tb.lines.size(); i++) tb.totalChars += textChars(tb.lines[i]) + 1;
    return tb;
}

float blockHeight(const TextBlock& tb, float lineH) {
    if (lineH <= 0.f) lineH = tb.font->d->lineH * tb.scale * 0.92f;
    return lineH * (float)tb.lines.size();
}

float drawBlock(const TextBlock& tb, float x, float y, uint32_t color, int maxChars, int align, float lineH, float alpha) {
    const Font& f = *tb.font;
    if (lineH <= 0.f) lineH = f.d->lineH * tb.scale * 0.92f;
    int budget = maxChars < 0 ? 0x3FFFFFFF : maxChars;
    float py = y;
    for (size_t i = 0; i < tb.lines.size(); i++) {
        const std::string& line = tb.lines[i];
        if (budget <= 0) break;
        int lc = textChars(line);
        drawText(f, line, x, py, color, tb.scale, std::min(budget, lc), align, alpha);
        budget -= lc + 1;
        py += lineH;
    }
    return py;
}
