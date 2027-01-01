#include "game.h"
#include "engine.h"
#include "art.h"
#include "audio.h"
#include "dialogue.h"
#include "battle.h"
#include "progression.h"
#include "enemies.h"
#include <cstdio>
#include <functional>
#include <vector>
#include <string>

enum class Scene { TITLE, INTRO, FLOWEY, RUINS, SNOWDIN, HALL, BATTLE, ENDING };

static inline float hash01(uint32_t n) {
    n = (n << 13) ^ n;
    n = n * (n * n * 15731u + 789221u) + 1376312589u;
    return (float)(n & 0x7fffffffu) / 2147483647.f;
}

static std::string itos(int v) { char b[24]; snprintf(b, sizeof(b), "%d", v); return std::string(b); }

// the secret Real Knife (found half-buried in Snowdin): hugely raises FIGHT damage and adds a cleave
bool gHasKnife = false;

static void drawSmallHp(float hp, float maxhp) {
    float x = 36.f, y = 452.f;
    drawText(F_SMALL, "HP", x, y - 8.f, C(244, 242, 250), 1.f);
    float bx0 = x + 34.f, bw0 = 118.f, bh0 = 13.f;
    fillRoundRect(bx0 - 2.f, y - 2.f, bw0 + 4.f, bh0 + 4.f, 4.f, C(250, 250, 252));
    fillRoundRect(bx0, y, bw0, bh0, 2.5f, C(26, 22, 34));
    float fr = clampf(hp / maxhp, 0.f, 1.f);
    uint32_t fillCol = C(255, 222, 70);
    if (hp <= 5.f) fillCol = mixC(C(255, 222, 70), C(255, 80, 60), 0.5f + 0.5f * sinf(gT * 9.f));
    if (fr > 0.f) fillRoundRect(bx0, y, bw0 * fr, bh0, 2.5f, fillCol);
    std::string nums = itos((int)ceilf(hp)) + " / " + itos((int)maxhp);
    drawText(F_SMALL, nums, bx0 + bw0 + 14.f, y - 8.f, C(248, 246, 250), 1.f);
}

struct Game::Impl {
    Scene scene = Scene::TITLE;
    float sceneT = 0.f;

    // transition
    struct Trans {
        bool active = false; int dir = 0; float t = 0.f;
        float outT = 0.55f, inT = 0.55f; uint32_t color = 0; int maxA = 255;
        std::function<void()> mid;
    } trans;

    // settings
    bool musicOn = true, sfxOn = true, scanOn = true;
    bool showFps = true, fps165 = true;
    int curMusic = -1;

    // title
    int titleSub = 0; // 0 main, 1 options, 2 credits
    int titleSel = 0, optSel = 0;

    // intro
    int introPage = 0; float introChars = 0.f;

    // flowey
    int flowStage = 0; // 0 dialogue, 1 tutorial, 2 toriel dialogue
    float flowRise = 0.f; float flowBaseY = 360.f; float flowT = 0.f;
    std::vector<std::string> flowTexts;
    // tutorial
    int tutSt = 0; float tutStT = 0.f; int tutRound = 0; float tutHP = 20.f;
    float tsx = 320.f, tsy = 318.f, tkx = 0.f, tky = 0.f;
    struct TP { float x, y, vx, vy, t; bool launched, dead; };
    std::vector<TP> tps;
    struct TFire { float x, y, vx, vy, r; };
    std::vector<TFire> tfires;
    std::string tutBubble; float tutBubbleChars = 0.f, tutBubbleT = 0.f, tutBubbleDur = 0.f; int tutBubbleTotal = 0;
    float tutWaveT = 0.f, tutShake = 0.f, tutFlash = 0.f, tutBox = 0.f, tutHitCd = 0.f;
    float torielX = -90.f; float flowExpr = 1; float tutFlashA = 0.f;
    float tutSpawnT = 0.f;

    // walker scenes (free 2D roaming on the walkable floor of each map)
    float friskX = 100.f, friskFoot = 446.f, friskDir = 1.f, walkPhase = 0.f; bool friskMoving = false;
    int walkStep = 0;
    struct SnowPrint { float x, y, age, dir; };
    std::vector<SnowPrint> snowPrints;
    float snowPrintT = 0.f;
    bool knifeNear = false;
    float pickFlash = 0.f;
    static constexpr float KNIFE_X = 150.f, KNIFE_Y = 404.f;
    static constexpr float SAVE_RUINS_X = 142.f, SAVE_RUINS_Y = 438.f;
    static constexpr float SAVE_SNOW_X = 250.f, SAVE_SNOW_Y = 454.f;
    bool triggered = false;
    bool pendingHallAfter = false;
    bool hallAfter = false, sansWalkAway = false, endingWalk = false; bool endingTriggered = false;
    float sansX = 480.f; float bright = 0.f;
    float hintAlpha = 1.f;
    bool floweyWatch = false; // Flowey gloating in Snowdin after the RUINS
    float saveFlash = 0.f;
    bool nearSave = false;

    // side encounters
    Scene returnScene = Scene::RUINS;
    float returnX = 100.f, returnFoot = 446.f, returnDir = 1.f;
    float encMeter = 0.f, encNext = 150.f, encGrace = 1.5f;
    EnemyType lastEnc = EnemyType::FROGGIT;

    // battle
    std::unique_ptr<Battle> battle; bool battleEnding = false;

    // ending
    int endStage = 0; float endScroll = 0.f; float creditsTotal = 0.f;
    std::string endLine; float endChars = 0.f;
    bool darkEnding = false;

    // ============================================================ helpers
    void playMusic(int id) {
        if (curMusic == id) return;
        curMusic = id;
        Au::music(id);
    }
    void applyAudio() {
#ifdef __EMSCRIPTEN__
        EM_ASM({ if (window.AudioSys) { AudioSys.setMusic($0); AudioSys.setSfx($1); } }, musicOn ? 1 : 0, sfxOn ? 1 : 0);
#endif
    }
    void fadeTo(std::function<void()> mid, float outT, float inT, uint32_t color = C(0, 0, 0), int maxA = 255) {
        trans.active = true; trans.dir = 1; trans.t = 0.f; trans.outT = outT; trans.inT = inT;
        trans.color = color; trans.maxA = maxA; trans.mid = std::move(mid);
    }
    void updateTrans(float dt) {
        if (!trans.active) return;
        if (trans.dir > 0) {
            trans.t += dt / std::max(0.01f, trans.outT);
            if (trans.t >= 1.f) {
                trans.t = 1.f; trans.dir = -1;
                auto m = trans.mid; trans.mid = nullptr;
                if (m) m();
            }
        } else {
            trans.t -= dt / std::max(0.01f, trans.inT);
            if (trans.t <= 0.f) { trans.t = 0.f; trans.active = false; trans.dir = 0; }
        }
    }
    void drawTrans() {
        if (!trans.active || trans.t <= 0.f) return;
        fillRect(0, 0, SW, SH, fadeC(trans.color, smooth01(trans.t) * (trans.maxA / 255.f)));
    }

    void closeDialogue() { gDlg.active = false; gDlg.onDone = nullptr; gDlg.idx = 0; }

    void startBattle(EnemyType t) {
        battle.reset(new Battle(t));
        battleEnding = false;
        scene = Scene::BATTLE; sceneT = 0.f;
        closeDialogue();
        playMusic(battle->musicId());
    }

    void startMinorBattle(EnemyType t, Scene from) {
        returnScene = from; returnX = friskX; returnFoot = friskFoot; returnDir = friskDir;
        battle.reset(new Battle(t));
        battleEnding = false;
        lastEnc = t;
        encMeter = 0.f; encNext = rndR(80.f, 125.f);
        scene = Scene::BATTLE; sceneT = 0.f;
        closeDialogue();
        playMusic(battle->musicId());
    }

