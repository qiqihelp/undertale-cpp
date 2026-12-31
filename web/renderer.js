/* renderer.js — presentation backends shared by the main thread and the render worker.
 *
 * Backend preference:
 *   1. WebGPU  — framebuffer rows uploaded with queue.writeTexture into an rgba8unorm texture,
 *                a COMPUTE shader applies vignette + scanline post-processing into a second
 *                texture, and a tiny render pipeline blits it to the canvas. The compute pass
 *                is skipped when neither the framebuffer nor the post flags changed.
 *   2. WebGL   — legacy fallback: same GLSL post-processing in the fragment shader.
 *   3. Canvas2D — last resort, no shader post (the C++ core draws vignette/scanlines itself).
 *
 * API:
 *   const r = await UTRenderer.create(canvasOrOffscreenCanvas, 640, 480);
 *   r.backend        -> 'webgpu' | 'webgl' | '2d'
 *   r.shaderPost     -> true when the backend applies vignette/scanlines on the GPU
 *   r.setScan(bool)  -> toggle scanlines
 *   r.present(fbU8, runs, full)
 *        fbU8  full-size Uint8Array (640*480*4), may be a view into wasm memory
 *        runs  flat array [y0, y1, ...] of dirty row ranges, or null
 *        full  true to upload the entire framebuffer
 */
