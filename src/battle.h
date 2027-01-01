// battle.h - Undertale-style turn based bullet-dodging battle system.
#pragma once
#include "engine.h"
#include "art.h"
#include "audio.h"
#include "dialogue.h"
#include "enemies.h"
#include "progression.h"
#include <functional>

enum class BattleResult { NONE = 0, SPARED, KILLED, FLED };

class Battle {
public:
    EnemyType type;
    EnemyDef info;
    BattleResult result = BattleResult::NONE;
    bool finished = false;
    float hp = 20.f, maxhp = 20.f;

    explicit Battle(EnemyType t);
    void update(float dt);
    void draw();
    int musicId() const;
    int dbgPhase() const { return (int)phase; }
    float dbgEnemyHp() const { return enemyHp; }
    int dbgSel() const { return selCat; }
    int dbgSub() const { return subSel; }
    void dbgSet(float php, float ehp) { if (php > 0.f) hp = std::min(php, maxhp); if (ehp >= 0.f) enemyHp = ehp; }

private:
    // ---------- constants ----------
    static constexpr float AX0 = 60.f, AX1 = 580.f, AY0 = 162.f, AY1 = 362.f;
    static constexpr float AL = 70.f, AR = 570.f, AT = 172.f, AB = 352.f; // inner arena bounds
    static constexpr float CX = 320.f;
    static constexpr float ENEMY_FOOT = 150.f;

    enum Phase { PH_INTRO, PH_MENU, PH_SUB, PH_FIGHT_AIM, PH_FIGHT_END, PH_MSG, PH_ENEMY, PH_SPARE_END, PH_DYING, PH_REWARD, PH_GAMEOVER };
    enum { CAT_FIGHT = 0, CAT_ACT, CAT_ITEM, CAT_MERCY };
    enum { G_DOWN = 0, G_LEFT, G_RIGHT, G_UP };
    enum { AFTER_ENEMY = 0, AFTER_SPARED = 1, AFTER_MENU = 2, AFTER_FLED = 3 };
    enum { BK_PELLET = 0, BK_FIRE, BK_BONE_V, BK_BONE_H, BK_BLASTER, BK_PLATFORM };

    struct Bullet {
        int kind = 0;
        float x = 0, y = 0, vx = 0, vy = 0;
        float w = 0, h = 0, r = 0;
        float t = 0, life = 12, seed = 0;
        bool blue = false, kr = false, dead = false;
        int dmg = 2;
        // blaster
        float angle = 0, chargeTime = 0.8f, fireTime = 0.3f, beamHalf = 12.f, bscale = 1.f;
        bool firedSfx = false, chargeSfx = false;
        // homing fire
        float homing = 0, speed = 0;
    };
    struct SpawnEv { float t; std::function<void()> fn; };
    struct InvItem { std::string name; int heal; std::string desc; int count; int initial; };
    struct MenuRow { std::string name, desc, right; };
    struct FloatTx { std::string text; float x, y, t, dur; uint32_t col; float scale; };
    struct Shard { float x, y, vx, vy, rot, vr, size; uint32_t col; };
    struct Spark { float x, y, vx, vy, life, maxLife, size; uint32_t col; };

    // ---------- state ----------
    Phase phase = PH_INTRO;
    float phaseT = 0.f;
    int selCat = CAT_FIGHT;
    int subSel = 0;
    std::vector<MenuRow> rows;
    std::vector<InvItem> items;

    // box (animated center + size)
    float bcx = 320, bcy = 255, bw = 60, bh = 40;
    float tbcx = 320, tbcy = 255, tbw = 220, tbh = 140;

    // enemy
    float enemyHp = 40, enemyMaxHp = 40;
    bool spareReady = false;
    int turnCount = 0;
    int talkCount = 0, flirtCount = 0, actProgress = 0;
    float hurtT = 0.f;
    float sansDodgeT = 0.f;
    float sansDodgeX = 0.f;
    float enemyShakeT = 0.f;

    // soul
    float sx = 320, sy = 267, svx = 0, svy = 0, kbx = 0, kby = 0;
    bool soulBlue = false;
    int grav = G_DOWN;
    bool grounded = false;
    float jumpCd = 0.f;
    float invuln = 0.f, hurtFlash = 0.f;
    bool soulDead = false;
    float lastLand = 0.f;

    // bullets + events
    std::vector<Bullet> bullets;
    std::vector<SpawnEv> events;
    size_t evIdx = 0;
    float turnTime = 0.f, enemyDuration = 1.f;
    float rngLocal = 1.f;
    float chargeSfxCd = 0.f, boneSfxCd = 0.f;