    void setScene(Scene s) {
        scene = s; sceneT = 0.f; gDlg.active = false; gDlg.onDone = nullptr;
        switch (s) {
            case Scene::TITLE:
                titleSub = 0; titleSel = 0; playMusic(M_TITLE);
                break;
            case Scene::INTRO:
                introPage = 0; introChars = 0.f; playMusic(M_TITLE);
                break;
            case Scene::FLOWEY:
                flowStage = 0; flowRise = 0.f; flowBaseY = 360.f; flowT = 0.f; playMusic(M_FLOWEY);
                gDlg.start({
                    dl(SP_NARR, "* You wake up in a bed of golden flowers."),
                    dl(SP_FLOWEY, "* Howdy! I'm FLOWEY. FLOWEY the FLOWER!", 1),
                    dl(SP_FLOWEY, "* Hmm... You're new to the UNDERGROUND, aren't you?", 0),
                    dl(SP_FLOWEY, "* Golly, you must be so confused.", 1),
                    dl(SP_FLOWEY, "* Someone ought to teach you how things work around here!", 0),
                    dl(SP_FLOWEY, "* I guess little old me will have to do.", 1),
                    dl(SP_FLOWEY, "* Ready? Here we go!", 1),
                }, [this] { flowStage = 1; initTutorial(); });
                break;
            case Scene::RUINS: {
                friskX = 100.f; friskFoot = 446.f; friskDir = 1.f; walkPhase = 0.f; walkStep = 0; triggered = false;
                snowPrints.clear(); snowPrintT = 0.f; knifeNear = false; pickFlash = 0.f;
                floweyWatch = false; saveFlash = 0.f; nearSave = false;
                encMeter = 0.f; encNext = rndR(70.f, 105.f); encGrace = 0.25f;
                playMusic(M_RUINS);
                gDlg.start({
                    dl(SP_NARR, "* THE RUINS. An ancient home of monsters, lit by soft violet light."),
                    dl(SP_TORIEL, "* This way, my child. Stay close to me.", 0),
                    dl(SP_NARR, "* Golden flowers drift through the still air. Somewhere ahead, something waits in the doorway."),
                });
                break;
            }
            case Scene::SNOWDIN: {
                friskX = 84.f; friskFoot = 444.f; friskDir = 1.f; walkPhase = 0.f; walkStep = 0; triggered = false;
                snowPrints.clear(); snowPrintT = 0.f; knifeNear = false; pickFlash = 0.f;
                saveFlash = 0.f; nearSave = false;
                encMeter = 0.f; encNext = rndR(75.f, 110.f); encGrace = 0.3f;
                playMusic(M_SNOWDIN);
                if (Progress::get().torielKilled) {
                    floweyWatch = true;
                    gDlg.start({
                        dl(SP_FLOWEY, "* Howdy! ...Did you have fun up there?", 2),
                        dl(SP_FLOWEY, "* She really cared about you, you know. And you just... well.", 0),
                        dl(SP_FLOWEY, "* ...Anyway! Snowdin is just ahead. Don't keep everyone waiting!", 4),
                        dl(SP_NARR, "* The snow swallows your footprints almost as fast as you make them. Somewhere ahead, a town glows faintly."),
                    });
                } else {
                    floweyWatch = false;
                    gDlg.start({
                        dl(SP_NARR, "* You step out into the cold. Snow falls softly over a quiet town."),
                        dl(SP_NARR, "* Behind you, the door to the RUINS closes with a soft, final click."),
                    });
                }
                break;
            }
            case Scene::HALL: {
                playMusic(M_HALL);
                nearSave = false; saveFlash = 0.f;
                Progress& pr = Progress::get();
                if (pendingHallAfter) {
                    pendingHallAfter = false; hallAfter = true;
                    friskX = 290.f; friskFoot = 444.f; friskDir = 1.f; walkPhase = 0.f;
                    triggered = true; sansX = 486.f; sansWalkAway = false; endingWalk = false; endingTriggered = false; bright = 0.f;
                    if (pr.papyrusKilled) {
                        gDlg.start({
                            dl(SP_SANS, "* ...welp. that's all i got.", 0),
                            dl(SP_SANS, "* i'm gonna go get a burger. you want anything?", 0),
                            dl(SP_NARR, "* You shake your head. You do not trust your voice."),
                            dl(SP_SANS, "* heh. suit yourself, kid.", 2),
                            dl(SP_SANS, "* ...i don't know what paps would say to you now.", 2),
                            dl(SP_SANS, "* go on. get out of here. and kid... don't come back.", 0),
                        }, [this] { sansWalkAway = true; });
                    } else {
                        gDlg.start({
                            dl(SP_SANS, "* ...welp. that's all i got.", 0),
                            dl(SP_SANS, "* i'm gonna go get a burger. you want anything?", 0),
                            dl(SP_NARR, "* You shake your head, smiling."),
                            dl(SP_SANS, "* heh. suit yourself, kid.", 2),
                            dl(SP_SANS, "* take care of yourself. and... say hi to the sun for me.", 2),
                            dl(SP_SANS, "* see ya.", 0),
                        }, [this] { sansWalkAway = true; });
                    }
                } else {
                    hallAfter = false; sansWalkAway = false; endingWalk = false; endingTriggered = false;
                    friskX = 84.f; friskFoot = 444.f; friskDir = 1.f; walkPhase = 0.f; walkStep = 0; triggered = false;
                    sansX = 486.f; bright = 0.f;
                    if (pr.papyrusKilled) {
                        gDlg.start({
                            dl(SP_NARR, "* THE LAST CORRIDOR. Golden light spills across the floor, cold and heavy."),
                            dl(SP_NARR, "* Someone is waiting for you at the end of the hall. He is not smiling."),
                        });
                    } else {
                        gDlg.start({ dl(SP_NARR, "* THE LAST CORRIDOR. Golden light spills across the floor, as if the sun itself were waiting at the end.") });
                    }
                }
                break;
            }
            case Scene::ENDING: {
                endStage = 0; endScroll = 0.f; endChars = 0.f;
                darkEnding = Progress::get().sansKilled;
                playMusic(M_ENDING);
                break;
            }
            default: break;
        }
        if (s != Scene::BATTLE) { battle.reset(); }
    }

    // ============================================================ init
    void init() {
        rngSeed(0xC0FFEEu);
#ifdef __EMSCRIPTEN__
        int sv = EM_ASM_INT({ try { return (window.localStorage && localStorage.getItem('ut_lang') !== null) ? parseInt(localStorage.getItem('ut_lang')) : 1; } catch (e) { return 1; } });
        gLang = (sv == 0) ? 0 : 1;
        int kv = EM_ASM_INT({ try { return (window.localStorage && localStorage.getItem('ut_knife') === '1') ? 1 : 0; } catch (e) { return 0; } });
        gHasKnife = kv != 0;
#endif
        setScene(Scene::TITLE);
        gInputLock = true;
        trans.active = true; trans.dir = -1; trans.t = 1.f; trans.outT = 0.2f; trans.inT = 0.9f; trans.color = C(0, 0, 0);
        scene = Scene::TITLE; titleSub = 0; titleSel = 0; playMusic(M_TITLE);
    }

    // ============================================================ TITLE
    void updateTitle(float dt) {
        if (trans.active) return;
        if (titleSub == 0) {
            if (keyHit(K_UP)) { titleSel = (titleSel + 2) % 3; Au::sfx(SFX_SEL); }
            if (keyHit(K_DOWN)) { titleSel = (titleSel + 1) % 3; Au::sfx(SFX_SEL); }
            if (hitConfirm()) {
                Au::sfx(SFX_CONFIRM);
                if (titleSel == 0) { Progress::get().resetRun(); fadeTo([this] { setScene(Scene::INTRO); }, 0.5f, 0.5f, C(0, 0, 0)); }
                else if (titleSel == 1) { titleSub = 1; optSel = 0; Au::sfx(SFX_MENU_OPEN); }
                else { titleSub = 2; Au::sfx(SFX_MENU_OPEN); }
            }
        } else if (titleSub == 1) {
            if (keyHit(K_UP)) { optSel = (optSel + 6) % 7; Au::sfx(SFX_SEL); }
            if (keyHit(K_DOWN)) { optSel = (optSel + 1) % 7; Au::sfx(SFX_SEL); }
            bool toggle = keyHit(K_LEFT) || keyHit(K_RIGHT) || hitConfirm();
            if (toggle) {
                if (optSel == 0) { musicOn = !musicOn; applyAudio(); Au::sfx(SFX_CONFIRM); }
                else if (optSel == 1) { sfxOn = !sfxOn; applyAudio(); Au::sfx(SFX_CONFIRM); }
                else if (optSel == 2) { scanOn = !scanOn; Au::sfx(SFX_CONFIRM); }
                else if (optSel == 3) {
                    gLang = (gLang == 1) ? 0 : 1; Au::sfx(SFX_CONFIRM);
#ifdef __EMSCRIPTEN__
                    EM_ASM({ try { localStorage.setItem('ut_lang', $0); } catch (e) {} }, gLang);
#endif
                }
                else if (optSel == 4) { fps165 = !fps165; Au::sfx(SFX_CONFIRM); }
                else if (optSel == 5) { showFps = !showFps; Au::sfx(SFX_CONFIRM); }
                else { titleSub = 0; Au::sfx(SFX_CANCEL); }
            }
            if (hitCancel()) { titleSub = 0; Au::sfx(SFX_CANCEL); }
        } else if (titleSub == 2) {
            if (hitConfirm() || hitCancel()) { titleSub = 0; Au::sfx(SFX_CANCEL); }
        }
    }

