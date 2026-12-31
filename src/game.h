#pragma once
#include <memory>

class Game {
public:
    Game();
    ~Game();
    static Game& get();
    void init();
    void update(float dt);
    void render();
    void key(int code, bool down);
    int debugState();
    void debugJump(int what);
    void debugSet(int php, int ehp);
    int videoFlags();
    struct Impl;
    std::unique_ptr<Impl> p;
};
