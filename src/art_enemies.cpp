// art_enemies.cpp - procedural vector-pixel artwork for the minor monsters.
// Each monster is drawn around (cx, footY); heights stay under ~130 px so they fit above the box.
#include "art.h"

namespace {
inline uint32_t outl() { return C(26, 18, 36); }

inline void oe(float cx, float cy, float rx, float ry, uint32_t fill, float ow = 2.2f) {
    fillEllipse(cx, cy, rx + ow, ry + ow, outl());
    fillEllipse(cx, cy, rx, ry, fill);
}
inline void orr(float x, float y, float w, float h, float r, uint32_t fill, float ow = 2.2f) {
    fillRoundRect(x - ow, y - ow, w + 2 * ow, h + 2 * ow, r + ow, outl());
    fillRoundRect(x, y, w, h, r, fill);
}
inline void opoly(const float* pts, int n, uint32_t fill, float ow = 2.2f) {
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        drawLine(pts[i * 2], pts[i * 2 + 1], pts[j * 2], pts[j * 2 + 1], ow * 2.f, outl());
    }
    fillPoly(pts, n, fill);
}

// ---------------------------------------------------------------- Froggit
void drawFroggit(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 2.6f) * 3.f * s;
    oe(cx - 30.f * s, fy - 6.f * s, 15.f * s, 8.f * s, K(96, 170, 84));
    oe(cx + 30.f * s, fy - 6.f * s, 15.f * s, 8.f * s, K(96, 170, 84));
    oe(cx, y - 32.f * s, 46.f * s, 33.f * s, K(112, 190, 96));
    fillEllipse(cx, y - 21.f * s, 29.f * s, 21.f * s, K(214, 240, 176));
    oe(cx - 23.f * s, y - 64.f * s, 16.f * s, 16.f * s, K(112, 190, 96));
    oe(cx + 23.f * s, y - 64.f * s, 16.f * s, 16.f * s, K(112, 190, 96));
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 23.f * s, ey = y - 63.f * s;
        if (expr == 1) {
            ringArc(ex, ey, 7.f * s, 6.f * s, 2.6f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        } else {
            fillCircle(ex, ey, 8.5f * s, C(252, 252, 246));
            fillCircle(ex + sd * 1.5f * s, ey + 1.5f * s, 5.f * s, C(26, 22, 34));
            fillCircle(ex + sd * 1.5f * s - 1.8f * s, ey - 1.f * s, 1.8f * s, C(255, 255, 255));
        }
    }
    if (expr == 2) fillEllipse(cx, y - 34.f * s, 15.f * s, 8.f * s, C(44, 26, 40));
    else ringArc(cx, y - 36.f * s, 27.f * s, 15.f * s, 3.0f * s, 0.18f, PI - 0.18f, C(30, 44, 34));
    fillEllipse(cx - 35.f * s, y - 34.f * s, 7.f * s, 4.5f * s, C(244, 150, 160, 150));
    fillEllipse(cx + 35.f * s, y - 34.f * s, 7.f * s, 4.5f * s, C(244, 150, 160, 150));
}

