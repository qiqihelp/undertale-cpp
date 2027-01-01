// progression.h - player growth: EXP raises Level, and Level IS LOVE (LV).
#pragma once

// Undertale-style EXP table. levels are 1-based; kExpTable[level - 1] is the total EXP needed.
struct Progress {
    int exp = 0;
    int level = 1;          // "Level" (EXP level); LOVE == Level
    int hp = 20;
    int kills = 0;
    int spared = 0;

    // story flags, used to branch dialogue after a kill instead of dead-ending the run
    bool torielKilled = false;
    bool papyrusKilled = false;
    bool sansKilled = false;

    static constexpr int kMaxLevel = 20;

    static Progress& get();
    void resetRun();
    void resetBattleHp();

    int love() const { return level; }
    int maxHp() const;
    int expFloor() const;       // total EXP at the start of the current Level
    int expForNext() const;     // total EXP needed for the next Level
    int expInLevel() const;
    int expSpan() const;

    // Adds EXP, levels up as many times as earned and grows max HP. Returns levels gained.
    int addExp(int amount);
};

int playerMaxHpForLevel(int level);
