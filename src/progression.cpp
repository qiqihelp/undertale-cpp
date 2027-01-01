// progression.cpp - EXP -> Level -> LOVE, HP growth and per-run story state.
#include "progression.h"
#include <algorithm>

namespace {
constexpr int kExpTable[Progress::kMaxLevel] = {
    0, 10, 30, 70, 120, 200, 300, 500, 800, 1200,
    1700, 2300, 3000, 3800, 4700, 5700, 6800, 8000, 9300, 10700
};
}

int playerMaxHpForLevel(int level) {
    level = std::clamp(level, 1, Progress::kMaxLevel);
    return 20 + (level - 1) * 4;
}

Progress& Progress::get() {
    static Progress p;
    return p;
}

void Progress::resetRun() {
    exp = 0; level = 1; hp = 20; kills = 0; spared = 0;
    torielKilled = papyrusKilled = sansKilled = false;
}

void Progress::resetBattleHp() {
    hp = maxHp();
}

int Progress::maxHp() const {
    return playerMaxHpForLevel(level);
}

int Progress::expFloor() const {
    return kExpTable[std::clamp(level, 1, kMaxLevel) - 1];
}

int Progress::expForNext() const {
    if (level >= kMaxLevel) return kExpTable[kMaxLevel - 1];
    return kExpTable[level];
}

int Progress::expInLevel() const {
    return std::max(0, exp - expFloor());
}

int Progress::expSpan() const {
    int span = expForNext() - expFloor();
    return span > 0 ? span : 1;
}

int Progress::addExp(int amount) {
    if (amount <= 0) return 0;
    exp += amount;
    int gained = 0;
    while (level < kMaxLevel && exp >= kExpTable[level]) {
        level++;
        gained++;
        hp = std::min(maxHp(), hp + 4);
    }
    return gained;
}
