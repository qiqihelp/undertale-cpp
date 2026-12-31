# UNDERTALE · 传说之下 同人致敬（C++26 → WebAssembly）

一个用 **纯 C++26** 编写核心逻辑与渲染、通过 **Emscripten 编译为 WebAssembly** 在浏览器中运行的《传说之下》风格网页游戏。
全部画面由自研的**软件像素渲染器**逐帧光栅化到 640×480 帧缓冲，全部音乐与音效由浏览器 **Web Audio** 实时合成——**不含任何原版素材**，是对原作的一封情书。
资源预处理与托管同时提供 **Node.js** 与 **PHP** 两套等价的常驻服务端（同一套 `/api/manifest`、压缩、缓存与后台重烘焙语义）。
渲染层默认走 **WebGPU**（Compute Shader 后处理 + 纹理脏行上传），并由 **OffscreenCanvas 渲染 Worker + SharedArrayBuffer 双缓冲**把呈现阶段整体搬离主线程；WebGPU 不可用时逐级回退到 WebGL / Canvas2D。

> 非官方、非商业的同人致敬作品。UNDERTALE 原作、角色与世界观归 Toby Fox 所有。

---

## 一、直接游玩

### 方式 A：常驻资源服务器（推荐）

`server/server.js` 是一个**零依赖的 Node.js 常驻服务**：启动后监听单个端口，持续负责资源预处理与分发，同时托管 `web/` 中的游戏本体。

```bash
npm start                         # 等价于 node server/server.js
# 或： PORT=8080 node server/server.js
# 浏览器打开 http://localhost:3000
```

| 路径 | 说明 |
| --- | --- |
| `/` | 游戏页面（服务器注入 `window.__UT_SERVER__=1`，客户端据此请求 manifest） |
| `/api/manifest` | 资源版本、内容哈希 URL（`/res/assets.bin?v=…`、`/res/cjk.bin?v=…`） |
| `/api/health` | 资源 ETag/大小、上次烘焙结果、压缩缓存数量等运行状态 |
| `POST /api/reprocess` | 手动触发一次资源重烘焙 |
| `/res/*`、`/*` | 静态资源；`.bin/.wasm/.js/.css` 优先返回 Brotli（`assets.bin` 4.9MB → 约 127KB，`cjk.bin` 2.7MB → 约 563KB，`game.wasm` 380KB → 约 113KB），带 ETag / 304；仅带当前内容哈希 `?v=` 的 URL 才 `immutable`，裸 URL 与过期版本号一律 `no-cache` |

常驻进程的职责（不是构建期一次性脚本）：

- **启动即自检**：比较 `src/`、`tools/` 与产物时间戳，缺失或过期就在后台调用 `tools/bake.cpp`（自动挑选支持 `-std=c++26` 的原生编译器编译预渲染器）与 `tools/bake_font.py` 重新生成 `web/assets.bin`、`web/cjk.bin`，写完原子替换并刷新版本号。
- **文件监听**：`fs.watch` 监听 `src/` 与 `tools/`，源码改动后 450ms 防抖自动重烘焙，压缩缓存与 ETag 随之失效重建。
- **内存压缩缓存**：启动后后台预热所有资源的 Brotli / gzip 变体并常驻内存，按 `Accept-Encoding` 直接下发。
- **容错**：任一步骤失败都会保留上一版产物继续服务，并在 `/api/health` 与日志中给出原因。

### 方式 A2：PHP 常驻资源服务器（`server/server.php`）

`server/server.php` 是**与 `server/server.js` 完全对等的 PHP 8.1+ 实现**，零依赖、无需 Composer，直接跑在 PHP 内置 Web 服务器上，同样承担资源预处理端与静态托管：

```bash
php -S 0.0.0.0:3000 server/server.php          # 或 npm run start:php
# 生产并发可开多个 worker：
PHP_CLI_SERVER_WORKERS=4 php -S 0.0.0.0:3000 server/server.php
# 浏览器打开 http://localhost:3000
```

| 能力 | PHP 端行为 |
| --- | --- |
| 路由 | `server.php` 就是内置服务器的 router：`/`、`/res/*`、`/api/*` 全部自行处理，不依赖 rewrite；`web/` 之外的文件不可访问 |
| API | `/api/manifest`、`/api/health`（额外返回 `engine: "php 8.3.x"`）、`POST /api/reprocess`，字段与 Node 版一致 |
| 后台重烘焙 | 首次请求或每 2 秒轮询一次 `src/`、`tools/` 的 mtime；缺失/过期时 `exec` 拉起独立 PHP worker（`php server/server.php --worker <reason>`），在 `server/cache/php/` 里编译 `tools/bake.cpp`（自动探测 `clang++ -std=c++26` / `--gcc-install-dir`，回退 C++23）、运行 `tools/bake_font.py`，完成后原子替换 `web/assets.bin`、`web/cjk.bin` 并更新版本号 |
| 压缩 | 有 Brotli 扩展/CLI 时用 Brotli，否则使用 `gzencode`（gzip level 6）；压缩结果按内容 ETag 缓存在 `server/cache/php/compressed/`，磁盘缓存命中后直接 `readfile` |
| 缓存策略 | 与 Node 版相同：只有 `?v=<当前内容哈希前 10 位>` 才返回 `public, max-age=31536000, immutable`，裸 URL / 过期 `?v=` 一律 `no-cache`，支持 `ETag` / `304` |
| 失败保护 | worker 用 `flock` 串行化；编译/烘焙失败保留旧产物，原因写入 `/api/health` 与 `server/cache/php/bake.log`；超过 240 秒的僵死状态自动解除 |