// ---------------------------------------------------------------- Whimsun
void drawWhimsun(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float cy = fy - 68.f * s + sinf(t * 3.f) * 5.f * s;
    float flap = sinf(t * 9.f) * 4.f * s;
    // wings
    for (int sd = -1; sd <= 1; sd += 2) {
        fillEllipse(cx + sd * 34.f * s, cy - 18.f * s - flap, 25.f * s, 32.f * s, outl());
        fillEllipse(cx + sd * 34.f * s, cy - 18.f * s - flap, 22.f * s, 29.f * s, fadeC(K(250, 242, 222), 0.92f));
        fillEllipse(cx + sd * 27.f * s, cy + 16.f * s + flap, 17.f * s, 21.f * s, outl());
        fillEllipse(cx + sd * 27.f * s, cy + 16.f * s + flap, 14.5f * s, 18.5f * s, fadeC(K(244, 232, 204), 0.92f));
        fillEllipse(cx + sd * 38.f * s, cy - 24.f * s - flap, 9.f * s, 12.f * s, C(255, 250, 235, 110));
    }
    // fluffy collar
    for (int i = 0; i < 5; i++) {
        float a = PI * (0.15f + i * 0.175f);
        oe(cx + cosf(a) * 15.f * s, cy + 8.f * s + sinf(a) * 7.f * s, 7.f * s, 7.f * s, K(236, 224, 196));
    }
    oe(cx, cy + 12.f * s, 15.f * s, 24.f * s, K(226, 214, 188));
    oe(cx, cy - 14.f * s, 19.f * s, 18.f * s, K(242, 232, 208));
    // antennae
    for (int sd = -1; sd <= 1; sd += 2) {
        drawLine(cx + sd * 7.f * s, cy - 29.f * s, cx + sd * 15.f * s, cy - 44.f * s, 2.2f * s, outl());
        fillEllipse(cx + sd * 17.f * s, cy - 46.f * s, 3.4f * s, 3.4f * s, outl());
        fillEllipse(cx + sd * 17.f * s, cy - 46.f * s, 2.f * s, 2.f * s, K(244, 210, 120));
    }
    // face
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 8.f * s, ey = cy - 15.f * s;
        if (expr == 1) {
            ringArc(ex, ey + 1.f * s, 5.f * s, 4.5f * s, 2.2f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        } else {
            fillEllipse(ex, ey, 4.6f * s, 5.8f * s, C(30, 22, 34));
            fillCircle(ex - 1.4f * s, ey - 1.8f * s, 1.6f * s, C(255, 255, 255));
            if (expr != 2) fillEllipse(ex + sd * 1.f * s, ey + 7.5f * s, 1.8f * s, 3.f * s, C(140, 206, 250, 210));
        }
    }
    if (expr == 2) fillEllipse(cx, cy - 4.f * s, 4.f * s, 3.2f * s, C(60, 30, 44));
    else ringArc(cx, cy - 7.f * s, 4.5f * s, 3.4f * s, 1.8f * s, PI + 0.55f, 2.f * PI - 0.55f, outl());
    // little hands
    oe(cx - 20.f * s, cy + 14.f * s, 5.f * s, 6.f * s, K(226, 214, 188));
    oe(cx + 20.f * s, cy + 14.f * s, 5.f * s, 6.f * s, K(226, 214, 188));
}

// ---------------------------------------------------------------- Loox
void drawLoox(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float cy = fy - 62.f * s + sinf(t * 2.4f) * 3.f * s;
    oe(cx - 17.f * s, fy - 8.f * s, 11.f * s, 7.f * s, K(126, 86, 186));
    oe(cx + 17.f * s, fy - 8.f * s, 11.f * s, 7.f * s, K(126, 86, 186));
    // side arms
    for (int sd = -1; sd <= 1; sd += 2) {
        drawLine(cx + sd * 36.f * s, cy + 6.f * s, cx + sd * 51.f * s, cy + 18.f * s + sinf(t * 4.f + sd) * 3.f * s, 4.5f * s, outl());
        drawLine(cx + sd * 36.f * s, cy + 6.f * s, cx + sd * 51.f * s, cy + 18.f * s + sinf(t * 4.f + sd) * 3.f * s, 2.f * s, K(126, 86, 186));
    }
    oe(cx, cy, 40.f * s, 38.f * s, K(152, 104, 214));
    fillEllipse(cx, cy, 27.f * s, 25.f * s, K(238, 224, 255));
    ringEllipse(cx, cy, 27.f * s, 25.f * s, 2.2f * s, outl());
    if (expr == 1) {
        // happy squint
        ringArc(cx, cy - 2.f * s, 13.f * s, 11.f * s, 3.4f * s, 0.2f, PI - 0.2f, outl());
        fillCircle(cx, cy + 1.f * s, 5.f * s, C(44, 24, 66));
    } else {
        float look = expr == 2 ? -4.f * s : 2.f * s;
        fillCircle(cx + look, cy + 1.f * s, 14.f * s, C(48, 26, 72));
        fillCircle(cx + look - 4.f * s, cy - 4.f * s, 4.6f * s, C(255, 255, 255));
        fillCircle(cx + look + 5.f * s, cy + 5.f * s, 2.2f * s, C(200, 170, 255, 180));
    }
    if (expr == 2) {
        drawLine(cx - 26.f * s, cy - 26.f * s, cx - 6.f * s, cy - 18.f * s, 4.f * s, outl());
        drawLine(cx + 26.f * s, cy - 26.f * s, cx + 6.f * s, cy - 18.f * s, 4.f * s, outl());
    } else {
        // a few stubby eyelashes on top
        for (int i = -1; i <= 1; i++) drawLine(cx + i * 10.f * s, cy - 37.f * s, cx + i * 12.f * s, cy - 45.f * s, 2.4f * s, outl());
    }
}