    // fight
    float barPos = 0.f, barDir = 1.f;
    float lastAcc = 0.f;
    bool fightHitApplied = false;
    float slashT = 0.f;

    // Real Knife cleave fx
    float cleaveT = 0.f, cleaveDur = 0.66f;
    bool cleaveCrit = false;
    int knifeHitCount = 0;
    float knifeHintT = 0.f;
    std::vector<Spark> sparks;
    void startCleaveFx(bool crit);
    void updateSparks(float dt);
    void drawCleave(float p, bool crit);
    void drawKnifeHud();

    // message
    std::string msgRaw;
    TextBlock msgTb;
    float msgChars = 0.f;
    int msgPageStart = 0;
    int msgAfter = AFTER_ENEMY;
    int msgLinesPerPage = 5;
    int msgLastBlip = 0;

    // bubble
    std::string bubbleText;
    TextBlock bubbleTb;
    float bubbleLife = 0.f, bubbleDur = 0.f;
    float bubbleChars = 0.f;

    // fx
    float shake = 0.f;
    float screenFlash = 0.f;
    uint32_t flashColor = C(255, 255, 255);
    std::vector<FloatTx> floats;
    float menuAlpha = 0.f;

    // kr
    float krPool = 0.f, krTick = 0.f;

    // game over
    float goT = 0.f;
    float goSoulX = 320, goSoulY = 267;
    std::vector<Shard> shards;
    bool goRetryHandled = false;

    // dying + reward
    float dieT = 0.f;
    bool dieDlgStarted = false;
    bool dieFinishRequested = false;
    std::vector<Shard> dust;
    std::vector<Shard> spareSparkles;
    float rewardT = 0.f;
    int rewardExp = 0;
    int rewardOldLevel = 1, rewardNewLevel = 1;

    // ---------- helpers ----------
    void setBox(float cx, float cy, float w, float h);
    void goMenu();
    void setBubble(const std::string& txt, float dur);
    void showMsg(const std::string& txt, int after);
    void openCategory();
    void buildRows();
    void confirmSub();
    void confirmBossAct(int sub);
    void confirmMinorAct(int sub);
    void confirmItem(int sub);
    void confirmMercy(int sub);
    void executeAfterMsg();
    void startEnemyTurn();
    void endEnemyTurn();
    void startGameOver();
    void retry();
    void startDying();
    void beginReward();
    void beginSpareEnd();
    void updateSpareState();

    // bullets
    Bullet& addB(int kind);
    void spawnPellet(float x, float y, float vx, float vy, int dmg, bool kr, float r, float life);
    void spawnFire(float x, float y, float vx, float vy, float r, int dmg, bool kr = false, float homing = 0.f, float life = 8.f, float speed = 0.f);
    void spawnBoneV(float cx, float top, float h, float vx, float vy = 0.f, bool blue = false, bool kr = false, int dmg = 2);
    void spawnBoneH(float left, float cy, float w, float vx, float vy = 0.f, bool blue = false, bool kr = false, int dmg = 2);
    void spawnPlatform(float left, float cy, float w);
    void spawnBlaster(float x, float y, float angle, float scale, float charge, float fireT, float beamHalf, bool kr, int dmg);
    void blasterFrom(int side, float along, float charge = 0.8f, float bscale = 1.f, float beamHalf = 12.f, bool kr = true, int dmg = 1, float lead = 0.12f, bool useAngle = false, float forceAngle = 0.f, float fixedX = 0.f, float fixedY = 0.f);
    void gateV(bool fromLeft, float gapCY, float gapHalf, float speed, bool blue, bool kr, int dmg);
    void boneHFrom(bool fromLeft, float cy, float w, float speed, bool blue, bool kr, int dmg);
    void updateBullets(float dt);
    void updateSoul(float dt);
    void updateBlueSoul(float dt);
    void collide();
    void hurt(int dmg, bool kr, float fx, float fy);
    void at(float t, std::function<void()> fn) { events.push_back({t, std::move(fn)}); }

    // patterns
    void patternToriel(int n);
    void patternPapyrus(int n);
    void patternSans(int n);
    void patternMinor(int n);
    void updateEnemyTurn(float dt);

    // drawing
    void drawEnemy();
    void drawBubble();
    void drawBoxBack();
    void drawBoxContent();
    void drawBullets(bool beamsOnly, bool headsOnly);
    void drawSubMenu();
    void drawButtons();
    void drawHpBar();
    void drawMsg();
    void drawFightBar();
    void drawFloats();
    void drawGameOver();
    void drawDying();
    void drawReward();
    void drawNameTag();
};
