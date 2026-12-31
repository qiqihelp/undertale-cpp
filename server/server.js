#!/usr/bin/env node
/* server.js — resident resource server for the C++ / WebAssembly game.
 *
 * Unlike a pure static host, this process stays alive and owns the resource pipeline:
 *   - re-bakes the static backdrop textures (tools/bake.cpp -> web/assets.bin, C++26) and the
 *     CJK glyph atlas (tools/bake_font.py -> web/cjk.bin) whenever sources change;
 *   - watches src/ and tools/ and refreshes the artifacts in the background;
 *   - pre-compresses every resource with Brotli / gzip in memory and serves it with ETag + 304;
 *   - publishes /api/manifest with content-hashed URLs so the browser can cache immutably;
 *   - serves the game itself (game.js, game.wasm, index.html, ...) on the same single port.
 *
 * No external dependencies. Listens on $PORT (default 3000) bound to 0.0.0.0.
 */
'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const crypto = require('crypto');
const { execFile } = require('child_process');

const ROOT = path.resolve(__dirname, '..');
const WEB = path.join(ROOT, 'web');
const SRC = path.join(ROOT, 'src');
const TOOLS = path.join(ROOT, 'tools');
const CACHE_DIR = path.join(__dirname, '.cache');
const PORT = parseInt(process.env.PORT || '3000', 10);
const HOST = process.env.HOST || '0.0.0.0';

// ------------------------------------------------------------------ helpers
const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.wasm': 'application/wasm',
  '.css': 'text/css; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png': 'image/png',
  '.svg': 'image/svg+xml',
  '.ttf': 'font/ttf',
  '.bin': 'application/octet-stream',
  '.txt': 'text/plain; charset=utf-8',
  '.md': 'text/markdown; charset=utf-8'
};
const COMPRESSIBLE = new Set(['.html', '.js', '.wasm', '.css', '.json', '.bin', '.ttf', '.svg', '.txt']);

function sha1(buf) { return crypto.createHash('sha1').update(buf).digest('hex'); }
function log(...args) { console.log(new Date().toISOString(), ...args); }

function run(cmd, args, timeoutMs) {
  return new Promise((resolve, reject) => {
    execFile(cmd, args, { cwd: ROOT, timeout: timeoutMs || 120000, maxBuffer: 8 * 1024 * 1024 }, (err, stdout, stderr) => {
      if (err) reject(new Error(stderr ? String(stderr).trim().slice(0, 400) : String(err.message)));
      else resolve(String(stdout || '').trim());
    });
  });
}

function newestMtime(files) {
  let t = 0;
  for (const f of files) {
    try { t = Math.max(t, fs.statSync(f).mtimeMs); } catch (e) { /* missing */ }
  }
  return t;
}
function walk(dir, out) {
  out = out || [];
  let ents;
  try { ents = fs.readdirSync(dir, { withFileTypes: true }); } catch (e) { return out; }
  for (const e of ents) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) walk(p, out);
    else if (e.isFile()) out.push(p);
  }
  return out;
}

// ------------------------------------------------------------------ resource pipeline
const state = {
  version: 'init',
  artifacts: {},          // name -> { etag, size, mtimeMs, builtAt, source }
  hits: 0,
  requests: 0,
  lastBake: null,         // { at, ok, ms, message }
  processing: false,
  bake: { ok: false, message: 'not started' }
};

// compressed variants keyed by absolute path; invalidated when mtime/size changes
const variants = new Map();

function webFile(name) { return path.join(WEB, name); }

function artifactInfo(name) {
  const p = webFile(name);
  let st;
  try { st = fs.statSync(p); } catch (e) { return null; }
  if (st.size <= 0) return null;
  const buf = fs.readFileSync(p);
  const etag = sha1(buf).slice(0, 16);
  return { etag, size: st.size, mtimeMs: st.mtimeMs };
}