// ---------------------------------------------------------------- Vegetoid
void drawVegetoid(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 2.1f) * 2.f * s;
    // leaves
    for (int i = 0; i < 4; i++) {
        float a = -PI * 0.5f + (i - 1.5f) * 0.55f + sinf(t * 1.8f + i) * 0.06f;
        float lx = cx + cosf(a) * 30.f * s, ly = y - 86.f * s + sinf(a) * 26.f * s;
        fillEllipse(lx, ly, 12.f * s, 22.f * s, outl());
        fillEllipse(lx, ly, 9.5f * s, 19.f * s, K(88, 172, 96));
    }
    oe(cx - 24.f * s, fy - 8.f * s, 13.f * s, 8.f * s, K(150, 112, 72));
    oe(cx + 24.f * s, fy - 8.f * s, 13.f * s, 8.f * s, K(150, 112, 72));
    // body
    fillEllipse(cx, y - 46.f * s, 32.f * s, 40.f * s, outl());
    fillEllipse(cx, y - 46.f * s, 29.5f * s, 37.5f * s, K(248, 242, 222));
    fillEllipse(cx, y - 12.f * s, 17.f * s, 13.f * s, K(236, 228, 204));
    // root rings
    for (int i = 0; i < 3; i++)
        drawLine(cx - 22.f * s, y - 30.f * s + i * 8.f * s, cx + 22.f * s, y - 30.f * s + i * 8.f * s, 1.4f * s, C(214, 204, 176, 160));
    // arms
    oe(cx - 33.f * s, y - 46.f * s, 7.f * s, 14.f * s, K(248, 242, 222));
    oe(cx + 33.f * s, y - 46.f * s, 7.f * s, 14.f * s, K(248, 242, 222));
    // face
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 11.f * s, ey = y - 56.f * s;
        if (expr == 1) {
            ringArc(ex, ey + 1.f * s, 5.f * s, 4.4f * s, 2.2f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        } else {
            fillEllipse(ex, ey, 4.2f * s, 5.8f * s, C(32, 26, 28));
            fillCircle(ex - 1.3f * s, ey - 1.8f * s, 1.4f * s, C(255, 255, 255));
        }
    }
    if (expr == 2) fillEllipse(cx, y - 44.f * s, 7.f * s, 5.f * s, C(90, 40, 40));
    else ringArc(cx, y - 46.f * s, 7.f * s, 5.f * s, 2.2f * s, 0.2f, PI - 0.2f, outl());
    fillEllipse(cx - 21.f * s, y - 49.f * s, 4.5f * s, 2.8f * s, C(240, 150, 150, 130));
    fillEllipse(cx + 21.f * s, y - 49.f * s, 4.5f * s, 2.8f * s, C(240, 150, 150, 130));
}