(function (global) {
  'use strict';

  var W = 640, H = 480, ROW = W * 4;

  function warn() {
    if (global.console && global.console.warn) global.console.warn.apply(global.console, arguments);
  }

  // ============================================================ WebGPU backend
  var COMPUTE_WGSL = [
    'struct Params { scan: f32, p0: f32, p1: f32, p2: f32 };',
    '@group(0) @binding(0) var srcTex: texture_2d<f32>;',
    '@group(0) @binding(1) var dstTex: texture_storage_2d<rgba8unorm, write>;',
    '@group(0) @binding(2) var<uniform> params: Params;',
    '@compute @workgroup_size(8, 8, 1)',
    'fn main(@builtin(global_invocation_id) gid: vec3<u32>) {',
    '  if (gid.x >= 640u || gid.y >= 480u) { return; }',
    '  let pix = vec2<i32>(i32(gid.x), i32(gid.y));',
    '  var c = textureLoad(srcTex, pix, 0).rgb;',
    '  let f = vec2<f32>(f32(gid.x), f32(gid.y)) + vec2<f32>(0.5, 0.5);',
    '  let p = (f - vec2<f32>(320.0, 240.0)) / vec2<f32>(320.0, 240.0);',
    '  let d = sqrt(p.x * p.x + p.y * p.y * 0.82);',
    '  let t = clamp((d - 0.55) / 0.75, 0.0, 1.0);',
    '  let v = t * t * (3.0 - 2.0 * t);',
    '  let a = floor(v * 150.0 * 0.85);',
    '  c = c * ((255.0 - a) / 255.0);',
    '  if (params.scan > 0.5 && ((i32(gid.y) & 1) == 1)) {',
    '    let u = floor(c * 255.0 + vec3<f32>(0.5));',
    '    let s = floor((u * 247.0 + vec3<f32>(127.0)) / 255.0);',
    '    c = s / 255.0;',
    '  }',
    '  textureStore(dstTex, pix, vec4<f32>(c, 1.0));',
    '}'
  ].join('\n');

  var RENDER_WGSL = [
    '@group(0) @binding(0) var dstTex: texture_2d<f32>;',
    '@group(0) @binding(1) var texSamp: sampler;',
    'struct VOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };',
    '@vertex fn vs(@builtin(vertex_index) vi: u32) -> VOut {',
    '  var pts = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));',
    '  let p = pts[vi];',
    '  var o: VOut;',
    '  o.pos = vec4<f32>(p, 0.0, 1.0);',
    '  o.uv = vec2<f32>(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);',
    '  return o;',
    '}',
    '@fragment fn fs(in: VOut) -> @location(0) vec4<f32> {',
    '  return textureSample(dstTex, texSamp, in.uv);',
    '}'
  ].join('\n');

  async function createWebGPU(target, w, h) {
    if (typeof navigator === 'undefined' || !navigator.gpu) return null;
    var adapter = null;
    try { adapter = await navigator.gpu.requestAdapter({ powerPreference: 'high-performance' }); } catch (e) { adapter = null; }
    if (!adapter) {
      try { adapter = await navigator.gpu.requestAdapter({ forceFallbackAdapter: true }); } catch (e2) { adapter = null; }
    }
    if (!adapter) return null;
    var device = null;
    try { device = await adapter.requestDevice(); } catch (e3) { return null; }
    if (!device) return null;
    if (device.addEventListener) {
      device.addEventListener('uncapturederror', function (ev) {
        warn('[render] WebGPU error:', ev.error && ev.error.message ? ev.error.message : ev.error);
      });
    }

    // Compile + validate both shader modules BEFORE touching the canvas context so a
    // validation failure can still fall back to WebGL/2D on the same canvas.
    var compMod = device.createShaderModule({ code: COMPUTE_WGSL });
    var rendMod = device.createShaderModule({ code: RENDER_WGSL });
    if (compMod.getCompilationInfo) {
      var ci = await compMod.getCompilationInfo();
      for (var i = 0; i < ci.messages.length; i++) if (ci.messages[i].type === 'error') throw new Error('compute WGSL: ' + ci.messages[i].message);
      var ci2 = await rendMod.getCompilationInfo();
      for (var j = 0; j < ci2.messages.length; j++) if (ci2.messages[j].type === 'error') throw new Error('render WGSL: ' + ci2.messages[j].message);
    }

    var compPipe = device.createComputePipeline({ layout: 'auto', compute: { module: compMod, entryPoint: 'main' } });
    var rendPipe = device.createRenderPipeline({
      layout: 'auto',
      vertex: { module: rendMod, entryPoint: 'vs' },
      fragment: { module: rendMod, entryPoint: 'fs', targets: [{ format: navigator.gpu.getPreferredCanvasFormat() }] },
      primitive: { topology: 'triangle-list' }
    });

    var srcTex = device.createTexture({
      size: [w, h, 1], format: 'rgba8unorm',
      usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC
    });
    var dstTex = device.createTexture({
      size: [w, h, 1], format: 'rgba8unorm',
      usage: GPUTextureUsage.STORAGE_BINDING | GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_SRC
    });
    var sampler = device.createSampler({ magFilter: 'nearest', minFilter: 'nearest' });
    var paramsBuf = device.createBuffer({ size: 16, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    var paramsData = new Float32Array([1, 0, 0, 0]);
    device.queue.writeBuffer(paramsBuf, 0, paramsData);

    var compBG = device.createBindGroup({
      layout: compPipe.getBindGroupLayout(0),
      entries: [
        { binding: 0, resource: srcTex.createView() },
        { binding: 1, resource: dstTex.createView() },
        { binding: 2, resource: { buffer: paramsBuf } }
      ]
    });
    var rendBG = device.createBindGroup({
      layout: rendPipe.getBindGroupLayout(0),
      entries: [
        { binding: 0, resource: dstTex.createView() },
        { binding: 1, resource: sampler }
      ]
    });

    var ctx = target.getContext('webgpu');
    if (!ctx) return null;
    var format = navigator.gpu.getPreferredCanvasFormat();
    ctx.configure({ device: device, format: format, alphaMode: 'opaque' });

    var scanOn = true, scanDirty = true, first = true, lost = false;
    device.lost.then(function (info) {
      lost = true;
      // "Device was destroyed." is the normal notification when the page is closed
      if (info && info.message !== 'Device was destroyed.') {
        warn('[render] WebGPU device lost:', info.reason, info.message);
      }
    });
    var gpu = { device: device, adapter: adapter };

    function writeRows(fb, y0, y1) {
      // fb is a full-size Uint8Array view; queue.writeTexture honours the explicit byte offset
      device.queue.writeTexture(
        { texture: srcTex, origin: { x: 0, y: y0 } },
        fb.buffer,
        { offset: fb.byteOffset + y0 * ROW, bytesPerRow: ROW, rows: y1 - y0 },
        { width: w, height: y1 - y0 }
      );
    }

    return {
      backend: 'webgpu',
      shaderPost: true,
      gpuInfo: (adapter.info && (adapter.info.architecture || adapter.info.vendor)) || '',
      isSoftware: !!(adapter.info && adapter.info.isFallbackAdapter),
      setScan: function (on) {
        if (on !== scanOn) { scanOn = on; scanDirty = true; }
      },
      present: function (fb, runs, full) {
        if (lost) return;
        var dirty = false;
        if (first) { first = false; full = true; }
        if (full) {
          writeRows(fb, 0, h);
          dirty = true;
        } else if (runs && runs.length) {
          for (var k = 0; k < runs.length; k += 2) {
            var y0 = runs[k] | 0, y1 = runs[k + 1] | 0;
            if (y1 > y0) { writeRows(fb, y0, y1); dirty = true; }
          }
        }
        if (scanDirty) {
          paramsData[0] = scanOn ? 1 : 0;
          device.queue.writeBuffer(paramsBuf, 0, paramsData);
          scanDirty = false;
          dirty = true;
        }
        var enc = device.createCommandEncoder();
        if (dirty) {
          var cp = enc.beginComputePass();
          cp.setPipeline(compPipe);
          cp.setBindGroup(0, compBG);
          cp.dispatchWorkgroups(Math.ceil(w / 8), Math.ceil(h / 8), 1);
          cp.end();
        }
        var view = ctx.getCurrentTexture().createView();
        var rp = enc.beginRenderPass({
          colorAttachments: [{
            view: view, clearValue: { r: 0, g: 0, b: 0, a: 1 }, loadOp: 'clear', storeOp: 'store'
          }]
        });
        rp.setPipeline(rendPipe);
        rp.setBindGroup(0, rendBG);
        rp.draw(3, 1, 0, 0);
        rp.end();
        device.queue.submit([enc.finish()]);
      }
    };
  }

  // ============================================================ WebGL fallback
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

  function createWebGL(target, w, h) {
    var gl = null;
    try {
      var opts = {
        alpha: false, antialias: false, depth: false, stencil: false,
        preserveDrawingBuffer: false, powerPreference: 'high-performance', desynchronized: true
      };
      gl = target.getContext('webgl', opts) || target.getContext('experimental-webgl', opts);
      if (!gl) return null;
      function compile(type, src) {
        var s = gl.createShader(type);
        gl.shaderSource(s, src);
        gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s) || 'shader');
        return s;
      }
      var vs = compile(gl.VERTEX_SHADER, VS_SRC), fs = compile(gl.FRAGMENT_SHADER, FS_SRC);
      var prog = gl.createProgram();
      gl.attachShader(prog, vs); gl.attachShader(prog, fs);
      gl.linkProgram(prog);
      if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) throw new Error('link');
      gl.useProgram(prog);
      var buf = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, buf);
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
      var aPos = gl.getAttribLocation(prog, 'aPos');
      gl.enableVertexAttribArray(aPos);
      gl.vertexAttribPointer(aPos, 2, gl.FLOAT, false, 0, 0);
      var tex = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      gl.uniform1i(gl.getUniformLocation(prog, 'uTex'), 0);
      var uScan = gl.getUniformLocation(prog, 'uScan');
      gl.viewport(0, 0, w, h);
    } catch (e) {
      return null;
    }
    var scanOn = true, scanDirty = true, first = true;
    function upload(fb, y0, y1) {
      var rows = y1 - y0;
      if (rows <= 0) return;
      var view = new Uint8Array(fb.buffer, fb.byteOffset + y0 * ROW, rows * ROW);
      gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, y0, w, rows, gl.RGBA, gl.UNSIGNED_BYTE, view);
    }
    return {
      backend: 'webgl',
      shaderPost: true,
      setScan: function (on) { if (on !== scanOn) { scanOn = on; scanDirty = true; } },
      present: function (fb, runs, full) {
        if (first) { first = false; full = true; }
        if (full) upload(fb, 0, h);
        else if (runs && runs.length) {
          for (var k = 0; k < runs.length; k += 2) upload(fb, runs[k] | 0, runs[k + 1] | 0);
        }
        if (scanDirty) { gl.uniform1f(uScan, scanOn ? 1.0 : 0.0); scanDirty = false; }
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
      }
    };
  }

  // ============================================================ Canvas2D fallback
  function create2D(target, w, h) {
    var ctx = null;
    try { ctx = target.getContext('2d', { alpha: false }); } catch (e) { ctx = null; }
    if (!ctx) return null;
    var img = ctx.createImageData(w, h);
    var first = true;
    return {
      backend: '2d',
      shaderPost: false,
      setScan: function () {},
      present: function (fb, runs, full) {
        if (first) { first = false; full = true; }
        if (full) {
          img.data.set(fb);
          ctx.putImageData(img, 0, 0);
        } else if (runs && runs.length) {
          for (var k = 0; k < runs.length; k += 2) {
            var y0 = runs[k] | 0, y1 = runs[k + 1] | 0;
            if (y1 <= y0) continue;
            var o = y0 * ROW;
            img.data.set(fb.subarray(o, y1 * ROW), o);
            ctx.putImageData(img, 0, 0, 0, y0, w, y1 - y0);
          }
        }
      }
    };
  }

  // ============================================================ factory
  async function create(target, w, h, opts) {
    w = w || W; h = h || H;
    W = w; H = h; ROW = W * 4;
    if (!opts || !opts.noGpu) {
      try {
        var g = await createWebGPU(target, w, h);
        if (g) return g;
      } catch (e) {
        warn('[render] WebGPU unavailable:', e && e.message ? e.message : e);
      }
    }
    try {
      var glr = createWebGL(target, w, h);
      if (glr) return glr;
    } catch (e2) {
      warn('[render] WebGL unavailable:', e2 && e2.message ? e2.message : e2);
    }
    return create2D(target, w, h);
  }

  global.UTRenderer = { create: create, W: W, H: H };
})(typeof self !== 'undefined' ? self : this);