function refreshArtifactInfo() {
  for (const name of ['assets.bin', 'cjk.bin']) {
    const info = artifactInfo(name);
    if (info) state.artifacts[name] = info;
  }
  const v = sha1(Object.keys(state.artifacts).sort().map(k => k + ':' + state.artifacts[k].etag).join('|')).slice(0, 10);
  state.version = v;
  log(`[resources] version=${v} assets=${state.artifacts['assets.bin'] ? state.artifacts['assets.bin'].size : 'missing'}B cjk=${state.artifacts['cjk.bin'] ? state.artifacts['cjk.bin'].size : 'missing'}B`);
}

function sourcesNewerThan(target) {
  let t = 0;
  try { t = fs.statSync(target).mtimeMs; } catch (e) { return true; }
  const srcM = newestMtime(walk(SRC).concat(walk(TOOLS)));
  // small tolerance: files extracted together from an archive may differ by a few ms
  return srcM > t + 1500;
}

// The project targets C++26.  Pick the first available native compiler that accepts
// -std=c++26; older toolchains fall back to -std=c++23 (the sources build under both).
let bakeToolchain = null;
function pickBakeToolchain() {
  if (bakeToolchain) return bakeToolchain;
  const probe = path.join(CACHE_DIR, 'probe.cpp');
  const probeOut = path.join(CACHE_DIR, 'probe.out');
  try { fs.mkdirSync(CACHE_DIR, { recursive: true }); fs.writeFileSync(probe, 'int main(){return 0;}\n'); } catch (e) {}
  const cands = [process.env.CXX, 'clang++-20', 'clang++-19', 'clang++-18', 'clang++', 'g++-16', 'g++-15', 'g++-14', 'g++']
    .filter(Boolean);
  const { spawnSync } = require('child_process');
  let gccDir = '';
  try {
    const g = spawnSync('g++', ['-print-file-name=libstdc++.so'], { encoding: 'utf8', timeout: 10000 });
    if (g.status === 0 && g.stdout) gccDir = path.dirname(g.stdout.trim());
  } catch (e) {}
  for (const c of cands) {
    const variants = [['c++26', []], ['c++26', gccDir && /clang/.test(c) ? ['--gcc-install-dir=' + gccDir] : null], ['c++23', []]];
    for (const [std, extra] of variants) {
      if (extra === null) continue;
      const r = spawnSync(c, ['-std=' + std, ...extra, probe, '-o', probeOut], { timeout: 20000 });
      if (r.status === 0) {
        bakeToolchain = { compiler: c, std, extra };
        try { fs.unlinkSync(probe); fs.unlinkSync(probeOut); } catch (e) {}
        return bakeToolchain;
      }
    }
  }
  bakeToolchain = { compiler: process.env.CXX || 'g++', std: 'c++23', extra: [] };
  return bakeToolchain;
}

async function ensureBakeBinary() {
  const bin = path.join(CACHE_DIR, 'bake');
  const inputs = [path.join(TOOLS, 'bake.cpp'), path.join(SRC, 'engine.cpp'), path.join(SRC, 'engine.h'),
    path.join(SRC, 'art.cpp'), path.join(SRC, 'art.h'), path.join(SRC, 'i18n.cpp'), path.join(SRC, 'i18n.h')];
  let need = true;
  try { need = !fs.existsSync(bin) || fs.statSync(bin).mtimeMs < newestMtime(inputs); } catch (e) { need = true; }
  if (!need) return bin;
  const tc = pickBakeToolchain();
  log(`[bake] compiling native pre-renderer (${tc.std} via ${tc.compiler}) ...`);
  await run(tc.compiler, ['-std=' + tc.std, ...(tc.extra || []), '-O2', '-I' + SRC, path.join(TOOLS, 'bake.cpp'), path.join(SRC, 'engine.cpp'),
    path.join(SRC, 'art.cpp'), path.join(SRC, 'i18n.cpp'), '-o', bin], 180000);
  return bin;
}