// ---------------------------------------------------------------- Migosp
void drawMigosp(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 3.1f) * 2.f * s;
    for (int sd = -1; sd <= 1; sd += 2) {
        drawLine(cx + sd * 7.f * s, y - 96.f * s, cx + sd * 21.f * s, y - 118.f * s, 2.4f * s, outl());
        fillCircle(cx + sd * 22.f * s, y - 120.f * s, 4.f * s, outl());
        fillCircle(cx + sd * 22.f * s, y - 120.f * s, 2.2f * s, K(238, 206, 108));
    }
    // legs
    for (int i = -1; i <= 1; i += 2) {
        oe(cx + i * 10.f * s, fy - 7.f * s, 7.f * s, 6.f * s, K(74, 126, 72));
        oe(cx + i * 22.f * s, fy - 7.f * s, 6.f * s, 6.f * s, K(74, 126, 72));
    }
    oe(cx, y - 46.f * s, 22.f * s, 29.f * s, K(92, 152, 86));
    fillEllipse(cx, y - 42.f * s, 13.f * s, 21.f * s, K(160, 206, 130));
    // arms
    oe(cx - 28.f * s, y - 50.f * s, 6.f * s, 11.f * s, K(92, 152, 86));
    oe(cx + 28.f * s, y - 50.f * s, 6.f * s, 11.f * s, K(92, 152, 86));
    oe(cx, y - 82.f * s, 21.f * s, 19.f * s, K(110, 174, 98));
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 9.f * s, ey = y - 84.f * s;
        if (expr == 1) {
            ringArc(ex, ey + 1.f * s, 5.5f * s, 4.6f * s, 2.2f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        } else {
            fillCircle(ex, ey, 6.f * s, C(250, 250, 242));
            fillCircle(ex + sd * 1.2f * s, ey + 0.8f * s, 3.1f * s, C(28, 22, 32));
            fillCircle(ex + sd * 1.2f * s - 1.1f * s, ey - 0.8f * s, 1.1f * s, C(255, 255, 255));
            if (expr == 2) drawLine(ex - sd * 7.f * s, ey - 8.f * s, ex + sd * 6.f * s, ey - 4.f * s, 2.6f * s, outl());
        }
    }
    if (expr == 2) fillEllipse(cx, y - 74.f * s, 6.f * s, 4.5f * s, C(44, 24, 36));
    else ringArc(cx, y - 75.f * s, 7.f * s, 5.f * s, 2.0f * s, 0.25f, PI - 0.25f, outl());
}

// ---------------------------------------------------------------- Moldsmal
void drawMoldsmal(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float wob = sinf(t * 2.3f) * 4.f * s;
    float y = fy + wob * 0.35f;
    fillEllipse(cx, y - 30.f * s, 50.f * s, 34.f * s, outl());
    fillEllipse(cx, y - 54.f * s + wob * 0.4f, 30.f * s, 24.f * s, outl());
    fillEllipse(cx - 4.f * s, y - 30.f * s, 47.f * s, 31.f * s, K(238, 208, 120));
    fillEllipse(cx, y - 55.f * s + wob * 0.4f, 28.f * s, 21.f * s, K(244, 220, 136));
    fillEllipse(cx - 16.f * s, y - 58.f * s, 13.f * s, 7.f * s, C(255, 246, 190, 170));
    // bubbles
    for (int i = 0; i < 5; i++) {
        float bx = cx - 34.f * s + i * 17.f * s + sinf(t * 1.7f + i) * 3.f * s;
        float by = y - 26.f * s - (i % 2) * 15.f * s;
        fillCircle(bx, by, (2.2f + (i % 3) * 1.1f) * s, K(212, 178, 92));
    }
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 14.f * s, ey = y - 40.f * s;
        if (expr == 1) ringArc(ex, ey + 1.f * s, 5.f * s, 4.f * s, 2.2f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        else if (expr == 2) {
            fillEllipse(ex, ey, 5.f * s, 3.4f * s, outl());
            fillCircle(ex, ey, 2.f * s, C(255, 244, 200));
        } else fillCircle(ex, ey, 3.6f * s, outl());
    }
    if (expr == 2) fillEllipse(cx, y - 29.f * s, 6.f * s, 5.f * s, C(70, 44, 30));
    else fillCircle(cx, y - 30.f * s, 3.f * s, outl());
}

