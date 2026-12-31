<?php
declare(strict_types=1);
/* server.php — PHP resident resource server for the C++26 / WebAssembly game.
 *
 * The PHP twin of server/server.js.  It owns the same resource pipeline and can be
 * started with the PHP built-in web server (no frameworks, no composer):
 *
 *     php -S 0.0.0.0:3000 server/server.php
 *
 * What it does:
 *   - re-bakes the static backdrop textures (tools/bake.cpp -> web/assets.bin, C++26) and the
 *     CJK glyph atlas (tools/bake_font.py -> web/cjk.bin) whenever sources change, using a
 *     background PHP worker (php server/server.php --worker);
 *   - polls src/ and tools/ mtimes on request (throttled) so edits trigger a background re-bake;
 *   - pre-compresses resources (Brotli when the extension is present, otherwise gzip) and
 *     caches the compressed variants on disk under server/.cache/php;
 *   - publishes /api/manifest with content-hashed URLs so the browser can cache immutably;
 *   - serves the game itself (game.js, game.wasm, index.html, ...) on the same single port.
 *
 * Environment: PORT is supplied by `php -S` itself (or by the host); optional UT_PHP_DEBUG=1.
 */

// -------------------------------------------------------------------- constants
define('ROOT', dirname(__DIR__));
define('WEB', ROOT . '/web');
define('SRC', ROOT . '/src');
define('TOOLS', ROOT . '/tools');
define('PHP_CACHE', __DIR__ . '/cache/php');
define('STATE_FILE', PHP_CACHE . '/state.json');
define('COMPRESS_DIR', PHP_CACHE . '/compressed');
define('BAKE_LOG', PHP_CACHE . '/bake.log');

if (PHP_SAPI === 'cli') {
    // ---------------------------------------------------------------- CLI worker mode
    if (isset($argv[1]) && $argv[1] === '--worker') {
        exit(bake_worker_main(isset($argv[2]) ? (string)$argv[2] : 'manual'));
    }
    fwrite(STDERR, "server.php is a router for the PHP built-in server:\n  php -S 0.0.0.0:3000 server/server.php\n");
    exit(2);
}


const MIME = [
    '.html' => 'text/html; charset=utf-8',
    '.js'   => 'application/javascript; charset=utf-8',
    '.wasm' => 'application/wasm',
    '.css'  => 'text/css; charset=utf-8',
    '.json' => 'application/json; charset=utf-8',
    '.png'  => 'image/png',
    '.svg'  => 'image/svg+xml',
    '.ttf'  => 'font/ttf',
    '.bin'  => 'application/octet-stream',
    '.txt'  => 'text/plain; charset=utf-8',
    '.md'   => 'text/markdown; charset=utf-8',
];
const COMPRESSIBLE = ['.html', '.js', '.wasm', '.css', '.json', '.bin', '.ttf', '.svg', '.txt'];
const WATCH_DIRS = ['src', 'tools'];

// -------------------------------------------------------------------- small helpers
function ensure_dirs(): void
{
    foreach ([PHP_CACHE, COMPRESS_DIR] as $d) {
        if (!is_dir($d)) @mkdir($d, 0775, true);
    }
}

function ut_log(string $msg): void
{
    ensure_dirs();
    @file_put_contents(BAKE_LOG, '[' . gmdate('c') . '] ' . $msg . "\n", FILE_APPEND | LOCK_EX);
}

function sha1_hex(string $s): string
{
    return sha1($s);
}

function default_state(): array
{
    return [
        'version'         => 'init',
        'artifacts'       => [],
        'files'           => [],   // relative path -> [mtimeMs, size, etag]
        'hits'            => 0,
        'requests'        => 0,
        'lastBake'        => null,
        'processing'      => false,
        'bake'            => ['ok' => false, 'message' => 'not started'],
        'lastWatchCheck'  => 0,
    ];
}

function normalize_state(array $s): array
{
    $d = default_state();
    return array_merge($d, $s);
}

function read_state_file(): array
{
    $raw = @file_get_contents(STATE_FILE);
    if ($raw === false || $raw === '') return default_state();
    $j = json_decode($raw, true);
    return is_array($j) ? normalize_state($j) : default_state();
}

function write_state_file(array $s): void
{
    ensure_dirs();
    $tmp = STATE_FILE . '.' . getmypid() . '.tmp';
    @file_put_contents($tmp, json_encode($s, JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE));
    @rename($tmp, STATE_FILE);
}