    void drawTitle() {
        drawTitleBG(gT);
        drawLogo(320.f, 86.f, 7.f, gT);
        drawTextShadow(F_SMALL, "A FAN TRIBUTE TO UNDERTALE", 320.f, 158.f, C(218, 206, 246), C(10, 6, 24, 200), 1.f, -1, 1, 0.95f, 1.6f);
        // floating heart emblem
        float hb = sinf(gT * 1.7f) * 4.f;
        glowCircle(320.f, 216.f + hb, 46.f, C(236, 48, 60, 46), 1.f);
        drawHeartPixel(320.f, 216.f + hb, 4.2f, C(238, 40, 48));
        for (int i = 0; i < 6; i++) {
            float a = gT * 0.7f + i * PI / 3.f;
            float rr = 46.f + sinf(gT * 2.f + i) * 5.f;
            float sx = 320.f + cosf(a) * rr, sy = 216.f + hb + sinf(a) * rr * 0.8f;
            fillCircle(sx, sy, 1.8f, C(255, 236, 180, 150));
        }
        if (titleSub == 0) {
            static const char* items[3] = {"START GAME", "OPTIONS", "CREDITS"};
            for (int i = 0; i < 3; i++) {
                bool sel = (i == titleSel);
                float y = 310.f + i * 40.f;
                uint32_t col = sel ? C(255, 228, 100) : C(170, 162, 194);
                if (sel) {
                    float pu = 0.75f + 0.25f * sinf(gT * 5.f);
                    drawTextShadow(F_TITLE, items[i], 320.f, y, col, fadeC(C(70, 30, 10), pu), 2.f, -1, 1, 1.f, 2.6f);
                    float tw = textWidth(F_TITLE, items[i], 2.f);
                    float bob = sinf(gT * 7.f) * 2.f;
                    drawHeartPixel(320.f - tw * 0.5f - 26.f, y + 9.f + bob, 2.f, C(240, 40, 48));
                } else {
                    drawTextShadow(F_TITLE, items[i], 320.f, y, col, C(8, 6, 20, 220), 2.f, -1, 1, 1.f, 2.4f);
                }
            }
            float pu = 0.55f + 0.45f * (0.5f + 0.5f * sinf(gT * 3.2f));
            drawText(F_SMALL, "ARROWS: MOVE    Z / ENTER: CONFIRM    X: BACK", 320.f, 430.f, C(206, 200, 226, (int)(215 * pu)), 1.f, -1, 1);
            fillRect(40.f, 448.f, 560.f, 1.f, C(255, 255, 255, 26));
            drawText(F_SMALL, "v1.0  C++26 + WebAssembly", 18.f, 458.f, C(150, 144, 176, 190), 1.f);
            drawText(F_SMALL, "FAN-MADE / NON-COMMERCIAL", 622.f, 458.f, C(150, 144, 176, 190), 1.f, -1, 2);
        } else if (titleSub == 1) {
            fillRect(0, 0, SW, SH, C(0, 0, 0, 130));
            fillRoundRect(126.f, 102.f, 392.f, 322.f, 14.f, C(240, 238, 250));
            fillRoundRect(122.f, 98.f, 396.f, 322.f, 14.f, C(252, 251, 255));
            fillRoundRect(126.f, 102.f, 388.f, 314.f, 11.f, C(12, 10, 20, 245));
            drawTextShadow(F_TITLE, "OPTIONS", 320.f, 118.f, C(255, 228, 100), C(60, 20, 10, 220), 2.f, -1, 1, 1.f, 2.5f);
            const char* labels[7] = {"MUSIC", "SOUND EFFECTS", "SCANLINES", "LANGUAGE", "FRAME RATE", "SHOW FPS", "BACK"};
            for (int i = 0; i < 7; i++) {
                bool sel = (i == optSel);
                float y = 166.f + i * 34.f;
                uint32_t col = sel ? C(255, 230, 120) : C(210, 204, 230);
                if (sel) drawHeartPixel(154.f, y + 16.f, 1.8f, C(240, 40, 48));
                drawText(F_BODY, labels[i], 176.f, y, col, 1.f);
                if (i < 6) {
                    bool on = false;
                    const char* val = "";
                    uint32_t vcol = C(160, 150, 176);
                    if (i == 0) { on = musicOn; val = on ? "ON" : "OFF"; }
                    else if (i == 1) { on = sfxOn; val = on ? "ON" : "OFF"; }
                    else if (i == 2) { on = scanOn; val = on ? "ON" : "OFF"; }
                    else if (i == 3) { on = (gLang == 1); val = (gLang == 1) ? "中文" : "ENGLISH"; vcol = C(140, 214, 255); }
                    else if (i == 4) { on = fps165; val = fps165 ? "165 FPS" : "VSYNC"; }
                    else { on = showFps; val = on ? "ON" : "OFF"; }
                    if (i != 3) vcol = on ? C(120, 226, 140) : C(160, 150, 176);
                    drawText(F_BODY, val, 472.f, y, vcol, 1.f, -1, 2);
                }
            }
            drawText(F_SMALL, "UP / DOWN: SELECT    Z / LEFT / RIGHT: CHANGE    X: BACK", 320.f, 436.f, C(160, 152, 186), 1.f, -1, 1);
        } else {
            fillRect(0, 0, SW, SH, C(4, 3, 10, 196));
            drawTextShadow(F_TITLE, "CREDITS", 320.f, 26.f, C(255, 228, 100), C(60, 20, 10, 220), 3.f, -1, 1, 1.f, 3.5f);
            struct CL { int st; const char* t; };
            static const CL cls[] = {
                {0, "UNDERTALE FAN TRIBUTE"},
                {2, "Original game, characters and world created by Toby Fox"},
                {3, ""},
                {0, "This Tribute"},
                {2, "C++26 compiled to WebAssembly"},
                {2, "Software pixel renderer / procedural vector-pixel art"},
                {2, "From-scratch battle engine / live chiptune synthesizer"},
                {3, ""},
                {0, "Fonts (SIL Open Font License 1.1)"},
                {2, "Press Start 2P - CodeMan38 / VT323 - Peter Hull"},
                {3, ""},
                {1, "All music is an original homage melody,"},
                {1, "synthesized live in your own browser."},
                {1, "No original UNDERTALE assets are included."},
                {1, "Made with love, for the fans."},
                {3, ""},
                {0, "Thank you for playing. Stay determined."},
            };
            float y = 64.f;
            for (auto& c : cls) {
                if (c.st == 0) { drawText(F_BODY, c.t, 320.f, y, C(255, 232, 140), 1.f, -1, 1); y += 26.f; }
                else if (c.st == 2) { drawText(F_SMALL, c.t, 320.f, y + 2.f, C(216, 212, 232), 1.f, -1, 1); y += 22.f; }
                else if (c.st == 1) { drawText(F_SMALL, c.t, 320.f, y + 2.f, C(168, 162, 192), 1.f, -1, 1); y += 21.f; }
                else { y += 12.f; }
            }
            float pu = 0.55f + 0.45f * (0.5f + 0.5f * sinf(gT * 3.2f));
            drawText(F_SMALL, "PRESS Z OR X TO RETURN", 320.f, 452.f, C(230, 224, 240, (int)(220 * pu)), 1.f, -1, 1);
        }
    }

    // ============================================================ INTRO
    static const std::vector<std::string>& introPages() {
        static const std::vector<std::string> pages = {
            "Long ago, two races ruled over Earth:\nHUMANS and MONSTERS.",
            "One day, war broke out between the two races.",
            "After a long battle, the humans were victorious.\nThey sealed the monsters underground with a magic spell.",
            "Many years later...\n\nMT. EBOTT\n201X",
            "Legends say that those who climb the mountain\nnever return.",
            "* A child climbs the mountain in the rain...\n\n* ...and falls into a world of monsters.",
        };
        return pages;
    }
    void updateIntro(float dt) {
        if (trans.active) return;
        const auto& pages = introPages();
        const std::string& pg = pages[introPage];
        int pc = makeText(F_BODY, pg, 540.f, 1.f).totalChars;
        introChars += dt * 36.f;
        if ((int)introChars > pc) introChars = (float)pc;
        if (hitConfirm()) {
            if (introChars < (float)pc - 0.5f) introChars = (float)pc;
            else {
                introPage++;
                introChars = 0.f; Au::sfx(SFX_SEL);
                if (introPage >= (int)pages.size()) {
                    fadeTo([this] { setScene(Scene::FLOWEY); }, 0.7f, 0.8f, C(0, 0, 0));
                }
            }
        }
    }
    void drawIntro() {
        drawTitleBG(gT, 0.60f);
        // soft central light
        glowCircle(320.f, 230.f, 300.f, C(80, 50, 110, 40), 1.f);
        const auto& pages = introPages();
        if (introPage >= (int)pages.size()) return;
        const std::string& pg = pages[introPage];
        TextBlock tb = makeText(F_BODY, pg, 540.f, 1.f);
        float h = blockHeight(tb, 38.f);
        drawBlock(tb, 320.f, 236.f - h * 0.5f, C(246, 242, 234), (int)introChars, 1, 38.f);
        // page dots
        for (int i = 0; i < (int)pages.size(); i++) {
            float dx = 320.f + (i - ((int)pages.size() - 1) * 0.5f) * 16.f;
            fillCircle(dx, 436.f, 3.f, i == introPage ? C(255, 226, 110) : C(255, 255, 255, 55));
        }
        drawWorldHint("Z / ENTER: NEXT", 0.92f);
    }

