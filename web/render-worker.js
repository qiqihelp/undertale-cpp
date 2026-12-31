/* render-worker.js — dedicated render thread.
 *
 * The C++/wasm main thread never touches the GPU.  It copies dirty framebuffer rows into one
 * of two SharedArrayBuffer slots (zero-copy across threads, no structured clone of pixels) and
 * posts a tiny wake-up tag.  This worker owns the OffscreenCanvas and the GPU device, reads the
 * shared control block with Atomics, uploads the changed rows and presents the frame.
 */
'use strict';

var R = null, W = 640, H = 480, ROW = W * 4;
var ctrls = null, pixels = null, fbCopy = null;

function ack(slot) { self.postMessage(slot); }

self.onmessage = async function (ev) {
  var m = ev.data;

  // steady-state frame wake-up: a bare number 1000 + slot
  if (typeof m === 'number') {
    if (m >= 1000) {
      var slot = m - 1000;
      if (!R || !ctrls) return;
      try {
        var ctrl = ctrls[slot], px = pixels[slot];
        var mode = Atomics.load(ctrl, 0);
        var runs = null, full = false;
        if (mode === 2) {
          full = true;
          fbCopy.set(px);
        } else if (mode === 1) {
          var count = Atomics.load(ctrl, 1);
          runs = [];
          for (var i = 0; i < count; i++) {
            var y0 = Atomics.load(ctrl, 2 + i * 2);
            var y1 = Atomics.load(ctrl, 3 + i * 2);
            if (y1 > y0) {
              runs.push(y0, y1);
              fbCopy.set(px.subarray(y0 * ROW, y1 * ROW), y0 * ROW);
            }
          }
        }
        R.present(fbCopy, runs, full);
      } catch (e) {
        if (self.console) console.warn('[render-worker] present failed:', e && e.message ? e.message : e);
      }
      ack(slot);
      return;
    }
    return;
  }

  if (!m || typeof m !== 'object') return;

  if (m.type === 'init') {
    W = m.W | 0; H = m.H | 0; ROW = W * 4;
    try {
      importScripts(m.rendererUrl || 'renderer.js');
    } catch (e) {
      self.postMessage({ type: 'error', message: 'renderer.js failed to load: ' + e });
      return;
    }
    pixels = [new Uint8Array(m.pixels[0]), new Uint8Array(m.pixels[1])];
    ctrls = [new Int32Array(m.ctrl[0]), new Int32Array(m.ctrl[1])];
    fbCopy = new Uint8Array(W * H * 4);
    try {
      R = await self.UTRenderer.create(m.canvas, W, H, { noGpu: !!m.noGpu });
    } catch (e2) {
      R = null;
    }
    if (!R) {
      self.postMessage({ type: 'error', message: 'no renderer backend available' });
      return;
    }
    self.postMessage({
      type: 'ready',
      backend: R.backend,
      shaderPost: !!R.shaderPost,
      gpuInfo: R.gpuInfo || '',
      isSoftware: !!R.isSoftware
    });
    return;
  }

  if (m.type === 'flags') {
    if (R) R.setScan(!!m.scan);
    return;
  }
};
