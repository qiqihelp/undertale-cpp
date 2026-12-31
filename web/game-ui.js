/* game-ui.js — canvas presentation (WebGL + shader post-processing, 2D fallback),
   input mapping, high-refresh main loop. The game itself is C++ (game.wasm). */
(function () {
  'use strict';
  var canvas = null, ctx2d = null, img = null, fbPtr = 0, ready = false, lastT = 0;
  var W = 640, H = 480;

  // engine key codes: 0 left, 1 right, 2 up, 3 down, 4 Z, 5 X, 6 Enter, 7 Esc
  var KEYMAP = {
    ArrowLeft: 0, KeyA: 0,
    ArrowRight: 1, KeyD: 1,
    ArrowUp: 2, KeyW: 2,
    ArrowDown: 3, KeyS: 3,
    KeyZ: 4, Space: 4,
    KeyX: 5, ShiftLeft: 5, ShiftRight: 5, KeyC: 5, Backspace: 5,
    Enter: 6, NumpadEnter: 6,
    Escape: 7
  };

  function fit() {
    var stage = document.getElementById('stage');
    if (!stage || !canvas) return;
    var r = stage.getBoundingClientRect();
    var s = Math.min((r.width - 2) / W, (r.height - 2) / H);
    if (!isFinite(s) || s <= 0) s = 1;
    var w = Math.max(160, Math.floor(W * s)), h = Math.max(120, Math.floor(H * s));
    canvas.style.width = w + 'px';
    canvas.style.height = h + 'px';
  }

  // ------------------------------------------------------------------ presentation
  // WebGL path: the software framebuffer is uploaded as an RGBA texture and drawn with a
  // full-screen shader that applies vignette + scanline post-processing on the GPU
  // (C++ skips those two passes when gPostInShader is on -> saves ~0.5 ms/frame).
  var gl = null, glProg = null, glTex = null, uScan = null, glBuf = null;
  var useShaderPost = false;

  var VS_SRC = [
    'attribute vec2 aPos;',
    'varying vec2 vUv;',
    'void main(){ vUv = vec2(aPos.x * 0.5 + 0.5, 0.5 - aPos.y * 0.5); gl_Position = vec4(aPos, 0.0, 1.0); }'
  ].join('\n');
  var FS_SRC = [
    'precision mediump float;',
    'varying vec2 vUv;',
    'uniform sampler2D uTex;',
    'uniform float uScan;',
    'void main(){',
    '  vec3 c = texture2D(uTex, vUv).rgb;',
    '  vec2 px = floor(vUv * vec2(640.0, 480.0));',
    '  vec2 p = (px + 0.5 - vec2(320.0, 240.0)) / vec2(320.0, 240.0);',
    '  float d = sqrt(p.x * p.x + p.y * p.y * 0.82);',
    '  float t = clamp((d - 0.55) / 0.75, 0.0, 1.0);',
    '  float v = t * t * (3.0 - 2.0 * t);',
    '  float a = floor(v * 150.0 * 0.85);',
    '  c *= (255.0 - a) / 255.0;',
    '  if (uScan > 0.5 && mod(px.y, 2.0) > 0.5) {',
    '    c = floor((floor(c * 255.0 + 0.5) * 247.0 + 127.0) / 255.0) / 255.0;',
    '  }',
    '  gl_FragColor = vec4(c, 1.0);',
    '}'
  ].join('\n');

  function compile(type, src) {
    var s = gl.createShader(type);
    gl.shaderSource(s, src);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s) || 'shader');
    return s;
  }

  function initGL() {
    try {
      var opts = {
        alpha: false, antialias: false, depth: false, stencil: false,
        preserveDrawingBuffer: false, powerPreference: 'high-performance', desynchronized: true
      };
      gl = canvas.getContext('webgl', opts) || canvas.getContext('experimental-webgl', opts);
      if (!gl) return false;
      var vs = compile(gl.VERTEX_SHADER, VS_SRC), fs = compile(gl.FRAGMENT_SHADER, FS_SRC);
      glProg = gl.createProgram();
      gl.attachShader(glProg, vs); gl.attachShader(glProg, fs);
      gl.linkProgram(glProg);
      if (!gl.getProgramParameter(glProg, gl.LINK_STATUS)) throw new Error('link');
      gl.useProgram(glProg);
      glBuf = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, glBuf);
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
      var aPos = gl.getAttribLocation(glProg, 'aPos');
      gl.enableVertexAttribArray(aPos);
      gl.vertexAttribPointer(aPos, 2, gl.FLOAT, false, 0, 0);
      glTex = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, glTex);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, W, H, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      gl.uniform1i(gl.getUniformLocation(glProg, 'uTex'), 0);
      uScan = gl.getUniformLocation(glProg, 'uScan');
      gl.viewport(0, 0, W, H);
      return true;
    } catch (e) {
      gl = null;
      return false;
    }
  }

  // Only the row runs that actually changed since the previous frame are uploaded
  // (the C++ core computes the difference in game_dirty_runs()). Text blinking, the
  // menu heart and slow fades now cost a few KB of texture traffic instead of 1.2 MB.
  var UPLOAD_GAP = 2;
  var dirtyPtr = 0, dirtyWords = null, dirtyBuf = null, fbView = null, fbViewBuf = null;
  var runs = [], subCache = {}, subBuf = null;
  function ensureViews() {
    var b = Module.HEAPU8.buffer;
    if (fbViewBuf !== b) {
      fbView = new Uint8Array(b, fbPtr, W * H * 4);
      fbViewBuf = b;
      subCache = {};
    }
    if (dirtyBuf !== b) {
      dirtyPtr = Module._game_dirty_runs();
      dirtyWords = new Uint32Array(b, dirtyPtr, H * 2);
      dirtyBuf = b;
    }
  }
  function subView(y0, rows) {
    var k = (y0 << 10) | rows;
    var v = subCache[k];
    if (!v) { v = fbView.subarray(y0 * W * 4, (y0 + rows) * W * 4); subCache[k] = v; }
    return v;
  }
  function present() {
    var full = true;
    if (Module._game_dirty_count) {
      var count = Module._game_dirty_count() | 0;
      if (count === 0) {
        if (gl) gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
        return;
      }
      if (count > 0) {
        ensureViews();
        full = false;
        runs.length = 0;
        var s = dirtyWords[0] | 0, e = dirtyWords[1] | 0;
        for (var i = 1; i < count; i++) {
          var s2 = dirtyWords[i * 2] | 0, e2 = dirtyWords[i * 2 + 1] | 0;
          if (s2 - e <= UPLOAD_GAP) { e = e2; }
          else { runs.push(s, e); s = s2; e = e2; }
        }
        runs.push(s, e);
      }
    }
    if (gl) {
      if (full) gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, W, H, gl.RGBA, gl.UNSIGNED_BYTE, fbView || (ensureViews(), fbView));
      else {
        for (var r = 0; r < runs.length; r += 2) {
          var y0 = runs[r], rows = runs[r + 1] - y0;
          if (rows <= 0) continue;
          gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, y0, W, rows, gl.RGBA, gl.UNSIGNED_BYTE, subView(y0, rows));
        }
      }
      if (uScanDirty) { gl.uniform1f(uScan, scanOn ? 1.0 : 0.0); uScanDirty = false; }
      gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    } else {
      var v2 = fbView || (ensureViews(), fbView);
      if (full) {
        img.data.set(v2);
        ctx2d.putImageData(img, 0, 0);
      } else {
        for (var r2 = 0; r2 < runs.length; r2 += 2) {
          var a = runs[r2], b2 = runs[r2 + 1];
          img.data.set(v2.subarray(a * W * 4, b2 * W * 4), a * W * 4);
          ctx2d.putImageData(img, 0, 0, 0, a, W, b2 - a);
        }
      }
    }
  }

  // ------------------------------------------------------------------ flags / badge
  var scanOn = true, showFps = true, mode165 = true, uScanDirty = true;
  var badge = null, frames = 0, fpsWinStart = 0, curFps = 0;

  function applyFlags() {
    if (!Module._game_video_flags) return;
    var f = Module._game_video_flags();
    var sc = !!(f & 1);
    if (sc !== scanOn) { scanOn = sc; uScanDirty = true; }
    var sf = !!(f & 2);
    mode165 = !!(f & 4);
    if (badge) badge.style.display = sf ? '' : 'none';
  }

  function step(now) {
    var dt = lastT ? (now - lastT) / 1000 : 0.016;
    lastT = now;
    if (dt > 0.08) dt = 0.08;
    if (dt < 0) dt = 0;
    Module._game_frame(dt);
    present();
    frames++;
    if (now - fpsWinStart >= 500) {
      curFps = frames * 1000 / (now - fpsWinStart);
      frames = 0; fpsWinStart = now;
      if (badge) badge.textContent = Math.round(curFps) + ' FPS';
    }
  }

  // ------------------------------------------------------------------ main loop
  // mode A ("165 FPS"): high-resolution timer loop, independent of the display's vsync cap.
  // mode B ("VSYNC"): plain requestAnimationFrame, follows the monitor refresh rate.
  var TARGET = 165;
  var rafId = 0, timerRunning = false, timerId = 0, nextDue = 0, chan = null, timerJitter = 0.5;

  function wakeMsg() { pump(); }

  function ensureChan() {
    if (!chan) {
      chan = new MessageChannel();
      chan.port1.onmessage = wakeMsg;
    }
  }

  function pump() {
    if (!timerRunning || !ready) return;
    applyFlags();
    if (!mode165) {
      timerRunning = false;
      if (!rafId) rafId = requestAnimationFrame(rafLoop);
      return;
    }
    if (document.hidden) {
      timerId = setTimeout(pump, 100);
      return;
    }
    var now = performance.now();
    var period = 1000 / TARGET;
    if (now >= nextDue) {
      step(now);
      nextDue += period;
      if (nextDue < now - period) nextDue = now + period;
    }
    var wait = nextDue - performance.now();
    // Sleep most of the wait in a timer, then spin the last few milliseconds through
    // MessageChannel tasks (fresh, non-nested macrotasks). The spin margin adapts to the
    // measured timer jitter so weak/mobile CPUs still land on the 165 Hz deadline.
    var margin = Math.min(7.0, Math.max(1.6, timerJitter * 1.6 + 1.2));
    if (wait <= 0) {
      ensureChan();
      chan.port2.postMessage(0);
    } else if (wait > margin) {
      ensureChan();
      timerId = setTimeout(function () {
        timerId = 0;
        var lag = performance.now() - nextDue + margin;
        if (lag > 0) timerJitter += (Math.min(lag, 12) - timerJitter) * 0.2;
        chan.port2.postMessage(0);
      }, Math.max(0, wait - margin));
    } else {
      ensureChan();
      chan.port2.postMessage(0);
    }
  }

  function rafLoop(now) {
    rafId = 0;
    if (!ready) return;
    applyFlags();
    if (mode165) {
      startTimer();
      return;
    }
    step(now);
    rafId = requestAnimationFrame(rafLoop);
  }

  function startTimer() {
    if (timerRunning) return;
    timerRunning = true;
    nextDue = performance.now();
    pump();
  }

  function start() {
    canvas = document.getElementById('screen');
    badge = document.getElementById('fpsbadge');
    Module._game_init();
    fbPtr = Module._game_fb();
    useShaderPost = initGL();
    if (useShaderPost) {
      if (Module._game_set_post) Module._game_set_post(1);
    } else {
      ctx2d = canvas.getContext('2d', { alpha: false });
      img = ctx2d.createImageData(W, H);
    }
    ready = true;
    fit();
    var ld = document.getElementById('loading');
    if (ld) ld.classList.add('hidden');
    applyFlags();
    startTimer();
    if (!rafId) rafId = requestAnimationFrame(rafLoop);
    setTimeout(supervisor, 150);
  }

  // supervisor: follows the in-game option (165 FPS <-> VSYNC) and keeps the badge in sync
  function supervisor() {
    if (ready) {
      applyFlags();
      if (mode165) {
        if (rafId) { cancelAnimationFrame(rafId); rafId = 0; }
        startTimer();
      } else if (!rafId) {
        rafId = requestAnimationFrame(rafLoop);
      }
    }
    setTimeout(supervisor, 150);
  }

  // ------------------------------------------------------------------ input
  window.addEventListener('keydown', function (e) {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    var k = KEYMAP[e.code];
    if (k === undefined) return;
    e.preventDefault();
    if (window.AudioSys) AudioSys.unlock();
    if (e.repeat) return;
    if (ready) Module._game_key(k, 1);
  }, { passive: false });
  window.addEventListener('keyup', function (e) {
    var k = KEYMAP[e.code];
    if (k === undefined) return;
    e.preventDefault();
    if (ready) Module._game_key(k, 0);
  });
  window.addEventListener('blur', function () {
    if (!ready) return;
    for (var i = 0; i < 8; i++) Module._game_key(i, 0);
  });

  // touch buttons
  function bindTouch() {
    var btns = document.querySelectorAll('#touch button');
    for (var i = 0; i < btns.length; i++) {
      (function (btn) {
        var k = parseInt(btn.getAttribute('data-key'), 10);
        function down(ev) {
          ev.preventDefault();
          if (window.AudioSys) AudioSys.unlock();
          if (ready) Module._game_key(k, 1);
          btn.classList.add('active');
        }
        function up(ev) {
          ev.preventDefault();
          if (ready) Module._game_key(k, 0);
          btn.classList.remove('active');
        }
        btn.addEventListener('pointerdown', down);
        btn.addEventListener('pointerup', up);
        btn.addEventListener('pointercancel', up);
        btn.addEventListener('pointerleave', up);
        btn.addEventListener('contextmenu', function (e) { e.preventDefault(); });
      })(btns[i]);
    }
  }

  window.addEventListener('resize', fit);
  window.addEventListener('orientationchange', function () { setTimeout(fit, 150); });
  window.addEventListener('load', function () { bindTouch(); fit(); });
  document.addEventListener('visibilitychange', function () {
    if (document.hidden && ready) { for (var i = 0; i < 8; i++) Module._game_key(i, 0); }
    lastT = 0;
    nextDue = performance.now();
  });

  // ------------------------------------------------------------------ resources
  // static backdrop layers (tools/bake.cpp) and the CJK glyph atlas (tools/bake_font.py)
  // are both produced on the build machine; the browser only uploads them into wasm memory.
  function fetchInto(url, onBuf, cacheMode) {
    if (typeof fetch !== 'function') { onBuf(null); return; }
    fetch(url, cacheMode ? { cache: cacheMode } : undefined).then(function (r) { return r.ok ? r.arrayBuffer() : null; })
      .then(function (buf) { onBuf(buf); })
      .catch(function () { onBuf(null); });
  }

  function loadAssets(done) {
    // The wasm validates each payload (magic + size) and returns 1 on success.  If a payload is
    // missing, truncated, or an OLD build served from a stale immutable browser cache (e.g. the
    // previous UTCJK1 glyph atlas), re-fetch it once bypassing the cache.  This keeps every
    // glyph from silently degrading to '?' after an update.
    function loadOne(url, minBytes, fn, cb, isRetry) {
      fetchInto(url, function (buf) {
        var ok = false;
        if (buf && buf.byteLength > minBytes && fn) {
          var ptr = Module._malloc(buf.byteLength);
          if (ptr) {
            Module.HEAPU8.set(new Uint8Array(buf), ptr);
            ok = fn(ptr, buf.byteLength) === 1;
            Module._free(ptr);
          }
        }
        if (!ok && !isRetry) {
          loadOne(url + (url.indexOf('?') >= 0 ? '&' : '?') + 'r=' + Date.now(), minBytes, fn, cb, true);
          return;
        }
        cb(ok);
      }, isRetry ? 'reload' : undefined);
    }
    function loadAll(urls) {
      var left = 2;
      var fin = function () { if (--left === 0) done(); };
      loadOne(urls.assets, 8, Module._game_assets_load, fin, false);
      loadOne(urls.cjk, 24, Module._game_cjk_load, function (ok) {
        if (!ok) {
          // last resort: the plain relative file, cache-busted
          loadOne('cjk.bin?r=' + Date.now(), 24, Module._game_cjk_load, function (ok2) {
            if (!ok2 && window.console) console.warn('[cjk] glyph atlas could not be loaded; non-ASCII text falls back to ?');
            fin();
          }, true);
          return;
        }
        fin();
      }, false);
    }
    // The resident server publishes /api/manifest with content-hashed, server-compressed
    // resource URLs; plain static hosting (no manifest) falls back to the relative files.
    var fallback = { assets: 'assets.bin', cjk: 'cjk.bin' };
    if (typeof fetch !== 'function' || !window.__UT_SERVER__) { loadAll(fallback); return; }
    fetch('api/manifest', { cache: 'no-store' })
      .then(function (r) { return r.ok ? r.json() : null; })
      .then(function (m) { loadAll(m && m.resources && m.resources.assets ? m.resources : fallback); })
      .catch(function () { loadAll(fallback); });
  }

  window.Module = {
    // game.wasm / game.js / game-ui.js URLs are versioned by the resident server so a new build
    // never pairs with an old immutable-cached counterpart.
    locateFile: function (p) {
      if (window.__UT_SERVER__ && window.__UT_W && /\.wasm(\?|$)/.test(p)) return p + '?v=' + window.__UT_W;
      return p;
    },
    onRuntimeInitialized: function () {
      loadAssets(function () {
        try { start(); }
        catch (err) {
          console.error(err);
          var sub = document.querySelector('#loading .load-sub');
          if (sub) sub.textContent = '初始化失败：' + err;
        }
      });
    }
  };
})();