    // ============================================================ FLOWEY
    void setTutBubble(const std::string& s, float dur) {
        tutBubble = T(s); tutBubbleChars = 0.f; tutBubbleDur = dur; tutBubbleT = 0.f;
        tutBubbleTotal = makeText(F_SMALL, tutBubble, 262.f, 1.f).totalChars;
    }
    void initTutorial() {
        flowStage = 1; tutSt = 0; tutStT = 0.f; tutRound = 0; tutHP = 20.f;
        tsx = 320.f; tsy = 318.f; tkx = tky = 0.f; tps.clear(); tfires.clear();
        tutBox = 0.f; tutShake = 0.f; tutFlash = 0.f; tutHitCd = 0.f; torielX = -90.f; flowExpr = 1;
        tutWaveT = 0.f; tutSpawnT = 0.f;
        setTutBubble("See that heart? That is your SOUL, the very culmination of your being!", 3.8f);
    }
    void startTutWave(int round) {
        tps.clear();
        float cx = 320.f, cy = 318.f;
        for (int i = 0; i < 5; i++) {
            float a = deg2radf(205.f + i * 32.5f);
            TP p;
            p.x = cx + cosf(a) * 118.f; p.y = cy + sinf(a) * 52.f;
            p.vx = p.vy = 0.f; p.t = 0.f; p.launched = false; p.dead = false;
            tps.push_back(p);
        }
        tutWaveT = 0.f;
    }
    static float deg2radf(float d) { return d * PI / 180.f; }
    void updateTutorial(float dt) {
        tutBox = damp(tutBox, 1.f, 9.f, dt);
        tutShake = std::max(0.f, tutShake - dt * 24.f);
        tutFlash = std::max(0.f, tutFlash - dt * 2.6f);
        tutHitCd = std::max(0.f, tutHitCd - dt);
        if (tutBubbleDur > 0.f) {
            tutBubbleT += dt;
            tutBubbleChars = std::min(tutBubbleChars + dt * 62.f, (float)tutBubbleTotal);
        }
        tutStT += dt;
        const float BL = 142.f, BR = 498.f, BT = 263.f, BB = 373.f; // soul bounds
        // soul movement
        float ix = (keyDown(K_RIGHT) ? 1.f : 0.f) - (keyDown(K_LEFT) ? 1.f : 0.f);
        float iy = (keyDown(K_DOWN) ? 1.f : 0.f) - (keyDown(K_UP) ? 1.f : 0.f);
        if (ix != 0.f && iy != 0.f) { ix *= 0.7071f; iy *= 0.7071f; }
        if (tutSt <= 8) {
            tsx += ix * 152.f * dt; tsy += iy * 152.f * dt;
            tsx = clampf(tsx, BL, BR); tsy = clampf(tsy, BT, BB);
        }

        switch (tutSt) {
            case 0: case 1: case 2: {
                if (tutStT > tutBubbleDur) {
                    if (tutSt == 0) { tutSt = 1; tutStT = 0; setTutBubble("Your SOUL starts off weak, but can grow strong if you gain a lot of LV.", 3.8f); }
                    else if (tutSt == 1) { tutSt = 2; tutStT = 0; setTutBubble("You want some LOVE, don't you? Don't worry, I'll share some with you!", 3.8f); }
                    else { tutSt = 3; tutStT = 0; setTutBubble("Down here, LOVE is shared through little white \"friendliness pellets\"!", 3.6f); }
                }
                break;
            }
            case 3: { // speech then wave
                if (tutStT > tutBubbleDur) {
                    tutSt = 4; tutStT = 0; tutWaveT = 0.f;
                    setTutBubble(tutRound == 0 ? "Here, have some!" : (tutRound == 1 ? "Catch!" : "One more! Eat up!"), 0.9f);
                    startTutWave(tutRound);
                }
                break;
            }
            case 4: { // wave active
                tutWaveT += dt;
                float lead = 0.10f;
                for (auto& p : tps) {
                    if (p.dead) continue;
                    p.t += dt;
                    if (!p.launched && p.t > 0.55f) {
                        p.launched = true;
                        float tx = tsx + ix * 152.f * lead, ty = tsy + iy * 152.f * lead;
                        float dx = tx - p.x, dy = ty - p.y, l = sqrtf(dx * dx + dy * dy) + 0.001f;
                        p.vx = dx / l * 172.f; p.vy = dy / l * 172.f;
                        Au::sfx(SFX_FIRE);
                    }
                    if (p.launched) { p.x += p.vx * dt; p.y += p.vy * dt; }
                    if (p.x < 90.f || p.x > 550.f || p.y < 215.f || p.y > 420.f) { p.dead = true; }
                    if (p.launched && tutHitCd <= 0.f && dist2(p.x, p.y, tsx, tsy) < 12.5f) {
                        p.dead = true;
                        if (tutHP > 1.f) tutHP -= 1.f;
                        tutHitCd = 0.6f; tutShake = 6.f; tutFlash = 0.7f; Au::sfx(SFX_HURT);
                        for (auto& q : tps) q.dead = true;
                        tutSt = 5; tutStT = 0.f; tutBubbleT = 0;
                        setTutBubble("Haha! You IDIOT!", 1.0f);
                        flowExpr = 2;
                    }
                }
                bool any = false;
                for (auto& p : tps) if (!p.dead) any = true;
                if (any && tutWaveT > 3.4f) { for (auto& p : tps) p.dead = true; any = false; }
                if (!any && tutSt == 4) {
                    if (tutStT < 99.f) { // ensure bubble if dodged
                        if (tutBubbleT < 0.01f) { setTutBubble("Hey! You missed!", 1.0f); flowExpr = 4; }
                    }
                    if (tutBubbleT > 1.05f) {
                        tutRound++;
                        if (tutRound < 3) { tutSt = 3; tutStT = 0.f; setTutBubble(tutRound == 1 ? "Catch!" : "One more!", 0.8f); flowExpr = 1; }
                        else { tutSt = 6; tutStT = 0.f; setTutBubble("You know what's going on here, don't you?", 2.6f); flowExpr = 2; }
                    }
                }
                break;
            }
            case 5: { // hit reaction bubble
                if (tutBubbleT > 1.1f) {
                    tutRound++;
                    flowExpr = 1;
                    if (tutRound < 3) { tutSt = 3; tutStT = 0.f; setTutBubble("Let's try that again!", 0.8f); }
                    else { tutSt = 6; tutStT = 0.f; setTutBubble("You know what's going on here, don't you?", 2.6f); flowExpr = 2; }
                }
                break;
            }
            case 6: {
                if (tutStT > 2.7f) { tutSt = 7; tutStT = 0.f; setTutBubble("You just want to see what happens.", 2.3f); flowExpr = 3; }
                break;
            }
            case 7: {
                if (tutStT > 2.4f) {
                    tutSt = 8; tutStT = 0.f; tps.clear();
                    for (int i = 0; i < 18; i++) {
                        float a = i * (2.f * PI / 18.f);
                        TP p; p.x = 320.f + cosf(a) * 150.f; p.y = 318.f + sinf(a) * 55.f;
                        float dx = tsx - p.x, dy = tsy - p.y, l = sqrtf(dx * dx + dy * dy) + 0.001f;
                        p.vx = dx / l * (l / 1.5f); p.vy = dy / l * (l / 1.5f); p.t = 0.f; p.launched = true; p.dead = false;
                        tps.push_back(p);
                    }
                    setTutBubble("Asgore will make you a nice cup of tea. Just hold still, okay?", 2.0f);
                    flowExpr = 2;
                }
                break;
            }
            case 8: { // ring closing
                for (auto& p : tps) { if (!p.dead) { p.x += p.vx * dt; p.y += p.vy * dt; } }
                if (tutStT > 1.9f) {
                    tutSt = 9; tutStT = 0.f; tutFlash = 1.2f; tutBubbleDur = 0.f;
                    tfires.clear();
                    Au::sfx(SFX_FIRE);
                    flowExpr = 3;
                }
                break;
            }
            case 9: { // rescue
                torielX = damp(torielX, 112.f, 6.f, dt);
                // spawn fireballs
                tutSpawnT += dt;
                if (tutSpawnT > 0.045f && tutStT < 0.9f) {
                    tutSpawnT = 0.f;
                    TFire l; l.x = torielX + 46.f; l.y = 280.f + rndR(0.f, 92.f); l.vx = 640.f; l.vy = rndR(-18.f, 18.f); l.r = 17.f;
                    tfires.push_back(l);
                    TFire r2; r2.x = 552.f; r2.y = 280.f + rndR(0.f, 92.f); r2.vx = -640.f; r2.vy = rndR(-18.f, 18.f); r2.r = 17.f;
                    tfires.push_back(r2);
                }
                for (auto& f : tfires) { f.x += f.vx * dt; f.y += f.vy * dt; }
                for (auto& p : tps) {
                    if (p.dead) continue;
                    for (auto& f : tfires) {
                        if (dist2(p.x, p.y, f.x, f.y) < f.r + 12.f) { p.dead = true; break; }
                    }
                }
                if (tutStT > 1.15f) {
                    tps.clear(); tfires.clear();
                    flowStage = 2; flowT = 0.f;
                    gDlg.start({
                        dl(SP_TORIEL, "* What a terrible creature, torturing such a poor, innocent youth...", 2),
                        dl(SP_TORIEL, "* Ah, do not be afraid, my child. I am TORIEL, caretaker of the RUINS.", 0),
                        dl(SP_TORIEL, "* I pass through this place every day to see if anyone has fallen down.", 0),
                        dl(SP_TORIEL, "* You are the first human to come here in a long time.", 0),
                        dl(SP_TORIEL, "* Come! I will guide you through the catacombs.", 0),
                    }, [this] { fadeTo([this] { setScene(Scene::RUINS); }, 0.7f, 0.8f, C(0, 0, 0)); });
                    tutHP = 20.f; Au::sfx(SFX_HEAL);
                }
                break;
            }
            default: break;
        }
    }
    void updateFlowey(float dt) {
        flowT += dt;
        if (flowStage == 0) {
            flowRise = std::min(1.f, flowRise + dt * 0.85f);
            if (gDlg.isActive()) gDlg.update(dt);
            else if (flowStage == 0) { /* callback sets stage */ }
        } else if (flowStage == 1) {
            flowRise = 1.f;
            updateTutorial(dt);
        } else if (flowStage == 2) {
            flowRise = std::max(0.f, flowRise - dt * 2.2f);
            if (gDlg.isActive()) gDlg.update(dt);
        }
    }
    void drawTutBoxBack(float x, float y, float w, float h) {
        fillRoundRect(x - 2.f, y - 2.f, w + 8.f, h + 8.f, 13.f, C(0, 0, 0, 100));
        fillRoundRect(x - 4.f, y - 4.f, w + 8.f, h + 8.f, 12.f, C(252, 251, 254));
        fillRoundRect(x, y, w, h, 8.f, C(5, 5, 10, 224));
    }
    void drawTutBubble() {
        if (tutBubbleDur <= 0.f || tutBubble.empty()) return;
        float aIn = clampf(tutBubbleT / 0.12f, 0.f, 1.f);
        float aOut = clampf((tutBubbleDur - tutBubbleT) / 0.2f, 0.f, 1.f);
        float a = std::min(aIn, std::max(0.f, aOut));
        if (a <= 0.01f) return;
        TextBlock tb = makeText(F_SMALL, tutBubble, 262.f, 1.f);
        float maxW = 0.f;
        for (auto& l : tb.lines) maxW = std::max(maxW, textWidth(F_SMALL, l, 1.f));
        float bx = 14.f, by = 10.f;
        float bwd = maxW + 28.f, bht = (float)tb.lines.size() * 23.f + 18.f;
        uint32_t frame = fadeC(C(26, 18, 36), a);
        fillRoundRect(bx + 3.f, by + 5.f, bwd, bht, 11.f, C(0, 0, 0, (int)(85 * a)));
        fillRoundRect(bx - 3.f, by - 3.f, bwd + 6.f, bht + 6.f, 12.f, frame);
        fillRoundRect(bx, by, bwd, bht, 9.f, fadeC(C(248, 246, 238), a));
        fillTriangle(bx + bwd - 3.f, by + bht - 30.f, bx + bwd + 18.f, by + bht - 18.f, bx + bwd - 3.f, by + bht - 8.f, frame);
        fillTriangle(bx + bwd - 2.f, by + bht - 26.f, bx + bwd + 12.f, by + bht - 18.f, bx + bwd - 2.f, by + bht - 12.f, fadeC(C(248, 246, 238), a));
        int budget = (int)tutBubbleChars;
        float ty = by + 9.f;
        for (auto& l : tb.lines) {
            if (budget <= 0) break;
            drawText(F_SMALL, l, bx + 14.f, ty, fadeC(C(30, 22, 36), a), 1.f, std::min(budget, textChars(l)));
            budget -= textChars(l) + 1;
            ty += 23.f;
        }
    }
    void drawFlowey() {
        if (flowStage == 0 || flowStage == 2) {
            drawMeadowBG(gT, flowStage == 2 ? 0.10f : 0.f);
            if (flowRise > 0.02f && !(flowStage == 2 && flowRise <= 0.02f)) {
                ::drawFlowey(320.f, flowBaseY, 1.55f, gT, flowStage == 0 ? 4 : 2, flowRise);
            }
            if (flowStage == 2) {
                float tx = damp(0.f, 1.f, 6.f, sceneT * 0.2f);
                drawToriel(118.f, 462.f, 1.04f, gT, 0, 0);
                (void)tx;
            }
        } else if (flowStage == 1) {
            drawMeadowBG(gT, 0.16f);
            // Flowey above the box
            ::drawFlowey(320.f, 236.f, 1.55f, gT, (int)flowExpr, 1.f);
            if (tutSt >= 9) {
                drawToriel(torielX, 464.f, 1.04f, gT, 3, 1);
            }
            float e = easeOutBack(clampf(tutBox, 0.f, 1.f));
            float bw = 384.f * e, bh = 140.f * e;
            float bx = 320.f - bw * 0.5f, by = 318.f - bh * 0.5f;
            drawTutBoxBack(bx, by, bw, bh);
            float shx = 0.f, shy = 0.f;
            if (tutShake > 0.2f) { shx = sinf(gT * 80.f) * tutShake; shy = cosf(gT * 67.f) * tutShake * 0.7f; }
            if (tutBox > 0.5f) {
                gfxSetClip((int)bx + 3, (int)by + 3, (int)bw - 6, (int)bh - 6);
                // pellets
                for (auto& p : tps) {
                    if (p.dead) continue;
                    float pulse = p.launched ? 1.f : (0.7f + 0.3f * sinf(gT * 14.f + p.x));
                    float rr = 7.5f * pulse;
                    glowCircle(p.x, p.y, rr * 2.6f, C(255, 244, 180, 60), 1.f);
                    fillCircle(p.x, p.y, rr + 2.4f, C(30, 24, 40));
                    fillCircle(p.x, p.y, rr, C(255, 252, 236));
                    fillCircle(p.x - rr * 0.3f, p.y - rr * 0.3f, rr * 0.32f, C(255, 255, 255));
                    if (!p.launched) ringEllipse(p.x, p.y, rr + 6.f, rr + 6.f, 1.6f, C(255, 240, 170, 120));
                }
                // rescue fireballs
                for (auto& f : tfires) {
                    drawFireball(f.x, f.y, f.r, gT, f.x * 0.01f, false);
                }
                // soul
                if (tutSt != 9) {
                    float blink = tutHitCd > 0.3f ? (0.5f + 0.5f * (sinf(gT * 40.f) > 0.f ? 1.f : 0.3f)) : 1.f;
                    drawSoul(tsx + shx, tsy + shy, false, tutFlash, blink);
                }
                gfxClearClip();
            }
            drawSmallHp(tutHP, 20.f);
            drawTutBubble();
            if (tutFlash > 0.01f) fillRect(0, 0, SW, SH, C(255, 255, 255, (int)(clampf(tutFlash, 0.f, 1.f) * 150)));
        }
    }

