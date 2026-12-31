// audio.h - thin C++ -> JS WebAudio bridge (all synthesis lives in web/audio.js)
#pragma once
#include <emscripten.h>

enum SfxId {
    SFX_SEL = 0, SFX_CONFIRM, SFX_CANCEL, SFX_HURT, SFX_SLASH, SFX_DAMAGE,
    SFX_HEAL, SFX_SPARE, SFX_BONE, SFX_CHARGE, SFX_BLAST, SFX_FIRE,
    SFX_JUMP, SFX_LAND, SFX_LAUGH, SFX_SHATTER, SFX_DING, SFX_EXPLODE,
    SFX_FLOWEY, SFX_GAMEOVER, SFX_MENU_OPEN, SFX_WARN, SFX_SLICE, SFX_MISS,
    SFX_BREAK, SFX_STAB, SFX_STEP
};
enum MusicId {
    M_NONE = 0, M_TITLE, M_FLOWEY, M_RUINS, M_TORIEL, M_SNOWDIN, M_PAPYRUS,
    M_SANS, M_HALL, M_ENDING, M_CREDITS, M_GAMEOVER
};

namespace Au {
inline void sfx(int id) {
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (window.AudioSys) AudioSys.sfx($0); }, id);
#endif
}
inline void music(int id) {
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (window.AudioSys) AudioSys.music($0); }, id);
#endif
}
inline void blip(int voice) {
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (window.AudioSys) AudioSys.blip($0); }, voice);
#endif
}
inline void duck(float v) {
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (window.AudioSys) AudioSys.duck($0); }, v);
#endif
}
}
