#pragma once
#include "engine.h"
#include "art.h"
#include "audio.h"
#include <functional>

enum Speaker { SP_NONE = 0, SP_NARR, SP_FLOWEY, SP_TORIEL, SP_PAPYRUS, SP_SANS, SP_FRISK };

struct DLine {
    int who = SP_NARR;
    std::string text;
    int expr = 0;
};

class Dialogue {
public:
    bool active = false;
    std::vector<DLine> lines;
    int idx = 0;
    float chars = 0.f;
    int lastBlipCount = 0;
    TextBlock tb;
    int totalChars = 0;
    float slide = 1.f; // 0 shown, 1 hidden
    std::function<void()> onDone;
    float lineT = 0.f;

    void start(std::vector<DLine> ls, std::function<void()> cb = nullptr);
    void update(float dt);
    void draw();
    void skipAll();
    bool isActive() const { return active; }
    void loadLine();
    void finishLine();
    void closeWithCallback();
};

extern Dialogue gDlg;

// helpers
inline DLine dl(int who, const std::string& text, int expr = 0) { return DLine{who, text, expr}; }