> 同一套页面可以任意在 Node 与 PHP 两种模式间切换；`web/game-ui.js` 只依赖 `/api/manifest` 与服务器注入的 `window.__UT_SERVER__`，两者产物逐字节一致。

### 方式 C：GitHub Actions 预处理端（AMD EPYC 9V45）

仓库：<https://github.com/qiqihelp/undertale-cpp> · 工作流：`.github/workflows/preprocess.yml`

GitHub Actions 现在也是**资源预处理端**，与 `server/server.js`、`server/server.php` 并列：

- **必须刷到 AMD EPYC 9V45**：GitHub 托管 `ubuntu-24.04` 的 CPU 池是混合的（EPYC 7763 / 9V74 / 9V45、Xeon 6975P / 8573C …）。工作流一次拉起 **32 个并行 shard**，每个先读 `/proc/cpuinfo`；不是 `AMD EPYC 9V45` 的 shard 直接绿色跳过，不占用编译时间；命中的 shard 才安装工具链并执行 `./build.sh`（Clang 18 + Emscripten 3.1.61 的 `-std=c++26`，现场重新烘焙 `assets.bin` / `cjk.bin` 并编译 `game.js` / `game.wasm`）。
- **产物回写仓库**：`collect` 任务汇总各 shard 的上传产物，校验 `build-info.json` 中确实为 `EPYC 9V45` 后，把 `web/game.js`、`web/game.wasm`、`web/assets.bin`、`web/cjk.bin`、`web/build-info.json` 与 `web/fonts/*.ttf` 提交回 `main`（提交带 `[skip ci]`，不会循环触发）。
- **如果 32 个 shard 全没刷中**：`collect` 会明确报错 `None of the runners landed on AMD EPYC 9V45`，在 Actions 页面点 **Re-run all jobs** 重新掷骰即可（单次命中概率约 99.6%）。
- **可追溯**：`web/build-info.json` 记录 CPU 型号、runner 名、run id、提交与时间；常驻服务器的 `/api/manifest` 与 `/api/health` 会把它作为 `preprocessor` 字段一并返回。
- **PHP 检查任务**：每次触发还会跑一个独立的 `php` job：`php -l server/server.php`，启动 `PHP_CLI_SERVER_WORKERS=4 php -S … server/server.php` 做健康检查 / manifest / gzip / 注入标记的冒烟测试。
- **触发方式**：`main` 上改动 `src/**`、`tools/**`、`build.sh`、`web/index.html`、`web/style.css`、`web/game-ui.js`、`web/audio.js`、`server/**` 或工作流文件会自动触发；也可以在 Actions 页手动 **Run workflow**。

### 方式 B：任意静态服务器

`web/` 也可作为纯静态站点托管（检测不到服务器标识时自动回退到相对路径资源，不产生额外请求；由于没有 COOP/COEP 响应头，`SharedArrayBuffer` 不可用，会自动使用主线程 WebGPU/WebGL/2D 渲染）：

```bash
cd web && python3 -m http.server 8000
```

任何静态服务器都可以（`npx serve web`、`python3 -m http.server` 等）；注意 `php -S localhost:8000 -t web` 只是纯静态托管，想要 PHP 端负责资源预处理请用上面的 `php -S 0.0.0.0:3000 server/server.php`。首次按键后音频解锁（浏览器自动播放策略）。

### 操作

| 按键 | 功能 |
| --- | --- |
| `↑ ↓ ← →` / `W A S D` | **地图内八方向自由走动**（前后左右、随纵深缩放、雪地留脚印）/ 菜单选择 / 蓝心模式下移动与跳跃（↑ 跳） |
| `Z` / `Space` / `Enter` | 确认、推进对话、调查调查物（捡刀）、跳跃、出刀 / 劈砍 |
| `X` / `Shift` / `C` / `Backspace` | 取消、返回、跳过制作人员名单 |
| 触屏按钮 | 窄屏或触屏设备上自动显示虚拟方向键 + Z / X |

---

### 本次更新（WebGPU Compute + 渲染 Worker + SharedArrayBuffer）

