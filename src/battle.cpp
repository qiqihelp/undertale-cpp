#include "battle.h"
#include <cstdio>

static inline std::string itos(int v) { char b[24]; snprintf(b, sizeof(b), "%d", v); return std::string(b); }
static inline float deg2rad(float d) { return d * PI / 180.f; }

Battle::Battle(EnemyType t) : type(t), info(enemyDef(t)) {
    Progress& pr = Progress::get();
    maxhp = (float)pr.maxHp();
    // bosses are a fresh, full-HP challenge; minor encounters keep the HP you walked in with
    if (info.minor) hp = (float)std::clamp(pr.hp, 1, pr.maxHp());
    else { pr.hp = pr.maxHp(); hp = maxhp; }
    items = {
        {"Monster Candy", 12, "A strange candy. Restores 12 HP.", 3, 3},
        {"Spider Donut", 16, "A donut made by spiders. Restores 16 HP.", 2, 2},
        {"Legendary Hero", 40, "A heroic sandwich. Restores 40 HP.", 1, 1},
        {"Sea Tea", 10, "Tastes like the sea. Restores 10 HP.", 2, 2},
    };
    enemyHp = enemyMaxHp = (float)info.hp;
    bcx = bcy = 255.f; bw = 46.f; bh = 24.f;
    setBox(320.f, 255.f, 230.f, 140.f);
    phase = PH_INTRO; phaseT = 0.f;
    selCat = CAT_FIGHT;
    if (gHasKnife) knifeHintT = 2.0f;
}

int Battle::musicId() const {
    if (info.minor) return info.theme == 2 ? M_SNOWDIN : M_RUINS;
    if (type == EnemyType::TORIEL) return M_TORIEL;
    if (type == EnemyType::PAPYRUS) return M_PAPYRUS;
    return M_SANS;
}

void Battle::setBox(float cx, float cy, float w, float h) {
    tbcx = cx; tbcy = cy; tbw = w; tbh = h;
}

void Battle::setBubble(const std::string& txt, float dur) {
    bubbleText = txt;
    bubbleTb = makeText(F_SMALL, txt, 272.f, 1.f);
    bubbleDur = dur; bubbleLife = dur;
    bubbleChars = 0.f;
}

void Battle::updateSpareState() {
    if (info.minor) {
        spareReady = (actProgress >= info.spareNeed) || (turnCount >= info.turnSpare);
    } else if (type == EnemyType::TORIEL) {
        spareReady = (turnCount >= 4) || (talkCount >= 2 && turnCount >= 2);
    } else if (type == EnemyType::PAPYRUS) {
        spareReady = (turnCount >= 4) || (turnCount >= 3 && flirtCount >= 1);
    } else {
        spareReady = (turnCount >= 6);
    }
}

void Battle::goMenu() {
    phase = PH_MENU; phaseT = 0.f;
    setBox(320.f, 255.f, 230.f, 140.f);
    soulBlue = false; grav = G_DOWN; grounded = false; kbx = kby = 0.f;
    rows.clear();
    updateSpareState();
}

// ============================================================ bullets spawn
Battle::Bullet& Battle::addB(int kind) {
    bullets.emplace_back();
    Bullet& b = bullets.back();
    b.kind = kind; b.t = 0.f; b.life = 12.f;
    return b;
}
void Battle::spawnPellet(float x, float y, float vx, float vy, int dmg, bool kr, float r, float life) {
    Bullet& b = addB(BK_PELLET);
    b.x = x; b.y = y; b.vx = vx; b.vy = vy; b.r = r; b.dmg = dmg; b.kr = kr; b.life = life;
    b.seed = rndR(0.f, 6.28f);
}
void Battle::spawnFire(float x, float y, float vx, float vy, float r, int dmg, bool kr, float homing, float life, float speed) {
    Bullet& b = addB(BK_FIRE);
    b.x = x; b.y = y; b.vx = vx; b.vy = vy; b.r = r; b.dmg = dmg; b.kr = kr; b.homing = homing; b.life = life;
    b.seed = rndR(0.f, 6.28f);
    b.speed = speed > 0.f ? speed : sqrtf(vx * vx + vy * vy);
    if (homing > 0.f) {
        // start heading toward arena center
        float a = atan2f(267.f - y, 320.f - x);
        b.vx = cosf(a) * b.speed; b.vy = sinf(a) * b.speed;
    }
    if (boneSfxCd <= 0.f) { Au::sfx(SFX_FIRE); boneSfxCd = 0.11f; }
}
void Battle::spawnBoneV(float cx, float top, float h, float vx, float vy, bool blue, bool kr, int dmg) {
    Bullet& b = addB(BK_BONE_V);
    b.x = cx; b.y = top; b.w = 15.f; b.h = h; b.vx = vx; b.vy = vy; b.blue = blue; b.kr = kr; b.dmg = dmg; b.life = 14.f;
    if (boneSfxCd <= 0.f && !blue) { /* sfx handled per gate */ }
}
void Battle::spawnBoneH(float left, float cy, float w, float vx, float vy, bool blue, bool kr, int dmg) {
    Bullet& b = addB(BK_BONE_H);
    b.x = left; b.y = cy; b.w = w; b.h = 15.f; b.vx = vx; b.vy = vy; b.blue = blue; b.kr = kr; b.dmg = dmg; b.life = 14.f;
}
void Battle::spawnPlatform(float left, float cy, float w) {
    Bullet& b = addB(BK_PLATFORM);
    b.x = left; b.y = cy; b.w = w; b.h = 15.f; b.life = 999.f;
}
void Battle::spawnBlaster(float x, float y, float angle, float scale, float charge, float fireT, float beamHalf, bool kr, int dmg) {
    Bullet& b = addB(BK_BLASTER);
    b.x = x; b.y = y; b.angle = angle; b.bscale = scale; b.chargeTime = charge; b.fireTime = fireT;
    b.beamHalf = beamHalf; b.kr = kr; b.dmg = dmg;
    b.life = charge + fireT + 0.36f;
    if (chargeSfxCd <= 0.f) { Au::sfx(SFX_CHARGE); chargeSfxCd = 0.12f; }
}
void Battle::blasterFrom(int side, float along, float charge, float bscale, float beamHalf, bool kr, int dmg, float lead, bool useAngle, float forceAngle, float fixedX, float fixedY) {
    float x, y;
    if (side == 0) { x = 320.f + along * 180.f; y = AT + 36.f * bscale; }
    else if (side == 1) { x = 320.f + along * 180.f; y = AB - 36.f * bscale; }
    else if (side == 2) { x = AL + 38.f * bscale; y = 262.f + along * 48.f; }
    else { x = AR - 38.f * bscale; y = 262.f + along * 48.f; }
    if (fixedX != 0.f) x = fixedX;
    if (fixedY != 0.f) y = fixedY;
    float tx = sx + svx * lead, ty = sy + svy * lead;
    float ang = useAngle ? forceAngle : atan2f(ty - y, tx - x);
    spawnBlaster(x, y, ang, bscale, charge, 0.3f, beamHalf, kr, dmg);
}
void Battle::gateV(bool fromLeft, float gapCY, float gapHalf, float speed, bool blue, bool kr, int dmg) {
    float x = fromLeft ? AL - 30.f : AR + 30.f;
    float vx = fromLeft ? speed : -speed;
    float hUp = gapCY - gapHalf - AT;
    float hLow = AB - (gapCY + gapHalf);
    bool any = false;
    if (hUp > 8.f) { spawnBoneV(x, AT, hUp, vx, 0.f, blue, kr, dmg); any = true; }
    if (hLow > 8.f) { spawnBoneV(x, gapCY + gapHalf, hLow, vx, 0.f, blue, kr, dmg); any = true; }
    if (any && boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; }
}
void Battle::boneHFrom(bool fromLeft, float cy, float w, float speed, bool blue, bool kr, int dmg) {
    float left = fromLeft ? AL - 24.f - w : AR + 24.f;
    float vx = fromLeft ? speed : -speed;
    spawnBoneH(left, cy, w, vx, 0.f, blue, kr, dmg);
    if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; }
}

// ============================================================ patterns
void Battle::patternToriel(int n) {
    if (n == 0) {
        enemyDuration = 8.4f; setBubble("My child, why must you do this?", 2.6f);
        for (int i = 0; i < 22; i++) {
            float t = 0.35f + i * 0.34f;
            int col = i % 3;
            float x = 132.f + col * 164.f + rndR(-20.f, 20.f);
            float vx = rndR(-18.f, 18.f), vy = rndR(150.f, 186.f);
            at(t, [this, x, vx, vy] { spawnFire(x, AY0 - 26.f, vx, vy, 13.f, 2); });
        }
        for (int k = 0; k < 4; k++) {
            float x = 110.f + k * 140.f + rndR(-15.f, 15.f);
            float vy = 175.f + rndR(-8.f, 18.f);
            at(4.6f + k * 0.1f, [this, x, vy] { spawnFire(x, AY0 - 26.f, 0.f, vy, 14.f, 2); });
        }
    } else if (n == 1) {
        enemyDuration = 8.9f; setBubble("Please, go back upstairs.", 2.4f);
        const int ROWS = 6; float ys[ROWS];
        for (int i = 0; i < ROWS; i++) ys[i] = AT + 10.f + i * 32.f;
        for (int w = 0; w < 8; w++) {
            int side = w % 2;
            int gap1 = rndI(0, ROWS - 1);
            bool two = rnd() < 0.45f;
            int gap2 = two ? std::min(ROWS - 1, gap1 + 1) : -1;
            float t = 0.4f + w * 1.02f;
            float x = side == 0 ? AL - 32.f : AR + 32.f;
            float vx = side == 0 ? 218.f : -218.f;
            at(t, [this, ys, gap1, gap2, x, vx] {
                for (int i = 0; i < 6; i++) {
                    if (i == gap1 || i == gap2) continue;
                    spawnFire(x, ys[i], vx, 0.f, 17.f, 2);
                }
            });
        }
    } else if (n == 2) {
        enemyDuration = 8.6f; setBubble("I am only doing this to protect you.", 2.8f);
        for (int k = 0; k < 48; k++) {
            float t = 0.4f + k * 0.16f;
            float ang = (PI / 2.f) + 0.98f * sinf((t - 0.4f) * 0.85f);
            float ex = 320.f + (k % 2 ? 11.f : -11.f);
            float ey = AY0 - 22.f;
            float vx = cosf(ang) * 168.f, vy = sinf(ang) * 168.f;
            at(t, [this, ex, ey, vx, vy] { spawnFire(ex, ey, vx, vy, 12.f, 2); });
        }
        at(1.7f, [this] { spawnFire(AL + 30.f, AT + 40.f, 60.f, 20.f, 13.f, 2, false, 1.1f, 5.8f, 80.f); });
        at(4.3f, [this] { spawnFire(AR - 30.f, AT + 50.f, -60.f, 20.f, 13.f, 2, false, 1.1f, 5.8f, 80.f); });
    } else {
        enemyDuration = 7.9f; setBubble("You are making this very difficult.", 2.8f);
        int gapCol = 5;
        for (int w = 0; w < 6; w++) {
            gapCol = std::clamp(gapCol + rndI(-2, 2), 0, 11);
            float t = 0.35f + w * 1.18f;
            int g = gapCol;
            at(t, [this, g] {
                for (int c = 0; c < 13; c++) {
                    if (c == g || c == g + 1) continue;
                    float x = AL + 20.f + c * 40.f;
                    spawnFire(x, AY0 - 26.f, 0.f, 178.f, 17.f, 2);
                }
            });
        }
    }
}