    // ============================================================ WALKERS
    void drawWorldHint(const std::string& s, float alpha) {
        if (s.empty() || alpha <= 0.01f) return;
        float w = textWidth(F_SMALL, s, 1.f) + 34.f;
        fillRoundRect(320.f - w * 0.5f, 447.f, w, 29.f, 14.5f, C(8, 6, 16, (int)(150 * alpha)));
        fillRoundRect(320.f - w * 0.5f, 447.f, w, 29.f, 14.5f, C(255, 255, 255, (int)(14 * alpha)));
        float pu = 0.72f + 0.28f * (0.5f + 0.5f * sinf(gT * 3.2f));
        drawText(F_SMALL, s, 320.f, 451.f, C(244, 240, 250, (int)(240 * alpha * pu)), 1.f, -1, 1);
    }
    float friskDepthScale() const {
        return 1.13f + 0.21f * clampf((friskFoot - 404.f) / 64.f, 0.f, 1.f);
    }
    void drawFriskWorld() {
        drawFrisk(friskX, friskFoot, friskDepthScale(), gT, walkPhase, friskDir, 1, friskMoving ? 1.f : 0.f);
    }
    void updateWalkers(float dt, Scene s) {
        sceneT += dt;
        if (pickFlash > 0.f) pickFlash = std::max(0.f, pickFlash - dt * 1.5f);
        if (saveFlash > 0.f) saveFlash = std::max(0.f, saveFlash - dt * 1.2f);
        if (encGrace > 0.f) encGrace = std::max(0.f, encGrace - dt);
        if (gDlg.isActive()) { gDlg.update(dt); friskMoving = false; return; }
        if (trans.active) { friskMoving = false; return; }
        // walkable floor rectangle (foot position) for each map
        float xMin = 68.f, xMax = 544.f, yMin = 404.f, yMax = 468.f;
        if (s == Scene::RUINS) { xMax = 446.f; }
        else if (s == Scene::SNOWDIN) { xMax = 548.f; yMin = 402.f; }
        else if (s == Scene::HALL) { xMax = hallAfter ? 606.f : 548.f; }
        float ix = (keyDown(K_RIGHT) ? 1.f : 0.f) - (keyDown(K_LEFT) ? 1.f : 0.f);
        float iy = (keyDown(K_DOWN) ? 1.f : 0.f) - (keyDown(K_UP) ? 1.f : 0.f);
        if (ix != 0.f && iy != 0.f) { ix *= 0.70710678f; iy *= 0.70710678f; }
        float ox = friskX, oy = friskFoot;
        if (ix != 0.f) friskDir = ix > 0 ? 1.f : -1.f;
        friskX = clampf(friskX + ix * 134.f * dt, xMin, xMax);
        friskFoot = clampf(friskFoot + iy * 90.f * dt, yMin, yMax);
        bool moved = fabsf(friskX - ox) + fabsf(friskFoot - oy) > 0.005f;
        friskMoving = (ix != 0.f || iy != 0.f);
        if (moved) walkPhase += dt * 11.5f;
        // snow prints follow the real 2D path
        if (s == Scene::SNOWDIN) {
            for (auto& p : snowPrints) p.age += dt;
            while (!snowPrints.empty() && snowPrints.front().age > 7.f) snowPrints.erase(snowPrints.begin());
            if (moved) {
                snowPrintT -= dt;
                if (snowPrintT <= 0.f) {
                    snowPrintT = 0.16f;
                    SnowPrint sp;
                    sp.x = friskX; sp.y = friskFoot + 1.f; sp.age = 0.f;
                    sp.dir = snowPrints.empty() ? 1.f : -snowPrints.back().dir;
                    snowPrints.push_back(sp);
                    if (snowPrints.size() > 28) snowPrints.erase(snowPrints.begin());
                }
            } else snowPrintT = 0.f;
        }
        if (s == Scene::SNOWDIN && floweyWatch && friskX > 214.f) floweyWatch = false;

        // save points are safe ground: compute proximity before rolling for encounters
        nearSave = false;
        if (s == Scene::RUINS) nearSave = dist2(friskX, friskFoot, SAVE_RUINS_X, SAVE_RUINS_Y) < 30.f;
        else if (s == Scene::SNOWDIN) nearSave = dist2(friskX, friskFoot, SAVE_SNOW_X, SAVE_SNOW_Y) < 30.f;

        // ---- side encounters: walking builds an encounter meter ----
        if (moved && encGrace <= 0.f && s != Scene::HALL && !nearSave) {
            bool bossEdge = (s == Scene::RUINS && (triggered || friskX > 346.f)) ||
                            (s == Scene::SNOWDIN && (triggered || friskX > 270.f));
            if (!bossEdge) {
                float dx = friskX - ox, dy = friskFoot - oy;
                encMeter += sqrtf(dx * dx + dy * dy);
                if (encMeter >= encNext) {
                    int cnt = 0;
                    const EnemyType* pool = enemyPool(s == Scene::SNOWDIN, cnt);
                    EnemyType pick = pool[rndI(0, cnt - 1)];
                    for (int tries = 0; tries < 4 && pick == lastEnc; tries++) pick = pool[rndI(0, cnt - 1)];
                    startMinorBattle(pick, s);
                    return;
                }
            }
        }

        // ---- secret Real Knife, half-buried in the Snowdin snowfield ----
        knifeNear = false;
        if (s == Scene::SNOWDIN && !gHasKnife) {
            knifeNear = dist2(friskX, friskFoot, KNIFE_X, KNIFE_Y) < 34.f;
            if (knifeNear && hitConfirm()) {
                gHasKnife = true; friskMoving = false; pickFlash = 1.f;
                Au::sfx(SFX_SPARE); Au::sfx(SFX_DING);
#ifdef __EMSCRIPTEN__
                EM_ASM({ try { localStorage.setItem('ut_knife', '1'); } catch (e) {} });
#endif
                gDlg.start({
                    dl(SP_NARR, "* Something is half-buried in the snow here..."),
                    dl(SP_NARR, "* You pull it out. It is a knife. A REAL knife."),
                    dl(SP_NARR, "* Its ATK is absurdly high. Your attacks now end in a wide CLEAVE."),
                    dl(SP_NARR, "* A red glint runs down the blade. You feel... determined."),
                });
                return;
            }
        }
        if (nearSave && !knifeNear && hitConfirm()) {
            Progress::get().resetBattleHp();
            saveFlash = 1.f; Au::sfx(SFX_HEAL); Au::sfx(SFX_DING);
            gDlg.start({
                dl(SP_NARR, s == Scene::RUINS ? "* (The shadow of the ruins looms above, filling you with determination.)"
                                              : "* (Snow drifts down over the quiet town, filling you with determination.)"),
                dl(SP_NARR, "* Your HP was fully restored."),
            });
            return;
        }

        if (s == Scene::RUINS) {
            if (!triggered && friskX > 372.f) {
                triggered = true; friskMoving = false;
                gDlg.start({
                    dl(SP_TORIEL, "* Do you truly wish to leave the RUINS?", 2),
                    dl(SP_NARR, "* You nod, slowly."),
                    dl(SP_TORIEL, "* I see... Then you must prove you can survive what lies beyond.", 2),
                    dl(SP_TORIEL, "* Show me, my child. Show me you can dodge what this world will throw at you.", 3),
                }, [this] { fadeTo([this] { startBattle(EnemyType::TORIEL); }, 0.32f, 0.32f, C(255, 255, 255)); });
            }
        } else if (s == Scene::SNOWDIN) {
            if (!triggered && friskX > 292.f) {
                triggered = true; friskMoving = false;
                Au::sfx(SFX_LAUGH);
                gDlg.start({
                    dl(SP_PAPYRUS, "* HUMAN!! STOP RIGHT THERE!", 1),
                    dl(SP_PAPYRUS, "* YOU HAVE WALKED STRAIGHT INTO MY... UH... MY LEGENDARY PRESENCE!", 0),
                    dl(SP_PAPYRUS, "* I, THE GREAT PAPYRUS, WILL CAPTURE YOU AND BECOME A ROYAL GUARDSMAN!", 1),
                    dl(SP_PAPYRUS, "* BUT WORRY NOT! I AM A FAIR AND NOBLE OPPONENT!", 0),
                    dl(SP_PAPYRUS, "* PREPARE YOURSELF FOR THE MOST EXCITING BATTLE OF YOUR LIFE! NYEH HEH HEH!!", 1),
                }, [this] { fadeTo([this] { startBattle(EnemyType::PAPYRUS); }, 0.28f, 0.3f, C(255, 255, 255)); });
            }
        } else if (s == Scene::HALL) {
            if (!hallAfter) {
                if (!triggered && friskX > 286.f) {
                    triggered = true; friskMoving = false;
                    if (Progress::get().papyrusKilled) {
                        gDlg.start({
                            dl(SP_SANS, "* so you finally made it.", 0),
                            dl(SP_SANS, "* ...", 0),
                            dl(SP_SANS, "* my brother believed in you. he believed everyone could be good.", 0),
                            dl(SP_SANS, "* he believed in you right up until... well.", 0),
                            dl(SP_SANS, "* i keep telling myself i'm not the judging type.", 0),
                            dl(SP_SANS, "* but for you...", 1),
                            dl(SP_SANS, "* ...should be burning in hell.", 1),
                        }, [this] { fadeTo([this] { startBattle(EnemyType::SANS); }, 0.30f, 0.3f, C(0, 0, 0)); });
                    } else {
                        gDlg.start({
                            dl(SP_SANS, "* so you finally made it.", 0),
                            dl(SP_SANS, "* ...", 0),
                            dl(SP_SANS, "* it's a beautiful day outside. birds are singing, flowers are blooming.", 0),
                            dl(SP_SANS, "* on days like these, kids like you...", 0),
                            dl(SP_SANS, "* ...should be burning in hell.", 1),
                        }, [this] { fadeTo([this] { startBattle(EnemyType::SANS); }, 0.30f, 0.3f, C(0, 0, 0)); });
                    }
                }
            } else {
                if (sansWalkAway) sansX = std::min(700.f, sansX + dt * 52.f);
                if (!endingTriggered) {
                    bright = damp(bright, clampf((friskX - 430.f) / 130.f, 0.f, 1.f), 4.f, dt);
                    if (friskX > 566.f) {
                        endingTriggered = true; endingWalk = true;
                        gDlg.active = false;
                        fadeTo([this] { setScene(Scene::ENDING); }, 0.95f, 0.9f, C(255, 248, 224));
                    }
                }
            }
        }
    }

