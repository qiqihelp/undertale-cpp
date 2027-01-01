// art.h - procedural vector-pixel artwork for characters, environments, bullets and UI.
#pragma once
#include "engine.h"

// Penumbra palette
namespace Pal {
constexpr uint32_t OUT   = 0x0F0A17FFu; // outline (0xAA BB GG RR : helper below)
inline constexpr uint32_t rgb(int r, int g, int b, int a = 255) {
    return (uint32_t)(r & 255) | ((uint32_t)(g & 255) << 8) | ((uint32_t)(b & 255) << 16) | ((uint32_t)(a & 255) << 24);
}
}
// NOTE: the above hex values are 0xAA BB GG RR; use C()/PAL() instead for clarity.
#define PAL(r, g, b) C(r, g, b)

// ---------- shared small bits ----------
void drawShadow(float cx, float cy, float rx, float ry, float alpha = 0.35f);
void drawHeartPixel(float cx, float cy, float scale, uint32_t color, float alpha = 1.f);
void drawHeartPixelRot(float cx, float cy, float scale, uint32_t color, float angle, float alpha = 1.f);

// ---------- logo ----------
void drawLogo(float cx, float y, float scale, float t, float alpha = 1.f);

// ---------- characters ----------
// Flowey: baseY is where the stem meets the ground. expr: 0 smile, 1 happy, 2 evil, 3 angry, 4 surprised
void drawFloweyHead(float cx, float cy, float s, float t, int expr);
void drawFlowey(float cx, float baseY, float s, float t, int expr, float rise = 1.f, float sway = 1.f);

// Toriel: footY is the ground. expr: 0 gentle, 1 closed eyes, 2 sad, 3 determined, 4 hurt
void drawTorielHead(float cx, float cy, float s, float t, int expr);
void drawToriel(float cx, float footY, float s, float t, int expr, int pose = 0);

// Papyrus: expr 0 grin, 1 smug, 2 shocked, 3 sad ; pose 0 hands-on-hips, 1 arm raised, 2 battle
void drawPapyrusHead(float cx, float cy, float s, float t, int expr, float dir = 0.f);
void drawPapyrus(float cx, float footY, float s, float t, int expr, int pose = 0);

// Sans: expr 0 grin, 1 serious, 2 wink, 3 tired ; pose 0 pockets, 1 shrug, 2 offering hand
void drawSansHead(float cx, float cy, float s, float t, int expr, float sweat = 0.f);
void drawSans(float cx, float footY, float s, float t, int expr, int pose = 0, float glow = 0.f);

// Frisk: expr 0 neutral(closed eyes), 1 open, 2 surprised, 3 hurt ; dir = -1 left / +1 right ; phase walk phase
void drawFriskHead(float cx, float cy, float s, float t, int expr, float dir = 1.f);
void drawFrisk(float cx, float footY, float s, float t, float phase, float dir = 1.f, int expr = 0, float moving = 0.f);

// Minor monsters (data-driven encounters). art: 10 Froggit, 11 Whimsun, 12 Loox, 13 Vegetoid,
// 14 Migosp, 15 Moldsmal, 16 Snowdrake, 17 Icecap, 18 Jerry, 19 Doggo, 20 Lesser Dog.
// expr: 0 normal, 1 happy/spareable, 2 attacking, 3 hurt.
void drawMinorEnemy(int art, float cx, float footY, float s, float t, int expr, float hurt = 0.f);

// The Real Knife (secret weapon) and its sparkle.  angle in radians, 0 = blade up.
void drawKnife(float cx, float cy, float s, float angle, float alpha = 1.f);
void drawKnifeGlint(float cx, float cy, float t, float size, float alpha = 1.f);

// Dialogue portraits: id 0 none, 1 flowey, 2 toriel, 3 papyrus, 4 sans, 5 frisk
void drawPortrait(int id, float cx, float cy, float s, float t, int expr);

// ---------- bullets ----------
void drawBoneV(float cx, float top, float h, float w, uint32_t body, uint32_t outline);
void drawBoneH(float left, float cy, float w, float h, uint32_t body, uint32_t outline);
void drawFireball(float cx, float cy, float r, float t, float seed, bool hot);
void drawSoul(float cx, float cy, bool blue, float flash = 0.f, float alpha = 1.f);
// angle in radians: direction the beam travels toward (0 = +x, PI/2 = +y down)
void drawBlasterBeam(float cx, float cy, float angle, float s, float charge, float fire, float t, float beamHalfW);
void drawBlasterHead(float cx, float cy, float angle, float s, float charge, float fire, float t, float beamHalfW = 11.f);
void drawBlaster(float cx, float cy, float angle, float s, float charge, float fire, float t, float beamHalfW = 11.f);

// ---------- baked static layers (pre-rendered on the server at build time) ----------
enum { BK_TITLE = 0, BK_MEADOW = 1, BK_RUINS = 2, BK_SNOWDIN = 3, BK_HALL = 4, BK_BATTLE1 = 5, BK_BATTLE2 = 6, BK_BATTLE3 = 7 };
extern bool gBakeMode;
bool artSetBaked(const void* data, int bytes);
int artBakeCount();
void artBakeRender(int id);

// ---------- environments ----------
void drawTitleBG(float t, float dim = 0.f);
void drawMeadowBG(float t, float dim = 0.f);
void drawRuinsBG(float t, float scroll = 0.f, float dim = 0.f);
void drawSnowdinBG(float t, float scroll = 0.f, bool footprints = false, float walkDist = 0.f, float dim = 0.f);
void drawHallBG(float t, float scroll = 0.f, float bright = 0.f, float dim = 0.f);
void drawBattleBG(int theme, float t);
void drawEndingBG(float t, float f);

// particles / fx
void drawSnowfall(float t, float density = 1.f, float alpha = 1.f);
void drawLeaves(float t, int count, float alpha = 1.f);
void drawDustMotes(float t, int count, uint32_t col, float alpha = 1.f);
void drawLightShaft(float xTop, float wTop, float xBottom, float wBottom, float yBottom, uint32_t col, float alpha);