/** Run $fn(&$state) under an exclusive lock, persisting the state afterwards. */
function with_state(callable $fn)
{
    ensure_dirs();
    $fp = @fopen(STATE_FILE . '.lock', 'c+');
    if ($fp) flock($fp, LOCK_EX);
    $s = read_state_file();
    $r = $fn($s);
    write_state_file($s);
    if ($fp) {
        flock($fp, LOCK_UN);
        fclose($fp);
    }
    return $r;
}

function web_file(string $name): string
{
    return WEB . '/' . $name;
}

function rel_web(string $abs): string
{
    $prefix = WEB . DIRECTORY_SEPARATOR;
    return str_starts_with($abs, $prefix) ? substr($abs, strlen($prefix)) : $abs;
}

/**
 * Content metadata for a file inside web/, cached in state.json keyed by mtime + size.
 * Avoids hashing multi-MB payloads on every request.
 */
function file_meta(string $abs): ?array
{
    clearstatcache(true, $abs);
    if (!is_file($abs)) return null;
    $size = @filesize($abs);
    $mtimeMs = (int)round(@filemtime($abs) * 1000);
    if ($size === false) return null;
    $rel = rel_web($abs);
    $s = read_state_file();
    $cached = $s['files'][$rel] ?? null;
    if (is_array($cached) && ($cached['mtimeMs'] ?? -1) === $mtimeMs && ($cached['size'] ?? -1) === $size) {
        return ['etag' => $cached['etag'], 'size' => $size, 'mtimeMs' => $mtimeMs, 'rel' => $rel];
    }
    $hash = @sha1_file($abs);
    if ($hash === false) return null;
    $etag = substr($hash, 0, 16);
    with_state(function (array &$st) use ($rel, $mtimeMs, $size, $etag): void {
        $st['files'][$rel] = ['mtimeMs' => $mtimeMs, 'size' => $size, 'etag' => $etag];
    });
    return ['etag' => $etag, 'size' => $size, 'mtimeMs' => $mtimeMs, 'rel' => $rel];
}

function artifact_info(string $name): ?array
{
    $abs = web_file($name);
    $meta = file_meta($abs);
    if (!$meta || $meta['size'] <= 0) return null;
    return ['etag' => $meta['etag'], 'size' => $meta['size'], 'mtimeMs' => $meta['mtimeMs']];
}

function refresh_artifact_info(): array
{
    $arts = [];
    foreach (['assets.bin', 'cjk.bin'] as $name) {
        $info = artifact_info($name);
        if ($info) {
            // the C++ bake format stores a little-endian mtime in its header; keep the real one
            $arts[$name] = $info;
        }
    }
    ksort($arts);
    $parts = [];
    foreach ($arts as $k => $v) $parts[] = $k . ':' . $v['etag'];
    $version = substr(sha1(implode('|', $parts)), 0, 10);
    with_state(function (array &$st) use ($arts, $version): void {
        $st['artifacts'] = $arts;
        $st['version'] = $version;
    });
    return $arts;
}

function read_build_info(): ?array
{
    $raw = @file_get_contents(web_file('build-info.json'));
    if ($raw === false) return null;
    $j = json_decode($raw, true);
    return is_array($j) ? $j : null;
}

function newest_mtime(string $dir): float
{
    $t = 0.0;
    if (!is_dir($dir)) return $t;
    try {
        $it = new RecursiveIteratorIterator(
            new RecursiveDirectoryIterator($dir, FilesystemIterator::SKIP_DOTS)
        );
        foreach ($it as $f) {
            if ($f->isFile()) $t = max($t, (float)$f->getMTime());
        }
    } catch (Throwable $e) {
        // unreadable directory: treat as unchanged
    }
    return $t;
}

function sources_mtime(): float
{
    return max(newest_mtime(SRC), newest_mtime(TOOLS));
}

function sources_newer_than(string $target): bool
{
    clearstatcache(true, $target);
    if (!is_file($target)) return true;
    return sources_mtime() > ((float)@filemtime($target) + 1.5);
}

function artifacts_stale(): bool
{
    $a = web_file('assets.bin');
    $c = web_file('cjk.bin');
    if (!is_file($a) || !is_file($c) || filesize($a) <= 0 || filesize($c) <= 0) return true;
    return sources_newer_than($a) || sources_newer_than($c);
}

