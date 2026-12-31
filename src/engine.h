// engine.h - software pixel framebuffer, AA shape rendering, bitmap text, input.
#pragma once
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include <initializer_list>
#include <unordered_map>
#include <cstring>
#include "font_data.h"
#include "i18n.h"

constexpr int SW = 640;
constexpr int SH = 480;
constexpr float PI = 3.14159265358979f;

inline uint32_t C(int r, int g, int b, int a = 255) {
    return (uint32_t)(r & 255) | ((uint32_t)(g & 255) << 8) | ((uint32_t)(b & 255) << 16) | ((uint32_t)(a & 255) << 24);
}
inline int cR(uint32_t c) { return (int)(c & 255); }
inline int cG(uint32_t c) { return (int)((c >> 8) & 255); }
inline int cB(uint32_t c) { return (int)((c >> 16) & 255); }
inline int cA(uint32_t c) { return (int)((c >> 24) & 255); }
inline uint32_t fadeC(uint32_t c, float a) {
    int alpha = (int)(cA(c) * std::clamp(a, 0.f, 1.f));
    return (c & 0x00FFFFFFu) | ((uint32_t)alpha << 24);
}
inline uint32_t mixC(uint32_t a, uint32_t b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return C((int)(cR(a) + (cR(b) - cR(a)) * t), (int)(cG(a) + (cG(b) - cG(a)) * t),
             (int)(cB(a) + (cB(b) - cB(a)) * t), (int)(cA(a) + (cA(b) - cA(a)) * t));
}

// --- framebuffer ---
extern uint32_t FB[SW * SH];
extern float gT;   // global time, seconds
extern bool gClipOn;
extern int gClipX0, gClipY0, gClipX1, gClipY1;

void fbClear(uint32_t c);
void vignettePass(float strength = 1.f);
void scanlinePass(int strength = 10);
extern bool gPostInShader; // when true the browser compositor applies vignette + scanlines
extern bool gHasKnife;     // the secret Real Knife has been picked up (huge damage + cleaving attacks)

void gfxSetClip(int x, int y, int w, int h);
void gfxClearClip();
void fbShift(int dx, int dy);
inline uint32_t div255(uint32_t v) { return (v * 257u + 32768u) >> 16; }
inline void blendPx(int x, int y, uint32_t c, float cov) {
    if ((unsigned)x >= (unsigned)SW || (unsigned)y >= (unsigned)SH) return;
    if (gClipOn && (x < gClipX0 || x >= gClipX1 || y < gClipY0 || y >= gClipY1)) return;
    int a = (int)(cA(c) * cov + 0.5f);
    if (a <= 0) return;
    uint32_t &d = FB[y * SW + x];
    if (a >= 255) { d = c | 0xFF000000u; return; }
    uint32_t sa = (uint32_t)a, ia = (uint32_t)(255 - a), dc = d, src = c;
    uint32_t r = ((src & 255u) * sa + (dc & 255u) * ia + 127u) * 257u >> 16;
    uint32_t g = (((src >> 8) & 255u) * sa + ((dc >> 8) & 255u) * ia + 127u) * 257u >> 16;
    uint32_t b = (((src >> 16) & 255u) * sa + ((dc >> 16) & 255u) * ia + 127u) * 257u >> 16;
    d = r | (g << 8) | (b << 16) | 0xFF000000u;
}
inline void px(int x, int y, uint32_t c) { blendPx(x, y, c, 1.f); }

void fillRect(float x, float y, float w, float h, uint32_t c);
void fillRectGrad(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
void fillRoundRect(float x, float y, float w, float h, float r, uint32_t c);
void fillCircle(float cx, float cy, float r, uint32_t c);
void fillEllipse(float cx, float cy, float rx, float ry, uint32_t c);
void ringEllipse(float cx, float cy, float rx, float ry, float thick, uint32_t c);
void ringArc(float cx, float cy, float rx, float ry, float thick, float a0, float a1, uint32_t c);
void drawLine(float x1, float y1, float x2, float y2, float thick, uint32_t c);
void fillTriangle(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c);
void fillPoly(const float* pts, int n, uint32_t c);
inline void fillPolyInit(std::initializer_list<float> pts, uint32_t c) { fillPoly(pts.begin(), (int)pts.size() / 2, c); }
void glowCircle(float cx, float cy, float r, uint32_t c, float alpha = 1.f); // soft radial additive-ish glow
void fillHeart(float cx, float cy, float size, uint32_t c); // smooth heart shape

// pixel sprite from char rows. pal maps char -> color ('.' and ' ' transparent)
void drawSprite(const char* const* rows, int w, int h, float x, float y, int scale, const uint32_t* pal, bool flip = false);

// --- text ---
struct Font { const FontDef* d; };
extern const Font F_TITLE;  // Press Start 2P, 8px cell (upscale 2+)
extern const Font F_BODY;   // VT323 32
extern const Font F_SMALL;  // VT323 24
extern const Font F_BIG;    // VT323 40

int textChars(const std::string& s);           // number of unicode code points
bool cjkLoad(const uint8_t* data, int bytes);  // load baked CJK bitmap atlas (web/cjk.bin)
bool cjkReady();
float textWidth(const Font& f, const std::string& s, float scale);
// multi-line, alignment 0=left 1=center 2=right. maxChars for typewriter reveal (-1 = all)
float drawText(const Font& f, const std::string& s, float x, float y, uint32_t color, float scale,
               int maxChars = -1, int align = 0, float alpha = 1.f);
float drawTextShadow(const Font& f, const std::string& s, float x, float y, uint32_t color, uint32_t shadow,
                     float scale, int maxChars = -1, int align = 0, float alpha = 1.f, float off = 2.f);

struct TextBlock {
    const Font* font = nullptr;
    float scale = 1.f;
    std::vector<std::string> lines;
    int totalChars = 0;
};
TextBlock makeText(const Font& f, const std::string& text, float maxW, float scale);
// returns bottom Y. reveals first maxChars characters (across lines).
float drawBlock(const TextBlock& tb, float x, float y, uint32_t color, int maxChars = -1, int align = 0,
                float lineH = 0.f, float alpha = 1.f);
float blockHeight(const TextBlock& tb, float lineH = 0.f);

// --- utilities ---
float clampf(float v, float a, float b);
float lerpf(float a, float b, float t);
float smooth01(float t);
float easeOut(float t);
float easeInOut(float t);
float easeOutBack(float t);
float damp(float cur, float target, float rate, float dt);
float dist2(float x1, float y1, float x2, float y2);
void rngSeed(uint32_t s);
uint32_t rngNext();
float rnd();                 // 0..1
float rndR(float a, float b);
int rndI(int a, int b);      // inclusive

// --- input ---
enum { K_LEFT, K_RIGHT, K_UP, K_DOWN, K_Z, K_X, K_ENTER, K_ESC, K_COUNT };
extern bool gKey[K_COUNT];
extern bool gHit[K_COUNT];
extern bool gInputLock;
inline bool keyDown(int k) { return !gInputLock && gKey[k]; }
inline bool keyHit(int k) { return !gInputLock && gHit[k]; }
inline bool hitConfirm() { return gHit[K_Z] || gHit[K_ENTER]; }
inline bool hitCancel() { return gHit[K_X] || gHit[K_ESC]; }
void inputEndFrame();

// --- audio (implemented in audio.h via EM_ASM) ---