按“渲染交给 GPU、逻辑交给 Wasm、多线程 + 零拷贝”的方案重构了前端呈现层（游戏逻辑仍为 C++26 → Wasm，未改动玩法）：

| 层级 | 实现 | 文件 |
| --- | --- | --- |
| GPU 呈现 | **WebGPU**：软件帧缓冲的脏行用 `queue.writeTexture` 写入 `rgba8unorm` 源纹理；每帧一个 **Compute Shader**（`@workgroup_size(8,8)`）读取源纹理，在 GPU 上完成暗角（vignette）与扫描线后处理并写入 storage texture；再由一个全屏三角形 render pipeline 以 nearest 采样呈现到画布。帧缓冲与后处理参数都没变时自动跳过 compute pass | `web/renderer.js` |
| 逻辑层 | **C++26 → Wasm**（`-O3 -flto -msimd128`）：逻辑、战斗、软件光栅化、帧差分全部留在 Wasm 内，无 JS 逻辑瓶颈、无 GC 停顿 | `src/*.cpp`、`web/game.wasm` |
| 多线程 | **Render Worker**：`canvas.transferControlToOffscreen()` 后，WebGPU 设备、compute pass、呈现与调度都在独立 Worker 线程；主线程只跑 C++ 帧 + 音频 + 输入 | `web/render-worker.js` |
| 零拷贝 | 两个 **SharedArrayBuffer** 帧槽（640×480×4）做双缓冲，主线程把脏行 `TypedArray.set` 进 SAB，用 `Int32Array` 控制块（`Atomics.store/load`）传脏行区间；`postMessage` 每帧只发一个数字唤醒标签，不序列化像素。Worker 处理完回传槽号 ack；两槽都在途时下一帧自动整帧重同步，绝不撕裂 | `web/game-ui.js`、`web/render-worker.js` |
| 跨源隔离 | Node / PHP 常驻服务器为所有响应加 `Cross-Origin-Opener-Policy: same-origin` 与 `Cross-Origin-Embedder-Policy: require-corp`，启用 `crossOriginIsolated` 与 `SharedArrayBuffer` | `server/server.js`、`server/server.php` |
| 逐级回退 | WebGPU → WebGL（GLSL 片元后处理）→ Canvas2D（C++ 自己画暗角/扫描线）；Worker/SAB 不可用时（例如纯静态托管没有 COOP/COEP）自动退回主线程渲染，画面与操作完全一致 | `web/renderer.js` |
| 状态可见 | 顶栏新增渲染徽标：`WEBGPU · WORKER` / `WEBGL · WORKER` / `2D · WORKER` / `… · MAIN`；`window.__UT_RENDER` 可查 backend/worker/shaderPost；`?worker=0`、`?webgpu=0` 可强制回退做诊断 | `web/index.html`、`web/game-ui.js` |

沙箱实测（AMD EPYC 9K65 + Chrome 156 + Xvfb 下的 **SwiftShader 软件 WebGPU**，非真实 GPU）：

| 路径 | 后端 / 线程 | 实测帧率 |
| --- | --- | --- |
| 默认（WebGPU + Worker + SAB） | `WEBGPU · WORKER`（compute post） | **155–160 FPS**（标题 / 雪镇 / 战斗冒烟） |
| `?worker=0` 主线程 WebGPU | `WEBGPU · MAIN` | 111–116 FPS |
| `?webgpu=0` Worker WebGL | `WEBGL · WORKER` | 165 FPS |
| 无 WebGPU 的无头环境 | `2D · WORKER`（C++ post） | 165 FPS |
| 纯静态托管（无 COOP/COEP） | `2D · MAIN` | 165 FPS |

> 说明：本作是 640×480 的像素风回合制游戏，没有上万实体/流体模拟，因此没有引入 `@weed.js/engine`、`three-avbd` 之类的通用引擎；Compute Shader 承担全屏后处理（每帧 307,200 像素），核心模拟与光栅化仍在 C++26 Wasm 中完成。WebGPU 路径下由软件适配器测得 155–160 FPS，真实 GPU 会进一步降低呈现开销。

### 本次更新（PHP 常驻资源端）

- 新增 `server/server.php`：PHP 8.1+ 的常驻资源服务器（PHP 内置服务器 router），与 `server/server.js` 功能对等——`/api/manifest`、`/api/health`、`POST /api/reprocess`、内容哈希 `?v=` 缓存策略、`ETag/304` 条件请求、gzip（有 Brotli 时自动升级）压缩磁盘缓存、`index.html` 版本化注入。
- PHP 同样是**资源预处理端**：轮询 `src/`、`tools/` 变化，后台拉起 `php server/server.php --worker`，自动挑选 C++26 编译器重新编译 `tools/bake.cpp` 并运行 `tools/bake_font.py`，原子替换 `web/assets.bin`、`web/cjk.bin`。
- `package.json` 新增 `npm run start:php` 与 `npm run lint:php`；`build.sh` 在检测到 `php` 时自动执行 `php -l`；GitHub Actions 工作流新增独立的 `php` 检查 job（lint + 冒烟测试）；页面顶栏技术标识更新为 `C++26 → WebAssembly · PHP`。
- 实测：`php -S` 下浏览器加载、`/api/manifest` 资源命中、gzip 压缩（`game.wasm` 380KB → 127KB、`cjk.bin` 2.7MB → 594KB）、`POST /api/reprocess` 后台重烘焙（4.8 秒，产物与仓库逐字节一致）全部通过。

