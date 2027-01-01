// enemies.h - data-driven enemy catalog: bosses, minor monsters, ACT options and rewards.
#pragma once
#include "engine.h"

enum class EnemyType {
    TORIEL = 0, PAPYRUS, SANS,
    // Ruins minor monsters
    FROGGIT, WHIMSUN, LOOX, VEGETOID, MIGOSP, MOLDSMAL,
    // Snowdin minor monsters
    SNOWDRAKE, ICECAP, JERRY, DOGGO, LESSERDOG,
    COUNT
};

struct ActOption {
    const char* name;
    const char* desc;
    const char* text;   // response on first use
    const char* text2;  // response on later uses (nullptr -> reuse text)
};

struct EnemyDef {
    EnemyType type;
    const char* name;
    int hp;
    int atk, def;
    int exp;            // granted on kill (feeds Level -> LOVE)
    int theme;          // battle background: 1 ruins, 2 snowdin, 3 hall
    int art;            // 0/1/2 = boss art, 10+ = drawMinorEnemy species
    uint32_t tint;      // name tag colour
    bool minor;
    bool canFlee;
    int actCount;
    ActOption acts[3];
    int spareNeed;      // successful ACTs needed before MERCY works
    int turnSpare;      // becomes spareable after this many enemy turns
    const char* checkText;
    const char* spareText;
    const char* spareFailText;
    const char* fleeText;
    int deathDialogue;  // 0 none, 1 Toriel, 2 Papyrus
    float deathDelay;   // seconds of dust before the reward screen
};

const EnemyDef& enemyDef(EnemyType t);
const EnemyType* enemyPool(bool snowdin, int& count);