// ---------------------------------------------------------------- Snowdrake
void drawSnowdrake(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 3.f) * 3.f * s;
    // tail feathers
    float tf[8] = {cx - 24.f * s, y - 46.f * s, cx - 48.f * s, y - 56.f * s, cx - 42.f * s, y - 34.f * s, cx - 24.f * s, y - 32.f * s};
    opoly(tf, 4, K(88, 146, 210));
    // legs
    for (int sd = -1; sd <= 1; sd += 2) {
        drawLine(cx + sd * 10.f * s, y - 16.f * s, cx + sd * 12.f * s, fy - 2.f * s, 3.2f * s, outl());
        drawLine(cx + sd * 12.f * s, fy - 2.f * s, cx + sd * 22.f * s, fy - 2.f * s, 2.6f * s, outl());
        drawLine(cx + sd * 12.f * s, fy - 2.f * s, cx + sd * 4.f * s, fy - 2.f * s, 2.6f * s, outl());
    }
    oe(cx, y - 40.f * s, 30.f * s, 28.f * s, K(124, 184, 234));
    fillEllipse(cx - 4.f * s, y - 34.f * s, 19.f * s, 17.f * s, K(236, 246, 255));
    oe(cx - 28.f * s, y - 42.f * s, 11.f * s, 19.f * s, K(90, 148, 212));
    // ice crest
    for (int i = 0; i < 3; i++) {
        float bx = cx - 12.f * s + i * 11.f * s, by = y - 90.f * s + (i % 2) * 4.f * s;
        float pts[6] = {bx - 6.f * s, y - 84.f * s, bx + 3.f * s, by - 16.f * s, bx + 7.f * s, y - 84.f * s};
        opoly(pts, 3, K(232, 248, 255));
    }
    oe(cx + 4.f * s, y - 76.f * s, 22.f * s, 20.f * s, K(140, 198, 242));
    // beak
    float bk[6] = {cx + 20.f * s, y - 78.f * s, cx + 40.f * s, y - 72.f * s, cx + 20.f * s, y - 66.f * s};
    opoly(bk, 3, K(250, 172, 70));
    // eye
    if (expr == 1) {
        ringArc(cx + 9.f * s, y - 80.f * s, 5.f * s, 4.f * s, 2.2f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
    } else {
        fillCircle(cx + 9.f * s, y - 80.f * s, 5.f * s, C(250, 250, 246));
        fillCircle(cx + 10.5f * s, y - 79.f * s, 3.f * s, C(28, 22, 34));
        fillCircle(cx + 9.3f * s, y - 80.6f * s, 1.1f * s, C(255, 255, 255));
        if (expr == 2) drawLine(cx + 2.f * s, y - 89.f * s, cx + 16.f * s, y - 84.f * s, 2.6f * s, outl());
    }
    // snow crystals
    for (int i = 0; i < 4; i++) {
        float sx = cx + (i % 2 ? 48.f : -52.f) * s;
        float sy = y - (26.f + i * 17.f) * s + sinf(t * 2.f + i * 1.7f) * 5.f * s;
        float a = 0.55f + 0.35f * sinf(t * 4.f + i);
        uint32_t c = C(255, 255, 255, (int)(230 * a));
        fillRect(sx - 6.f * s, sy - 1.f * s, 12.f * s, 2.f * s, c);
        fillRect(sx - 1.f * s, sy - 6.f * s, 2.f * s, 12.f * s, c);
    }
}