### 本次更新（字体全变问号修复 + C++26）

1. **修复“全部字体变成问号”**：问号不是图集坏了，而是**旧缓存与新内核错配**——之前 `game-ui.js / game.js / game.wasm` 用不带版本号的固定 URL 且返回 `immutable` 长缓存，更新后浏览器仍运行旧 JS/WASM，却按新 manifest 拉到了新版 UTF-8 图集（旧内核只认 UTCJK1，新图集是 UTCJK2），校验失败后所有汉字退化成 `?`。现在：
   - 服务器在 `index.html` 里给 `style.css / audio.js / game-ui.js / game.js` 全部打上**内容哈希 `?v=`**，`game.wasm` 通过 `locateFile` 同样带 `?v=`；只有携带当前哈希的 URL 才返回 `immutable`，裸 URL 或过期 `?v=` 一律 `no-cache`，从根上杜绝版本错配；
   - 引擎的 `game_cjk_load / game_assets_load` 改为返回校验结果，前端发现加载失败（文件缺失、截断、旧格式）会**自动绕过缓存重拉一次**，再不行回退到相对路径 `cjk.bin?r=…`，并在控制台给出明确警告，不再静默变成问号。
2. **C++ 标准升级到 C++26**：WASM 内核改用 `em++ -std=c++26`（Clang 19 的 C++26 模式，`__cplusplus = 202400L`），原生预渲染器 `tools/bake.cpp` 在本机用 `clang++-18 -std=c++26` 编译；`build.sh` 与常驻服务器都会自动探测支持 C++26 的编译器，没有时回退 C++23。标题栏、标题画面版本号与制作人员页同步显示 `C++26`。


#### 上一轮更新（中文显示修复 + 自由走动 + 真刀）

1. **修复中文“显示不全 / 被切字”**，两个根因都已处理：
   - **字形被裁**：旧版把每个汉字画进 `字号×字号` 的格子，粗体笔画的边缘和抗锯齿像素正好贴着边界被切掉（如“同人作品 / 非商业用途”底部缺一截）。现在每个字形放进带内边距的格子（16/20/24/32px 对应 24/28/32/44 格，引擎按文件头记录的格宽扣除 4–6px 偏移），所有 645 个字全部完整。
   - **换行后文字被截断**：旧版 `makeText()` 在每个汉字之间插入了空格，导致排版后的字符数大于原文；打字机（旁白、对话、教学气泡）按原文码点数截断，尾部整行显示不出来。现在只在原文有空格处保留空格，中文按字紧凑排布，打字机计数与排版结果一致，多行文本完整显示。
2. **地图自由走动**：遗迹 / 雪镇 / 最后走廊三张地图都能八方向走动，带纵深缩放、前后遮挡排序、雪地脚印轨迹与靠近调查物提示。
3. **隐藏的真刀**：雪镇雪原左后方的雪堆里半埋着真刀（只露出刀柄与红色寒光），按 `Z` 拔出后攻击力暴涨，每次 FIGHT 都变成大范围**劈砍**，并可斩杀原本无法命中的 Sans。

## 二、收录内容（流程）

```
TITLE ─▶ INTRO（6 页旁白）─▶ FLOWEY（对话 + 弹幕教学 + Toriel 救援）
      ─▶ RUINS（遗迹行走）─▶ TORIEL 决战 ─┬─ 饶恕 ─▶ SNOWDIN（雪镇）
                                           └─ 击杀 ─▶ KILL_END（杀戮线结局）
SNOWDIN（Papyrus 登场）─▶ PAPYRUS 决战 ─▶ HALL（最后走廊 / Sans）
      ─▶ SANS 决战 ─▶ HALL（结局对话）─▶ ENDING（日出 + 滚动制作人员）─▶ 回到标题
```

- **标题画面**：渐变像素 LOGO、月夜群山、跳动的心形、`START GAME / OPTIONS / CREDITS`。
  - OPTIONS 可开关音乐、音效、扫描线，**切换语言（简体中文 / English，即时生效并记住选择）**，选择**帧率上限（165 FPS / 同步垂直刷新）**与显示 FPS 徽标。
  - CREDITS 为完整的致敬声明与素材版权说明页。