void Battle::patternPapyrus(int n) {
    if (n == 0) {
        enemyDuration = 9.9f; setBubble("NYEH HEH HEH! BEHOLD MY BLUE ATTACK! REMEMBER: BLUE MEANS DON'T MOVE!", 3.2f);
        for (int i = 0; i < 3; i++) {
            float t = 0.45f + i * 2.95f;
            at(t, [this] { spawnBoneV(AR + 30.f, AT, AB - AT, -265.f, 0.f, true, false, 2); Au::sfx(SFX_BONE); });
        }
        for (int i = 0; i < 3; i++) {
            float t = 1.85f + i * 2.9f;
            float g = AT + 60.f + rndR(0.f, AB - AT - 120.f);
            at(t, [this, g] { gateV(false, g, 46.f, 235.f, false, false, 2); });
        }
    } else if (n == 1) {
        enemyDuration = 9.2f; setBubble("I SEE YOU LIKE DODGING! BUT CAN YOU HANDLE... THE GREAT PAPYRUS?!", 3.2f);
        float gaps[8];
        for (int i = 0; i < 8; i++) {
            float base = (i % 2 == 0) ? AT + 52.f : AB - 52.f;
            gaps[i] = clampf(base + rndR(-14.f, 14.f), AT + 52.f, AB - 52.f);
        }
        for (int w = 0; w < 8; w++) {
            float t = 0.35f + w * 1.1f;
            bool fromLeft = (w % 2 == 0);
            float g = gaps[w];
            at(t, [this, fromLeft, g] { gateV(fromLeft, g, 44.f, 245.f, false, false, 2); });
        }
        at(4.6f, [this] { boneHFrom(false, AB - 42.f, 150.f, 220.f, false, false, 2); });
    } else if (n == 2) {
        enemyDuration = 10.8f; setBubble("NYEH HEH HEH! HOW DO YOU LIKE MY SPECIAL ATTACK? JUMP, HUMAN, JUMP!", 3.2f);
        soulBlue = true; grav = G_DOWN; sx = AL + 60.f; sy = AB - 5.f; svx = svy = 0.f; grounded = true; kbx = kby = 0.f;
        const float times[14] = {1.0f, 1.85f, 2.7f, 3.45f, 4.2f, 4.9f, 5.18f, 5.65f, 6.4f, 7.1f, 7.8f, 8.05f, 8.5f, 9.2f};
        const float hs[14] = {38, 38, 44, 38, 44, 38, 34, 44, 38, 44, 38, 34, 44, 38};
        for (int i = 0; i < 14; i++) {
            float t = times[i], h = hs[i];
            at(t, [this, h] { spawnBoneV(AR + 30.f, AB - h, h, -270.f, 0.f, false, false, 2); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        }
    } else {
        enemyDuration = 9.4f; setBubble("WOWIE!! YOU ARE REALLY GOOD AT THIS! LET US FINISH WITH STYLE!!", 3.2f);
        const float ts[4] = {0.4f, 2.9f, 5.3f, 7.7f};
        for (int i = 0; i < 4; i++) at(ts[i], [this] { spawnBoneV(AR + 30.f, AT, AB - AT, -265.f, 0.f, true, false, 2); Au::sfx(SFX_BONE); });
        const float gt[4] = {1.35f, 3.85f, 6.25f, 8.5f};
        for (int i = 0; i < 4; i++) {
            bool fromLeft = (i % 2 == 1);
            float g = AT + 60.f + rndR(0.f, AB - AT - 120.f);
            at(gt[i], [this, fromLeft, g] { gateV(fromLeft, g, 46.f, 245.f, false, false, 2); });
        }
    }
}

void Battle::patternSans(int n) {
    if (n == 0) {
        enemyDuration = 9.9f; setBubble("heya. you've been busy, huh?", 2.8f);
        at(0.55f, [this] { blasterFrom(0, -0.35f, 0.80f, 1.f, 12.f, true, 1, 0.15f); });
        at(1.15f, [this] { blasterFrom(0, 0.35f, 0.80f, 1.f, 12.f, true, 1, 0.15f); });
        at(1.55f, [this] { boneHFrom(false, AT + 68.f, 150.f, 205.f, false, true, 1); });
        at(2.25f, [this] { boneHFrom(false, AB - 68.f, 150.f, 205.f, false, true, 1); });
        at(3.0f, [this] { blasterFrom(2, -0.2f, 0.78f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(3, 0.2f, 0.78f, 1.f, 12.f, true, 1, 0.1f); });
        at(4.0f, [this] { gateV(false, AT + 100.f, 42.f, 215.f, false, true, 1); });
        at(5.2f, [this] { blasterFrom(0, 0.f, 0.80f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(2, 0.1f, 0.80f, 1.f, 12.f, true, 1, 0.1f); });
        at(6.2f, [this] { boneHFrom(true, AT + 100.f, 160.f, 205.f, false, true, 1); });
        at(7.0f, [this] { gateV(true, AT + 75.f, 42.f, 205.f, false, true, 1); });
        at(7.9f, [this] { blasterFrom(3, -0.25f, 0.78f, 1.f, 12.f, true, 1, 0.12f); blasterFrom(1, 0.3f, 0.78f, 1.f, 12.f, true, 1, 0.12f); });
    } else if (n == 1) {
        enemyDuration = 9.7f; setBubble("you didn't think i'd just let you pass, did you?", 2.9f);
        at(0.30f, [this] { spawnBoneV(AR + 30.f, AT, AB - AT, -285.f, 0.f, true, true, 1); Au::sfx(SFX_BONE); });
        at(2.00f, [this] { blasterFrom(0, -0.3f, 0.72f, 1.f, 12.f, true, 1, 0.05f); blasterFrom(1, 0.3f, 0.72f, 1.f, 12.f, true, 1, 0.05f); });
        at(2.70f, [this] { boneHFrom(false, AT + 75.f, 150.f, 235.f, false, true, 1); });
        at(3.75f, [this] { spawnBoneV(AR + 30.f, AT, AB - AT, -285.f, 0.f, true, true, 1); Au::sfx(SFX_BONE); });
        at(4.90f, [this] { blasterFrom(2, 0.15f, 0.72f, 1.f, 12.f, true, 1, 0.05f); blasterFrom(3, -0.15f, 0.72f, 1.f, 12.f, true, 1, 0.05f); });
        at(5.50f, [this] { boneHFrom(true, AT + 52.f, 140.f, 235.f, false, true, 1); boneHFrom(true, AT + 128.f, 140.f, 235.f, false, true, 1); });
        at(6.85f, [this] { spawnBoneV(AR + 30.f, AT, AB - AT, -285.f, 0.f, true, true, 1); Au::sfx(SFX_BONE); });
        at(7.95f, [this] { blasterFrom(0, 0.f, 0.70f, 1.f, 12.f, true, 1, 0.08f); blasterFrom(0, -0.55f, 0.70f, 1.f, 12.f, true, 1, 0.08f); blasterFrom(0, 0.55f, 0.70f, 1.f, 12.f, true, 1, 0.08f); });
    } else if (n == 2) {
        enemyDuration = 10.0f; setBubble("hmm. let's make this interesting.", 2.8f);
        at(0.25f, [this] { blasterFrom(0, -0.35f, 0.82f, 1.f, 12.f, true, 1, 0.12f); blasterFrom(0, 0.35f, 0.82f, 1.f, 12.f, true, 1, 0.12f); });
        at(1.00f, [this] { boneHFrom(false, 257.f, 150.f, 205.f, false, true, 1); });
        at(1.75f, [this] { blasterFrom(2, -0.2f, 0.78f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(3, 0.2f, 0.78f, 1.f, 12.f, true, 1, 0.1f); });
        at(2.40f, [this] { boneHFrom(true, 282.f, 150.f, 205.f, false, true, 1); });
        at(3.15f, [this] { blasterFrom(0, 0.f, 0.80f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(1, 0.f, 0.80f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(2, 0.f, 0.80f, 1.f, 12.f, true, 1, 0.1f); });
        at(3.90f, [this] { boneHFrom(false, 262.f, 170.f, 215.f, false, true, 1); });
        at(4.55f, [this] { blasterFrom(0, -0.45f, 0.74f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(0, 0.45f, 0.74f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(1, 0.f, 0.74f, 1.f, 12.f, true, 1, 0.1f); });
        at(5.30f, [this] { boneHFrom(true, 232.f, 130.f, 215.f, false, true, 1); });
        at(5.95f, [this] { blasterFrom(2, -0.35f, 0.72f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(3, -0.35f, 0.72f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(0, 0.2f, 0.72f, 1.f, 12.f, true, 1, 0.1f); });
        at(6.65f, [this] { boneHFrom(false, 300.f, 140.f, 215.f, false, true, 1); });
        at(7.20f, [this] { blasterFrom(0, 0.f, 0.86f, 1.f, 12.f, true, 1, 0.06f); blasterFrom(1, 0.f, 0.86f, 1.f, 12.f, true, 1, 0.06f); blasterFrom(2, 0.f, 0.86f, 1.f, 12.f, true, 1, 0.06f); blasterFrom(3, 0.f, 0.86f, 1.f, 12.f, true, 1, 0.06f); });
        at(8.50f, [this] { blasterFrom(0, 0.4f, 0.74f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(3, 0.1f, 0.74f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(1, -0.4f, 0.74f, 1.f, 12.f, true, 1, 0.1f); });
    } else if (n == 3) {
        enemyDuration = 11.4f; setBubble("here we go.", 2.0f);
        soulBlue = true; grav = G_DOWN; sx = AL + 70.f; sy = AB - 5.f; svx = svy = 0.f; grounded = true; kbx = kby = 0.f;
        at(0.20f, [this] { spawnPlatform(260.f, 300.f, 140.f); spawnPlatform(400.f, 252.f, 120.f); });
        const float ft[14] = {0.9f, 1.75f, 2.55f, 3.3f, 4.05f, 4.75f, 5.45f, 6.15f, 6.85f, 7.55f, 8.25f, 8.95f, 9.6f, 10.2f};
        const float fh[14] = {36, 36, 42, 36, 42, 36, 42, 36, 42, 36, 42, 36, 42, 36};
        for (int i = 0; i < 14; i++) {
            float t = ft[i], h = fh[i];
            at(t, [this, h] { spawnBoneV(AR + 30.f, AB - h, h, -295.f, 0.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        }
        const float bt[4] = {1.9f, 4.5f, 7.1f, 9.6f};
        for (int i = 0; i < 4; i++) {
            float t = bt[i];
            at(t, [this] { spawnBlaster(AR + 44.f, AB - 14.f, PI, 1.0f, 0.8f, 0.28f, 12.f, true, 1); });
        }
        at(3.4f, [this] { spawnBoneV(330.f, AT - 30.f, 120.f, 0.f, 270.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        at(6.0f, [this] { spawnBoneV(460.f, AT - 30.f, 120.f, 0.f, 270.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        at(8.6f, [this] { spawnBoneV(330.f, AT - 30.f, 120.f, 0.f, 270.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
    } else if (n == 4) {
        enemyDuration = 10.8f; setBubble("what? you're still standing?", 2.6f);
        soulBlue = true; grav = G_DOWN; sx = 320.f; sy = AB - 5.f; svx = svy = 0.f; grounded = true; kbx = kby = 0.f;
        at(0.35f, [this] { spawnBoneV(AR + 30.f, AB - 42.f, 42.f, -250.f, 0.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        at(1.15f, [this] { spawnBoneV(AR + 30.f, AB - 42.f, 42.f, -250.f, 0.f, false, true, 1); });
        at(1.90f, [this] { spawnBoneV(AR + 30.f, AB - 42.f, 42.f, -250.f, 0.f, false, true, 1); });
        at(2.35f, [this] { grav = G_LEFT; grounded = false; svx = -260.f; svy = 0.f; Au::sfx(SFX_WARN); shake = 4.f; });
        const float ht[3] = {2.75f, 3.45f, 4.1f};
        for (int i = 0; i < 3; i++) {
            float t = ht[i];
            at(t, [this] { spawnBoneH(AL - 6.f, AB + 30.f, 100.f, 0.f, -235.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        }
        at(4.80f, [this] { grav = G_RIGHT; grounded = false; svx = 260.f; svy = 0.f; Au::sfx(SFX_WARN); shake = 4.f; });
        const float ht2[3] = {5.15f, 5.85f, 6.5f};
        for (int i = 0; i < 3; i++) {
            float t = ht2[i];
            at(t, [this] { spawnBoneH(AR - 94.f, AT - 30.f, 100.f, 0.f, 235.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        }
        at(7.20f, [this] { grav = G_UP; grounded = false; svx = 0.f; svy = -260.f; Au::sfx(SFX_WARN); shake = 4.f; });
        const float vt[3] = {7.55f, 8.25f, 8.9f};
        for (int i = 0; i < 3; i++) {
            float t = vt[i];
            at(t, [this] { spawnBoneV(AL - 30.f, AT - 6.f, 96.f, 250.f, 0.f, false, true, 1); if (boneSfxCd <= 0.f) { Au::sfx(SFX_BONE); boneSfxCd = 0.07f; } });
        }
        at(9.60f, [this] { grav = G_DOWN; grounded = false; svx = 0.f; svy = 260.f; Au::sfx(SFX_WARN); shake = 4.f; });
        at(9.95f, [this] { spawnBoneV(AR + 30.f, AB - 42.f, 42.f, -250.f, 0.f, false, true, 1); });
        at(10.35f, [this] { spawnBoneV(AR + 30.f, AB - 42.f, 42.f, -250.f, 0.f, false, true, 1); });
    } else {
        enemyDuration = 11.4f; setBubble("alright. time for my special attack.", 2.4f);
        at(0.35f, [this] { blasterFrom(0, -0.4f, 0.80f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(0, 0.4f, 0.80f, 1.f, 12.f, true, 1, 0.1f); });
        at(0.95f, [this] { boneHFrom(false, 250.f, 150.f, 210.f, false, true, 1); });
        at(1.20f, [this] { blasterFrom(2, -0.3f, 0.80f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(3, 0.3f, 0.80f, 1.f, 12.f, true, 1, 0.1f); });
        at(1.85f, [this] { boneHFrom(true, 290.f, 150.f, 210.f, false, true, 1); });
        at(2.15f, [this] { blasterFrom(1, -0.35f, 0.78f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(1, 0.35f, 0.78f, 1.f, 12.f, true, 1, 0.1f); });
        at(2.90f, [this] { boneHFrom(false, 262.f, 170.f, 220.f, false, true, 1); });
        at(3.20f, [this] { blasterFrom(2, 0.2f, 0.78f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(3, -0.2f, 0.78f, 1.f, 12.f, true, 1, 0.1f); blasterFrom(0, 0.f, 0.78f, 1.f, 12.f, true, 1, 0.1f); });
        // ===== giant blaster phase =====
        at(4.25f, [this] { setBubble("say goodnight.", 2.2f); });
        at(4.30f, [this] { spawnBlaster(320.f, AY0 - 26.f, PI * 0.5f, 2.25f, 1.65f, 0.75f, 42.f, true, 1); Au::sfx(SFX_EXPLODE); });
        at(4.55f, [this] { boneHFrom(false, 250.f, 150.f, 205.f, false, true, 1); });
        at(5.20f, [this] { boneHFrom(true, 290.f, 150.f, 205.f, false, true, 1); });
        at(5.60f, [this] { boneHFrom(false, 270.f, 150.f, 215.f, false, true, 1); });
        at(6.55f, [this] { spawnBlaster(320.f, AY1 + 26.f, -PI * 0.5f, 2.0f, 1.35f, 0.65f, 38.f, true, 1); Au::sfx(SFX_CHARGE); });
        at(6.90f, [this] { boneHFrom(true, 252.f, 150.f, 205.f, false, true, 1); });
        at(7.40f, [this] { boneHFrom(false, 288.f, 150.f, 205.f, false, true, 1); });
        // ===== final volley =====
        at(8.55f, [this] { blasterFrom(0, 0.f, 0.86f, 1.f, 12.f, true, 1, 0.06f); blasterFrom(2, 0.f, 0.86f, 1.f, 12.f, true, 1, 0.06f); blasterFrom(3, 0.f, 0.86f, 1.f, 12.f, true, 1, 0.06f); });
    }
}

// ---- minor monsters: compact, fair bullet patterns (two variants per species) ----
namespace {
const char* kMinorQuips[11][2] = {
    {"Ribbit.", "Croak?"},
    {"P-please don't hurt me...", "I'm sorry..."},
    {"Don't pick on me!", "Stop staring!"},
    {"Eat your greens!", "Fresh and healthy!"},
    {"Dance with me!", "Heh heh!"},
    {"...", "Wiggle."},
    {"Snow problem!", "Ice to meet you!"},
    {"Stay frosty!", "Chill out!"},
    {"So anyway...", "Can I tell you something?"},
    {"WHO GOES THERE?", "I CAN HEAR YOU BREATHING!"},
    {"Woof!", "Pet me! Pet me!"},
};
}

void Battle::patternMinor(int n) {
    const bool alt = (n % 2) != 0;
    const int idx = std::clamp(info.art - 10, 0, 10);
    setBubble(T(kMinorQuips[idx][alt ? 1 : 0]), 2.0f);
    enemyDuration = 7.4f;

    switch (type) {
        case EnemyType::FROGGIT:
            if (!alt) {
                // three hops of pellets rising from the floor
                enemyDuration = 7.2f;
                for (int w = 0; w < 6; w++) {
                    at(0.45f + w * 0.95f, [this, w] {
                        for (int i = 0; i < 3; i++) {
                            float x = 122.f + (float)((w * 73 + i * 127) % 400);
                            float vx = (x < 320.f ? 1.f : -1.f) * 34.f;
                            spawnPellet(x, AY1 + 18.f, vx, -136.f, 2, false, 8.f, 6.2f);
                        }
                    });
                }
            } else {
                // alternating side hops
                for (int i = 0; i < 20; i++) {
                    at(0.35f + i * 0.32f, [this, i] {
                        bool right = (i % 2) != 0;
                        float x = right ? AR + 18.f : AL - 18.f;
                        float y = 198.f + (float)((i * 37) % 128);
                        spawnPellet(x, y, right ? -174.f : 174.f, (float)((i % 3) - 1) * 18.f, 2, false, 8.f, 5.5f);
                    });
                }
            }
            break;

        case EnemyType::WHIMSUN:
            if (!alt) {
                // slow drifting tears, a couple of them gently home in
                enemyDuration = 7.6f;
                for (int i = 0; i < 8; i++) {
                    at(0.5f + i * 0.82f, [this] {
                        spawnPellet(rndR(AL + 20.f, AR - 20.f), AY0 - 20.f, 0.f, 76.f, 1, false, 8.f, 7.4f);
                        float x = rndR(AL + 20.f, AR - 20.f);
                        spawnPellet(x, AY0 - 20.f, 0.f, 62.f, 1, false, 7.f, 6.4f);
                        bullets.back().homing = 0.9f; bullets.back().speed = 62.f;
                    });
                }
                for (int i = 0; i < 3; i++) at(1.2f + i * 2.0f, [this] {
                    spawnPellet(320.f + rndR(-120.f, 120.f), AY0 - 20.f, 0.f, 60.f, 1, false, 7.f, 6.4f);
                    bullets.back().homing = 1.0f; bullets.back().speed = 60.f;
                });
            } else {
                for (int i = 0; i < 18; i++) {
                    at(0.35f + i * 0.36f, [this, i] {
                        float x = AL - 10.f + (float)((i * 101) % 540);
                        spawnPellet(x, AY0 - 20.f, (i % 2) ? 26.f : -26.f, 112.f, 1, false, 7.5f, 7.2f);
                    });
                }
            }
            break;

        case EnemyType::LOOX:
            if (!alt) {
                // three expanding rings from the big eye
                for (int b = 0; b < 3; b++) {
                    at(0.8f + b * 2.35f, [this, b] {
                        for (int i = 0; i < 12; i++) {
                            float a = b * 0.26f + i * (2.f * PI / 12.f);
                            spawnPellet(320.f, 110.f, cosf(a) * 112.f, sinf(a) * 112.f, 2, false, 8.f, 6.f);
                        }
                    });
                }
                enemyDuration = 7.6f;
            } else {
                for (int i = 0; i < 15; i++) {
                    at(0.5f + i * 0.46f, [this] {
                        float a = atan2f(sy - 110.f, sx - 320.f) + rndR(-0.18f, 0.18f);
                        spawnPellet(320.f, 110.f, cosf(a) * 148.f, sinf(a) * 148.f, 2, false, 8.f, 5.5f);
                    });
                }
                enemyDuration = 7.4f;
            }
            break;

        case EnemyType::VEGETOID:
            if (!alt) {
                // vegetable rain with a shifting gap
                enemyDuration = 7.6f;
                for (int w = 0; w < 9; w++) {
                    at(0.4f + w * 0.8f, [this, w] {
                        int gap = (w * 3 + 1) % 6;
                        for (int c = 0; c < 6; c++) {
                            if (c == gap || c == (gap + 1) % 6) continue;
                            float x = 112.f + c * 84.f + sinf(w * 1.7f + c) * 8.f;
                            spawnPellet(x, AY0 - 22.f, 0.f, 160.f + (c % 2) * 24.f, 2, false, 10.f, 5.2f);
                        }
                    });
                }
            } else {
                // "healthy" homing snacks
                for (int r = 0; r < 4; r++) {
                    at(0.6f + r * 1.85f, [this, r] {
                        for (int k = 0; k < 2; k++) {
                            float x = (r + k) % 2 ? AL + 40.f : AR - 40.f;
                            spawnPellet(x, AY0 - 16.f, 0.f, 66.f, 2, false, 9.f, 6.2f);
                            bullets.back().homing = 0.95f; bullets.back().speed = 68.f;
                        }
                    });
                }
                for (int i = 0; i < 8; i++) at(0.9f + i * 0.8f, [this] {
                    spawnPellet(rndR(AL + 30.f, AR - 30.f), AY0 - 20.f, 0.f, 128.f, 1, false, 9.f, 5.8f);
                });
            }
            break;

        case EnemyType::MIGOSP:
            if (!alt) {
                // zig-zagging bugs from both sides
                enemyDuration = 7.2f;
                for (int i = 0; i < 22; i++) {
                    at(0.3f + i * 0.3f, [this, i] {
                        bool right = (i % 2) != 0;
                        float x = right ? AR + 18.f : AL - 18.f;
                        float y = 194.f + (float)((i * 41) % 134);
                        spawnPellet(x, y, right ? -184.f : 184.f, (i % 4 < 2 ? 24.f : -24.f), 2, false, 7.5f, 5.2f);
                    });
                }
            } else {
                // scurrying swarm from the corners
                for (int w = 0; w < 6; w++) {
                    at(0.4f + w * 1.05f, [this, w] {
                        for (int k = 0; k < 3; k++) {
                            bool left = ((w + k) % 2) == 0;
                            float x = left ? AL - 20.f : AR + 20.f;
                            float y = 200.f + ((w * 37 + k * 53) % 130);
                            spawnPellet(x, y, left ? 168.f : -168.f, 18.f * (k - 1), 2, false, 8.f, 5.6f);
                        }
                    });
                }
                enemyDuration = 6.9f;
            }
            break;

        case EnemyType::MOLDSMAL:
            if (!alt) {
                // slow rising bubbles
                for (int i = 0; i < 13; i++) {
                    at(0.4f + i * 0.52f, [this, i] {
                        for (int k = 0; k < 2; k++) {
                            float x = AL + 30.f + ((i * 67 + k * 201) % 440);
                            spawnPellet(x, AY1 + 20.f, rndR(-12.f, 12.f), -88.f - k * 10.f, 1, false, 10.f, 6.8f);
                        }
                    });
                }
                enemyDuration = 7.5f;
            } else {
                // oozing walls from both sides
                for (int i = 0; i < 14; i++) {
                    at(0.35f + i * 0.48f, [this, i] {
                        bool right = (i % 2) != 0;
                        float x = right ? AR + 18.f : AL - 18.f;
                        float y = 196.f + (float)((i * 47) % 132);
                        spawnPellet(x, y, right ? -132.f : 132.f, sinf(i * 1.3f) * 16.f, 1, false, 10.f, 5.6f);
                    });
                }
                enemyDuration = 7.2f;
            }
            break;

        case EnemyType::SNOWDRAKE:
            if (!alt) {
                for (int i = 0; i < 26; i++) {
                    at(0.35f + i * 0.27f, [this, i] {
                        float x = AL - 8.f + (float)((i * 97) % 540);
                        spawnPellet(x, AY0 - 20.f, (float)((i % 3) - 1) * 30.f, 150.f, 2, false, 8.f, 5.6f);
                    });
                }
                enemyDuration = 7.5f;
            } else {
                for (int w = 0; w < 7; w++) {
                    at(0.4f + w * 1.02f, [this, w] {
                        bool left = (w % 2) == 0;
                        float x = left ? AL - 20.f : AR + 20.f;
                        float vx = left ? 164.f : -164.f;
                        for (int k = 0; k < 3; k++) {
                            spawnPellet(x, 198.f + k * 56.f + (w % 3) * 8.f, vx, 0.f, 2, false, 8.f, 5.4f);
                        }
                        if (w % 2 == 0) spawnPellet(x, 292.f, vx * 0.85f, 18.f, 2, false, 8.f, 5.8f);
                    });
                }
                enemyDuration = 7.5f;
            }
            break;

        case EnemyType::ICECAP:
            if (!alt) {
                // icicle pillars with a moving gap
                int gap = 320;
                for (int w = 0; w < 6; w++) {
                    gap = std::clamp(gap + rndI(-70, 70), 180, 460);
                    int g = gap;
                    at(0.45f + w * 1.14f, [this, g] {
                        for (int c = 0; c < 11; c++) {
                            float x = AL + 18.f + c * 44.f;
                            if (fabsf(x - (float)g) < 62.f) continue;
                            spawnPellet(x, AY0 - 26.f, 0.f, 190.f, 2, false, 9.f, 5.0f);
                        }
                    });
                }
                enemyDuration = 7.2f;
            } else {
                for (int b = 0; b < 3; b++) {
                    at(0.8f + b * 2.1f, [this, b] {
                        for (int i = 0; i < 12; i++) {
                            float a = b * 0.26f + i * (2.f * PI / 12.f);
                            spawnPellet(320.f, 110.f, cosf(a) * 102.f, sinf(a) * 102.f, 2, false, 8.f, 6.f);
                        }
                    });
                }
                for (int i = 0; i < 10; i++) at(0.5f + i * 0.68f, [this] {
                    spawnPellet(rndR(AL + 20.f, AR - 20.f), AY0 - 20.f, 0.f, 118.f, 1, false, 7.5f, 6.2f);
                });
                enemyDuration = 7.6f;
            }
            break;

        case EnemyType::JERRY:
            if (!alt) {
                // very gentle, slow pellets from every edge
                for (int i = 0; i < 11; i++) {
                    at(0.5f + i * 0.64f, [this, i] {
                        int side = i % 4;
                        if (side == 0) spawnPellet(AL - 20.f, rndR(196.f, 330.f), 96.f, rndR(-16.f, 16.f), 1, false, 9.f, 6.8f);
                        else if (side == 1) spawnPellet(AR + 20.f, rndR(196.f, 330.f), -96.f, rndR(-16.f, 16.f), 1, false, 9.f, 6.8f);
                        else if (side == 2) spawnPellet(rndR(AL + 40.f, AR - 40.f), AY0 - 20.f, 0.f, 96.f, 1, false, 9.f, 6.8f);
                        else spawnPellet(rndR(AL + 40.f, AR - 40.f), AY1 + 20.f, 0.f, -96.f, 1, false, 9.f, 6.8f);
                    });
                }
                enemyDuration = 7.3f;
            } else {
                for (int i = 0; i < 6; i++) {
                    at(0.7f + i * 1.2f, [this] {
                        spawnPellet(rndR(AL + 50.f, AR - 50.f), AY0 - 20.f, 0.f, 56.f, 1, false, 8.f, 6.6f);
                        bullets.back().homing = 0.8f; bullets.back().speed = 56.f;
                    });
                }
                enemyDuration = 7.5f;
            }
            break;

        case EnemyType::DOGGO:
            if (!alt) {
                // fast side slashes
                for (int i = 0; i < 11; i++) {
                    at(0.35f + i * 0.6f, [this, i] {
                        bool right = (i % 2) != 0;
                        float x = right ? AR + 18.f : AL - 18.f;
                        float y = 192.f + (float)((i * 53) % 140);
                        float vx = right ? -196.f : 196.f;
                        spawnPellet(x, y, vx, 0.f, 2, false, 8.f, 5.2f);
                        if (i % 3 == 0) spawnPellet(x, y + 42.f, vx, 0.f, 2, false, 8.f, 5.2f);
                    });
                }
                enemyDuration = 7.2f;
            } else {
                // triple aimed volleys
                for (int b = 0; b < 5; b++) {
                    at(0.5f + b * 1.46f, [this] {
                        float a = atan2f(sy - 110.f, sx - 320.f);
                        for (int k = -1; k <= 1; k++) {
                            float aa = a + k * 0.19f;
                            spawnPellet(320.f, 110.f, cosf(aa) * 158.f, sinf(aa) * 158.f, 2, false, 8.f, 5.2f);
                        }
                    });
                }
                enemyDuration = 7.2f;
            }
            break;

        case EnemyType::LESSERDOG:
            if (!alt) {
                // crossing arcs from the top corners
                for (int i = 0; i < 10; i++) {
                    at(0.4f + i * 0.7f, [this, i] {
                        float off = (float)((i * 29) % 46);
                        spawnPellet(AL - 18.f, AY0 - 8.f + off, 150.f, 66.f, 2, false, 8.f, 5.8f);
                        spawnPellet(AR + 18.f, AY0 - 8.f + off, -150.f, 66.f, 2, false, 8.f, 5.8f);
                    });
                }
                enemyDuration = 7.3f;
            } else {
                for (int i = 0; i < 5; i++) {
                    at(0.7f + i * 1.34f, [this] {
                        spawnPellet(rndR(AL + 60.f, AR - 60.f), AY0 - 20.f, 0.f, 64.f, 2, false, 9.f, 6.4f);
                        bullets.back().homing = 1.05f; bullets.back().speed = 66.f;
                    });
                }
                for (int i = 0; i < 7; i++) at(0.4f + i * 0.95f, [this, i] {
                    bool right = (i % 2) != 0;
                    spawnPellet(right ? AR + 18.f : AL - 18.f, 210.f + (i * 37) % 110, right ? -128.f : 128.f, 0.f, 1, false, 8.f, 5.8f);
                });
                enemyDuration = 7.2f;
            }
            break;

        default: break;
    }
}

// ============================================================ enemy turn engine
void Battle::startEnemyTurn() {
    bullets.clear(); events.clear(); evIdx = 0; turnTime = 0.f; enemyDuration = 2.f;
    floats.clear();
    soulBlue = false; grav = G_DOWN; grounded = false; svx = svy = 0.f; kbx = kby = 0.f; jumpCd = 0.f; soulDead = false;
    sx = 320.f; sy = 267.f;
    invuln = std::max(invuln, 0.45f);
    krTick = 0.f;
    phase = PH_ENEMY; phaseT = 0.f;
    setBox(320.f, 262.f, 520.f, 200.f);
    bubbleLife = 0.f; bubbleChars = 0.f;
    rngSeed(0x9E3779B9u ^ (uint32_t)((int)type * 7919 + turnCount * 977 + 13));
    chargeSfxCd = 0.f; boneSfxCd = 0.f;
    if (info.minor) {
        patternMinor(turnCount);
    } else if (type == EnemyType::TORIEL) {
        if (turnCount >= 4) {
            enemyDuration = 2.4f;
            setBubble("Ha... ha... I cannot keep fighting like this. If you truly wish to go... I will not stop you.", 2.6f);
        } else patternToriel(turnCount);
    } else if (type == EnemyType::PAPYRUS) {
        if (turnCount >= 4) {
            enemyDuration = 1.8f;
            setBubble("NYEH HEH HEH! I AM WAITING PATIENTLY FOR YOUR ANSWER!", 2.1f);
        } else patternPapyrus(turnCount);
    } else {
        if (turnCount >= 6) {
            enemyDuration = 1.9f;
            setBubble("welp. that's all i got. your turn, kid.", 2.2f);
        } else patternSans(turnCount);
    }
    std::stable_sort(events.begin(), events.end(), [](const SpawnEv& a, const SpawnEv& b) { return a.t < b.t; });
}

void Battle::endEnemyTurn() {
    turnCount++;
    bullets.clear(); events.clear(); evIdx = 0;
    soulBlue = false; grav = G_DOWN; grounded = false; kbx = kby = 0.f;
    floats.clear();
    goMenu();
}

void Battle::updateBullets(float dt) {
    for (auto& b : bullets) {
        if (b.dead) continue;
        b.t += dt;
        if (b.kind != BK_BLASTER) b.life -= dt; // blasters compare absolute b.t against b.life
        if (b.kind == BK_PELLET || b.kind == BK_FIRE) {
            if (b.homing > 0.f) {
                float cur = atan2f(b.vy, b.vx);
                float want = atan2f(sy - b.y, sx - b.x);
                float diff = want - cur;
                while (diff > PI) diff -= 2 * PI;
                while (diff < -PI) diff += 2 * PI;
                float turn = clampf(diff, -b.homing * dt, b.homing * dt);
                float na = cur + turn;
                b.vx = cosf(na) * b.speed; b.vy = sinf(na) * b.speed;
            }
            b.x += b.vx * dt; b.y += b.vy * dt;
            if (b.life <= 0.f || b.x < -70.f || b.x > SW + 70.f || b.y < -90.f || b.y > SH + 90.f) b.dead = true;
        } else if (b.kind == BK_BONE_V) {
            b.x += b.vx * dt; b.y += b.vy * dt;
            if (b.x < -60.f || b.x > SW + 60.f || b.y + b.h < -80.f || b.y > SH + 80.f) b.dead = true;
        } else if (b.kind == BK_BONE_H) {
            b.x += b.vx * dt; b.y += b.vy * dt;
            if (b.x + b.w < -60.f || b.x > SW + 60.f || b.y < -50.f || b.y > SH + 50.f) b.dead = true;
        } else if (b.kind == BK_BLASTER) {
            if (b.t >= b.chargeTime && !b.firedSfx) {
                b.firedSfx = true;
                if (chargeSfxCd <= 0.f) { Au::sfx(SFX_BLAST); chargeSfxCd = 0.05f; }
                shake = std::max(shake, b.beamHalf > 25.f ? 7.f : 2.8f);
            }
            if (b.t >= b.life) b.dead = true;
        }
    }
    bullets.erase(std::remove_if(bullets.begin(), bullets.end(), [](const Bullet& b) { return b.dead; }), bullets.end());
}

void Battle::updateSoul(float dt) {
    if (soulDead) return;
    if (soulBlue) { updateBlueSoul(dt); return; }
    float ix = (keyDown(K_RIGHT) ? 1.f : 0.f) - (keyDown(K_LEFT) ? 1.f : 0.f);
    float iy = (keyDown(K_DOWN) ? 1.f : 0.f) - (keyDown(K_UP) ? 1.f : 0.f);
    if (ix != 0.f && iy != 0.f) { ix *= 0.70710678f; iy *= 0.70710678f; }
    sx += (ix * 160.f + kbx) * dt; sy += (iy * 160.f + kby) * dt;
    sx = clampf(sx, AL + 5.f, AR - 5.f); sy = clampf(sy, AT + 5.f, AB - 5.f);
    kbx = damp(kbx, 0.f, 11.f, dt); kby = damp(kby, 0.f, 11.f, dt);
}

void Battle::updateBlueSoul(float dt) {
    static const float gvx[4] = {0.f, -1.f, 1.f, 0.f};
    static const float gvy[4] = {1.f, 0.f, 0.f, -1.f};
    float gx = gvx[grav], gy = gvy[grav];
    float tx = -gy, ty = gx;
    float ix = (keyDown(K_RIGHT) ? 1.f : 0.f) - (keyDown(K_LEFT) ? 1.f : 0.f);
    float iy = (keyDown(K_DOWN) ? 1.f : 0.f) - (keyDown(K_UP) ? 1.f : 0.f);
    float along = clampf(ix * tx + iy * ty, -1.f, 1.f);
    float jumpIn = -(ix * gx + iy * gy);
    bool wasGrounded = grounded;
    float vt = svx * tx + svy * ty;
    float vg = svx * gx + svy * gy;
    vt = damp(vt, along * 158.f, 20.f, dt);
    vg += 1520.f * dt;
    jumpCd -= dt;
    if (grounded && jumpIn > 0.5f && jumpCd <= 0.f) {
        vg = -462.f; grounded = false; jumpCd = 0.09f;
        Au::sfx(SFX_JUMP);
    }
    float nsvx = tx * vt + gx * vg;
    float nsvy = ty * vt + gy * vg;
    float px = sx, py = sy;
    sx += (nsvx + kbx * 0.4f) * dt;
    sy += (nsvy + kby * 0.4f) * dt;
    float l = AL + 5.f, r = AR - 5.f, t = AT + 5.f, b = AB - 5.f;
    bool ground = false;
    float landSpd = 0.f;
    if (sx < l) { sx = l; if (gx < -0.5f) { ground = true; landSpd = -nsvx; } if (nsvx < 0.f) nsvx = 0.f; }
    if (sx > r) { sx = r; if (gx > 0.5f) { ground = true; landSpd = nsvx; } if (nsvx > 0.f) nsvx = 0.f; }
    if (sy < t) { sy = t; if (gy < -0.5f) { ground = true; landSpd = -nsvy; } if (nsvy < 0.f) nsvy = 0.f; }
    if (sy > b) { sy = b; if (gy > 0.5f) { ground = true; landSpd = nsvy; } if (nsvy > 0.f) nsvy = 0.f; }
    float nvt = nsvx * tx + nsvy * ty;
    float nvg = nsvx * gx + nsvy * gy;
    if (ground) nvg = 0.f;
    if (grav == G_DOWN) {
        for (auto& bl : bullets) {
            if (bl.kind != BK_PLATFORM || bl.dead) continue;
            if (sx + 5.f > bl.x && sx - 5.f < bl.x + bl.w) {
                float top = bl.y - 7.f;
                float feet = sy + 5.f, prevFeet = py + 5.f;
                if (nsvy >= 0.f && prevFeet <= top + 2.5f && feet >= top && feet <= top + 18.f) {
                    if (!ground) landSpd = std::max(0.f, nsvy);
                    sy = top - 5.f; nsvy = 0.f; nvg = 0.f; ground = true;
                }
            }
        }
    }
    if (ground && !wasGrounded && landSpd > 240.f && boneSfxCd <= 0.f) { Au::sfx(SFX_LAND); boneSfxCd = 0.08f; }
    grounded = ground;
    if (ground) nvg = 0.f;
    svx = tx * nvt + gx * nvg; svy = ty * nvt + gy * nvg;
    kbx = damp(kbx, 0.f, 11.f, dt); kby = damp(kby, 0.f, 11.f, dt);
}

void Battle::collide() {
    if (soulDead || invuln > 0.f) return;
    bool moving = keyDown(K_LEFT) || keyDown(K_RIGHT) || keyDown(K_UP) || keyDown(K_DOWN);
    for (auto& b : bullets) {
        if (b.dead) continue;
        if (b.kind == BK_PLATFORM) continue;
        if (b.kind == BK_PELLET || b.kind == BK_FIRE) {
            float rr = b.r * 0.72f + 5.f;
            if (dist2(sx, sy, b.x, b.y) < rr) { b.dead = true; hurt(b.dmg, b.kr, b.x, b.y); if (invuln > 0.f) return; }
        } else if (b.kind == BK_BONE_V) {
            if (b.blue && !moving) continue;
            if (fabsf(sx - b.x) < 7.0f && sy > b.y - 5.f && sy < b.y + b.h + 5.f) { hurt(b.dmg, b.kr, b.x, b.y + b.h * 0.5f); return; }
        } else if (b.kind == BK_BONE_H) {
            if (b.blue && !moving) continue;
            if (fabsf(sy - b.y) < 7.0f && sx > b.x - 5.f && sx < b.x + b.w + 5.f) { hurt(b.dmg, b.kr, b.x + b.w * 0.5f, b.y); return; }
        } else if (b.kind == BK_BLASTER) {
            if (b.t < b.chargeTime || b.t >= b.chargeTime + b.fireTime) continue;
            float ca = cosf(b.angle), sa = sinf(b.angle);
            float ox = b.x + ca * 8.f * b.bscale, oy = b.y + sa * 8.f * b.bscale;
            float dx = sx - ox, dy = sy - oy;
            float proj = dx * ca + dy * sa;
            if (proj < 0.f) continue;
            float perp = fabsf(-dx * sa + dy * ca);
            if (perp < b.beamHalf + 4.5f) { hurt(b.dmg, b.kr, b.x, b.y); return; }
        }
    }
}

void Battle::hurt(int dmg, bool kr, float fx, float fy) {
    if (phase != PH_ENEMY || invuln > 0.f || soulDead) return;
    invuln = 0.95f; hurtFlash = 1.f; screenFlash = 0.55f; flashColor = C(255, 66, 66); shake = 7.f;
    hp -= (float)dmg;
    if (kr) krPool = std::min(8.f, krPool + 2.f);
    float dx = sx - fx, dy = sy - fy;
    float l = sqrtf(dx * dx + dy * dy) + 0.001f;
    kbx += dx / l * 150.f; kby += dy / l * 150.f;
    Au::sfx(SFX_HURT);
    if (hp <= 0.f) { hp = 0.f; goSoulX = sx; goSoulY = sy; startGameOver(); }
}

// ============================================================ game over / retry / dying / spare
void Battle::startGameOver() {
    if (phase == PH_GAMEOVER) return;
    phase = PH_GAMEOVER; goT = 0.f; soulDead = true; krPool = 0.f;
    bullets.clear(); events.clear(); floats.clear(); bubbleLife = 0.f; soulBlue = false;
    shards.clear();
    rngSeed(0x5150u + (uint32_t)type * 31u);
    for (int i = 0; i < 14; i++) {
        float a = rndR(-PI, 0.f) + rndR(-0.3f, 0.3f);
        float sp = rndR(90.f, 260.f);
        Shard s;
        s.x = goSoulX + rndR(-6.f, 6.f); s.y = goSoulY + rndR(-6.f, 6.f);
        s.vx = cosf(a) * sp; s.vy = sinf(a) * sp - 60.f;
        s.rot = rndR(0.f, 6.28f); s.vr = rndR(-9.f, 9.f); s.size = rndR(1.5f, 3.2f);
        s.col = (i % 3 == 0) ? C(255, 255, 255) : C(238, 40, 48);
        shards.push_back(s);
    }
    Au::sfx(SFX_SHATTER);
    Au::music(M_GAMEOVER);
}

void Battle::retry() {
    hp = maxhp; krPool = 0.f; krTick = 0.f; invuln = 1.6f; hurtFlash = 0.f;
    Progress::get().resetBattleHp();
    for (auto& it : items) it.count = it.initial;
    bullets.clear(); events.clear(); evIdx = 0; floats.clear(); shards.clear();
    soulDead = false; soulBlue = false; grav = G_DOWN; kbx = kby = 0.f; sx = 320.f; sy = 267.f;
    bubbleLife = 0.f; screenFlash = 0.6f; flashColor = C(255, 255, 255); shake = 0.f;
    Au::sfx(SFX_CONFIRM);
    Au::music(musicId());
    goMenu();
    phaseT = 0.f;
}

static std::vector<DLine> deathDialogue(EnemyType type) {
    if (type == EnemyType::TORIEL) {
        return {
            dl(SP_TORIEL, "* ... Ha... ha... Pathetic, is it not?", 4),
            dl(SP_TORIEL, "* I cannot save even a single child.", 2),
            dl(SP_TORIEL, "* No... I understand. You would be unhappy trapped down here.", 2),
            dl(SP_TORIEL, "* My child... be good, will you? And please... take care of yourself.", 1),
        };
    }
    if (type == EnemyType::PAPYRUS) {
        return {
            dl(SP_PAPYRUS, "* NYEH HEH HEH... HUMAN... YOU ARE... VERY STRONG...", 3),
            dl(SP_PAPYRUS, "* I... I STILL BELIEVE... YOU CAN BE... A GOOD PERSON...", 3),
            dl(SP_PAPYRUS, "* SOMEWHERE... THE GREAT PAPYRUS... WILL MAKE SPAGHETTI... FOR EVERYONE...", 2),
            dl(SP_PAPYRUS, "* NYEH... HEH... HEH...", 2),
        };
    }
    return {};
}

void Battle::startDying() {
    phase = PH_DYING; dieT = 0.f; dieDlgStarted = false; dieFinishRequested = false;
    bullets.clear(); events.clear(); soulBlue = false; bubbleLife = 0.f;
    dust.clear();
    rngSeed(0xD057u + (uint32_t)type);
    int count = info.minor ? 60 : 90;
    float spread = info.minor ? 39.f : 55.f;
    float height = info.minor ? 104.f : 155.f;
    for (int i = 0; i < count; i++) {
        Shard s;
        float u = rndR(0.f, 1.f);
        s.x = 320.f + rndR(-spread, spread) * (1.f - 0.4f * u);
        s.y = ENEMY_FOOT - u * height + rndR(-6.f, 6.f);
        s.vx = rndR(-16.f, 16.f); s.vy = rndR(-70.f, -18.f);
        s.rot = 0.f; s.vr = rndR(-2.f, 2.f); s.size = rndR(1.6f, info.minor ? 3.4f : 4.4f);
        s.col = (i % 4 == 0) ? C(236, 232, 226) : C(206, 200, 210);
        dust.push_back(s);
    }
    if (type == EnemyType::SANS) Au::sfx(SFX_SHATTER);
    Au::music(M_NONE);
}

void Battle::beginReward() {
    if (dieFinishRequested) return;
    dieFinishRequested = true;
    Progress& pr = Progress::get();
    pr.hp = std::min(pr.maxHp(), std::max(1, (int)ceilf(hp)));
    rewardOldLevel = pr.level;
    rewardExp = info.exp;
    pr.kills++;
    pr.addExp(info.exp);
    rewardNewLevel = pr.level;
    maxhp = (float)pr.maxHp();
    hp = (float)pr.hp;
    rewardT = 0.f; phase = PH_REWARD; phaseT = 0.f;
    bullets.clear(); events.clear(); bubbleLife = 0.f; cleaveT = 0.f;
    Au::sfx(SFX_DING);
    if (rewardNewLevel > rewardOldLevel) Au::sfx(SFX_HEAL);
}

void Battle::beginSpareEnd() {
    phase = PH_SPARE_END; phaseT = 0.f;
    bullets.clear(); events.clear(); bubbleLife = 0.f;
    Au::sfx(SFX_SPARE);
    Progress::get().spared++;
    spareSparkles.clear();
    rngSeed(0x5BE7u + (uint32_t)type);
    for (int i = 0; i < 40; i++) {
        Shard s;
        s.x = 320.f + rndR(-90.f, 90.f);
        s.y = ENEMY_FOOT - rndR(0.f, 140.f);
        s.vx = rndR(-14.f, 14.f); s.vy = rndR(-90.f, -30.f);
        s.rot = rndR(0.f, 6.28f); s.vr = rndR(-3.f, 3.f); s.size = rndR(1.6f, 4.0f);
        s.col = (i % 3 == 0) ? C(255, 240, 180) : ((i % 3 == 1) ? C(255, 255, 255) : C(150, 220, 255));
        spareSparkles.push_back(s);
    }
}

// ============================================================ actions / messages
void Battle::showMsg(const std::string& txt, int after) {
    msgRaw = txt;
    msgTb = makeText(F_BODY, txt, 472.f, 1.f);
    msgChars = 0.f; msgPageStart = 0; msgAfter = after; msgLastBlip = 0;
    phase = PH_MSG; phaseT = 0.f;
    setBox(320.f, 254.f, 520.f, 172.f);
    bubbleLife = 0.f;
}

void Battle::buildRows() {
    rows.clear();
    if (selCat == CAT_ACT) {
        if (info.minor) {
            for (int i = 0; i < info.actCount; i++)
                rows.push_back({T(info.acts[i].name), T(info.acts[i].desc), ""});
        } else if (type == EnemyType::TORIEL) {
            rows.push_back({T("Check"), T("See the enemy's stats."), ""});
            rows.push_back({T("Talk"), T("Tell Toriel how you feel."), ""});
            rows.push_back({T("Hum"), T("Hum a melody."), ""});
        } else if (type == EnemyType::PAPYRUS) {
            rows.push_back({T("Check"), T("See the enemy's stats."), ""});
            rows.push_back({T("Flirt"), T("Flirt with Papyrus."), ""});
            rows.push_back({T("Joke"), T("Tell a pun."), ""});
        } else {
            rows.push_back({T("Check"), T("See the enemy's stats."), ""});
            rows.push_back({T("Joke"), T("Tell a skeleton pun."), ""});
        }
    } else if (selCat == CAT_ITEM) {
        for (auto& it : items) rows.push_back({T(it.name), T(it.desc), "x" + itos(it.count)});
    } else if (selCat == CAT_MERCY) {
        rows.push_back({T("Spare"), T("Show mercy to your opponent."), ""});
        rows.push_back({T("Flee"), T("Escape from the battle."), ""});
    }
}

void Battle::openCategory() {
    Au::sfx(SFX_CONFIRM);
    phaseT = 0.f;
    if (selCat == CAT_FIGHT) {
        phase = PH_FIGHT_AIM;
        barPos = 0.f; barDir = 1.f;
        setBox(320.f, 250.f, 420.f, 150.f);
    } else {
        buildRows();
        subSel = 0;
        phase = PH_SUB;
        float h = 20.f + (float)rows.size() * 31.f + 40.f;
        setBox(320.f, 178.f + h * 0.5f, 452.f, h);
    }
}

void Battle::confirmSub() {
    Au::sfx(SFX_CONFIRM);
    if (selCat == CAT_ACT) {
        if (info.minor) confirmMinorAct(subSel);
        else confirmBossAct(subSel);
    } else if (selCat == CAT_ITEM) {
        confirmItem(subSel);
    } else if (selCat == CAT_MERCY) {
        confirmMercy(subSel);
    }
}

void Battle::confirmMinorAct(int sub) {
    if (sub <= 0) {
        showMsg(T(info.checkText), AFTER_ENEMY);
        return;
    }
    if (sub >= info.actCount) return;
    actProgress++;
    const ActOption& a = info.acts[sub];
    const char* line = (actProgress > 1 && a.text2) ? a.text2 : a.text;
    showMsg(line ? T(line) : T("* Nothing happens."), AFTER_ENEMY);
}

void Battle::confirmBossAct(int sub) {
    if (type == EnemyType::TORIEL) {
        if (sub == 0) {
            showMsg("* TORIEL - ATK 6 DEF 2\n* Knows what is best for you.\n* She is trying to protect you, even from herself.", AFTER_ENEMY);
        } else if (sub == 1) {
            talkCount++;
            std::string s;
            if (talkCount == 1) s = "* You tell TORIEL you want to go home.\n* TORIEL: ... I know. But it is dangerous out there.";
            else if (talkCount == 2) s = "* You tell TORIEL you understand her worry.\n* TORIEL: ... You are a thoughtful child. (Her flames flicker softly.)";
            else s = "* You tell TORIEL you will never forget her kindness.\n* TORIEL: ... And I will never forget you, my child.";
            showMsg(s, AFTER_ENEMY);
        } else {
            talkCount++;
            std::string s;
            if (talkCount == 1) s = "* You hum a tune you heard TORIEL humming.\n* TORIEL: ... My child, you have a lovely voice.";
            else s = "* You hum TORIEL's melody again.\n* TORIEL: ... That is our song. You remembered it.";
            showMsg(s, AFTER_ENEMY);
        }
    } else if (type == EnemyType::PAPYRUS) {
        if (sub == 0) {
            showMsg("* PAPYRUS - ATK 6 DEF 3\n* Likes big bones.\n* Wants to be friends. He is trying VERY hard to look cool.", AFTER_ENEMY);
        } else if (sub == 1) {
            flirtCount++;
            std::string s;
            if (flirtCount == 1) s = "* You flirt with PAPYRUS.\n* PAPYRUS: OH NO!! YOU'RE MEETING ALL MY STANDARDS!!\n* PAPYRUS: I... I MUST GO TO THE BATHROOM.";
            else s = "* You flirt with PAPYRUS again.\n* PAPYRUS: NYEH!! I AM IMMUNE TO YOUR CHARMS!! ...MOSTLY.";
            showMsg(s, AFTER_ENEMY);
        } else {
            showMsg("* You tell PAPYRUS a joke about spaghetti.\n* PAPYRUS: SPAGHETTI IS A SERIOUS BUSINESS!!\n* PAPYRUS: ...BUT I SUPPOSE THAT WAS A LITTLE FUNNY.", AFTER_ENEMY);
        }
    } else {
        if (sub == 0) {
            showMsg("* SANS - ATK 1 DEF 1\n* THE EASIEST ENEMY IN THE GAME.\n* He is winking at you. Somehow, it is not reassuring.", AFTER_ENEMY);
        } else {
            showMsg("* You tell SANS a skeleton pun.\n* SANS: heh. tibia honest, that was humerus.\n* SANS: i'll give you that one, kid.", AFTER_ENEMY);
        }
    }
}

void Battle::confirmItem(int sub) {
    if (sub < 0 || sub >= (int)items.size()) return;
    InvItem& it = items[sub];
    if (it.count <= 0) {
        if (isZh()) showMsg("* 你的" + T(it.name) + "已经用完了。\n* 口袋里或许还有别的东西？", AFTER_MENU);
        else showMsg("* You are all out of " + it.name + ".\n* Maybe there is something else in your pocket?", AFTER_MENU);
        return;
    }
    it.count--;
    float before = hp;
    hp = std::min(maxhp, hp + (float)it.heal);
    float healed = hp - before;
    krPool = 0.f;
    std::string s;
    if (isZh()) {
        if (healed <= 0.5f) s = "* 你吃掉了" + T(it.name) + "。\n* 你的 HP 已经满了。";
        else s = "* 你吃掉了" + T(it.name) + "。\n* 恢复了 " + itos((int)roundf(healed)) + " 点 HP！";
    } else {
        if (healed <= 0.5f) s = "* You ate the " + it.name + ".\n* Your HP is already full.";
        else s = "* You ate the " + it.name + ".\n* You recovered " + itos((int)roundf(healed)) + " HP!";
    }
    Au::sfx(SFX_HEAL);
    showMsg(s, AFTER_ENEMY);
}

void Battle::confirmMercy(int sub) {
    if (info.minor) {
        if (sub == 0) {
            if (spareReady) showMsg(T(info.spareText), AFTER_SPARED);
            else showMsg(T(info.spareFailText), AFTER_ENEMY);
        } else {
            showMsg(T(info.fleeText), AFTER_FLED);
        }
        return;
    }
    if (sub == 0) {
        if (spareReady) {
            if (type == EnemyType::TORIEL) {
                showMsg("* You spare TORIEL.\n* TORIEL: ... Ha... ha... Pathetic, is it not? I cannot save even a single child.\n* TORIEL: No... I understand. You would be unhappy trapped down here.\n* TORIEL: If you truly wish to leave, I will not stop you. Be good, my child. And... take care of yourself.", AFTER_SPARED);
            } else if (type == EnemyType::PAPYRUS) {
                showMsg("* You spare PAPYRUS.\n* PAPYRUS: WOWIE!! I, THE GREAT PAPYRUS, ACCEPT YOUR MERCY!\n* PAPYRUS: I CAN TELL WE ARE GOING TO BE GREAT FRIENDS. I WILL MAKE YOU SPAGHETTI TO CELEBRATE!\n* PAPYRUS: NYEH HEH HEH!!", AFTER_SPARED);
            } else {
                showMsg("* You spare SANS.\n* SANS: ...welp. that's all i got. i'm out of tricks.\n* SANS: i'm gonna go get a burger. you know how it is.\n* SANS: take care of yourself, kid.", AFTER_SPARED);
            }
        } else {
            if (type == EnemyType::TORIEL) {
                if (talkCount > 0) showMsg("* You tried to spare TORIEL.\n* TORIEL: ... I know, my child. But I cannot let you go just yet.", AFTER_ENEMY);
                else showMsg("* You tried to spare TORIEL.\n* She blocks the way with a gentle, sad smile.", AFTER_ENEMY);
            } else if (type == EnemyType::PAPYRUS) {
                if (flirtCount > 0) showMsg("* You tried to spare PAPYRUS.\n* PAPYRUS IS TOO FLUSTERED TO NOTICE!", AFTER_ENEMY);
                else showMsg("* You tried to spare PAPYRUS.\n* PAPYRUS: NYEH HEH HEH! OUR BATTLE HAS ONLY JUST BEGUN!", AFTER_ENEMY);
            } else {
                if (turnCount < 3) showMsg("* You tried to spare SANS.\n* SANS: spare? heh. we haven't even gotten started.", AFTER_ENEMY);
                else showMsg("* You tried to spare SANS.\n* SANS: nope. not yet, kid. i've still got a few tricks.", AFTER_ENEMY);
            }
        }
    } else {
        if (type == EnemyType::TORIEL) showMsg("* You tried to run away...\n* ...The way back is gone. You have to see this through.", AFTER_ENEMY);
        else if (type == EnemyType::PAPYRUS) showMsg("* You tried to run away...\n* PAPYRUS: YOU CANNOT ESCAPE THE GREAT PAPYRUS!! NYEH HEH HEH!", AFTER_ENEMY);
        else showMsg("* You tried to run away...\n* SANS: where do you think you're going, kiddo? the door is locked.", AFTER_ENEMY);
    }
}

void Battle::executeAfterMsg() {
    if (msgAfter == AFTER_ENEMY) startEnemyTurn();
    else if (msgAfter == AFTER_SPARED) beginSpareEnd();
    else if (msgAfter == AFTER_FLED) { finished = true; result = BattleResult::FLED; }
    else goMenu();
}

static int pageChars(const TextBlock& tb, int startLine, int maxLines) {
    int n = (int)tb.lines.size(); int c = 0;
    for (int i = startLine; i < n && i < startLine + maxLines; i++) c += textChars(tb.lines[i]) + 1;
    return c;
}

// ============================================================ update
void Battle::updateEnemyTurn(float dt) {
    turnTime += dt;
    while (evIdx < events.size() && events[evIdx].t <= turnTime) { events[evIdx].fn(); evIdx++; }
    updateBullets(dt);
    if (phase != PH_ENEMY) return;
    updateSoul(dt);
    collide();
    if (phase != PH_ENEMY) return;
    for (auto& b : bullets) {
        if (b.kind == BK_BLASTER && b.beamHalf > 25.f && b.t >= b.chargeTime && b.t < b.chargeTime + b.fireTime) shake = std::max(shake, 5.2f);
    }
    if (turnTime >= enemyDuration) endEnemyTurn();
}

void Battle::update(float dt) {
    phaseT += dt;
    chargeSfxCd -= dt; boneSfxCd -= dt;
    hurtT = std::max(0.f, hurtT - dt);
    invuln = std::max(0.f, invuln - dt);
    hurtFlash = std::max(0.f, hurtFlash - dt * 3.2f);
    screenFlash = std::max(0.f, screenFlash - dt * 2.4f);
    shake = std::max(0.f, shake - dt * 26.f);
    if (cleaveT > 0.f) cleaveT = std::max(0.f, cleaveT - dt);
    if (knifeHintT > 0.f) knifeHintT = std::max(0.f, knifeHintT - dt);
    updateSparks(dt);
    if (sansDodgeT > 0.f) sansDodgeT = std::max(0.f, sansDodgeT - dt);
    bcx = damp(bcx, tbcx, 15.f, dt); bcy = damp(bcy, tbcy, 15.f, dt);
    bw = damp(bw, tbw, 15.f, dt); bh = damp(bh, tbh, 15.f, dt);
    menuAlpha = damp(menuAlpha, (phase == PH_MENU || phase == PH_SUB) ? 1.f : 0.f, 16.f, dt);
    if (bubbleLife > 0.f) {
        bubbleLife -= dt;
        bubbleChars = std::min(bubbleChars + dt * 78.f, (float)bubbleTb.totalChars);
    }
    for (auto& f : floats) f.t += dt;
    floats.erase(std::remove_if(floats.begin(), floats.end(), [](const FloatTx& f) { return f.t >= f.dur; }), floats.end());

    // KR poison drain
    if (phase != PH_GAMEOVER && phase != PH_DYING && phase != PH_REWARD && phase != PH_SPARE_END && phase != PH_INTRO && krPool > 0.001f) {
        krTick += dt;
        if (krTick >= 0.55f) {
            krTick = 0.f;
            float d = std::min(1.f, krPool);
            krPool -= d; hp -= d; hurtFlash = std::max(hurtFlash, 0.7f);
            if (hp <= 0.f) {
                hp = 0.f;
                goSoulX = (phase == PH_ENEMY) ? sx : 320.f;
                goSoulY = (phase == PH_ENEMY) ? sy : 267.f;
                startGameOver();
                return;
            }
        }
    }

    if (phase == PH_GAMEOVER) {
        goT += dt;
        for (auto& s : shards) { s.vy += 330.f * dt; s.x += s.vx * dt; s.y += s.vy * dt; s.rot += s.vr * dt; }
        if (goT > 1.35f && hitConfirm()) retry();
        return;
    }

    switch (phase) {
        case PH_INTRO:
            if (phaseT > 0.75f) goMenu();
            break;
        case PH_MENU:
            if (keyHit(K_LEFT)) { selCat = (selCat + 3) % 4; Au::sfx(SFX_SEL); }
            if (keyHit(K_RIGHT)) { selCat = (selCat + 1) % 4; Au::sfx(SFX_SEL); }
            if (hitConfirm()) openCategory();
            break;
        case PH_SUB:
            if (!rows.empty()) {
                if (keyHit(K_UP)) { subSel = (subSel + (int)rows.size() - 1) % (int)rows.size(); Au::sfx(SFX_SEL); }
                if (keyHit(K_DOWN)) { subSel = (subSel + 1) % (int)rows.size(); Au::sfx(SFX_SEL); }
            }
            if (hitConfirm()) {
                if (rows.empty()) Au::sfx(SFX_CANCEL);
                else confirmSub();
            } else if (hitCancel()) {
                phase = PH_MENU; phaseT = 0.f;
                setBox(320.f, 255.f, 230.f, 140.f);
                Au::sfx(SFX_CANCEL);
            }
            break;
        case PH_FIGHT_AIM: {
            barPos += barDir * dt * 1.55f;
            if (barPos >= 1.f) { barPos = 1.f; barDir = -1.f; }
            if (barPos <= 0.f) { barPos = 0.f; barDir = 1.f; }
            if (hitConfirm()) {
                lastAcc = clampf(1.f - fabsf(barPos - 0.5f) * 2.05f, 0.f, 1.f);
                phase = PH_FIGHT_END; phaseT = 0.f;
                hurtT = 0.f;
                if (type == EnemyType::SANS && !gHasKnife) {
                    floats.push_back({"MISS", 320.f, 96.f, 0.f, 1.05f, C(255, 255, 255), 2.6f});
                    sansDodgeT = 0.55f; sansDodgeX = 86.f;
                    Au::sfx(SFX_MISS);
                    setBubble("nope.", 1.3f);
                } else if (gHasKnife) {
                    // ---- THE REAL KNIFE: overwhelming damage + a wide cleaving slash ----
                    bool crit = lastAcc >= 0.86f;
                    int dmg = 180 + (int)roundf(320.f * lastAcc);
                    if (crit) dmg = (int)roundf((float)dmg * 1.5f);
                    knifeHitCount++;
                    enemyHp = std::max(0.f, enemyHp - (float)dmg);
                    std::string label = crit ? T("CRITICAL CLEAVE ") : T("CLEAVE ");
                    floats.push_back({label + itos(dmg), 320.f, 86.f, 0.f, 1.35f, crit ? C(255, 222, 96) : C(255, 132, 108), crit ? 2.9f : 3.3f});
                    hurtT = 0.6f; enemyShakeT = 0.5f;
                    screenFlash = 0.62f; flashColor = crit ? C(255, 240, 214) : C(255, 214, 200);
                    shake = crit ? 13.f : 10.f;
                    startCleaveFx(crit);
                    Au::sfx(SFX_SLICE); Au::sfx(SFX_STAB); Au::sfx(SFX_EXPLODE);
                    if (!info.minor && enemyHp > 0.f) {
                        if (type == EnemyType::PAPYRUS) setBubble("NYEH?! WHAT?! MY BATTLE BODY?!", 1.8f);
                        else if (type == EnemyType::SANS) setBubble(knifeHitCount == 1 ? "heh. a real knife. guess dodging won't help." : "okay. ow. that actually hurts.", 1.8f);
                        else if (type == EnemyType::TORIEL) setBubble("...My child... what is that blade...?", 1.8f);
                    }
                } else {
                    int base = type == EnemyType::TORIEL ? 3 : 2;
                    int range = type == EnemyType::TORIEL ? 11 : 7;
                    // LOVE makes every strike a little stronger
                    int dmg = base + (int)roundf((float)range * lastAcc) + (Progress::get().level - 1);
                    bool crit = lastAcc >= 0.86f;
                    enemyHp = std::max(0.f, enemyHp - (float)dmg);
                    floats.push_back({std::string(crit ? T("CRITICAL ") : "") + itos(dmg), 320.f, 90.f, 0.f, 1.15f, crit ? C(255, 224, 96) : C(255, 255, 255), crit ? 2.6f : 3.1f});
                    hurtT = 0.5f; enemyShakeT = 0.4f;
                    screenFlash = 0.35f; flashColor = C(255, 255, 255); shake = 5.f;
                    Au::sfx(SFX_SLICE); Au::sfx(SFX_DAMAGE);
                    if (type == EnemyType::PAPYRUS && enemyHp > 0.f && enemyHp <= 8.f) {
                        setBubble("NYEH?! WHAT?! MY BATTLE BODY?!", 1.6f);
                    }
                }
            }
            break;
        }
        case PH_FIGHT_END:
            if (phaseT > 0.95f) {
                if (enemyHp <= 0.f) startDying();
                else startEnemyTurn();
            }
            break;
        case PH_MSG: {
            int n = (int)msgTb.lines.size();
            int pc = pageChars(msgTb, msgPageStart, msgLinesPerPage);
            msgChars = std::min(msgChars + dt * 68.f, (float)pc);
            int cnt = (int)msgChars;
            if (cnt != msgLastBlip) {
                if (cnt % 3 == 0 && cnt < pc) Au::blip(0);
                msgLastBlip = cnt;
            }
            if (hitConfirm()) {
                if (msgChars < (float)pc - 0.01f) msgChars = (float)pc;
                else {
                    msgPageStart += msgLinesPerPage;
                    if (msgPageStart < n) { msgChars = 0.f; msgLastBlip = 0; Au::sfx(SFX_SEL); }
                    else executeAfterMsg();
                }
            }
            break;
        }
        case PH_ENEMY:
            updateEnemyTurn(dt);
            break;
        case PH_SPARE_END: {
            phaseT += 0.f; // phaseT already incremented above
            for (auto& s : spareSparkles) { s.x += s.vx * dt; s.y += s.vy * dt; s.rot += s.vr * dt; }
            if (phaseT > 1.2f && !finished) { finished = true; result = BattleResult::SPARED; }
            break;
        }
        case PH_DYING: {
            dieT += dt;
            for (auto& s : dust) { s.x += s.vx * dt + sinf(dieT * 2.f + s.size * 3.f) * 8.f * dt; s.y += s.vy * dt; s.rot += s.vr * dt; }
            if (info.deathDialogue != 0) {
                if (dieT > 0.35f && !dieDlgStarted) {
                    dieDlgStarted = true;
                    gDlg.start(deathDialogue(type), [this] { beginReward(); });
                }
                if (dieDlgStarted) {
                    if (gDlg.isActive()) gDlg.update(dt);
                    else beginReward();
                }
            } else if (dieT >= info.deathDelay) {
                beginReward();
            }
            break;
        }
        case PH_REWARD: {
            rewardT += dt;
            if (rewardT > 2.1f || (rewardT > 0.55f && hitConfirm())) {
                if (!finished) { finished = true; result = BattleResult::KILLED; }
            }
            break;
        }
        default: break;
    }
}

// ============================================================ Real Knife cleave fx
void Battle::startCleaveFx(bool crit) {
    cleaveT = cleaveDur;
    cleaveCrit = crit;
    sparks.clear();
    uint32_t s = 0x9E3779B9u ^ (uint32_t)(knifeHitCount * 7919 + 17);
    auto R = [&]() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xFFFF) / 65535.f; };
    int n = crit ? 46 : 34;
    for (int i = 0; i < n; i++) {
        Spark sp;
        float a = R() * 2.f * PI;
        float speed = 90.f + R() * (crit ? 430.f : 330.f);
        sp.x = 320.f + cosf(a) * R() * 46.f;
        sp.y = 96.f + sinf(a) * R() * 34.f;
        sp.vx = cosf(a) * speed * 1.15f + (R() - 0.5f) * 80.f;
        sp.vy = sinf(a) * speed * 0.75f - 60.f;
        sp.maxLife = sp.life = 0.24f + R() * 0.46f;
        sp.size = 1.4f + R() * 2.4f;
        sp.col = (i % 3 == 0) ? C(255, 255, 255) : ((i % 3 == 1) ? (crit ? C(255, 214, 96) : C(255, 110, 92)) : C(255, 168, 140));
        sparks.push_back(sp);
    }
    // a short wide impact streak
    for (int i = 0; i < 7; i++) {
        Spark sp;
        float a = -1.05f + i * 0.30f + (R() - 0.5f) * 0.10f;
        float speed = 300.f + R() * 160.f;
        sp.x = 320.f + (R() - 0.5f) * 60.f;
        sp.y = 96.f + (R() - 0.5f) * 40.f;
        sp.vx = cosf(a) * speed; sp.vy = sinf(a) * speed;
        sp.maxLife = sp.life = 0.18f + R() * 0.12f;
        sp.size = 2.6f + R() * 2.2f;
        sp.col = C(255, 246, 236);
        sparks.push_back(sp);
    }
}
void Battle::updateSparks(float dt) {
    if (sparks.empty()) return;
    for (auto& s : sparks) {
        s.life -= dt;
        s.vy += 520.f * dt;
        s.vx *= (1.f - 1.2f * dt);
        s.x += s.vx * dt; s.y += s.vy * dt;
    }
    sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const Spark& s) { return s.life <= 0.f; }), sparks.end());
}
void Battle::drawCleave(float p, bool crit) {
    float ex = 320.f, ey = 98.f;
    float sweep = clampf(p / 0.30f, 0.f, 1.f);
    float fade = clampf((1.f - p) / 0.55f, 0.f, 1.f);
    if (fade <= 0.01f) return;
    uint32_t hot = crit ? C(255, 214, 96) : C(255, 96, 80);
    // shock ring
    float br = 22.f + easeOut(sweep) * 132.f;
    ringEllipse(ex, ey, br, br * 0.68f, 5.0f * fade + 0.8f, C(255, 240, 226, (int)(200 * fade)));
    ringEllipse(ex, ey, br * 0.74f, br * 0.5f, 2.4f * fade + 0.5f, fadeC(hot, 0.9f * fade));
    // two huge crossing crescent cuts sweeping across the enemy
    float r0 = 104.f + sweep * 58.f;
    float a0 = -2.42f + sweep * 1.34f;
    ringArc(ex, ey - 8.f, r0, r0 * 0.76f, 11.f * (0.35f + 0.65f * fade), a0, a0 + 1.18f, C(255, 255, 255, (int)(248 * fade)));
    ringArc(ex, ey - 8.f, r0 * 0.84f, r0 * 0.64f, 5.f * fade + 1.2f, a0 + 0.12f, a0 + 0.92f, fadeC(hot, 0.95f * fade));
    ringArc(ex, ey - 8.f, r0 * 0.70f, r0 * 0.52f, 2.4f * fade + 0.6f, a0 + 0.26f, a0 + 0.80f, C(255, 250, 244, (int)(210 * fade)));
    float b0 = PI - a0 - 1.18f;
    ringArc(ex, ey - 8.f, r0 * 1.08f, r0 * 0.84f, 8.5f * (0.35f + 0.65f * fade), b0 - 0.04f, b0 + 1.12f, C(255, 238, 224, (int)(230 * fade)));
    ringArc(ex, ey - 8.f, r0 * 0.92f, r0 * 0.71f, 4.f * fade + 1.f, b0 + 0.10f, b0 + 0.86f, fadeC(hot, 0.9f * fade));
    // raw scar lines carved into the target
    for (int i = 0; i < 3; i++) {
        float off = (i - 1) * 16.f;
        float sl = 0.5f + 0.5f * sweep;
        drawLine(ex - 82.f * sl + off, ey - 46.f, ex + 82.f * sl + off, ey + 46.f, 3.4f * fade + 0.6f, C(255, 248, 242, (int)(240 * fade)));
        drawLine(ex + 76.f * sl - off, ey - 48.f, ex - 72.f * sl - off, ey + 44.f, 2.0f * fade + 0.5f, fadeC(hot, 0.85f * fade));
        fillCircle(ex + 82.f * sl + off, ey + 46.f, 3.2f * fade + 0.6f, C(255, 255, 255, (int)(220 * fade)));
    }
    // blade trail (first fifth of the animation)
    if (p < 0.26f) {
        float q = p / 0.26f;
        float x1 = 54.f + q * 262.f, y1 = 16.f + q * 26.f;
        drawLine(x1, y1, x1 + 286.f, y1 + 94.f, 5.5f * (1.f - q) + 1.f, C(255, 255, 255, (int)(235 * (1.f - q))));
        drawLine(x1 + 5.f, y1 + 2.f, x1 + 291.f, y1 + 96.f, 2.4f * (1.f - q) + 0.6f, fadeC(hot, 0.9f * (1.f - q)));
        drawKnifeGlint(x1 + 286.f * 0.86f, y1 + 86.f, gT * 2.2f, 20.f + 16.f * (1.f - q), 1.f - q * 0.5f);
    }
}
void Battle::drawKnifeHud() {
    if (!gHasKnife || phase == PH_GAMEOVER) return;
    float x = SW - 26.f, y = 48.f;
    float bob = sinf(gT * 4.f) * 1.2f;
    float pulse = knifeHintT > 0.f ? (0.8f + 0.2f * sinf(gT * 16.f)) : 1.f;
    drawKnife(x - 92.f, y + 26.f + bob, 0.42f, -0.62f, 1.f);
    drawTextShadow(F_SMALL, "REAL KNIFE", x, y + 2.f, C(255, 186, 162, (int)(250 * pulse)), C(30, 4, 8, 225), 1.f, -1, 2, 1.f, 1.5f);
    drawText(F_SMALL, "ATK 999", x, y + 22.f, C(255, 228, 136, (int)(235 * pulse)), 1.f, -1, 2);
    // small pulsing red glow behind the icon
    glowCircle(x - 92.f, y + 26.f + bob, 24.f, C(255, 70, 60, (int)(46 * pulse)), 1.f);
}

// ============================================================ drawing
void Battle::drawEnemy() {
    float ex = 320.f;
    if (hurtT > 0.f) ex += sinf(hurtT * 90.f) * 5.f * (hurtT / 0.5f);
    if (info.minor) {
        if ((phase == PH_DYING || phase == PH_REWARD) && dieT > 0.22f) return;
        int expr = 0;
        if (phase == PH_ENEMY) expr = 2;
        if (spareReady && (phase == PH_MENU || phase == PH_SUB || phase == PH_MSG || phase == PH_SPARE_END)) expr = 1;
        if (hurtT > 0.06f) expr = 3;
        float hurt = clampf(hurtT / 0.2f, 0.f, 1.f);
        drawMinorEnemy(info.art, ex, ENEMY_FOOT, 0.95f, gT, expr, hurt);
        return;
    }
    if (type == EnemyType::TORIEL) {
        if ((phase == PH_DYING || phase == PH_REWARD) && dieT > 0.22f) return;
        int expr = 0, pose = 0;
        if (phase == PH_INTRO) { expr = 0; pose = 0; }
        else if (phase == PH_ENEMY) { expr = 3; pose = 1; }
        else if (phase == PH_DYING) { expr = 4; pose = 0; }
        else if (spareReady && turnCount >= 4) { expr = 2; pose = 0; }
        else if (turnCount > 0) { expr = 2; pose = 0; }
        drawToriel(ex, ENEMY_FOOT, 0.86f, gT, expr, pose);
    } else if (type == EnemyType::PAPYRUS) {
        if ((phase == PH_DYING || phase == PH_REWARD) && dieT > 0.22f) return;
        int expr = 1, pose = 0;
        if (phase == PH_INTRO) { expr = 0; pose = 1; }
        else if (phase == PH_ENEMY) { expr = 1; pose = 2; }
        if (hurtT > 0.08f) expr = 2;
        if (spareReady && (phase == PH_MENU || phase == PH_SUB ||
            (phase == PH_MSG && (fmodf(gT, 1.6f) < 0.8f)))) { if (hurtT <= 0.08f) { expr = 0; pose = 1; } }
        if (phase == PH_SPARE_END) { expr = 0; pose = 1; }
        drawPapyrus(ex, ENEMY_FOOT, 0.76f, gT, expr, pose);
    } else {
        if ((phase == PH_DYING || phase == PH_REWARD) && dieT > 0.22f) return;
        int expr = 0, pose = 0;
        if (phase == PH_INTRO) { expr = 0; pose = 0; }
        else if (phase == PH_SPARE_END) { expr = 2; pose = 2; }
        else if (spareReady && turnCount >= 6) { expr = 0; pose = 1; }
        else if (phase == PH_ENEMY || turnCount >= 2) { expr = 1; }
        float dx = 0.f;
        if (sansDodgeT > 0.f) { float p = 1.f - sansDodgeT / 0.55f; dx = sinf(p * PI) * sansDodgeX; }
        if (sansDodgeT > 0.f) {
            for (int i = 0; i < 5; i++) {
                float a = clampf(sansDodgeT / 0.55f, 0.f, 1.f) * 160.f;
                drawLine(ex + dx - 26.f - i * 9.f, 62.f + i * 16.f, ex + dx - 62.f - i * 9.f, 62.f + i * 16.f, 3.f, C(120, 214, 255, (int)a));
            }
        }
        drawSans(ex + dx, ENEMY_FOOT, 1.0f, gT, expr, pose, expr == 1 ? 1.f : 0.f);
    }
}

void Battle::drawBubble() {
    if (bubbleLife <= 0.f || bubbleDur <= 0.f) return;
    float aIn = clampf((bubbleDur - bubbleLife) / 0.12f, 0.f, 1.f);
    float aOut = clampf(bubbleLife / 0.25f, 0.f, 1.f);
    float a = std::min(aIn, aOut);
    if (a <= 0.01f) return;
    float maxW = 0.f;
    for (auto& l : bubbleTb.lines) maxW = std::max(maxW, textWidth(F_SMALL, l, 1.f));
    float bx = 14.f, by = 10.f;
    float bwd = maxW + 28.f, bht = (float)bubbleTb.lines.size() * 23.f + 18.f;
    uint32_t frame = fadeC(C(26, 18, 36), a);
    uint32_t fillc = fadeC(C(248, 246, 238), a);
    fillRoundRect(bx + 3.f, by + 5.f, bwd, bht, 11.f, C(0, 0, 0, (int)(85 * a)));
    fillRoundRect(bx - 3.f, by - 3.f, bwd + 6.f, bht + 6.f, 12.f, frame);
    // tail toward enemy
    fillTriangle(bx + bwd - 3.f, by + bht - 34.f, bx + bwd + 18.f, by + bht - 18.f, bx + bwd - 3.f, by + bht - 10.f, frame);
    fillRoundRect(bx, by, bwd, bht, 9.f, fillc);
    fillTriangle(bx + bwd - 2.f, by + bht - 30.f, bx + bwd + 13.f, by + bht - 18.f, bx + bwd - 2.f, by + bht - 13.f, fillc);
    // text
    int budget = (int)bubbleChars;
    float ty = by + 9.f;
    for (auto& l : bubbleTb.lines) {
        if (budget <= 0) break;
        drawText(F_SMALL, l, bx + 14.f, ty, fadeC(C(30, 22, 36), a), 1.f, std::min(budget, textChars(l)));
        budget -= textChars(l) + 1;
        ty += 23.f;
    }
}

void Battle::drawBoxBack() {
    float x = bcx - bw * 0.5f, y = bcy - bh * 0.5f;
    fillRoundRect(x - 2.f, y - 2.f, bw + 8.f, bh + 8.f, 13.f, C(0, 0, 0, 100));
    fillRoundRect(x - 4.f, y - 4.f, bw + 8.f, bh + 8.f, 12.f, C(252, 251, 254));
    fillRoundRect(x, y, bw, bh, 8.f, C(5, 5, 10, 224));
    // inner soft top glow
    if (phase == PH_ENEMY) fillRoundRect(x + 3.f, y + 3.f, bw - 6.f, 14.f, 6.f, C(255, 255, 255, 8));
}

void Battle::drawBullets(bool beamsOnly, bool headsOnly) {
    if (beamsOnly) {
        for (auto& b : bullets) if (b.kind == BK_PLATFORM) drawBoneH(b.x, b.y, b.w, 15.f, C(74, 168, 255), C(16, 56, 120));
        for (auto& b : bullets) {
            if (b.kind == BK_BONE_V) {
                if (b.blue) drawBoneV(b.x, b.y, b.h, 15.f, C(72, 166, 255), C(16, 56, 120));
                else drawBoneV(b.x, b.y, b.h, 15.f, C(250, 248, 240), C(38, 30, 52));
            } else if (b.kind == BK_BONE_H) {
                if (b.blue) drawBoneH(b.x, b.y, b.w, 15.f, C(72, 166, 255), C(16, 56, 120));
                else drawBoneH(b.x, b.y, b.w, 15.f, C(250, 248, 240), C(38, 30, 52));
            }
        }
        for (auto& b : bullets) {
            if (b.kind == BK_FIRE) drawFireball(b.x, b.y, b.r, gT, b.seed, false);
            else if (b.kind == BK_PELLET) {
                fillCircle(b.x, b.y, b.r + 2.4f, C(32, 24, 44));
                fillCircle(b.x, b.y, b.r, C(250, 248, 238));
                fillCircle(b.x - b.r * 0.3f, b.y - b.r * 0.3f, b.r * 0.35f, C(255, 255, 255));
            } else if (b.kind == BK_BLASTER) {
                float ch = clampf(b.t / b.chargeTime, 0.f, 1.f);
                float fire = 0.f;
                if (b.t >= b.chargeTime && b.t < b.chargeTime + b.fireTime) {
                    fire = std::min(1.f, std::min((b.t - b.chargeTime) / 0.04f, (b.chargeTime + b.fireTime - b.t) / 0.05f));
                    fire = clampf(fire, 0.f, 1.f);
                }
                if (fire > 0.f) drawBlasterBeam(b.x, b.y, b.angle, b.bscale, ch, fire, gT, b.beamHalf);
            }
        }
        // soul
        float blink = 1.f;
        if (invuln > 0.f && hurtFlash < 0.05f) blink = 0.45f + 0.55f * (sinf(gT * 42.f) > 0.f ? 1.f : 0.35f);
        drawSoul(sx, sy, soulBlue, std::max(hurtFlash, 0.f), blink);
    }
    if (headsOnly) {
        for (auto& b : bullets) {
            if (b.kind != BK_BLASTER) continue;
            float ch = clampf(b.t / b.chargeTime, 0.f, 1.f);
            float fire = 0.f;
            if (b.t >= b.chargeTime && b.t < b.chargeTime + b.fireTime) {
                fire = std::min(1.f, std::min((b.t - b.chargeTime) / 0.04f, (b.chargeTime + b.fireTime - b.t) / 0.05f));
                fire = clampf(fire, 0.f, 1.f);
            }
            drawBlasterHead(b.x, b.y, b.angle, b.bscale, ch, fire, gT, b.beamHalf);
        }
    }
}

void Battle::drawFightBar() {
    float fx0 = bcx - bw * 0.5f + 38.f, fx1 = bcx + bw * 0.5f - 38.f;
    float barW = fx1 - fx0;
    float cy = bcy - 6.f;
    fillRoundRect(fx0 - 16.f, cy - 34.f, barW + 32.f, 68.f, 8.f, C(20, 19, 32, 235));
    fillRoundRect(fx0 - 16.f, cy - 34.f, barW + 32.f, 3.f, 1.5f, C(255, 255, 255, 40));
    // target zone
    fillRect(fx0 + barW * 0.42f, cy - 24.f, barW * 0.16f, 48.f, C(255, 236, 150, 26));
    fillRect(fx0 + barW * 0.42f - 1.f, cy - 24.f, 2.f, 48.f, C(255, 236, 150, 110));
    fillRect(fx0 + barW * 0.58f - 1.f, cy - 24.f, 2.f, 48.f, C(255, 236, 150, 110));
    // ticks
    for (int i = 0; i <= 10; i++) {
        float tx = fx0 + barW * (i / 10.f);
        float hh = (i == 5) ? 18.f : 8.f;
        fillRect(tx - 1.f, cy - 24.f - (i == 5 ? 4.f : 0.f), 2.f, hh, C(255, 255, 255, i == 5 ? 120 : 50));
        fillRect(tx - 1.f, cy + 24.f - hh + (i == 5 ? 4.f : 0.f), 2.f, hh, C(255, 255, 255, i == 5 ? 120 : 50));
    }
    // base line
    fillRect(fx0, cy - 1.5f, barW, 3.f, C(255, 255, 255, 34));
    // moving bar
    bool locked = (phase != PH_FIGHT_AIM);
    float pos = fx0 + barPos * barW;
    uint32_t bc = locked ? (lastAcc >= 0.86f ? C(255, 224, 96) : (lastAcc >= 0.5f ? C(160, 230, 255) : C(200, 200, 210)))
                         : C(255, 255, 255);
    fillRect(pos - 8.f, cy - 30.f, 16.f, 60.f, fadeC(bc, 0.22f));
    fillRect(pos - 3.f, cy - 32.f, 6.f, 64.f, fadeC(bc, 0.55f));
    fillRect(pos - 2.f, cy - 34.f, 4.f, 68.f, bc);
    // prompt
    if (!locked) {
        float pu = 0.6f + 0.4f * sinf(gT * 7.f);
        drawText(F_SMALL, gHasKnife ? "PRESS Z TO CLEAVE!" : "PRESS Z TO STRIKE!", bcx, bcy + 36.f,
                 gHasKnife ? C(255, 190, 170, (int)(230 * pu)) : C(230, 226, 240, (int)(210 * pu)), 1.f, -1, 1);
    }
    // slash effect on enemy (drawn in screen coords, clip is box-only so we skip; handled in drawFloats)
}

void Battle::drawSubMenu() {
    float x = bcx - bw * 0.5f + 48.f;
    float y = bcy - bh * 0.5f + 14.f;
    if (rows.empty()) {
        drawText(F_BODY, "* You have nothing to use.", bcx, bcy - 20.f, C(240, 238, 246), 1.f, -1, 1);
        return;
    }
    for (int i = 0; i < (int)rows.size(); i++) {
        bool sel = (i == subSel);
        uint32_t col = sel ? C(255, 232, 110) : C(226, 222, 236);
        if (sel) {
            float bob = sinf(gT * 8.f) * 1.2f;
            drawHeartPixel(bcx - bw * 0.5f + 26.f, y + 17.f + bob, 2.f, C(238, 40, 48));
        }
        std::string line = "* " + rows[i].name;
        if (sel) drawText(F_BODY, line, x + 1.f, y + 1.f, C(0, 0, 0, 160), 1.f);
        drawText(F_BODY, line, x, y, col, 1.f);
        if (!rows[i].right.empty()) {
            drawText(F_SMALL, rows[i].right, bcx + bw * 0.5f - 26.f, y + 7.f, sel ? C(255, 232, 110) : C(180, 176, 196), 1.f, -1, 2);
        }
        y += 31.f;
    }
    fillRect(bcx - bw * 0.5f + 20.f, y + 3.f, bw - 40.f, 1.6f, C(255, 255, 255, 36));
    if (subSel >= 0 && subSel < (int)rows.size()) {
        drawText(F_SMALL, rows[subSel].desc, bcx - bw * 0.5f + 26.f, y + 10.f, C(184, 180, 200), 1.f);
    }
}

void Battle::drawMsg() {
    float x = bcx - bw * 0.5f + 24.f;
    float y = bcy - bh * 0.5f + 14.f;
    int n = (int)msgTb.lines.size();
    int end = std::min(n, msgPageStart + msgLinesPerPage);
    int budget = (int)msgChars;
    for (int i = msgPageStart; i < end; i++) {
        int len = textChars(msgTb.lines[i]);
        if (budget > 0) drawText(F_BODY, msgTb.lines[i], x, y, C(248, 246, 240), 1.f, std::min(budget, len));
        budget -= len + 1;
        y += 31.f;
    }
    int pc = pageChars(msgTb, msgPageStart, msgLinesPerPage);
    if (msgChars >= (float)pc - 0.01f) {
        float bob = sinf(gT * 6.f) * 2.2f;
        float ax = bcx + bw * 0.5f - 24.f, ay = bcy + bh * 0.5f - 18.f + bob;
        fillTriangle(ax - 7.f, ay - 5.f, ax + 7.f, ay - 5.f, ax, ay + 6.f, C(255, 222, 96));
    }
}

void Battle::drawButtons() {
    if (menuAlpha < 0.02f) return;
    static const char* names[4] = {"FIGHT", "ACT", "ITEM", "MERCY"};
    static const uint32_t cols[4] = {C(255, 152, 54), C(96, 184, 255), C(98, 226, 132), C(255, 214, 84)};
    static const float xs[4] = {96.f, 230.f, 366.f, 508.f};
    for (int i = 0; i < 4; i++) {
        bool sel = (i == selCat) && (phase == PH_MENU || phase == PH_SUB);
        uint32_t col = sel ? mixC(cols[i], C(255, 255, 255), 0.18f) : mixC(cols[i], C(38, 34, 50), 0.55f);
        drawTextShadow(F_TITLE, names[i], xs[i], 388.f, fadeC(col, menuAlpha), C(6, 5, 10, menuAlpha * 0.9f), 2.f, -1, 1, menuAlpha, 2.5f);
        if (sel) {
            float bob = sinf(gT * 7.f) * 1.8f;
            float tw = textWidth(F_TITLE, names[i], 2.f);
            drawHeartPixel(xs[i] - tw * 0.5f - 22.f, 400.f + bob, 2.f, C(240, 38, 46), menuAlpha);
        }
    }
}

void Battle::drawHpBar() {
    if (phase == PH_GAMEOVER) return;
    float x = 36.f, y = 452.f;
    drawText(F_SMALL, "HP", x, y - 8.f, C(244, 242, 250), 1.f);
    float bx0 = x + 34.f, bw0 = 118.f, bh0 = 13.f;
    fillRoundRect(bx0 - 2.f, y - 2.f, bw0 + 4.f, bh0 + 4.f, 4.f, C(250, 250, 252));
    fillRoundRect(bx0, y, bw0, bh0, 2.5f, C(26, 22, 34));
    float fr = clampf(hp / maxhp, 0.f, 1.f);
    uint32_t fillCol = C(255, 222, 70);
    if (hp <= 5.f) fillCol = mixC(C(255, 222, 70), C(255, 80, 60), 0.5f + 0.5f * sinf(gT * 9.f));
    if (fr > 0.f) fillRoundRect(bx0, y, bw0 * fr, bh0, 2.5f, fillCol);
    if (krPool > 0.01f && hp > 0.f) {
        float kr = std::min(krPool, hp) / maxhp;
        float start2 = std::max(0.f, fr - kr);
        fillRoundRect(bx0 + bw0 * start2, y, bw0 * (fr - start2), bh0, 1.5f, C(178, 98, 255));
    }
    std::string nums = itos((int)ceilf(hp)) + " / " + itos((int)maxhp);
    drawText(F_SMALL, nums, bx0 + bw0 + 14.f, y - 8.f, C(248, 246, 250), 1.f);
    if (krPool > 0.01f) {
        float pu = 0.65f + 0.35f * sinf(gT * 8.f);
        drawTextShadow(F_SMALL, "KR", bx0 + bw0 + 104.f, y - 8.f, C(196, 120, 255, (int)(255 * pu)), C(40, 0, 60, 160), 1.f, -1, 0, 1.f, 1.5f);
    }
    // ---- Level / LOVE / EXP readout ----
    Progress& pr = Progress::get();
    float rx = SW - 32.f;
    drawTextShadow(F_TITLE, "LV " + itos(pr.level), rx, 427.f, C(255, 226, 112), C(30, 18, 6, 220), 1.15f, -1, 2, 1.f, 2.f);
    drawText(F_SMALL, "LOVE " + itos(pr.love()), rx, 446.f, C(214, 232, 255), 1.f, -1, 2);
    float ex0 = SW - 208.f, ey0 = 466.f, ew = 176.f, eh = 6.f;
    drawText(F_SMALL, "EXP " + itos(pr.expInLevel()) + "/" + itos(pr.expSpan()), ex0, 446.f, C(196, 214, 236), 1.f);
    fillRoundRect(ex0 - 1.5f, ey0 - 1.5f, ew + 3.f, eh + 3.f, 3.f, C(246, 244, 250));
    fillRoundRect(ex0, ey0, ew, eh, 2.f, C(24, 20, 34));
    float ef = clampf((float)pr.expInLevel() / (float)pr.expSpan(), 0.f, 1.f);
    if (ef > 0.f) fillRoundRect(ex0, ey0, std::max(3.f, ew * ef), eh, 2.f, C(104, 214, 255));
}

void Battle::drawFloats() {
    for (auto& f : floats) {
        float p = clampf(f.t / f.dur, 0.f, 1.f);
        float pop = f.t < 0.14f ? easeOutBack(f.t / 0.14f) : 1.f;
        float a = clampf((1.f - p) / 0.25f, 0.f, 1.f);
        float yy = f.y - easeOut(p) * 26.f;
        drawTextShadow(F_TITLE, f.text, f.x, yy, fadeC(f.col, a), C(20, 10, 20, a), f.scale * (0.6f + 0.4f * pop), -1, 1, a, 3.f);
    }
    // slash arc
    if (phase == PH_FIGHT_END && !gHasKnife && type != EnemyType::SANS && phaseT < 0.36f) {
        float p = phaseT / 0.36f;
        float r = 58.f + p * 46.f;
        float a0 = -1.9f + p * 1.3f, a1 = a0 + 1.05f;
        uint32_t c = C(255, 255, 255, (int)(235 * (1.f - p)));
        ringArc(320.f, 96.f, r, r * 0.82f, 7.f * (1.f - p * 0.5f), a0, a1, c);
        ringArc(320.f, 96.f, r * 0.72f, r * 0.6f, 4.f * (1.f - p * 0.5f), a0 + 0.3f, a1, fadeC(C(255, 236, 160), 1.f - p));
    }
    if (phase == PH_FIGHT_END && !gHasKnife && type == EnemyType::SANS && phaseT < 0.32f) {
        float p = phaseT / 0.32f;
        ringArc(320.f, 96.f, 62.f + p * 30.f, 52.f + p * 24.f, 6.f, -1.9f + p * 1.2f, -0.8f + p * 1.2f, C(220, 244, 255, (int)(200 * (1.f - p))));
    }
}

void Battle::drawGameOver() {
    float dim = clampf(goT / 0.55f, 0.f, 1.f);
    fillRect(0, 0, SW, SH, C(2, 1, 4, (int)(232 * dim)));
    // shards (little hearts drifting up and falling)
    if (goT < 1.3f) {
        for (auto& s : shards) drawHeartPixelRot(s.x, s.y, s.size, s.col, s.rot, clampf(1.f - (goT - 0.85f) / 0.45f, 0.f, 1.f));
    }
    if (goT > 0.45f) {
        float a = clampf((goT - 0.45f) / 0.4f, 0.f, 1.f);
        float sc = 4.f + (1.f - easeOut(a)) * 1.6f;
        drawTextShadow(F_TITLE, "GAME OVER", 320.f, 146.f, C(255, 72, 64, (int)(255 * a)), C(46, 4, 8, (int)(230 * a)), sc, -1, 1, a, 5.f);
    }
    if (goT > 0.95f) {
        float a = clampf((goT - 0.95f) / 0.5f, 0.f, 1.f);
        std::string flavor;
        if (type == EnemyType::TORIEL) flavor = "You cannot give up just yet...\nToriel is still holding back. Stay determined!";
        else if (type == EnemyType::PAPYRUS) flavor = "DON'T WORRY, HUMAN! THE GREAT PAPYRUS BELIEVES IN YOU!\nSTAY DETERMINED! NYEH HEH HEH!";
        else if (info.minor) flavor = "You cannot give up just yet...\nStay determined!";
        else flavor = "heh. didn't think you'd give up that easy.\n...get up, kid. stay determined.";
        TextBlock tb = makeText(F_SMALL, flavor, 540.f, 1.f);
        float yy = 262.f - tb.lines.size() * 12.f;
        drawBlock(tb, 320.f, yy, C(242, 238, 230, (int)(255 * a)), -1, 1, 28.f, a);
    }
    if (goT > 1.35f) {
        float pu = 0.55f + 0.45f * sinf(gT * 6.f);
        drawText(F_TITLE, "PRESS Z TO STAY DETERMINED", 320.f, 356.f, C(255, 224, 96, (int)(230 * pu)), 1.6f, -1, 1);
    }
}

void Battle::drawDying() {
    float a = clampf(1.f - (dieT - 0.4f) / 1.6f, 0.f, 1.f);
    for (auto& s : dust) {
        fillRect(s.x - s.size * 0.5f, s.y - s.size * 0.5f, s.size, s.size, fadeC(s.col, a * 0.9f));
    }
    if (gDlg.isActive()) gDlg.draw();
}

void Battle::drawReward() {
    float a = clampf(rewardT / 0.22f, 0.f, 1.f);
    fillRect(0, 0, SW, SH, C(4, 3, 10, (int)(168 * a)));
    float py = 146.f + (1.f - easeOut(a)) * 14.f;
    float px = 136.f, pw = 368.f, ph = 194.f;
    fillRoundRect(px - 4.f, py - 4.f, pw + 8.f, ph + 8.f, 16.f, C(248, 246, 252, (int)(255 * a)));
    fillRoundRect(px, py, pw, ph, 13.f, C(12, 10, 22, (int)(248 * a)));
    fillRoundRect(px + 8.f, py + 8.f, pw - 16.f, 2.f, 1.f, C(255, 255, 255, (int)(26 * a)));
    drawTextShadow(F_TITLE, T("YOU WON!"), 320.f, py + 18.f, fadeC(C(255, 228, 110), a), C(60, 24, 8, (int)(220 * a)), 2.2f, -1, 1, a, 2.6f);
    drawText(F_BODY, std::string("+ ") + itos(rewardExp) + " EXP", 320.f, py + 54.f, fadeC(C(150, 226, 255), a), 1.f, -1, 1, a);

    Progress& pr = Progress::get();
    float bx = px + 44.f, by = py + 92.f, bwid = pw - 88.f, bht = 12.f;
    float prevExp = (float)(pr.exp - rewardExp);
    float curExp = prevExp + (float)rewardExp * clampf((rewardT - 0.15f) / 0.75f, 0.f, 1.f);
    auto frac = [&](float e) {
        if (pr.level >= Progress::kMaxLevel) return 1.f;
        float lo = (float)pr.expFloor(), hi = (float)pr.expForNext();
        return clampf((e - lo) / std::max(1.f, hi - lo), 0.f, 1.f);
    };
    fillRoundRect(bx - 2.f, by - 2.f, bwid + 4.f, bht + 4.f, 5.f, fadeC(C(248, 248, 252), a));
    fillRoundRect(bx, by, bwid, bht, 3.f, fadeC(C(26, 22, 36), a));
    float fill = frac(curExp);
    if (rewardNewLevel > rewardOldLevel && curExp < (float)pr.expFloor()) fill = 1.f;
    if (fill > 0.f) fillRoundRect(bx, by, std::max(4.f, bwid * fill), bht, 3.f, fadeC(C(104, 214, 255), a));
    std::string expTxt = itos((int)curExp) + " / " + (pr.level >= Progress::kMaxLevel ? std::string("MAX") : itos(pr.expForNext()));
    drawText(F_SMALL, expTxt, 320.f, py + 108.f, fadeC(C(190, 208, 232), a), 1.f, -1, 1, a);
    std::string lvLine = std::string(T("LEVEL ")) + itos(pr.level) + "    " + T("LOVE ") + itos(pr.love());
    drawText(F_BODY, lvLine, 320.f, py + 131.f, fadeC(C(244, 240, 250), a), 1.f, -1, 1, a);
    if (rewardNewLevel > rewardOldLevel) {
        float pu = 0.75f + 0.25f * sinf(gT * 8.f);
        std::string up = std::string(T("LEVEL UP!")) + "  " + T("LOVE ") + itos(rewardOldLevel) + " -> " + itos(rewardNewLevel);
        drawTextShadow(F_BODY, up, 320.f, py + 160.f, fadeC(C(255, 228, 100), a * pu), C(70, 30, 6, (int)(a * 220)), 1.0f, -1, 1, a, 1.8f);
    } else {
        drawText(F_SMALL, T("Z: CONTINUE"), 320.f, py + 166.f, fadeC(C(176, 170, 198), a), 1.f, -1, 1, a);
    }
}

void Battle::drawNameTag() {
    const char* nm = info.name;
    uint32_t col = info.tint;
    float w = textWidth(F_SMALL, nm, 1.f);
    float x = SW - 26.f, y = 14.f;
    if (phase == PH_ENEMY || phase == PH_GAMEOVER) return;
    drawTextShadow(F_SMALL, nm, x, y, fadeC(col, 0.85f), C(10, 8, 16, 200), 1.f, -1, 2, 1.f, 1.5f);
    drawHeartPixel(x - w - 16.f, y + 12.f, 1.4f, C(238, 40, 48), 0.9f);
}

void Battle::draw() {
    drawBattleBG(info.theme, gT);
    // enemy
    drawEnemy();
    drawBubble();
    drawBoxBack();

    float x = bcx - bw * 0.5f, y = bcy - bh * 0.5f;
    if (phase == PH_ENEMY) {
        gfxSetClip((int)floorf(x) + 3, (int)floorf(y) + 3, (int)floorf(bw) - 6, (int)floorf(bh) - 6);
        drawBullets(true, false);
        gfxClearClip();
        drawBullets(false, true);
    } else {
        gfxSetClip((int)floorf(x) + 3, (int)floorf(y) + 3, (int)floorf(bw) - 6, (int)floorf(bh) - 6);
        if (phase == PH_FIGHT_AIM || phase == PH_FIGHT_END) drawFightBar();
        else if (phase == PH_SUB) drawSubMenu();
        else if (phase == PH_MSG) drawMsg();
        gfxClearClip();
    }
    // spare sparkles (drawn over enemy)
    if (phase == PH_SPARE_END) {
        for (auto& s : spareSparkles) {
            float a = clampf(1.f - phaseT / 1.25f, 0.f, 1.f);
            float tw = 0.6f + 0.4f * sinf(gT * 12.f + s.size * 4.f);
            fillRect(s.x - s.size * 0.5f, s.y - s.size * 0.5f, s.size, s.size, fadeC(s.col, a * tw));
            fillRect(s.x - s.size * 1.4f, s.y - 0.9f, s.size * 2.8f, 1.8f, fadeC(s.col, a * tw * 0.7f));
            fillRect(s.x - 0.9f, s.y - s.size * 1.4f, 1.8f, s.size * 2.8f, fadeC(s.col, a * tw * 0.7f));
        }
    }

    // Real Knife cleave (screen space, over enemy and box)
    if (cleaveT > 0.f) drawCleave(1.f - cleaveT / cleaveDur, cleaveCrit);
    for (auto& sp : sparks) {
        float a = clampf(sp.life / sp.maxLife, 0.f, 1.f);
        if (a <= 0.02f) continue;
        drawLine(sp.x, sp.y, sp.x - sp.vx * 0.035f, sp.y - sp.vy * 0.035f, sp.size * (0.5f + 0.5f * a), fadeC(sp.col, a));
        fillCircle(sp.x, sp.y, sp.size * 0.42f * a + 0.4f, fadeC(C(255, 248, 240), a));
    }

    drawNameTag();
    drawFloats();
    drawButtons();
    drawHpBar();
    drawKnifeHud();
    if (phase == PH_DYING) drawDying();
    if (phase == PH_SPARE_END) {
        float a = clampf((phaseT - 0.35f) / 0.85f, 0.f, 1.f);
        if (a > 0.f) fillRect(0, 0, SW, SH, C(255, 255, 252, (int)(a * 235)));
    }
    if (phase == PH_REWARD) drawReward();
    if (phase == PH_GAMEOVER) {
        drawGameOver();
    }
    // screen shake
    if (shake > 0.2f) {
        int dx = (int)roundf(sinf(gT * 83.f) * shake);
        int dy = (int)roundf(cosf(gT * 71.f) * shake * 0.8f);
        fbShift(dx, dy);
    }
    // flash
    if (screenFlash > 0.01f) {
        fillRect(0, 0, SW, SH, fadeC(flashColor, 0.30f * clampf(screenFlash, 0.f, 1.f)));
    }
}