// ---------------------------------------------------------------- Icecap
void drawIcecap(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 2.5f) * 2.5f * s;
    oe(cx - 17.f * s, fy - 6.f * s, 12.f * s, 7.f * s, K(78, 124, 178));
    oe(cx + 17.f * s, fy - 6.f * s, 12.f * s, 7.f * s, K(78, 124, 178));
    oe(cx, y - 38.f * s, 32.f * s, 36.f * s, K(168, 214, 246));
    fillEllipse(cx, y - 30.f * s, 19.f * s, 23.f * s, K(214, 238, 255));
    // tiny face
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 10.f * s, ey = y - 42.f * s;
        if (expr == 1) ringArc(ex, ey + 1.f * s, 4.5f * s, 3.8f * s, 2.f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        else {
            fillCircle(ex, ey, 3.4f * s, C(24, 28, 44));
            fillCircle(ex - 1.f * s, ey - 1.f * s, 1.f * s, C(255, 255, 255));
            if (expr == 2) drawLine(ex - sd * 5.f * s, ey - 6.f * s, ex + sd * 5.f * s, ey - 3.f * s, 2.2f * s, outl());
        }
    }
    if (expr == 2) fillEllipse(cx, y - 32.f * s, 5.f * s, 4.f * s, C(30, 36, 60));
    else ringArc(cx, y - 33.f * s, 4.5f * s, 3.2f * s, 1.8f * s, PI + 0.5f, 2.f * PI - 0.5f, outl());
    // big snow cap
    orr(cx - 33.f * s, y - 112.f * s, 66.f * s, 54.f * s, 26.f * s, K(238, 248, 255));
    oe(cx, y - 64.f * s, 43.f * s, 12.f * s, K(250, 253, 255));
    fillEllipse(cx - 12.f * s, y - 98.f * s, 15.f * s, 6.f * s, C(255, 255, 255, 180));
    fillCircle(cx + 36.f * s, y - 68.f * s, 8.f * s, outl());
    fillCircle(cx + 36.f * s, y - 68.f * s, 6.f * s, K(226, 242, 255));
    // frost puffs
    for (int i = 0; i < 3; i++) {
        float fx = cx + (38.f + i * 8.f) * s + sinf(t * 2.f + i) * 3.f * s;
        float fy2 = y - (32.f - i * 8.f) * s;
        fillCircle(fx, fy2, (3.2f + i * 0.7f) * s, C(230, 246, 255, 130 - i * 30));
    }
}

// ---------------------------------------------------------------- Jerry
void drawJerry(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 2.7f) * 3.f * s;
    oe(cx - 17.f * s, fy - 6.f * s, 12.f * s, 7.f * s, K(94, 148, 142));
    oe(cx + 17.f * s, fy - 6.f * s, 12.f * s, 7.f * s, K(94, 148, 142));
    oe(cx - 32.f * s, y - 36.f * s, 6.f * s, 11.f * s, K(126, 180, 170));
    oe(cx + 32.f * s, y - 36.f * s, 6.f * s, 11.f * s, K(126, 180, 170));
    oe(cx, y - 35.f * s, 33.f * s, 32.f * s, K(126, 180, 170));
    fillEllipse(cx, y - 27.f * s, 20.f * s, 18.f * s, K(206, 232, 216));
    // little curly tuft
    fillCircle(cx - 7.f * s, y - 67.f * s, 5.f * s, outl());
    fillCircle(cx - 7.f * s, y - 67.f * s, 3.f * s, K(126, 180, 170));
    fillCircle(cx + 7.f * s, y - 68.f * s, 5.f * s, outl());
    fillCircle(cx + 7.f * s, y - 68.f * s, 3.f * s, K(126, 180, 170));
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 12.f * s, ey = y - 47.f * s;
        if (expr == 1) ringArc(ex, ey + 1.f * s, 5.5f * s, 4.6f * s, 2.2f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        else {
            fillCircle(ex, ey, 6.4f * s, C(252, 252, 246));
            fillCircle(ex + sd * 1.f * s, ey + 1.f * s, 3.4f * s, C(26, 24, 30));
            fillCircle(ex + sd * 1.f * s - 1.2f * s, ey - 0.8f * s, 1.2f * s, C(255, 255, 255));
        }
    }
    if (expr == 2) fillEllipse(cx, y - 37.f * s, 9.f * s, 7.f * s, C(48, 30, 40));
    else ringArc(cx, y - 38.f * s, 14.f * s, 9.f * s, 2.8f * s, 0.25f, PI - 0.25f, outl());
    fillEllipse(cx - 22.f * s, y - 42.f * s, 5.f * s, 3.f * s, C(240, 160, 150, 130));
    fillEllipse(cx + 22.f * s, y - 42.f * s, 5.f * s, 3.f * s, C(240, 160, 150, 130));
}