- **开场旁白**：6 页打字机文本（人类与怪物、结界、伊波特山 201X…）。
- **Flowey 与“友谊颗粒”教学**：还原经典教学段——三波追踪颗粒（可以走位躲开，也可以被打中触发 “Haha! You IDIOT!”）、18 颗环形收束、Toriel 火球救援，随后进入 Toriel 的对话。
- **地图自由走动（遗迹 / 雪镇 / 最后走廊）**：不再是一条直线。Frisk 可以在每张地图的地面区域内**上下左右自由移动**，脚下纵深决定角色缩放，可以走到 NPC 身后（按脚底 Y 排序遮挡），雪地会留下沿真实路径分布的脚印。走到出口 / NPC 面前才会触发剧情与战斗。
- **隐藏武器 · 真刀（The Real Knife）**：雪镇（SNOWDIN）雪原的左后方、路牌左侧的雪堆里**半埋着一把刀**——只露出刀柄和一点红色寒光。自由走动靠近后会出现 `Z：调查` 提示，按 Z 拔出：
  - 获得后全局永久生效（存 `localStorage`），战斗界面右上角显示「真刀 / ATK 999」；
  - **FIGHT 伤害暴涨**：180 起步、最高 500，暴击再 ×1.5（最高 750），Toriel / Papyrus / Sans 都撑不住几下；
  - **攻击附带劈砍**：会心时更远更亮——交叉月牙刀光、冲击环、刻在敌人身上的交叉刀痕、飞溅火花、大刀拖尾与顿帧震动，伤害数字显示「劈砍 / 会心劈砍」；
  - **破除 Sans 的闪避**：普通攻击永远 MISS 的 Sans，面对真刀无法躲避（首次命中会吐槽 “heh. a real knife. guess dodging won't help.”）；Sans / Toriel 被击杀各有独立的杀戮线结局文本。
- **三场完整 Boss 战**（回合制 4 按钮 `FIGHT / ACT / ITEM / MERCY`、行动框形变、红/蓝双形态 SOUL、KR 中毒、碎心 GAME OVER 与重试）：

| 对手 | 特色攻击 | 战斗机制 | 饶恕条件 |
| --- | --- | --- | --- |
| **TORIEL** | 四套火焰弹幕：垂直火雨、留缺口的三列火墙、扇形追踪火球、带缺口的地毯式火柱 | 战斗主题曲、施法姿态 | 撑过 4 回合，或 ACT·Talk/Hum 两次并撑过 2 回合；也可 FIGHT 击杀进入杀戮线 |
| **PAPYRUS** | 蓝色骨头（不动就不受伤）、缺口骨门、**蓝色 SOUL** 重力模式下的跳跃骨头大战 | 血量被削到 1 时会惊慌（“MY BATTLE BODY?!”）；ACT 可用 Flirt / Joke | 撑过 4 回合、Flirt 后 3 回合，或把他削到 1 血 |
| **SANS** | 加斯特冲击波（蓄力环 → 蓝白激光，带追踪预判）、白/蓝骨门、骨头雨、**蓝色 SOUL** 三向重力 + 平台跳跃、**巨型冲击波**连段、KR 中毒 | 每次 FIGHT 都被他闪避（MISS），6 回合后他主动认输；**装备真刀后可劈砍命中**（999 HP，约 2–4 刀） | 撑过 6 回合后 MERCY·Spare |

- **GAME OVER**：碎心动画 + 针对当前对手的鼓励语 + “STAY DETERMINED” 重试（保留对手血量）。
- **结局**：`ENDING` 日落场景（Toriel、Frisk、Papyrus、Sans 并肩看日出）→ 滚动制作人员 → `THANK YOU` → 回到标题。

---

## 三、技术实现