// Re-run both server-side pre-processors. Serialised; never throws out of the watcher.
let bakeChain = Promise.resolve();
function scheduleBake(reason) {
  bakeChain = bakeChain.then(async () => {
    if (state.processing) return;
    state.processing = true;
    const t0 = Date.now();
    const notes = [];
    let ok = true;
    try {
      const bin = await ensureBakeBinary();
      const tmpA = path.join(WEB, 'assets.bin.tmp');
      const out = await run(bin, [tmpA], 60000);
      fs.renameSync(tmpA, webFile('assets.bin'));
      notes.push(out);
      const tmpC = path.join(WEB, 'cjk.bin.tmp');
      const py = await run('python3', [path.join(TOOLS, 'bake_font.py'), tmpC, SRC], 60000);
      fs.renameSync(tmpC, webFile('cjk.bin'));
      notes.push(py);
    } catch (e) {
      ok = false;
      notes.push('bake failed: ' + (e && e.message ? e.message : e));
      for (const t of ['assets.bin.tmp', 'cjk.bin.tmp', 'assets.bin.tmp'].map(webFile)) { try { fs.unlinkSync(t); } catch (_) {} }
    }
    // drop cached compressed variants for refreshed artifacts
    for (const k of Array.from(variants.keys())) {
      if (k.endsWith('assets.bin') || k.endsWith('cjk.bin')) variants.delete(k);
    }
    refreshArtifactInfo();
    const msg = notes.join(' | ');
    state.lastBake = { at: new Date().toISOString(), ok, ms: Date.now() - t0, reason: reason || 'manual', message: msg };
    state.processing = false;
    log(`[bake] ${ok ? 'ok' : 'FAILED'} in ${Date.now() - t0}ms (${reason || 'manual'}): ${msg}`);
  }).catch(e => { state.processing = false; log('[bake] chain error', e && e.message ? e.message : e); });
  return bakeChain;
}

// Brotli + gzip variants kept resident in memory (built on first use, async via libuv threadpool)
function compressVariant(buf, kind) {
  if (kind === 'br') {
    return new Promise((resolve, reject) => zlib.brotliCompress(buf, {
      params: { [zlib.constants.BROTLI_PARAM_QUALITY]: 5, [zlib.constants.BROTLI_PARAM_SIZE_HINT]: buf.length }
    }, (e, r) => e ? reject(e) : resolve(r)));
  }
  return new Promise((resolve, reject) => zlib.gzip(buf, { level: 6 }, (e, r) => e ? reject(e) : resolve(r)));
}

async function getVariants(abs) {
  const st = fs.statSync(abs);
  let v = variants.get(abs);
  if (v && v.mtimeMs === st.mtimeMs && v.size === st.size) return v;
  const raw = fs.readFileSync(abs);
  const etag = sha1(raw).slice(0, 16);
  v = { mtimeMs: st.mtimeMs, size: st.size, etag, raw, br: null, gz: null };
  const ext = path.extname(abs).toLowerCase();
  if (COMPRESSIBLE.has(ext) && raw.length > 512) {
    try { v.br = await compressVariant(raw, 'br'); } catch (e) { v.br = null; }
    try { v.gz = await compressVariant(raw, 'gz'); } catch (e) { v.gz = null; }
  }
  variants.set(abs, v);
  return v;
}

// Warm the pre-compression cache in the background right after boot.
async function warmCompression() {
  const names = ['index.html', 'style.css', 'renderer.js', 'render-worker.js', 'game-ui.js', 'audio.js', 'game.js', 'game.wasm', 'assets.bin', 'cjk.bin'];
  let t0 = Date.now();
  for (const n of names) {
    const p = webFile(n);
    try { await getVariants(p); } catch (e) { /* optional file */ }
  }
  log(`[compress] warmed ${variants.size} resources in ${Date.now() - t0}ms`);
}

// ------------------------------------------------------------------ HTTP
function sendJson(res, code, obj, extra) {
  const body = Buffer.from(JSON.stringify(obj));
  res.writeHead(code, Object.assign({
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': body.length,
    'Cache-Control': 'no-store',
    'Access-Control-Allow-Origin': '*'
  }, extra || {}));
  res.end(body);
}

function readBuildInfo() {
  // written by the offline build.sh / the GitHub Actions EPYC 9V45 pre-processing workflow
  try { return JSON.parse(fs.readFileSync(webFile('build-info.json'), 'utf8')); } catch (e) { return null; }
}