// ---------------------------------------------------------------- Doggo
void drawDoggo(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 2.2f) * 1.5f * s;
    // daggers held at both sides
    for (int sd = -1; sd <= 1; sd += 2) {
        float hx = cx + sd * 34.f * s, hy = y - 48.f * s;
        drawLine(hx, hy, hx + sd * 9.f * s, hy - 32.f * s, 5.f * s, outl());
        drawLine(hx, hy, hx + sd * 9.f * s, hy - 30.f * s, 2.6f * s, K(206, 220, 238));
        drawLine(hx - sd * 2.f * s, hy + 3.f * s, hx + sd * 2.f * s, hy + 3.f * s, 4.f * s, C(46, 34, 40));
    }
    oe(cx - 16.f * s, fy - 6.f * s, 13.f * s, 7.f * s, K(224, 234, 246));
    oe(cx + 16.f * s, fy - 6.f * s, 13.f * s, 7.f * s, K(224, 234, 246));
    oe(cx, y - 36.f * s, 26.f * s, 29.f * s, K(222, 234, 248));
    fillEllipse(cx, y - 32.f * s, 15.f * s, 19.f * s, K(196, 216, 240));
    // guard collar
    orr(cx - 18.f * s, y - 54.f * s, 36.f * s, 9.f * s, 4.f * s, K(72, 128, 206));
    fillCircle(cx, y - 49.f * s, 4.5f * s, outl());
    fillCircle(cx, y - 49.f * s, 3.f * s, C(250, 214, 96));
    // arms
    oe(cx - 28.f * s, y - 42.f * s, 7.f * s, 13.f * s, K(222, 234, 248));
    oe(cx + 28.f * s, y - 42.f * s, 7.f * s, 13.f * s, K(222, 234, 248));
    // ears
    oe(cx - 26.f * s, y - 88.f * s, 9.f * s, 16.f * s, K(58, 66, 92));
    oe(cx + 26.f * s, y - 88.f * s, 9.f * s, 16.f * s, K(58, 66, 92));
    oe(cx, y - 80.f * s, 26.f * s, 24.f * s, K(242, 247, 255));
    fillEllipse(cx, y - 69.f * s, 15.f * s, 11.f * s, K(255, 255, 255));
    fillEllipse(cx, y - 72.f * s, 5.f * s, 4.f * s, C(26, 24, 34));
    if (expr == 2) drawLine(cx - 6.f * s, y - 63.f * s, cx + 6.f * s, y - 63.f * s, 2.4f * s, outl());
    else ringArc(cx, y - 67.f * s, 6.f * s, 5.f * s, 1.8f * s, 0.3f, PI - 0.3f, outl());
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 11.f * s, ey = y - 82.f * s;
        if (expr == 1) {
            ringArc(ex, ey + 1.f * s, 5.f * s, 4.f * s, 2.2f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        } else {
            uint32_t eye = expr == 2 ? C(80, 190, 255) : C(36, 48, 74);
            fillCircle(ex, ey, 5.f * s, eye);
            fillCircle(ex, ey, 2.4f * s, C(255, 255, 255));
            fillCircle(ex + sd * 0.8f * s, ey + 0.6f * s, 1.3f * s, C(16, 20, 30));
        }
    }
}

