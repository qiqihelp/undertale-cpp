/* game-ui.js — presentation orchestration (WebGPU compute post / WebGL / 2D fallback, optional
   offscreen render worker with SharedArrayBuffer double buffering), input mapping and the
   high-refresh main loop. The game itself is C++26 compiled to WebAssembly (game.wasm). */
(function () {
  'use strict';
  var canvas = null, fbPtr = 0, ready = false, lastT = 0;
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
  // Renderer backends live in renderer.js: WebGPU (texture upload + compute-shader post FX),
  // WebGL fallback, Canvas2D last resort.  When Worker + OffscreenCanvas + SharedArrayBuffer
  // are available (cross-origin isolated page), GPU work is moved to render-worker.js and the
  // framebuffer travels through two SharedArrayBuffer slots — zero structured clone, and the
  // main thread never touches the GPU API while running the C++ core.
  var renderer = null, rendererBackend = '', rendererPost = false, rendererWorker = false;
  var renderBadge = null;
  var worker = null, wPixels = null, wCtrl = null, wSlots = [true, true], wNeedFull = true;
  var CTRL_WORDS = 2 + H * 2;
  var FRAME_TAG = 1000;
  var UPLOAD_GAP = 2;
  var dirtyPtr = 0, dirtyWords = null, dirtyBuf = null, fbView = null, fbViewBuf = null, runs = [];

  function setRenderBadge() {
    if (!renderBadge) return;
    var b = (rendererBackend || '?').toUpperCase();
    renderBadge.textContent = b + (rendererWorker ? ' · WORKER' : ' · MAIN');
    renderBadge.title = rendererWorker
      ? 'OffscreenCanvas render worker + SharedArrayBuffer, ' + b + ' backend'
      : b + ' backend on the main thread';
  }

  function workerSupported() {
    if (/[?&]worker=0\b/.test(location.search)) return false; // diagnostics: force main-thread rendering
    return typeof Worker !== 'undefined' &&
      typeof SharedArrayBuffer !== 'undefined' &&
      typeof OffscreenCanvas !== 'undefined' &&
      !!(canvas && canvas.transferControlToOffscreen);
  }

  function initRenderWorker() {
    return new Promise(function (resolve, reject) {
      var w = null, off = null;
      try {
        var wurl = 'render-worker.js' + (window.__UT_RW ? '?v=' + encodeURIComponent(window.__UT_RW) : '');
        w = new Worker(wurl);
        off = canvas.transferControlToOffscreen();
      } catch (e) {
        reject(e);
        return;
      }
      var sabPixels = [new SharedArrayBuffer(W * H * 4), new SharedArrayBuffer(W * H * 4)];
      var sabCtrl = [new SharedArrayBuffer(CTRL_WORDS * 4), new SharedArrayBuffer(CTRL_WORDS * 4)];
      var settled = false;
      w.onmessage = function (ev) {
        var m = ev.data;
        if (typeof m === 'number') { if (m === 0 || m === 1) wSlots[m] = true; return; }
        if (!m || typeof m !== 'object') return;
        if (m.type === 'ready') {
          if (settled) return;
          settled = true;
          worker = w;
          wPixels = [new Uint8Array(sabPixels[0]), new Uint8Array(sabPixels[1])];
          wCtrl = [new Int32Array(sabCtrl[0]), new Int32Array(sabCtrl[1])];
          wSlots = [true, true];
          wNeedFull = true;
          rendererBackend = m.backend;
          rendererPost = !!m.shaderPost;
          rendererWorker = true;
          renderer = { backend: m.backend, shaderPost: rendererPost, remote: true };
          w.onerror = function (e) {
            if (window.console) console.warn('[render-worker]', e.message || e);
          };
          resolve(renderer);
        } else if (m.type === 'error') {
          if (settled) return;
          settled = true;
          try { w.terminate(); } catch (e) { /* ignore */ }
          reject(new Error(m.message || 'render worker error'));
        }
      };
      w.onerror = function (ev) {
        if (settled) return;
        settled = true;
        try { w.terminate(); } catch (e) { /* ignore */ }
        reject(new Error(ev.message || 'render worker failed to start'));
      };
      w.postMessage({
        type: 'init',
        canvas: off,
        W: W, H: H,
        pixels: sabPixels,
        ctrl: sabCtrl,
        noGpu: /[?&]webgpu=0\b/.test(location.search),
        rendererUrl: 'renderer.js' + (window.__UT_RR ? '?v=' + encodeURIComponent(window.__UT_RR) : '')
      }, [off]);
    });
  }

  async function initRenderer() {
    if (workerSupported()) {
      try {
        await initRenderWorker();
        return;
      } catch (e) {
        if (window.console) console.warn('[render] worker path unavailable, falling back to main thread:', e && e.message ? e.message : e);
        // a transferred canvas can never get a 2D/WebGL context back — swap in a fresh <canvas>
        try {
          var old = canvas;
          var neu = old.cloneNode(false);
          old.parentNode.replaceChild(neu, old);
          canvas = neu;
        } catch (e2) { /* ignore */ }
        worker = null;
      }
    }
    if (typeof UTRenderer === 'undefined') throw new Error('renderer.js not loaded');
    renderer = await UTRenderer.create(canvas, W, H, { noGpu: /[?&]webgpu=0\b/.test(location.search) });
    if (!renderer) throw new Error('no renderer backend available');
    rendererBackend = renderer.backend;
    rendererPost = !!renderer.shaderPost;
    rendererWorker = false;
    window.__UT_R = renderer;
  }

  // Only the row runs that actually changed since the previous frame are uploaded
  // (the C++ core computes the difference in game_dirty_runs()). Text blinking, the
  // menu heart and slow fades now cost a few KB of texture traffic instead of 1.2 MB.
  function ensureViews() {
    var b = Module.HEAPU8.buffer;
    if (fbViewBuf !== b) {
      fbView = new Uint8Array(b, fbPtr, W * H * 4);
      fbViewBuf = b;
    }
    if (dirtyBuf !== b) {
      dirtyPtr = Module._game_dirty_runs();
      dirtyWords = new Uint32Array(b, dirtyPtr, H * 2);
      dirtyBuf = b;
    }
  }

  function collectRuns() {
    runs.length = 0;
    var count = Module._game_dirty_count() | 0;
    if (count <= 0) return 0;
    var s = dirtyWords[0] | 0, e = dirtyWords[1] | 0;
    for (var i = 1; i < count; i++) {
      var s2 = dirtyWords[i * 2] | 0, e2 = dirtyWords[i * 2 + 1] | 0;
      if (s2 - e <= UPLOAD_GAP) { e = e2; }
      else { runs.push(s, e); s = s2; e = e2; }
    }
    runs.push(s, e);
    return runs.length >> 1;
  }

  function present() {
    ensureViews();
    var hasDirtyApi = !!Module._game_dirty_count;
    if (worker) {
      // double-buffered SharedArrayBuffer handshake: never overwrite a slot the worker is reading
      var slot = wSlots[0] ? 0 : (wSlots[1] ? 1 : -1);
      if (slot < 0) {
        // both slots in flight — resync with a full frame as soon as the worker acknowledges one
        wNeedFull = true;
        return;
      }
      var mode = 0;
      if (wNeedFull || !hasDirtyApi) {
        mode = 2;
        wPixels[slot].set(fbView);
        wNeedFull = false;
      } else {
        var count = Module._game_dirty_count() | 0;
        if (count > 0) {
          collectRuns();
          var total = 0;
          for (var t = 0; t < runs.length; t += 2) total += runs[t + 1] - runs[t];
          if (total >= H * 0.55) {
            mode = 2;
            wPixels[slot].set(fbView);
          } else {
            mode = 1;
            var px = wPixels[slot], ctrl = wCtrl[slot], n = runs.length >> 1;
            for (var k = 0; k < n; k++) {
              var y0 = runs[k * 2], y1 = runs[k * 2 + 1];
              px.set(fbView.subarray(y0 * W * 4, y1 * W * 4), y0 * W * 4);
              ctrl[2 + k * 2] = y0;
              ctrl[3 + k * 2] = y1;
            }
            ctrl[1] = n;
          }
        }
      }
      // mode 0 still wakes the worker so it redraws the existing texture into the swapchain
      Atomics.store(wCtrl[slot], 0, mode);
      wSlots[slot] = false;
      worker.postMessage(FRAME_TAG + slot);
      return;
    }
    if (!renderer) return;
    if (!hasDirtyApi) { renderer.present(fbView, null, true); return; }
    var c2 = Module._game_dirty_count() | 0;
    if (c2 === 0) { renderer.present(fbView, null, false); return; }
    collectRuns();
    renderer.present(fbView, runs, false);
  }

  // ------------------------------------------------------------------ flags / badge
  var scanOn = true, showFps = true, mode165 = true;
  var badge = null, frames = 0, fpsWinStart = 0, curFps = 0;

  function applyFlags() {
    if (!Module._game_video_flags) return;
    var f = Module._game_video_flags();
    var sc = !!(f & 1);
    if (sc !== scanOn) {
      scanOn = sc;
      if (worker) worker.postMessage({ type: 'flags', scan: scanOn });
      else if (renderer && renderer.setScan) renderer.setScan(scanOn);
    }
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

  async function start() {
    canvas = document.getElementById('screen');
    badge = document.getElementById('fpsbadge');
    renderBadge = document.getElementById('renderbadge');
    Module._game_init();
    fbPtr = Module._game_fb();
    await initRenderer();
    // WebGPU compute / WebGL shader does vignette + scanlines on the GPU -> C++ skips them
    if (Module._game_set_post) Module._game_set_post(rendererPost ? 1 : 0);
    ready = true;
    fit();
    var ld = document.getElementById('loading');
    if (ld) ld.classList.add('hidden');
    applyFlags();
    setRenderBadge();
    window.__UT_RENDER = {
      backend: rendererBackend,
      worker: rendererWorker,
      shaderPost: rendererPost,
      crossOriginIsolated: !!window.crossOriginIsolated
    };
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
        start().catch(function (err) {
          console.error(err);
          var sub = document.querySelector('#loading .load-sub');
          if (sub) sub.textContent = '初始化失败：' + err;
        });
      });
    }
  };
})();