// -------------------------------------------------------------------- process helpers
/**
 * Run a command without a shell (argv array), capturing stdout+stderr, with a timeout.
 * @return array{code:int,out:string}
 */
function run_argv(array $argv, int $timeoutSec = 120, ?string $cwd = null): array
{
    $cmd = implode(' ', array_map('escapeshellarg', $argv));
    $desc = [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']];
    $p = @proc_open($cmd, $desc, $pipes, $cwd ?? ROOT);
    if (!is_resource($p)) return ['code' => 127, 'out' => 'proc_open failed'];
    fclose($pipes[0]);
    stream_set_blocking($pipes[1], false);
    stream_set_blocking($pipes[2], false);
    $out = '';
    $deadline = microtime(true) + $timeoutSec;
    $timedOut = false;
    while (true) {
        $read = [$pipes[1], $pipes[2]];
        $w = $e = null;
        $n = @stream_select($read, $w, $e, 0, 200000);
        if ($n > 0) {
            foreach ($read as $r) {
                $chunk = fread($r, 65536);
                if ($chunk !== false && $chunk !== '') $out .= $chunk;
            }
        }
        $st = proc_get_status($p);
        if (!$st || !$st['running']) break;
        if (microtime(true) > $deadline) {
            $timedOut = true;
            @proc_terminate($p, 9);
            break;
        }
    }
    // drain
    $out .= (string)stream_get_contents($pipes[1]);
    $out .= (string)stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    $code = proc_close($p);
    if ($timedOut) {
        $out .= "\n[timeout after {$timeoutSec}s]";
        if ($code === 0 || $code === -1) $code = 124;
    }
    return ['code' => $code, 'out' => trim($out)];
}

function command_exists(string $cmd): bool
{
    $r = run_argv(['/bin/sh', '-c', 'command -v ' . escapeshellarg($cmd)], 5);
    return $r['code'] === 0 && $r['out'] !== '';
}

/** Pick the first native compiler accepting -std=c++26 (falls back to C++23). */
function pick_bake_toolchain(): array
{
    $cacheFile = PHP_CACHE . '/toolchain.json';
    if (is_file($cacheFile)) {
        $j = json_decode((string)@file_get_contents($cacheFile), true);
        if (is_array($j) && !empty($j['compiler'])) return $j;
    }
    ensure_dirs();
    $probe = PHP_CACHE . '/probe.cpp';
    $probeOut = PHP_CACHE . '/probe.out';
    @file_put_contents($probe, "int main(){return 0;}\n");
    $gccDir = '';
    $g = run_argv(['g++', '-print-file-name=libstdc++.so'], 10);
    if ($g['code'] === 0 && $g['out'] !== '') $gccDir = dirname($g['out']);

    $cands = array_filter(array_merge(
        [getenv('CXX') ?: null],
        ['clang++-20', 'clang++-19', 'clang++-18', 'clang++', 'g++-16', 'g++-15', 'g++-14', 'g++']
    ));
    foreach ($cands as $c) {
        $variants = [];
        $variants[] = ['c++26', []];
        if ($gccDir !== '' && str_contains($c, 'clang')) $variants[] = ['c++26', ['--gcc-install-dir=' . $gccDir]];
        $variants[] = ['c++23', []];
        foreach ($variants as [$std, $extra]) {
            $r = run_argv(array_merge([$c, '-std=' . $std], $extra, [$probe, '-o', $probeOut]), 20);
            if ($r['code'] === 0) {
                $tc = ['compiler' => $c, 'std' => $std, 'extra' => $extra];
                @unlink($probe);
                @unlink($probeOut);
                @file_put_contents($cacheFile, json_encode($tc));
                return $tc;
            }
        }
    }
    @unlink($probe);
    @unlink($probeOut);
    $tc = ['compiler' => getenv('CXX') ?: 'g++', 'std' => 'c++23', 'extra' => []];
    @file_put_contents($cacheFile, json_encode($tc));
    return $tc;
}

function ensure_bake_binary(): string
{
    ensure_dirs();
    $bin = PHP_CACHE . '/bake';
    $inputs = [
        TOOLS . '/bake.cpp',
        SRC . '/engine.cpp', SRC . '/engine.h',
        SRC . '/art.cpp', SRC . '/art.h',
        SRC . '/i18n.cpp', SRC . '/i18n.h',
    ];
    clearstatcache();
    $need = !is_file($bin);
    if (!$need) {
        $bt = (float)@filemtime($bin);
        foreach ($inputs as $f) {
            if (is_file($f) && (float)@filemtime($f) > $bt) { $need = true; break; }
        }
    }
    if (!$need) return $bin;
    $tc = pick_bake_toolchain();
    ut_log('[bake] compiling native pre-renderer (' . $tc['std'] . ' via ' . $tc['compiler'] . ')');
    $argv = array_merge([$tc['compiler'], '-std=' . $tc['std']], $tc['extra'] ?? [], [
        '-O2', '-I' . SRC,
        TOOLS . '/bake.cpp', SRC . '/engine.cpp', SRC . '/art.cpp', SRC . '/i18n.cpp',
        '-o', $bin,
    ]);
    $r = run_argv($argv, 180);
    if ($r['code'] !== 0 || !is_file($bin)) {
        throw new RuntimeException('native pre-renderer compile failed: ' . substr($r['out'], -400));
    }
    return $bin;
}

/** Worker entry point: run both pre-processors and atomically swap the artifacts in. */
function bake_worker_main(string $reason): int
{
    ensure_dirs();
    $t0 = microtime(true);
    // serialise workers: if another worker holds the lock, exit quietly
    $lockFp = @fopen(PHP_CACHE . '/worker.lock', 'c+');
    if ($lockFp && !flock($lockFp, LOCK_EX | LOCK_NB)) {
        fclose($lockFp);
        return 0;
    }
    with_state(function (array &$st) use ($reason): void {
        $st['processing'] = true;
        $st['bake'] = ['ok' => false, 'message' => 'baking (' . $reason . ')'];
    });

    $ok = true;
    $notes = [];
    $tmpA = web_file('assets.bin.tmp');
    $tmpC = web_file('cjk.bin.tmp');
    try {
        $bin = ensure_bake_binary();
        $r = run_argv([$bin, $tmpA], 90);
        if ($r['code'] !== 0 || !is_file($tmpA)) throw new RuntimeException('bake: ' . substr($r['out'], -300));
        if (!@rename($tmpA, web_file('assets.bin'))) throw new RuntimeException('cannot replace assets.bin');
        $notes[] = $r['out'];

        $py = command_exists('python3') ? 'python3' : 'python';
        $r2 = run_argv([$py, TOOLS . '/bake_font.py', $tmpC, SRC], 90);
        if ($r2['code'] !== 0 || !is_file($tmpC)) throw new RuntimeException('bake_font: ' . substr($r2['out'], -300));
        if (!@rename($tmpC, web_file('cjk.bin'))) throw new RuntimeException('cannot replace cjk.bin');
        $notes[] = $r2['out'];
    } catch (Throwable $e) {
        $ok = false;
        $notes[] = 'bake failed: ' . $e->getMessage();
        @unlink($tmpA);
        @unlink($tmpC);
    }

    // invalidate cached compressed variants for the refreshed artifacts
    foreach (glob(COMPRESS_DIR . '/*') ?: [] as $f) {
        @unlink($f);
    }
    refresh_artifact_info();
    $ms = (int)round((microtime(true) - $t0) * 1000);
    $msg = implode(' | ', $notes);
    with_state(function (array &$st) use ($ok, $ms, $reason, $msg): void {
        $st['lastBake'] = [
            'at' => gmdate('c'),
            'ok' => $ok,
            'ms' => $ms,
            'reason' => $reason,
            'message' => substr($msg, 0, 600),
        ];
        $st['processing'] = false;
        $st['processingSince'] = 0;
        $st['bake'] = ['ok' => $ok, 'message' => $ok ? 'artifacts up to date' : substr($msg, 0, 300)];
    });
    ut_log('[bake] ' . ($ok ? 'ok' : 'FAILED') . " in {$ms}ms ({$reason}): " . substr($msg, 0, 300));
    if ($lockFp) {
        flock($lockFp, LOCK_UN);
        fclose($lockFp);
    }
    return $ok ? 0 : 1;
}

/** Launch the background PHP worker unless one is already planned/running. */
function schedule_bake(string $reason): bool
{
    ensure_dirs();
    $spawnLock = @fopen(PHP_CACHE . '/spawn.lock', 'c+');
    if ($spawnLock) flock($spawnLock, LOCK_EX);
    $st = read_state_file();
    if (!empty($st['processing'])) {
        // a crashed worker must not wedge the pipeline forever
        $since = (float)($st['processingSince'] ?? 0);
        if ($since > 0 && (microtime(true) - $since) > 240.0) {
            with_state(function (array &$st): void {
                $st['processing'] = false;
            });
        } else {
            if ($spawnLock) { flock($spawnLock, LOCK_UN); fclose($spawnLock); }
            return false;
        }
    }
    with_state(function (array &$st) use ($reason): void {
        $st['processing'] = true;
        $st['processingSince'] = microtime(true);
        $st['bake'] = ['ok' => false, 'message' => 'queued (' . $reason . ')'];
    });
    $php = PHP_BINARY ?: 'php';
    $cmd = escapeshellarg($php) . ' ' . escapeshellarg(__FILE__) . ' --worker ' . escapeshellarg($reason)
         . ' >> ' . escapeshellarg(BAKE_LOG) . ' 2>&1 & echo $!';
    @exec($cmd, $out, $code);
    if ($spawnLock) { flock($spawnLock, LOCK_UN); fclose($spawnLock); }
    ut_log('[bake] scheduled (' . $reason . ')' . (!empty($out[0]) ? ' pid=' . $out[0] : ''));
    return true;
}

/** Throttled staleness poll so php -S behaves like the Node fs.watch server. */
function maybe_auto_bake(): void
{
    $st = read_state_file();
    $now = microtime(true);
    if (!empty($st['processing'])) return;
    if ($now - (float)($st['lastWatchCheck'] ?? 0) < 2.0) return;
    with_state(function (array &$st) use ($now): void {
        $st['lastWatchCheck'] = $now;
    });
    if (artifacts_stale()) schedule_bake('poll');
}

// -------------------------------------------------------------------- HTTP helpers
function send_json(int $code, array $obj, array $extra = []): void
{
    http_response_code($code);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('Access-Control-Allow-Origin: *');
    foreach ($extra as $k => $v) header($k . ': ' . $v);
    echo json_encode($obj, JSON_UNESCAPED_SLASHES | JSON_UNESCAPED_UNICODE);
}

function manifest(): array
{
    $s = read_state_file();
    $arts = $s['artifacts'];
    // make sure the manifest reflects the files currently on disk
    foreach (['assets.bin', 'cjk.bin'] as $n) {
        $info = artifact_info($n);
        if ($info && (!isset($arts[$n]) || ($arts[$n]['etag'] ?? '') !== $info['etag'])) {
            $arts = refresh_artifact_info();
            $s = read_state_file();
            break;
        }
    }
    $mk = function (string $n) use ($arts): string {
        return isset($arts[$n]) ? '/res/' . $n . '?v=' . substr($arts[$n]['etag'], 0, 10) : $n;
    };
    return [
        'version'       => $s['version'],
        'generatedAt'   => gmdate('c'),
        'lang'          => 'zh',
        'engine'        => 'php',
        'resources'     => [
            'assets' => $mk('assets.bin'),
            'cjk'    => $mk('cjk.bin'),
        ],
        'artifacts'     => $arts,
        'preprocessor'  => read_build_info(),
        'server'        => [
            'uptimeSec' => (int)round(microtime(true) - (float)($_SERVER['REQUEST_TIME_FLOAT'] ?? microtime(true))),
            'pipeline'  => !empty($s['processing']) ? 'baking' : 'idle',
        ],
    ];
}

function safe_resolve(string $name): ?string
{
    $clean = ltrim($name, '/');
    if ($clean === '' || str_contains($clean, "\0")) return null;
    if (str_contains($clean, '..')) return null;
    $abs = WEB . '/' . $clean;
    $real = realpath($abs);
    $webReal = realpath(WEB);
    if ($real === false || $webReal === false) return null;
    if ($real !== $webReal && !str_starts_with($real, $webReal . DIRECTORY_SEPARATOR)) return null;
    return is_file($real) ? $real : null;
}

function etag_matches(string $etag): bool
{
    $inm = $_SERVER['HTTP_IF_NONE_MATCH'] ?? '';
    if ($inm === '') return false;
    foreach (explode(',', $inm) as $tag) {
        $t = trim($tag);
        if (str_starts_with($t, 'W/')) $t = substr($t, 2);
        if ($t === '"' . $etag . '"') return true;
    }
    return false;
}

function accept_encoding(): string
{
    return (string)($_SERVER['HTTP_ACCEPT_ENCODING'] ?? '');
}

/** Path of a cached compressed variant keyed by content etag, or null if unavailable. */
function compressed_variant(string $abs, array $meta, string $kind): ?string
{
    $ext = strtolower(pathinfo($abs, PATHINFO_EXTENSION));
    if (!in_array('.' . $ext, COMPRESSIBLE, true) || $meta['size'] <= 512) return null;
    ensure_dirs();
    $cacheFile = COMPRESS_DIR . '/' . $meta['etag'] . '.' . ($kind === 'br' ? 'br' : 'gz');
    if (is_file($cacheFile) && filesize($cacheFile) > 0) return $cacheFile;
    $raw = @file_get_contents($abs);
    if ($raw === false) return null;
    $compressed = null;
    if ($kind === 'br') {
        if (function_exists('brotli_compress')) {
            $compressed = @brotli_compress($raw, 5);
        } else {
            // optional CLI fallback; skipped silently when brotli is unavailable
            static $hasCli = null;
            if ($hasCli === null) $hasCli = command_exists('brotli');
            if ($hasCli) {
                // pipe the binary payload through `brotli -c` without touching the shell
                $desc = [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']];
                $p = @proc_open('brotli -q 5 -c', $desc, $pipes);
                if (is_resource($p)) {
                    fwrite($pipes[0], $raw);
                    fclose($pipes[0]);
                    $data = stream_get_contents($pipes[1]);
                    fclose($pipes[1]);
                    fclose($pipes[2]);
                    proc_close($p);
                    if (is_string($data) && $data !== '') $compressed = $data;
                }
            }
        }
    } else {
        $compressed = extension_loaded('zlib') ? @gzencode($raw, 6) : null;
    }
    if (!is_string($compressed) || $compressed === '') return null;
    $tmp = $cacheFile . '.' . getmypid() . '.tmp';
    if (@file_put_contents($tmp, $compressed) !== false && @rename($tmp, $cacheFile)) return $cacheFile;
    @unlink($tmp);
    return null;
}

function serve_file(string $abs, string $queryString): void
{
    $meta = file_meta($abs);
    if (!$meta) {
        http_response_code(404);
        header('Content-Type: text/plain');
        echo 'not found';
        return;
    }
    $ext = strtolower(pathinfo($abs, PATHINFO_EXTENSION));
    $isHtml = $ext === 'html';
    $reqV = null;
    if ($queryString !== '') {
        parse_str($queryString, $q);
        if (isset($q['v']) && is_string($q['v'])) $reqV = $q['v'];
    }
    // Only URLs versioned with the current content hash may be cached forever; a bare or stale
    // URL must always revalidate so a new wasm can never pair with an old cached glyph atlas.
    $hashed = $reqV !== null && $reqV === substr($meta['etag'], 0, 10);
    $cacheCtl = $isHtml ? 'no-cache' : ($hashed ? 'public, max-age=31536000, immutable' : 'no-cache');

    if (etag_matches($meta['etag'])) {
        http_response_code(304);
        header('ETag: "' . $meta['etag'] . '"');
        header('Cache-Control: ' . $cacheCtl);
        return;
    }

    $ae = accept_encoding();
    $enc = null;
    $fileToSend = $abs;
    if (preg_match('/\bbr\b/', $ae)) {
        $br = compressed_variant($abs, $meta, 'br');
        if ($br !== null) { $fileToSend = $br; $enc = 'br'; }
    }
    if ($enc === null && preg_match('/\bgzip\b/', $ae)) {
        $gz = compressed_variant($abs, $meta, 'gz');
        if ($gz !== null) { $fileToSend = $gz; $enc = 'gzip'; }
    }

    http_response_code(200);
    header('Content-Type: ' . (MIME['.' . $ext] ?? 'application/octet-stream'));
    header('Content-Length: ' . filesize($fileToSend));
    header('ETag: "' . $meta['etag'] . '"');
    header('Cache-Control: ' . $cacheCtl);
    header('Vary: Accept-Encoding');
    header('Accept-Ranges: none');
    if ($enc !== null) header('Content-Encoding: ' . $enc);
    if (strtoupper($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'HEAD') return;
    readfile($fileToSend);
    with_state(function (array &$st): void {
        $st['hits']++;
    });
}

// -------------------------------------------------------------------- request dispatch
ensure_dirs();
// cross-origin isolation unlocks SharedArrayBuffer + the OffscreenCanvas render worker
header('Cross-Origin-Opener-Policy: same-origin');
header('Cross-Origin-Embedder-Policy: require-corp');
$method = strtoupper($_SERVER['REQUEST_METHOD'] ?? 'GET');
$uri = (string)($_SERVER['REQUEST_URI'] ?? '/');
$path = parse_url($uri, PHP_URL_PATH);
if (!is_string($path) || $path === '') $path = '/';
$path = rawurldecode($path);
$qs = (string)(parse_url($uri, PHP_URL_QUERY) ?? '');

// API endpoints ---------------------------------------------------------------
if (str_starts_with($path, '/api/')) {
    if ($path === '/api/manifest') {
        maybe_auto_bake();
        send_json(200, manifest());
        return true;
    }
    if ($path === '/api/health') {
        maybe_auto_bake();
        $s = read_state_file();
        send_json(200, [
            'ok'                => true,
            'engine'            => 'php ' . PHP_VERSION,
            'version'           => $s['version'],
            'uptimeSec'         => (int)round(microtime(true) - (float)($_SERVER['REQUEST_TIME_FLOAT'] ?? microtime(true))),
            'artifacts'         => $s['artifacts'],
            'preprocessor'      => read_build_info(),
            'processing'        => !empty($s['processing']),
            'lastBake'          => $s['lastBake'],
            'bake'              => $s['bake'],
            'requests'          => $s['requests'],
            'servedCompressed'  => $s['hits'],
            'cachedResources'   => count(glob(COMPRESS_DIR . '/*') ?: []),
        ]);
        return true;
    }
    if ($path === '/api/reprocess') {
        if ($method !== 'POST') {
            send_json(405, ['ok' => false, 'error' => 'POST only']);
            return true;
        }
        $started = schedule_bake('api');
        $s = read_state_file();
        send_json(202, ['ok' => true, 'started' => $started, 'version' => $s['version']]);
        return true;
    }
    send_json(404, ['ok' => false, 'error' => 'unknown endpoint']);
    return true;
}

// Static hosting --------------------------------------------------------------
if ($path === '/') $path = '/index.html';
if (str_starts_with($path, '/res/')) $path = substr($path, 4);

// increment request counter (cheap; persisted under the same lock as hits)
with_state(function (array &$st): void {
    $st['requests']++;
});

if ($path === '/index.html') {
    maybe_auto_bake();
    $ver = function (string $n): string {
        $i = artifact_info($n);
        return $i ? substr($i['etag'], 0, 10) : '';
    };
    $tag = function (string $name) use ($ver): string {
        $h = $ver($name);
        return $h !== '' ? $name . '?v=' . $h : $name;
    };
    $html = (string)@file_get_contents(web_file('index.html'));
    $html = str_replace('href="style.css"', 'href="' . $tag('style.css') . '"', $html);
    $html = str_replace('src="audio.js"', 'src="' . $tag('audio.js') . '"', $html);
    $html = str_replace('src="renderer.js"', 'src="' . $tag('renderer.js') . '"', $html);
    $html = str_replace('src="game-ui.js"', 'src="' . $tag('game-ui.js') . '"', $html);
    $html = str_replace('src="game.js"', 'src="' . $tag('game.js') . '"', $html);
    $html = str_replace(
        '<head>',
        '<head>' . "\n" . '  <script>window.__UT_SERVER__=1;window.__UT_W=' . json_encode($ver('game.wasm')) .
        ';window.__UT_RW=' . json_encode($ver('render-worker.js')) . ';window.__UT_RR=' . json_encode($ver('renderer.js')) . ';</script>',
        $html
    );
    $body = $html;
    http_response_code(200);
    header('Content-Type: text/html; charset=utf-8');
    header('Content-Length: ' . strlen($body));
    header('Cache-Control: no-cache');
    if ($method === 'HEAD') return true;
    echo $body;
    return true;
}

$abs = safe_resolve($path);
if ($abs === null) {
    http_response_code(404);
    header('Content-Type: text/plain; charset=utf-8');
    echo '404';
    return true;
}
serve_file($abs, $qs);
return true;