    void drawSavePoint(float x, float y) {
        float bob = sinf(gT * 2.6f) * 2.2f;
        float near = nearSave ? 1.f : 0.f;
        uint32_t glow = C(255, 238, 150, (int)(46 + 34 * near + 95 * saveFlash));
        glowCircle(x, y - 20.f + bob, 28.f + 10.f * near + 24.f * saveFlash, glow, 1.f);
        float cy = y - 20.f + bob;
        fillPolyInit({x, cy - 15.f, x + 3.6f, cy, x, cy + 15.f, x - 3.6f, cy}, C(255, 246, 196));
        fillPolyInit({x - 12.f, cy, x, cy - 3.4f, x + 12.f, cy, x, cy + 3.4f}, C(255, 226, 110));
        fillCircle(x, cy, 2.4f, C(255, 252, 226));
        for (int i = 0; i < 3; i++) {
            float a = gT * 1.4f + i * 2.1f;
            fillCircle(x + cosf(a) * (17.f + 3.f * sinf(gT * 3.f + i)), cy + sinf(a) * 9.f, 1.3f, C(255, 244, 180, 190));
        }
    }
    void drawMapHud() {
        Progress& pr = Progress::get();
        float x = 12.f, y = 9.f, w = 262.f, h = 50.f;
        fillRoundRect(x, y, w, h, 11.f, C(8, 6, 16, 148));
        fillRoundRect(x, y, w, h, 11.f, C(255, 255, 255, 12));
        drawText(F_TITLE, "LV " + itos(pr.level), x + 12.f, y + 8.f, C(255, 226, 112), 1.05f);
        drawText(F_SMALL, "LOVE " + itos(pr.love()), x + 76.f, y + 4.f, C(206, 228, 255), 1.f);
        drawText(F_SMALL, "EXP " + itos(pr.expInLevel()) + "/" + itos(pr.expSpan()), x + w - 12.f, y + 4.f, C(186, 206, 232), 1.f, -1, 2);
        drawText(F_SMALL, "HP", x + 12.f, y + 25.f, C(244, 242, 250), 1.f);
        float bx = x + 40.f, by = y + 32.f, bw = 78.f, bh = 7.f;
        fillRoundRect(bx - 1.5f, by - 1.5f, bw + 3.f, bh + 3.f, 3.f, C(246, 244, 250));
        fillRoundRect(bx, by, bw, bh, 2.f, C(24, 20, 34));
        float fr = clampf((float)pr.hp / (float)pr.maxHp(), 0.f, 1.f);
        if (fr > 0.f) fillRoundRect(bx, by, std::max(2.f, bw * fr), bh, 2.f, pr.hp <= 5 ? C(255, 96, 76) : C(255, 222, 70));
        drawText(F_SMALL, itos(pr.hp) + " / " + itos(pr.maxHp()), bx + bw + 8.f, y + 22.f, C(244, 242, 250), 1.f);
    }
    void drawWalkers(Scene s) {
        if (s == Scene::RUINS) {
            drawRuinsBG(gT, 0.f, 0.f);
            drawSavePoint(SAVE_RUINS_X, SAVE_RUINS_Y);
            int tExpr = 0;
            if (triggered) tExpr = 3;
            else if (friskX > 250.f) tExpr = 2;
            bool behind = friskFoot < 445.f;
            if (behind) drawFriskWorld();
            drawToriel(503.f, 446.f, 1.0f, gT, tExpr, 0);
            if (!behind) drawFriskWorld();
            if (!triggered && !gDlg.isActive() && !trans.active) {
                if (nearSave) drawWorldHint("Z: SAVE", 1.f);
                else if (friskX < 230.f) drawWorldHint("FREE ROAM: ARROWS", 1.f - clampf((friskX - 130.f) / 100.f, 0.f, 1.f));
            }
        } else if (s == Scene::SNOWDIN) {
            drawSnowdinBG(gT, 0.f, false, 0.f, 0.f);
            drawSavePoint(SAVE_SNOW_X, SAVE_SNOW_Y);
            if (floweyWatch) ::drawFlowey(166.f, 444.f, 0.58f, gT, 2, 1.f);
            // footprints (drawn under everything on the snow)
            for (auto& p : snowPrints) {
                float d = clampf((p.y - 404.f) / 64.f, 0.f, 1.f);
                float a = clampf(1.f - p.age / 7.f, 0.f, 1.f);
                float sc = 0.82f + 0.32f * d;
                float px = p.x + p.dir * 4.5f;
                fillEllipse(px, p.y + 1.f, 7.6f * sc, 3.3f * sc, C(148, 176, 212, (int)(150 * a)));
                fillEllipse(px - 1.f, p.y, 4.8f * sc, 1.9f * sc, C(190, 212, 238, (int)(120 * a)));
            }
            // the half-buried Real Knife (only until picked up)
            if (!gHasKnife) {
                float kx = KNIFE_X, ky = KNIFE_Y;
                fillEllipse(kx, ky + 1.f, 25.f, 8.f, C(150, 178, 214, 120));
                // only the handle sticks out of the snow; the red blade is buried below
                drawKnife(kx + 2.f, ky - 8.f, 0.52f, PI + 0.42f, 1.f);
                fillEllipse(kx, ky, 21.f, 7.f, C(214, 228, 244));
                fillEllipse(kx - 3.f, ky - 2.5f, 13.f, 4.4f, C(240, 247, 254));
                fillEllipse(kx + 11.f, ky + 1.f, 10.f, 3.2f, C(188, 208, 232, 170));
                drawKnifeGlint(kx + 9.f, ky - 27.f, gT, 4.5f + (knifeNear ? 5.5f : 0.f), knifeNear ? 1.f : 0.42f);
            }
            int pExpr = 1, pPose = 1;
            if (triggered) { pExpr = 0; pPose = 2; }
            float papX = triggered ? 502.f : 505.f;
            bool behind = friskFoot < 443.f;
            if (behind) drawFriskWorld();
            drawPapyrus(papX, 444.f, 1.06f, gT, pExpr, pPose);
            if (!behind) drawFriskWorld();
            if (pickFlash > 0.01f) drawKnifeGlint(friskX, friskFoot - 66.f, gT * 3.f, 8.f + 22.f * pickFlash, pickFlash);
            if (!triggered && !gDlg.isActive() && !trans.active) {
                if (knifeNear) drawWorldHint("Z: INSPECT", 1.f);
                else if (nearSave) drawWorldHint("Z: SAVE", 1.f);
                else drawWorldHint("FREE ROAM: ARROWS", clampf(1.4f - sceneT * 0.16f, 0.f, 1.f));
            }
        } else if (s == Scene::HALL) {
            drawHallBG(gT, 0.f, bright, 0.f);
            if (hallAfter) {
                float gl = bright;
                glowCircle(626.f, 300.f, 150.f + 60.f * gl, C(255, 240, 200, (int)(60 + 90 * gl)), 1.f);
                fillRectGrad(606.f, 120.f, 40.f, 330.f, C(255, 248, 226, (int)(60 + 170 * gl)), C(255, 244, 210, (int)(30 + 140 * gl)));
            }
            bool behind = friskFoot < 443.f;
            if (behind) drawFriskWorld();
            if (sansX < 700.f) {
                int sExpr = 0, sPose = 0;
                if (sansWalkAway) { sExpr = 2; sPose = 0; }
                else if (triggered && hallAfter) { sExpr = 0; sPose = 1; }
                drawSans(sansX, 444.f, 1.22f, gT, sExpr, sPose, 0.f);
            }
            if (!behind) drawFriskWorld();
            if (hallAfter) { if (!endingTriggered && !gDlg.isActive()) drawWorldHint("WALK INTO THE LIGHT", 1.f); }
            else if (!triggered && friskX < 200.f && !gDlg.isActive() && !trans.active) drawWorldHint("FREE ROAM: ARROWS", 1.f - clampf((friskX - 100.f) / 80.f, 0.f, 1.f));
        }
        drawMapHud();
    }

