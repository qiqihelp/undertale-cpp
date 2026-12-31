#include "dialogue.h"

Dialogue gDlg;

static const char* speakerName(int who) {
    switch (who) {
        case SP_FLOWEY: return "FLOWEY";
        case SP_TORIEL: return "TORIEL";
        case SP_PAPYRUS: return "PAPYRUS";
        case SP_SANS: return "SANS";
        case SP_FRISK: return "FRISK";
        default: return "";
    }
}
static int speakerPortrait(int who) {
    switch (who) {
        case SP_FLOWEY: return 1;
        case SP_TORIEL: return 2;
        case SP_PAPYRUS: return 3;
        case SP_SANS: return 4;
        case SP_FRISK: return 5;
        default: return 0;
    }
}
static uint32_t speakerColor(int who) {
    switch (who) {
        case SP_FLOWEY: return C(255, 226, 116);
        case SP_TORIEL: return C(226, 202, 255);
        case SP_PAPYRUS: return C(255, 128, 112);
        case SP_SANS: return C(126, 210, 255);
        case SP_FRISK: return C(255, 238, 168);
        default: return C(248, 246, 240);
    }
}
static int speakerVoice(int who) {
    switch (who) {
        case SP_FLOWEY: return 1;
        case SP_TORIEL: return 2;
        case SP_PAPYRUS: return 3;
        case SP_SANS: return 4;
        case SP_FRISK: return 5;
        default: return 0;
    }
}

void Dialogue::loadLine() {
    const DLine& l = lines[idx];
    bool hasPortrait = speakerPortrait(l.who) != 0;
    float maxW = hasPortrait ? 448.f : 512.f;
    tb = makeText(F_BODY, l.text, maxW, 1.f);
    totalChars = tb.totalChars;
    chars = 0.f;
    lastBlipCount = 0;
    lineT = 0.f;
}

void Dialogue::start(std::vector<DLine> ls, std::function<void()> cb) {
    lines = std::move(ls);
    onDone = std::move(cb);
    idx = 0;
    active = true;
    slide = 1.f;
    loadLine();
    Au::sfx(SFX_MENU_OPEN);
}

void Dialogue::closeWithCallback() {
    active = false;
    auto cb = onDone;
    onDone = nullptr;
    if (cb) cb();
}

void Dialogue::skipAll() {
    if (!active) return;
    idx = (int)lines.size();
    closeWithCallback();
}

static void advanceAfterLine(Dialogue& d) {
    d.idx++;
    if (d.idx >= (int)d.lines.size()) {
        d.closeWithCallback();
    } else {
        d.loadLine();
    }
}

void Dialogue::update(float dt) {
    if (!active) return;
    lineT += dt;
    slide = damp(slide, 0.f, 14.f, dt);
    chars += dt * 48.f;
    if (chars > (float)totalChars) chars = (float)totalChars;
    int cnt = (int)chars;
    if (cnt != lastBlipCount) {
        // blip on visible, non-space characters (throttled)
        bool blip = false;
        for (int i = lastBlipCount; i < cnt && i < totalChars; i++) {
            // find the character in the wrapped lines
            int rem = i;
            for (auto& line : tb.lines) {
                int lc = textChars(line);
                if (rem < lc) {
                    size_t pos = 0;
                    for (int k = 0; k < rem && pos < line.size(); k++) {
                        unsigned char cc = (unsigned char)line[pos];
                        pos += cc < 0x80 ? 1 : ((cc & 0xE0) == 0xC0 ? 2 : ((cc & 0xF0) == 0xE0 ? 3 : 4));
                    }
                    if (pos < line.size() && line[pos] != ' ') blip = true;
                    break;
                }
                rem -= lc + 1;
            }
        }
        if (blip && (cnt % 2 == 0)) Au::blip(speakerVoice(lines[idx].who));
        lastBlipCount = cnt;
    }
    bool done = chars >= (float)totalChars - 0.001f;
    if (hitConfirm()) {
        if (!done) {
            chars = (float)totalChars;
            lastBlipCount = totalChars;
        } else if (lineT > 0.08f) {
            Au::sfx(SFX_SEL);
            advanceAfterLine(*this);
        }
    }
}

void Dialogue::draw() {
    if (!active) return;
    const DLine& l = lines[idx];
    int pid = speakerPortrait(l.who);
    float bx = 28.f;
    float by = 322.f + slide * 160.f;
    float bw = 584.f, bh = 140.f;
    // shadow
    fillRoundRect(bx + 4, by + 6, bw, bh, 12, C(0, 0, 0, 110));
    // border + body
    fillRoundRect(bx - 3, by - 3, bw + 6, bh + 6, 12, C(250, 249, 252));
    fillRoundRect(bx, by, bw, bh, 9, C(9, 8, 13, 244));
    fillRoundRect(bx + 5, by + 5, bw - 10, bh - 10, 6, C(255, 255, 255, 0));
    ringEllipse(0, 0, 0, 0, 0, 0);
    // inner subtle frame
    float fr = 0;
    (void)fr;
    // portrait panel
    float tx = bx + 20.f;
    float maxW = 512.f;
    if (pid) {
        uint32_t accent = speakerColor(l.who);
        fillRoundRect(bx + 14, by + 16, 92, 108, 10, C(30, 26, 40));
        fillRoundRect(bx + 14, by + 16, 92, 108, 10, fadeC(accent, 0.12f));
        ringEllipse(0, 0, 0, 0, 0, 0);
        // frame stroke
        fillRoundRect(bx + 14, by + 16, 92, 4, 2, fadeC(accent, 0.7f));
        fillRoundRect(bx + 14, by + 120, 92, 4, 2, fadeC(accent, 0.7f));
        float bobY = sinf(gT * 2.2f) * 1.6f;
        int expr = l.expr;
        drawPortrait(pid, bx + 60, by + 64 + bobY, 1.f, gT, expr);
        tx = bx + 124.f;
        maxW = 442.f;
    }
    // name tag
    if (l.who != SP_NARR) {
        uint32_t nc = speakerColor(l.who);
        std::string nm = speakerName(l.who);
        float nw = textWidth(F_SMALL, nm, 1.f) + 26.f;
        float nx = tx - 8.f, ny = by - 19.f;
        fillRoundRect(nx - 2, ny - 2, nw + 4, 30, 9, nc);
        fillRoundRect(nx, ny, nw, 26, 7, C(16, 13, 22));
        drawText(F_SMALL, nm, nx + 13, ny + 1, nc, 1.f);
    }
    // body text
    float ty = by + 15.f;
    // dim the tail of typed text to hint at source text? keep clean
    drawBlock(tb, tx, ty, C(248, 246, 240), (int)chars, 0, 30.f);
    // continue arrow
    bool done = chars >= (float)totalChars - 0.001f;
    if (done) {
        float bob = sinf(gT * 6.f) * 2.2f;
        float ax = bx + bw - 26.f, ay = by + bh - 22.f + bob;
        fillTriangle(ax - 8, ay - 5, ax + 8, ay - 5, ax, ay + 6, C(255, 222, 96));
        fillTriangle(ax - 5, ay - 5, ax + 5, ay - 5, ax, ay + 3, C(255, 244, 190));
    }
}
