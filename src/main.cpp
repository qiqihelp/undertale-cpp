// main.cpp - WebAssembly entry points for the C++ game core.
#include <emscripten.h>
#include <cstring>
#include "engine.h"
#include "game.h"
#include "art.h"

// ---- frame differencing: only changed row runs are uploaded to the GPU ----
static uint32_t gPrevFB[SW * SH];
static int gDirtyRuns[SH * 2];
static int gDirtyCount = 0;
static bool gDirtyFirst = true;

static void computeDirtyRuns() {
    if (gDirtyFirst) {
        gDirtyFirst = false;
        memcpy(gPrevFB, FB, sizeof(FB));
        gDirtyRuns[0] = 0; gDirtyRuns[1] = SH; gDirtyCount = 1;
        return;
    }
    int count = 0, runStart = -1;
    for (int y = 0; y < SH; y++) {
        const uint32_t* cur = FB + y * SW;
        uint32_t* prev = gPrevFB + y * SW;
        if (memcmp(cur, prev, SW * sizeof(uint32_t)) != 0) {
            memcpy(prev, cur, SW * sizeof(uint32_t));
            if (runStart < 0) runStart = y;
        } else if (runStart >= 0) {
            gDirtyRuns[count * 2] = runStart;
            gDirtyRuns[count * 2 + 1] = y;
            count++;
            runStart = -1;
        }
    }
    if (runStart >= 0) {
        gDirtyRuns[count * 2] = runStart;
        gDirtyRuns[count * 2 + 1] = SH;
        count++;
    }
    gDirtyCount = count;
}

extern "C" {

EMSCRIPTEN_KEEPALIVE void game_init() {
    Game::get().init();
}

EMSCRIPTEN_KEEPALIVE void game_frame(float dt) {
    gT += dt;
    Game::get().update(dt);
    Game::get().render();
    inputEndFrame();
    computeDirtyRuns();
}

// pointer to int pairs [y0, y1) of changed row runs in the last frame
EMSCRIPTEN_KEEPALIVE int* game_dirty_runs() {
    return gDirtyRuns;
}

EMSCRIPTEN_KEEPALIVE int game_dirty_count() {
    return gDirtyCount;
}

EMSCRIPTEN_KEEPALIVE void game_dirty_reset() {
    gDirtyFirst = true;
}

EMSCRIPTEN_KEEPALIVE void game_key(int code, int down) {
    Game::get().key(code, down != 0);
}

EMSCRIPTEN_KEEPALIVE int game_dbg() {
    return Game::get().debugState();
}

EMSCRIPTEN_KEEPALIVE void game_dbg_jump(int what) {
    Game::get().debugJump(what);
}

EMSCRIPTEN_KEEPALIVE void game_dbg_set(int php, int ehp) {
    Game::get().debugSet(php, ehp);
}

EMSCRIPTEN_KEEPALIVE int game_assets_load(void* ptr, int bytes) {
    return artSetBaked(ptr, bytes) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int game_video_flags() {
    return Game::get().videoFlags();
}

EMSCRIPTEN_KEEPALIVE void game_set_post(int on) {
    gPostInShader = on != 0;
}

EMSCRIPTEN_KEEPALIVE void game_set_lang(int lang) {
    gLang = lang == 0 ? 0 : 1;
}

EMSCRIPTEN_KEEPALIVE int game_get_lang() {
    return gLang;
}

EMSCRIPTEN_KEEPALIVE int game_cjk_load(void* ptr, int bytes) {
    return cjkLoad((const uint8_t*)ptr, bytes) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int game_cjk_ready() {
    return cjkReady() ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int game_has_knife() {
    return gHasKnife ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE uint32_t* game_fb() {
    return FB;
}

}