    // ============================================================ BATTLE
    void updateBattle(float dt) {
        if (!battle) return;
        battle->update(dt);
        if (!battle->finished || battleEnding) return;
        battleEnding = true;
        EnemyType bt = battle->type;
        BattleResult br = battle->result;
        Progress& pr = Progress::get();
        if (br != BattleResult::KILLED) pr.hp = std::clamp((int)ceilf(battle->hp), 1, pr.maxHp());

        if (battle->info.minor) {
            // side encounters drop you back exactly where you were standing
            Scene back = returnScene;
            float bx = returnX, bf = returnFoot, bd = returnDir;
            fadeTo([this, back, bx, bf, bd] {
                battle.reset();
                scene = back; sceneT = 0.f;
                friskX = bx; friskFoot = bf; friskDir = bd;
                friskMoving = false;
                encGrace = 1.4f;
                playMusic(back == Scene::SNOWDIN ? M_SNOWDIN : M_RUINS);
            }, 0.14f, 0.2f, C(255, 255, 255), 235);
            return;
        }

        // Bosses always advance the story, whether spared or killed.
        if (bt == EnemyType::TORIEL) {
            pr.torielKilled = (br == BattleResult::KILLED);
            bool dark = pr.torielKilled;
            fadeTo([this] { battle.reset(); setScene(Scene::SNOWDIN); }, dark ? 0.85f : 0.3f, 0.8f, dark ? C(0, 0, 0) : C(255, 255, 255));
        } else if (bt == EnemyType::PAPYRUS) {
            pr.papyrusKilled = (br == BattleResult::KILLED);
            bool dark = pr.papyrusKilled;
            fadeTo([this] { battle.reset(); setScene(Scene::HALL); }, dark ? 0.85f : 0.3f, 0.8f, dark ? C(0, 0, 0) : C(255, 255, 255));
        } else if (bt == EnemyType::SANS) {
            pr.sansKilled = (br == BattleResult::KILLED);
            if (pr.sansKilled) fadeTo([this] { battle.reset(); setScene(Scene::ENDING); }, 1.0f, 0.9f, C(10, 4, 10));
            else fadeTo([this] { pendingHallAfter = true; battle.reset(); setScene(Scene::HALL); }, 0.3f, 0.85f, C(255, 255, 255));
        }
    }