function manifest() {
  const base = '/res/';
  const mk = n => state.artifacts[n] ? `${base}${n}?v=${state.artifacts[n].etag.slice(0, 10)}` : n;
  return {
    version: state.version,
    generatedAt: new Date().toISOString(),
    lang: 'zh',
    resources: {
      assets: mk('assets.bin'),
      cjk: mk('cjk.bin')
    },
    artifacts: state.artifacts,
    preprocessor: readBuildInfo(),
    server: { uptimeSec: Math.round(process.uptime()), pipeline: state.processing ? 'baking' : 'idle' }
  };
}

function safeResolve(name) {
  // map /res/<name> or /<name> to a file inside web/
  const clean = name.replace(/^\/+/, '');
  if (!clean || clean.includes('\0')) return null;
  const abs = path.normalize(path.join(WEB, clean));
  if (abs !== WEB && !abs.startsWith(WEB + path.sep)) return null;
  try { if (!fs.statSync(abs).isFile()) return null; } catch (e) { return null; }
  return abs;
}

async function serveFile(req, res, abs, url) {
  const ext = path.extname(abs).toLowerCase();
  const isHtml = ext === '.html';
  let v;
  try { v = await getVariants(abs); } catch (e) { res.writeHead(404); res.end('not found'); return; }

  // Only URLs versioned with the current content hash may be cached forever; a bare or stale URL
  // (e.g. an old ?v= from a previous build) must always revalidate so a new wasm can never pair
  // with an old cached glyph atlas / script.
  const reqV = url ? url.searchParams.get('v') : null;
  const hashed = !!reqV && reqV === v.etag.slice(0, 10);
  const cacheCtl = isHtml ? 'no-cache' : (hashed ? 'public, max-age=31536000, immutable' : 'no-cache');

  const inm = req.headers['if-none-match'];
  if (inm && inm.split(',').map(s => s.trim().replace(/^W\//, '')).includes('"' + v.etag + '"')) {
    res.writeHead(304, { 'ETag': '"' + v.etag + '"', 'Cache-Control': cacheCtl });
    res.end();
    return;
  }

  let body = v.raw, enc = null;
  const ae = String(req.headers['accept-encoding'] || '');
  if (v.br && /\bbr\b/.test(ae)) { body = v.br; enc = 'br'; }
  else if (v.gz && /\bgzip\b/.test(ae)) { body = v.gz; enc = 'gzip'; }

  const headers = {
    'Content-Type': MIME[ext] || 'application/octet-stream',
    'Content-Length': body.length,
    'ETag': '"' + v.etag + '"',
    'Cache-Control': cacheCtl,
    'Vary': 'Accept-Encoding',
    'Accept-Ranges': 'none'
  };
  if (enc) headers['Content-Encoding'] = enc;
  if (req.method === 'HEAD') { res.writeHead(200, headers); res.end(); return; }
  res.writeHead(200, headers);
  res.end(body);
  state.hits++;
  if (state.requests++ % 200 === 0) log(`[serve] ${state.requests} requests, ${variants.size} cached resources`);
}

const server = http.createServer(async (req, res) => {
  try {
    // cross-origin isolation unlocks SharedArrayBuffer + the OffscreenCanvas render worker
    res.setHeader('Cross-Origin-Opener-Policy', 'same-origin');
    res.setHeader('Cross-Origin-Embedder-Policy', 'require-corp');
    const u = new URL(req.url, 'http://localhost');
    let p = decodeURIComponent(u.pathname);

    if (p === '/api/manifest') {
      // make sure the manifest reflects the current files on disk
      return sendJson(res, 200, manifest());
    }
    if (p === '/api/health') {
      return sendJson(res, 200, {
        ok: true,
        version: state.version,
        uptimeSec: Math.round(process.uptime()),
        artifacts: state.artifacts,
        preprocessor: readBuildInfo(),
        processing: state.processing,
        lastBake: state.lastBake,
        bake: state.bake,
        requests: state.requests,
        servedCompressed: state.hits,
        cachedResources: variants.size
      });
    }
    if (p === '/api/reprocess') {
      if (req.method !== 'POST') return sendJson(res, 405, { ok: false, error: 'POST only' });
      scheduleBake('api');
      return sendJson(res, 202, { ok: true, started: true, version: state.version });
    }

    if (p === '/') p = '/index.html';
    if (p.startsWith('/res/')) p = p.slice('/res'.length);
    if (p === '/index.html') {
      // tell the client that a resident server (manifest + hashed, pre-compressed resources) is present,
      // and stamp every script / stylesheet with its content hash so a new index.html can never run
      // against an old immutable-cached game.js / game-ui.js / game.wasm.
      const ver = n => { const i = artifactInfo(n); return i ? i.etag.slice(0, 10) : ''; };
      const tag = (name) => { const h = ver(name); return h ? name + '?v=' + h : name; };
      let html = fs.readFileSync(webFile('index.html'), 'utf8');
      html = html.replace('href="style.css"', 'href="' + tag('style.css') + '"');
      html = html.replace('src="audio.js"', 'src="' + tag('audio.js') + '"');
      html = html.replace('src="renderer.js"', 'src="' + tag('renderer.js') + '"');
      html = html.replace('src="game-ui.js"', 'src="' + tag('game-ui.js') + '"');
      html = html.replace('src="game.js"', 'src="' + tag('game.js') + '"');
      html = html.replace('<head>', '<head>\n  <script>window.__UT_SERVER__=1;window.__UT_W=' + JSON.stringify(ver('game.wasm')) +
        ';window.__UT_RW=' + JSON.stringify(ver('render-worker.js')) + ';window.__UT_RR=' + JSON.stringify(ver('renderer.js')) + ';</script>');
      const body = Buffer.from(html);
      res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8', 'Content-Length': body.length, 'Cache-Control': 'no-cache' });
      res.end(req.method === 'HEAD' ? undefined : body);
      return;
    }
    const abs = safeResolve(p);
    if (!abs) { res.writeHead(404, { 'Content-Type': 'text/plain' }); res.end('404'); return; }
    await serveFile(req, res, abs, u);
  } catch (e) {
    log('[http] error', e && e.message ? e.message : e);
    try { res.writeHead(500, { 'Content-Type': 'text/plain' }); res.end('500'); } catch (_) {}
  }
});

// ------------------------------------------------------------------ boot
function startWatching() {
  const watchers = [];
  let pending = null;
  const onChange = (why) => {
    if (pending) return;
    pending = setTimeout(() => { pending = null; scheduleBake(why); }, 450);
  };
  for (const dir of [SRC, TOOLS]) {
    try {
      const w = fs.watch(dir, { persistent: false }, () => onChange('watch:' + path.basename(dir)));
      w.on('error', () => {});
      watchers.push(w);
    } catch (e) { log('[watch] disabled for', dir, e.message); }
  }
  log(`[watch] ${watchers.length} directories watched (${SRC}, ${TOOLS})`);
}

function boot() {
  try { fs.mkdirSync(CACHE_DIR, { recursive: true }); } catch (e) { /* read-only deploy: keep serving existing artifacts */ }
  refreshArtifactInfo();

  const missing = !state.artifacts['assets.bin'] || !state.artifacts['cjk.bin'];
  const stale = sourcesNewerThan(webFile('assets.bin')) || sourcesNewerThan(webFile('cjk.bin'));
  if (missing) {
    state.bake = { ok: false, message: 'artifacts missing, baking' };
    scheduleBake('boot:missing');
  } else if (stale) {
    log('[boot] sources newer than baked artifacts -> refreshing in background');
    scheduleBake('boot:stale');
  } else {
    state.bake = { ok: true, message: 'artifacts up to date' };
  }
  startWatching();
  setImmediate(() => { warmCompression().catch(e => log('[compress] warm failed', e.message)); });

  server.listen(PORT, HOST, () => {
    log(`[server] resident resource server listening on http://${HOST}:${PORT} (version ${state.version})`);
  });
}

if (require.main === module) boot();

module.exports = { server, manifest, state };