| 模块 | 文件 | 说明 |
| --- | --- | --- |
| 引擎 | `src/engine.h/.cpp` | 640×480 ARGB 软件帧缓冲、抗锯齿 SDF 图元（圆/椭圆/圆角矩形/多边形子采样/胶囊/椭圆环弧/心形曲线/发光/渐变）、裁剪栈、整屏偏移震动、暗角与扫描线后处理、位图字体排版（自动换行、打字机绘制） |
| 资源预渲染 | `tools/bake.cpp` → `web/assets.bin` | 服务器端烘焙 8 张静态背景层（RGB565+有序抖动），运行时只贴图 |
| 像素美术 | `src/art.h/.cpp` | 约 1500 行**纯程序化矢量像素绘制**：Flowey、Toriel、Papyrus、Sans、Frisk 的程序化角色（表情/姿态/呼吸浮动）、心形与旋转心、骨头、火焰、加斯特冲击波、六套场景背景与粒子（飘雪、花瓣、尘埃、光柱） |
| 字体 | `tools/genfont.py` → `src/font_data.h` | 用 Pillow 将开源字体（Press Start 2P、VT323）光栅化为行位掩码位图 |
| 中文图集 | `tools/bake_font.py` → `web/cjk.bin` | 扫描源码中出现的全部汉字，在构建机上用 Noto Sans CJK SC 光栅化成 16/20/24/32px 四级灰度位图图集（约 645 字）；**每个字形带 4–6px 内边距的独立格子**（格 24/28/32/44，文件头同时记录字号与格宽），浏览器零字体加载 |
| 国际化 | `src/i18n.h/.cpp` | 英文原句 → 简体中文整句词典 + `T()` 查表；文本层统一完成翻译、UTF-8 解码与中英混排；动态句（物品、暴击、数值）单独处理 |
| 音频接口 | `src/audio.h` | `Au::sfx / music / blip` 通过 `EM_ASM` 调用前端合成器 |
| 对话系统 | `src/dialogue.h/.cpp` | 打字机、角色音色 blip、头像框、名牌、回调 |
| 战斗系统 | `src/battle.h/.cpp` | 五阶段行动框动画、子弹系统（颗粒/火球/骨头/冲击波/平台）、SOUL 物理（含蓝心多方向重力与平台碰撞）、事件时间轴脚本、伤害与 KR、闪避无敌帧、胜负与重试；**真刀劈砍**：超高伤害、交叉刀光 / 冲击环 / 刀痕 / 火花 / 拖尾、真刀 HUD、Sans 与 Toriel 的击杀演出 |
| 场景总控 | `src/game.h/.cpp` | 场景状态机、转场淡入淡出、标题/选项/制作人员、旁白、Flowey 教学、**可自由走动的三张地图（2D 移动 / 纵深缩放 / 脚印 / 调查与隐藏真刀）**、结局滚动 |
| 资源常驻服务 | `server/server.js`、`server/server.php`、`package.json` | 双实现单端口常驻：Node（`fs.watch` + 内存压缩缓存）与 PHP（内置服务器 router + 轮询 + 磁盘压缩缓存），都提供后台自动重烘焙、Brotli/gzip、ETag/304、manifest、健康检查 |
| 渲染呈现 | `web/renderer.js`、`web/render-worker.js`、`web/game-ui.js` | **WebGPU**：脏行 `writeTexture` + **Compute Shader** 后处理（暗角/扫描线）+ 全屏三角形 nearest 呈现；**OffscreenCanvas Render Worker** + **SharedArrayBuffer 双缓冲** + `Atomics` 控制块零拷贝传帧；回退 WebGL / 2D；`src/main.cpp` 帧差分得到脏行区间 |
| 入口 | `src/main.cpp` | `game_init / game_frame / game_key / game_fb / game_assets_load / game_cjk_load / game_dirty_*` 导出 |

### 前端

| 文件 | 作用 |
| --- | --- |
| `web/index.html` | 页面结构：标题栏、画框、Canvas、Loading、图例与触屏按键 |
| `web/style.css` | 暗紫星夜主题、画框光晕、加载动画、响应式布局（≤640px 自动切换触屏布局） |
| `web/game-ui.js` | Keyboard → 引擎键码映射、自适应缩放、渲染器编排（优先 Render Worker + SAB 双缓冲，失败回退主线程）、165 FPS 自适应调度（可切回 VSYNC）、FPS / 渲染徽标、manifest 资源加载、资源失败重试 |
| `web/renderer.js` | 三种呈现后端：**WebGPU**（compute-shader 后处理 + render pipeline）、WebGL（GLSL 后处理）、Canvas2D；主线程与 Worker 共用 |
| `web/render-worker.js` | 专用渲染 Worker：持有 OffscreenCanvas 与 GPU 设备，读取 SAB 控制块/像素槽，调用对应后端呈现并回传槽号 ack |
| `web/audio.js` | Web Audio 芯片音乐合成器：3 声道音符序列 + 鼓组（kick/snare/hat）、11 首原创致敬曲目、27 种音效、6 种对话音色；`setInterval` 前瞻 0.28s 调度 |

### 性能：资源预处理全部放在服务器 / 构建机

- `tools/bake.cpp`（C++26 原生程序）复用同一套 `engine.cpp / art.cpp` 光栅化器，把 8 张静态背景层（标题、草地、遗迹、雪镇、走廊、三套战斗背景）逐像素渲染后经 4×4 有序抖动量化成 RGB565 写入 `web/assets.bin`（4.9 MB）；像素字节序用 C++26 的 `std::endian` / `std::byteswap` 归一化。
- 战斗背景的**常驻色调层与底部渐变**、标题画面的**花丛暖光**都已并入静态层烘焙——此前它们每帧要做两次全屏填充 + 30 次大半径辉光。
- `tools/bake_font.py` 扫描源码中的全部汉字，用 Noto Sans CJK SC 光栅化成 16/20/24/32px 四级灰度位图图集 `web/cjk.bin`（645 字，2.7 MB，Brotli 后约 563 KB），浏览器零字体加载。
- 运行时只 `blitBaked()` 整屏 `memcpy` 贴图（约 1.2 MB），动态层仅保留星空闪烁、流星、花瓣、飘雪、尘埃等少量元素。
- 常驻服务器启动后还会把 `assets.bin` / `cjk.bin` / `game.wasm` 等预压缩：Node 版用 Brotli 常驻内存，PHP 版优先 Brotli、否则 gzip 并缓存到 `server/cache/php/compressed/`（资源体积降到约 1/40）。

