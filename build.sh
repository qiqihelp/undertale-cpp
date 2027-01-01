#!/usr/bin/env bash
# Build the C++ core (C++26) to WebAssembly (Emscripten) and emit web/game.js + game.wasm.
# All heavy resources are pre-processed here on the build machine:
#   1) tools/bake.cpp      -> web/assets.bin  (pre-rendered static backdrop layers, RGB565)
#   2) tools/bake_font.py  -> web/cjk.bin     (CJK bitmap glyph atlas for the Chinese translation)
# The browser only uploads these textures and blits them.
set -e
cd "$(dirname "$0")"
# Emscripten can live anywhere (local /opt/emsdk, CI $HOME/emsdk, or already on PATH)
EMSDK_DIR="${EMSDK_DIR:-/opt/emsdk}"
if [ -f "$EMSDK_DIR/emsdk_env.sh" ]; then
  # shellcheck disable=SC1090
  source "$EMSDK_DIR/emsdk_env.sh" >/dev/null 2>&1 || true
fi
mkdir -p web/fonts build
# keep the original project fonts available to the web folder
cp -f fonts/VT323-Regular.ttf fonts/PressStart2P-Regular.ttf web/fonts/ 2>/dev/null || true

# --- C++ standard: C++26.  The WASM core is compiled by Emscripten's Clang 19 in -std=c++26
# mode; the native pre-renderer picks the first host compiler that accepts -std=c++26
# (clang++ 18+ / g++ 14+), falling back to -std=c++23 only on an old toolchain.
CXX_BIN="${CXX:-}"
CXX_STD="c++26"
CXX_EXTRA=""
GCC_DIR=""
if command -v g++ >/dev/null 2>&1; then GCC_DIR="$(dirname "$(g++ -print-file-name=libstdc++.so)")"; fi
probe_cxx() { printf 'int main(){}\n' | "$@" -std=c++26 -x c++ - -o /tmp/ut_cxx_probe >/dev/null 2>&1; }
if [ -z "$CXX_BIN" ]; then
  for c in clang++-20 clang++-19 clang++-18 clang++ g++-16 g++-15 g++-14; do
    command -v "$c" >/dev/null 2>&1 || continue
    if probe_cxx "$c"; then CXX_BIN="$c"; break; fi
    case "$c" in
      clang*)
        if [ -n "$GCC_DIR" ] && probe_cxx "$c" --gcc-install-dir="$GCC_DIR"; then
          CXX_BIN="$c"; CXX_EXTRA="--gcc-install-dir=$GCC_DIR"; break
        fi ;;
    esac
  done
fi
if [ -z "$CXX_BIN" ]; then CXX_BIN=g++; CXX_STD="c++23"; fi
rm -f /tmp/ut_cxx_probe
echo "[build] native compiler: $CXX_BIN $CXX_EXTRA (-std=$CXX_STD); wasm compiler: em++ (-std=c++26)"

# 1) resource pre-processing on the build machine: pre-render all static backdrop layers
echo "[bake] compiling server-side asset pre-renderer..."
"$CXX_BIN" $CXX_EXTRA -std="$CXX_STD" -O2 -Isrc tools/bake.cpp src/engine.cpp src/art.cpp src/i18n.cpp -o build/bake
echo "[bake] rendering static layers -> web/assets.bin"
./build/bake web/assets.bin

# 2) server-side CJK glyph atlas (scans src/*.cpp for non-ASCII characters)
echo "[bake] rasterising CJK glyph atlas -> web/cjk.bin"
python3 tools/bake_font.py web/cjk.bin src

# 3) compile the game core to WebAssembly
em++ -std=c++26 -O3 -flto -msimd128 \
  src/main.cpp src/engine.cpp src/art.cpp src/art_enemies.cpp src/dialogue.cpp \
  src/battle.cpp src/enemies.cpp src/progression.cpp src/game.cpp src/i18n.cpp \
  -s WASM=1 \
  -s INITIAL_MEMORY=33554432 \
  -s ALLOW_MEMORY_GROWTH=1 \
  -s STACK_SIZE=1048576 \
  -s EXPORTED_FUNCTIONS='["_game_init","_game_frame","_game_key","_game_fb","_game_dbg","_game_dbg_jump","_game_dbg_set","_game_assets_load","_game_cjk_load","_game_cjk_ready","_game_has_knife","_game_video_flags","_game_set_post","_game_set_lang","_game_get_lang","_game_dirty_runs","_game_dirty_count","_game_dirty_reset","_malloc","_free"]' \
  -s EXPORTED_RUNTIME_METHODS='["HEAPU8","HEAPU32"]' \
  -s MODULARIZE=0 \
  -s ENVIRONMENT=web \
  -s FILESYSTEM=0 \
  -s ASSERTIONS=0 \
  -o web/game.js
echo "build ok: $(ls -la web/game.js web/game.wasm web/assets.bin web/cjk.bin | awk '{print $5, $9}' | tr '\n' ' ')"

# 4) lint the PHP resident server twin when PHP is available
if command -v php >/dev/null 2>&1; then
  echo "[lint] php -l server/server.php"
  php -l server/server.php
fi