// ---------------------------------------------------------------- Lesser Dog
void drawLesserDog(float cx, float fy, float s, float t, int expr, float hurt) {
    auto K = [&](int r, int g, int b) {
        uint32_t c = C(r, g, b);
        return hurt > 0.01f ? mixC(c, C(255, 255, 255), clampf(hurt, 0.f, 1.f) * 0.5f) : c;
    };
    float y = fy + sinf(t * 3.f) * 2.5f * s;
    float neck = expr == 1 ? 14.f * s : 0.f;
    // tail
    drawLine(cx + 22.f * s, y - 32.f * s, cx + 38.f * s, y - 48.f * s - sinf(t * 9.f) * 5.f * s, 4.f * s, outl());
    drawLine(cx + 22.f * s, y - 32.f * s, cx + 38.f * s, y - 48.f * s - sinf(t * 9.f) * 5.f * s, 1.8f * s, K(246, 248, 254));
    oe(cx - 14.f * s, fy - 6.f * s, 11.f * s, 6.5f * s, K(232, 238, 248));
    oe(cx + 14.f * s, fy - 6.f * s, 11.f * s, 6.5f * s, K(232, 238, 248));
    oe(cx, y - 27.f * s, 25.f * s, 22.f * s, K(244, 247, 254));
    // long neck when petted
    orr(cx - 9.f * s, y - 66.f * s - neck, 18.f * s, 26.f * s + neck, 8.f * s, K(244, 247, 254));
    float hy = y - 76.f * s - neck;
    // ears
    for (int sd = -1; sd <= 1; sd += 2) {
        oe(cx + sd * 24.f * s, hy + 4.f * s, 8.f * s, 17.f * s, K(232, 238, 250));
        fillEllipse(cx + sd * 24.f * s, hy + 8.f * s, 4.f * s, 10.f * s, C(236, 190, 198, 150));
    }
    oe(cx, hy, 22.f * s, 20.f * s, K(250, 251, 255));
    fillEllipse(cx, hy + 8.f * s, 13.f * s, 9.5f * s, K(255, 255, 255));
    fillEllipse(cx, hy + 5.f * s, 4.4f * s, 3.5f * s, C(28, 26, 36));
    for (int sd = -1; sd <= 1; sd += 2) {
        float ex = cx + sd * 9.f * s, ey = hy - 4.f * s;
        if (expr == 1) ringArc(ex, ey + 1.f * s, 4.4f * s, 3.8f * s, 2.1f * s, PI + 0.3f, 2.f * PI - 0.3f, outl());
        else {
            fillCircle(ex, ey, 3.6f * s, C(26, 24, 34));
            fillCircle(ex - 1.f * s, ey - 1.f * s, 1.1f * s, C(255, 255, 255));
        }
    }
    if (expr == 1) fillEllipse(cx, hy + 13.f * s, 4.6f * s, 5.6f * s, C(246, 142, 160));
    else ringArc(cx, hy + 10.f * s, 6.f * s, 4.4f * s, 1.8f * s, 0.35f, PI - 0.35f, outl());
}
} // namespace

void drawMinorEnemy(int art, float cx, float footY, float s, float t, int expr, float hurt) {
    if (hurt > 0.02f) cx += sinf(t * 78.f) * 4.5f * s * clampf(hurt, 0.f, 1.f);
    switch (art) {
        case 10: drawFroggit(cx, footY, s, t, expr, hurt); break;
        case 11: drawWhimsun(cx, footY, s, t, expr, hurt); break;
        case 12: drawLoox(cx, footY, s, t, expr, hurt); break;
        case 13: drawVegetoid(cx, footY, s, t, expr, hurt); break;
        case 14: drawMigosp(cx, footY, s, t, expr, hurt); break;
        case 15: drawMoldsmal(cx, footY, s, t, expr, hurt); break;
        case 16: drawSnowdrake(cx, footY, s, t, expr, hurt); break;
        case 17: drawIcecap(cx, footY, s, t, expr, hurt); break;
        case 18: drawJerry(cx, footY, s, t, expr, hurt); break;
        case 19: drawDoggo(cx, footY, s, t, expr, hurt); break;
        case 20: drawLesserDog(cx, footY, s, t, expr, hurt); break;
        default: break;
    }
}