### 性能：面向手机的渲染热路径重写

| 优化 | 说明 |
| --- | --- |
| `fillRoundRect` 行扫描 | 直边行按解析区间整段填充，只有两端各 2r 个像素做 SDF 抗锯齿；不再对整块矩形逐像素开方 |
| `fillEllipse` 行扫描 | 内部完全覆盖区按 `k ≤ 1 − 0.5/mn` 解析求跨度，仅边缘 2px 带做 SDF；大椭圆提速数倍 |
| `fillRect / fillRectGrad` | 裁剪与跨度一次算好，按行指针内联整型混合，去掉逐像素边界/裁剪判断 |
| `drawLine`（胶囊线） | 每行解析出线段在该行的 x 范围 + 端点圆帽，内部像素跳过 `sqrt`，只对边缘 1px 带算覆盖率 |
| `glowCircle` | 预计算列方向 `dx²`，查表 + 直接行指针混合，去掉每像素边界判断 |
| 文字字形 | 位图字形按亮像素**连续段**整段写入；CJK 字形表裁剪后直接写帧缓冲，不再逐像素调用 `fillRect` |
| `fillPoly` | 扫描线求交 + 2 行子采样 + 解析水平覆盖率（标题场景占比从 43% 降到 <1%） |
| 编译 | **C++26**（`-std=c++26`）、`-O3 -flto -msimd128`：整数混合循环自动向量化，`memcpy`/帧差分走 WASM SIMD |
| 脏行上传 | C++ 每帧与上一帧逐行 `memcmp`，把变化的行区间传给前端；WebGL 只上传变化行（战斗中平均 254/480 行，标题界面更少），无变化帧零上传；视图与输入数组全部复用，无每帧堆分配 |
| 调度 | 自适应唤醒余量：根据实测定时器抖动动态调整 `setTimeout` 睡眠点，剩余时间用 `MessageChannel` 新任务唤醒，减少软件/低端设备上的唤醒延迟 |

实测单帧 WASM 耗时（含逻辑 + 全部软件光栅化 + 帧差分 + 上传前的呈现计算，640×480 逐像素）：

| 场景 | 标题 | Toriel 战 | Sans 战 |
| --- | --- | --- | --- |
| 本轮优化前（桌面 1×） | 0.60 ms | 1.80 ms | 1.60 ms |
| 本轮优化后（桌面 1×） | **0.6–0.7 ms** | **0.8–0.9 ms** | **0.6–0.7 ms** |
| 4× CPU 节流（模拟中端手机） | 1.5–1.7 ms | 1.9–2.0 ms | 1.6–1.7 ms |
| 8× CPU 节流（模拟低端手机） | 3.7–3.9 ms | 4.4–5.1 ms | 3.9–4.2 ms |

### 165 FPS 高刷新

- 默认「165 FPS」模式不依赖显示器垂直同步：以 `performance.now()` 绝对截止时间 + 自适应 `setTimeout` / `MessageChannel` 混合唤醒，输出 165 次/秒的 `update + render + present`；OPTIONS 可切回「垂直同步」。
- 165 FPS 的单帧预算为 6.06 ms。本机无头 Chromium + 软件 WebGL（SwiftShader）实测：

| 场景 | 1×（真机 GPU 路径） | 4× CPU 节流 | 8× CPU 节流 |
| --- | --- | --- | --- |
| 标题画面 | 165 FPS | 159–161 FPS | 113–124 FPS |
| Toriel 战 | 165 FPS | 152–155 FPS | 99–108 FPS |
| Sans 战 | 165 FPS | 156–159 FPS | 114–115 FPS |

- 说明：沙箱用 SwiftShader 软件模拟 GPU，并额外叠加 CPU 节流，调度噪声会被成倍放大；真正的手机 GPU 上呈现耗时更低。在 4× 节流下 WASM 只占约 2 ms，剩余时间全部留给浏览器调度。若设备性能不足以跑满，顶栏会实时显示实测帧率，OPTIONS 可切到「垂直同步」或关闭扫描线来省电。

---

## 四、重新编译