    // ============================================================ ENDING
    struct CreditLine { int st; const char* t; };
    static const std::vector<CreditLine>& creditLines() {
        static const std::vector<CreditLine> ls = {
            {4, "UNDERTALE"}, {5, "A FAN TRIBUTE"}, {1, ""},
            {2, "ORIGINAL WORLD, CHARACTERS AND STORY"}, {0, "Toby Fox"}, {1, ""},
            {2, "ENGINE & RENDERING"}, {0, "C++26  -  WebAssembly  -  Software Pixel Renderer"}, {0, "Procedural Vector-Pixel Art  -  From-Scratch Battle Engine"}, {1, ""},
            {2, "MUSIC & SOUND"}, {0, "Original Chiptune Score Synthesized Live with Web Audio"}, {1, ""},
            {2, "FONTS  (SIL OPEN FONT LICENSE 1.1)"}, {0, "Press Start 2P - CodeMan38"}, {0, "VT323 - Peter Hull"}, {1, ""},
            {2, "SCENES"}, {0, "The Golden Flowers  -  The Ruins  -  Toriel's Trial"}, {0, "Snowdin  -  The Great Papyrus  -  The Last Corridor"}, {0, "Sans  -  Dawn"}, {1, ""},
            {2, "SPECIAL THANKS"}, {0, "Everyone who fell in love with a little red SOUL."}, {1, ""},
            {3, "Thank you for playing."}, {3, "Stay determined."},
        };
        return ls;
    }
    float creditsHeight() {
        float h = 0.f;
        for (auto& c : creditLines()) h += (c.st == 4) ? 48.f : (c.st == 5 ? 38.f : (c.st == 2 ? 36.f : 28.f));
        return h;
    }
    void updateEnding(float dt) {
        sceneT += dt;
        if (endStage == 0) {
            if (sceneT > 2.3f && endChars < 60.f) endChars += dt * 26.f;
            if (hitConfirm() && sceneT > 1.2f) { endStage = 1; endScroll = 0.f; endChars = 0.f; Au::sfx(SFX_CONFIRM); }
            if (sceneT > 7.2f) { endStage = 1; endScroll = 0.f; }
        } else if (endStage == 1) {
            endScroll += dt * 40.f;
            if (hitCancel()) endScroll = std::max(endScroll, creditsHeight() + 600.f);
            if (endScroll > creditsHeight() + 560.f) { endStage = 2; sceneT = 0.f; Au::sfx(SFX_SPARE); }
        } else {
            if (sceneT > 1.2f && (hitConfirm() || hitCancel())) {
                fadeTo([this] { setScene(Scene::TITLE); }, 0.8f, 0.8f, C(0, 0, 0));
            }
        }
    }
    void drawEnding() {
        float f = clampf(sceneT / 4.f, 0.f, 1.f);
        drawEndingBG(gT, f);
        if (endStage == 0) {
            if (darkEnding) {
                fillRect(0, 0, SW, SH, C(4, 2, 8, 192));
                std::string line1 = "* The corridor is silent now.";
                std::string line2 = "* Nothing is waiting at the end.";
                int c1 = (int)clampf(sceneT * 24.f, 0.f, (float)textChars(T(line1)));
                drawTextShadow(F_BODY, line1, 320.f, 198.f, C(238, 230, 238, 245), C(20, 10, 24, 225), 1.f, c1, 1, 1.f, 2.f);
                if (sceneT > 2.3f) {
                    int c2 = (int)clampf(endChars, 0.f, (float)textChars(T(line2)));
                    drawTextShadow(F_BODY, line2, 320.f, 232.f, C(220, 198, 208, 245), C(20, 10, 24, 210), 1.f, c2, 1, 1.f, 2.f);
                }
            } else {
                // characters watching the sunrise (only those still standing)
                Progress& pr = Progress::get();
                float bob = sinf(gT * 1.4f) * 2.f;
                if (!pr.torielKilled) drawToriel(134.f, 446.f + bob, 0.96f, gT, 1, 0);
                drawFrisk(262.f, 448.f, 1.22f, gT, 0.f, 1.f, 1, 0.f);
                if (!pr.papyrusKilled) drawPapyrus(406.f, 444.f - bob, 0.86f, gT, 0, 1);
                if (!pr.sansKilled) drawSans(524.f, 446.f, 1.05f, gT, 0, 0, 0.f);
                std::string line1 = "* The sun rises over the surface.";
                std::string line2 = "* You are going home.";
                int c1 = (int)clampf(sceneT * 24.f, 0.f, (float)textChars(T(line1)));
                drawTextShadow(F_BODY, line1, 320.f, 20.f, C(255, 244, 226, 245), C(46, 22, 36, 225), 1.f, c1, 1, 1.f, 2.f);
                if (sceneT > 2.3f) {
                    int c2 = (int)clampf(endChars, 0.f, (float)textChars(T(line2)));
                    drawTextShadow(F_BODY, line2, 320.f, 52.f, C(255, 236, 180, 245), C(60, 24, 20, 200), 1.f, c2, 1, 1.f, 2.f);
                }
            }
            if (sceneT > 2.6f) {
                float pu = 0.65f + 0.35f * (0.5f + 0.5f * sinf(gT * 3.2f));
                drawTextShadow(F_SMALL, "Z: CONTINUE", 620.f, 452.f, C(250, 244, 232, (int)(235 * pu)), C(20, 14, 26, 230), 1.f, -1, 2, 1.f, 1.6f);
            }
        } else if (endStage == 1) {
            fillRect(0, 0, SW, SH, C(8, 6, 14, 222));
            // vignette top/bottom gradients
            fillRectGrad(0, 0, SW, 70, C(8, 6, 14, 255), C(8, 6, 14, 0));
            fillRectGrad(0, 410, SW, 70, C(8, 6, 14, 0), C(8, 6, 14, 255));
            float y = 470.f - endScroll + 70.f;
            // clip credits area
            gfxSetClip(0, 60, SW, 356);
            for (auto& c : creditLines()) {
                if (c.st == 4) {
                    drawTextShadow(F_TITLE, c.t, 320.f, y, C(255, 228, 110), C(60, 20, 10, 230), 3.f, -1, 1, 1.f, 3.f); y += 48.f;
                } else if (c.st == 5) {
                    drawText(F_SMALL, c.t, 320.f, y, C(214, 202, 244), 1.f, -1, 1); y += 38.f;
                } else if (c.st == 2) {
                    drawText(F_TITLE, c.t, 320.f, y + 6.f, C(130, 204, 255), 1.f, -1, 1); y += 36.f;
                } else if (c.st == 3) {
                    drawText(F_BODY, c.t, 320.f, y, C(255, 236, 170), 1.f, -1, 1); y += 34.f;
                } else if (c.st == 0) {
                    drawText(F_BODY, c.t, 320.f, y - 2.f, C(240, 236, 246), 1.f, -1, 1); y += 28.f;
                } else {
                    y += 28.f;
                }
            }
            gfxClearClip();
            drawText(F_SMALL, "X: SKIP", 616.f, 458.f, C(170, 164, 190, 150), 1.f, -1, 2);
        } else {
            fillRect(0, 0, SW, SH, C(8, 6, 14, 218));
            float hb = sinf(gT * 1.8f) * 4.f;
            glowCircle(320.f, 132.f, 60.f, C(236, 48, 60, 50), 1.f);
            drawHeartPixel(320.f, 132.f + hb, 4.f, C(238, 40, 48));
            if (darkEnding) {
                drawTextShadow(F_TITLE, "THE END", 320.f, 198.f, C(255, 90, 80), C(30, 4, 8, 230), 4.f, -1, 1, 1.f, 4.5f);
                drawText(F_BODY, "But nobody came.", 320.f, 262.f, C(226, 220, 232), 1.f, -1, 1);
                Progress& pr = Progress::get();
                std::string stat = std::string(T("LOVE ")) + itos(pr.love()) + "   EXP " + itos(pr.exp) + "   " + T("KILLS ") + itos(pr.kills);
                drawText(F_SMALL, stat, 320.f, 308.f, C(206, 196, 220), 1.f, -1, 1);
                float pu = 0.55f + 0.45f * (0.5f + 0.5f * sinf(gT * 3.2f));
                drawText(F_SMALL, "PRESS Z TO RETURN TO THE TITLE", 320.f, 430.f, C(220, 214, 236, (int)(220 * pu)), 1.f, -1, 1);
            } else {
                drawTextShadow(F_TITLE, "THANK YOU", 320.f, 198.f, C(255, 228, 100), C(60, 20, 10, 230), 4.f, -1, 1, 1.f, 4.5f);
                drawText(F_BODY, "for playing.", 320.f, 262.f, C(244, 240, 250), 1.f, -1, 1);
                drawText(F_SMALL, "Stay determined.", 320.f, 310.f, C(214, 204, 244), 1.f, -1, 1);
                drawText(F_TITLE, "UNDERTALE", 320.f, 356.f, C(180, 170, 210), 1.f, -1, 1);
                float pu = 0.55f + 0.45f * (0.5f + 0.5f * sinf(gT * 3.2f));
                drawText(F_SMALL, "PRESS Z TO RETURN TO THE TITLE", 320.f, 430.f, C(220, 214, 236, (int)(220 * pu)), 1.f, -1, 1);
            }
        }
    }

    // ============================================================ main update / render
    void update(float dt) {
        dt = std::min(dt, 0.05f);
        gInputLock = trans.active;
        updateTrans(dt);
        gInputLock = trans.active;
        if (gInputLock) {
            // let the scene's own animations keep ticking without accepting input
            // (scene updates guard on trans.active where necessary)
        }
        sceneT += 0.f; // sceneT is advanced inside each scene update where needed
        switch (scene) {
            case Scene::TITLE: sceneT += dt; updateTitle(dt); break;
            case Scene::INTRO: sceneT += dt; updateIntro(dt); break;
            case Scene::FLOWEY: sceneT += dt; updateFlowey(dt); break;
            case Scene::RUINS: updateWalkers(dt, Scene::RUINS); break;
            case Scene::SNOWDIN: updateWalkers(dt, Scene::SNOWDIN); break;
            case Scene::HALL: updateWalkers(dt, Scene::HALL); break;
            case Scene::BATTLE: sceneT += dt; updateBattle(dt); break;
            case Scene::ENDING: updateEnding(dt); break;
        }
    }

    void render() {
        fbClear(C(0, 0, 0));
        switch (scene) {
            case Scene::TITLE: drawTitle(); break;
            case Scene::INTRO: drawIntro(); break;
            case Scene::FLOWEY: drawFlowey(); break;
            case Scene::RUINS: drawWalkers(Scene::RUINS); break;
            case Scene::SNOWDIN: drawWalkers(Scene::SNOWDIN); break;
            case Scene::HALL: drawWalkers(Scene::HALL); break;
            case Scene::BATTLE: if (battle) battle->draw(); break;
            case Scene::ENDING: drawEnding(); break;
        }
        if (gDlg.isActive() && scene != Scene::BATTLE) gDlg.draw();
        // post-process (the browser compositor does vignette + scanlines in a shader when available)
        if (!gPostInShader) {
            vignettePass(0.85f);
            if (scanOn) scanlinePass(8);
        }
        drawTrans();
    }
};

static std::unique_ptr<Game::Impl> gImpl;
Game::Game() { p.reset(); }
Game::~Game() {}

Game& Game::get() {
    static Game inst;
    return inst;
}
void Game::init() {
    Game::get();
    gImpl.reset(new Game::Impl());
    gImpl->init();
}
void Game::update(float dt) { if (gImpl) gImpl->update(dt); }
void Game::render() { if (gImpl) gImpl->render(); }
int Game::debugState() {
    if (!gImpl) return -1;
    int s = (int)gImpl->scene * 10000000 + gImpl->flowStage * 1000000 + ((int)gImpl->scene == 2 ? gImpl->tutSt * 100000 : 0);
    int sel = gImpl->battle ? gImpl->battle->dbgSel() : 0;
    s += sel * 10000;
    s += (gDlg.active ? 5000 : 0) + (gImpl->battle ? 1000 + (int)gImpl->battle->type * 100 + gImpl->battle->dbgPhase() * 10 + (gImpl->battleEnding ? 1 : 0) : 0);
    return s;
}
void Game::debugJump(int what) {
    if (!gImpl) return;
    gImpl->trans.active = false; gImpl->trans.dir = 0; gImpl->trans.t = 0.f; gImpl->trans.mid = nullptr;
    gInputLock = false;
    switch (what) {
        case 0: gImpl->setScene(Scene::TITLE); break;
        case 1: gImpl->setScene(Scene::INTRO); break;
        case 2: gImpl->setScene(Scene::FLOWEY); break;
        case 3: gImpl->setScene(Scene::RUINS); break;
        case 4: gImpl->setScene(Scene::SNOWDIN); break;
        case 5: gImpl->setScene(Scene::HALL); break;
        case 6: gImpl->startBattle(EnemyType::TORIEL); break;
        case 7: gImpl->startBattle(EnemyType::PAPYRUS); break;
        case 8: gImpl->startBattle(EnemyType::SANS); break;
        case 9: gImpl->setScene(Scene::ENDING); break;
        case 10: Progress::get().sansKilled = true; gImpl->setScene(Scene::ENDING); break;
        case 11: gImpl->setScene(Scene::FLOWEY); gDlg.skipAll(); break;
        case 12: gImpl->pendingHallAfter = true; gImpl->setScene(Scene::HALL); break;
        default:
            if (what >= 20 && what < 20 + (int)EnemyType::COUNT) {
                gImpl->startBattle((EnemyType)(what - 20));
            }
            break;
    }
    gHit[0]=gHit[1]=gHit[2]=gHit[3]=gHit[4]=gHit[5]=gHit[6]=gHit[7]=false;
}
int Game::videoFlags() {
    if (!gImpl) return 0;
    return (gImpl->scanOn ? 1 : 0) | (gImpl->showFps ? 2 : 0) | (gImpl->fps165 ? 4 : 0);
}
void Game::debugSet(int php, int ehp) {
    if (gImpl && gImpl->battle) gImpl->battle->dbgSet((float)php, (float)ehp);
}
void Game::key(int code, bool down) {
    if (code < 0 || code >= K_COUNT) return;
    if (down && !gKey[code]) gHit[code] = true;
    gKey[code] = down;
}