依赖 [Emscripten SDK](https://emscripten.org/)（本项目使用 3.1.61，基于 Clang 19，`em++ -std=c++26`）与支持 C++26 的原生编译器（`clang++ ≥ 18` 或 `g++ ≥ 14`；`build.sh` 与常驻服务器会自动探测，老工具链才回退 `-std=c++23`）。

```bash
./build.sh
```

脚本依次执行：

1. **服务器端资源预处理**（C++26）：编译并运行 `tools/bake.cpp` → `web/assets.bin`；运行 `tools/bake_font.py` → `web/cjk.bin`；
2. **编译游戏核心**为 WebAssembly（C++26，`-O3 -flto -msimd128`）：

```bash
clang++ -std=c++26 -O2 -Isrc tools/bake.cpp src/engine.cpp src/art.cpp src/i18n.cpp -o build/bake
./build/bake web/assets.bin
python3 tools/bake_font.py web/cjk.bin src
em++ -std=c++26 -O3 -flto -msimd128 \
  src/main.cpp src/engine.cpp src/art.cpp src/dialogue.cpp src/battle.cpp src/game.cpp src/i18n.cpp \
  -s WASM=1 -s INITIAL_MEMORY=33554432 -s ALLOW_MEMORY_GROWTH=1 -s STACK_SIZE=1048576 \
  -s EXPORTED_FUNCTIONS='["_game_init","_game_frame","_game_key","_game_fb","_game_dbg","_game_dbg_jump","_game_dbg_set","_game_assets_load","_game_cjk_load","_game_cjk_ready","_game_has_knife","_game_video_flags","_game_set_post","_game_set_lang","_game_get_lang","_game_dirty_runs","_game_dirty_count","_game_dirty_reset","_malloc","_free"]' \
  -s EXPORTED_RUNTIME_METHODS='["HEAPU8","HEAPU32"]' -s ENVIRONMENT=web -s FILESYSTEM=0 \
  -o web/game.js
```

> 需要兼容较老的浏览器时可去掉 `-msimd128`（所有现代手机浏览器自 2021 起均支持 WASM SIMD）。
> 导出的 `_game_dbg*` 仅用于开发期自动化测试（读取场景状态、直接跳场景、设置血量），游戏 UI 中没有入口；`_game_dirty_*` 供呈现层做脏行上传。

> 导出的 `_game_dbg*` 仅用于开发期自动化测试（读取场景状态、直接跳场景、设置血量），游戏 UI 中没有任何入口，不影响正常游玩。

重新生成字体位图（可选，需要 `pillow`）：

```bash
python3 tools/genfont.py
```

---

## 五、目录结构

```
undertale-cpp/
├── build.sh               # 一键编译（资源预处理 + 中文图集 + WASM）
├── package.json           # npm start → node server/server.js；npm run start:php → PHP 内置服务器
├── fonts/                 # 开源字体（OFL）
├── server/
│   ├── server.js          # 常驻资源服务器（Node，零依赖）：自动重烘焙、监听、压缩缓存、manifest、静态托管
│   └── server.php         # 常驻资源服务器（PHP 8.1+，router + 后台 worker）：与 Node 版等价
├── .github/workflows/       # preprocess.yml：GitHub Actions 预处理端（刷 EPYC 9V45 后烘焙资源并回写）
├── tools/
│   ├── genfont.py         # TTF → 英文位图字体数据
│   ├── bake.cpp           # 静态背景层预渲染（C++26）
│   └── bake_font.py       # 中文字形图集烘焙
├── src/                   # C++26 游戏核心
│   ├── main.cpp  engine.*  art.*  audio.h  dialogue.*  battle.*  game.*  i18n.*
│   └── font_data.h
└── web/                   # 可直接部署的静态站点
    ├── index.html  style.css  audio.js
    ├── game-ui.js            # 渲染编排 / SAB 双缓冲 / 调度 / 输入 / 资源加载
    ├── renderer.js           # WebGPU compute + WebGL + 2D 后端
    ├── render-worker.js      # OffscreenCanvas 渲染 Worker
    ├── game.js  game.wasm    # Emscripten 产物
    ├── assets.bin  cjk.bin   # 预渲染背景 + 中文位图字集
    └── fonts/                # 页面标题字体
```

---

## 六、说明与声明

- **原创性**：所有代码、像素美术、编曲、音效均为本项目原创实现；没有使用或反编译原版 UNDERTALE 的任何图片、音频、字体或代码。
- **致敬**：战斗旋律、场景编排与角色台词是对原作的同人再创作（例如 Toriel 的“My child…”、Papyrus 的“NYEH HEH HEH!”、Sans 的“it's a beautiful day outside…”），仅用于非商业的粉丝表达。
- **字体**：Press Start 2P（CodeMan38）与 VT323（Peter Hull），以及用于烘焙中文字集的 Noto Sans CJK SC（Google / Adobe），均为 SIL Open Font License 1.1。
- **翻译**：简体中文翻译为本项目自行翻译（非官方文本），专有名词沿用通用译名（托丽尔、帕派瑞斯、杉斯、遗迹、雪镇、决心……）；在 OPTIONS → 语言 可随时切回 English。
- **可访问性**：支持键盘与触屏；支持窗口自适应；音乐/音效/扫描线可分别关闭。

*Stay determined.*
