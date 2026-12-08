# 全链路响应提速与 `Caps+C` / `Caps+V` 去卡顿专项实施计划

- **基线版本**：`codex/wave3-validation-600`（`b1727c8`，`0.4.600` / UXP `0.3.201`；已包含 Wave 1/2、`plugin_data_watcher.py`、`GlyphOutlineHost.exe`、`ManagerPanel.h`、模块化 `native/tools/*` 与 `uxp/offline-probe/src/*`、`GrFl`/`GRADIENTMAP` 等）
- **更新日期**：2026-12-08（已剔除 `0.4.600` 中已落地的项，精确聚焦剩余增量与用户最新键位/DPI/自动装图决定）
- **问题背景**：Phase 1–3 解决了表格 `app.refresh()` 1.15s、HKCR 全扫和 WARP 静止 CPU 等单点大头，但**高频日常交互底座**（普通 Caps 唤出、`Caps+C` / `Caps+V` 复制粘贴、各类单步命令）仍普遍存在 **150–700 ms** 体感卡顿。
- **核心目标**：在不破坏一次撤销、`PendingUxp` 未知保护、目标校验与旧配置兼容的前提下，结合 2026-12-07 用户最新产品决定，一次性解决四大高频痛点：
  1. **键位彻底解耦与零弹窗剪贴板**：默认改用 **`Tab`** 唤出主菜单，解放 `CapsLock` 为纯组合前缀；`Caps+D`（D = 底色/填充）直接复制形状填充、`Caps+C` 直接复制图层样式、`Caps+D+C` 一起复制填充+样式、`Caps+V` 零弹窗持续粘贴最近复制项、`Caps+X` 保持为剪切移动图层（`Caps+D/C` 压至 `< 20–50 ms`，`Caps+V` 压至 `< 30–80 ms`；接环回 WebSocket 后再降半）。
  2. **全链路轮询与 `fsync` 瘦身**：用 Win32 目录变更通知替代 `15.6/46.9 ms` 盲睡，异步化 `TaskStore` UI 历史，后置 UXP 清理，并规划本机环回 WebSocket 主通道。
  3. **跨 DPI 文本预览精确对齐**：修复 `MenuToolsPanel.h` 坐标系混用与 `transform`/分辨率换算，确保 72/150/300 ppi 与 Windows 100%–200% DPI 下预览比例、宽度与 PS 画布严丝合缝。
  4. **跨 PS 版本画布背景稳定加载与全自动安装**：PS 24.2+ 优先免装直走 `ps.imaging.getPixels`，PS 23.3–24.1 将 Generator 接入全自动安装/健康自检与兜底轮询。

---

## 0. 根因实证总表（基于 `0.4.557` 源码逐毫秒剖析）

| # | 卡顿根因 | 精确代码位置 | 单次额外耗时 | 影响范围 |
| --- | --- | --- | ---: | --- |
| **R1** | **Windows 15.625 ms 定时器量化**（全仓无 `timeBeginPeriod(1)` 与目录变更事件）：`sleep(0.008)` 实际睡 `15.6 ms`；`_monitor_layer_context` 的 `wait(0.04)` 实际睡 `46.9 ms`（Caps 开菜单 `basic`+`completed` 连睡两次！） | `backend/uxp_bridge.py:378`, `backend/desktop.py:1102,1122` | **+16 ~ +94 ms** | 所有 UXP 调用与每次 Caps 开菜单 |
| **R2** | **`CapsLock` 按下 0.2 ms 立刻触发 `HoldBegin` 抢跑 `refreshMenuContext` (`executeAsModal`)**：人类按 `CapsLock` 后 40–100 ms 才按 `C`/`V`，此时 UXP 已被 `observeShape()` 的 `executeAsModal` 占死 `running=true`，且 `HoldPin` 再加一次同步 `SendMessageTimeout` | `native/HotkeyHost.cpp:159,363-391`, `backend/desktop.py:1454-1468,1765`, `uxp/offline-probe/main.js:297,479` | **+15 ~ +150+ ms** + 画面闪烁 | 几乎每次实体 `Caps+C` / `Caps+V` |
| **R3** | **`Caps+C` / `Caps+V` 强制 2 次完整 UXP 文件往返**：`Caps+V` 已知唯一 `lastPasteCommand` 仍先跑一次 `inspect(clipboard_options)`；单选项 `Caps+C` 也要跑完 `inspect` 再跑第二轮 `set_label` 且把刚读过的填充/描边/样式全部重读一遍 | `backend/main.py:378-440`, `uxp/offline-probe/labels.js:17-91` | **+40 ~ +120 ms** | 每次 `Caps+C` / `Caps+V` |
| **R4** | **只读 `Caps+C` 走完整写事务管线 + `readOrder()` 顶层数 Bug**：`shape.copy*` 不改 PS 文档却走 `modifying=True`（3 次同步 `os.fsync()` + 4 次 UXP 写盘 + `executeAsModal` + `updateLayerContext`）；`copyStyle`/`pasteStyle` 在 `labels.js:2185` 只判断 `doc.layers.length >= 64`，含分组 PSD（如 12 组 200 层）跌回慢速 DOM 全树递归遍历**两遍** | `backend/photoshop_bridge.py:296-297`, `backend/uxp_bridge.py:285,465`, `uxp/offline-probe/labels.js:1079-1194,2185-2255` | **+50 ~ +500 ms** | `Caps+C`、`Caps+V` 及分组 PSD 所有排序/样式操作 |
| **R5** | **`shape.paste*` 单层粘贴过度快照**：改一个纯色填充却跑 2 次全文档 `creationTree(doc)` + 2 次完整 `pathContents` 贝塞尔矢量读取 + 4 次递归排序 `JSON.stringify` (`stable()`) | `uxp/offline-probe/labels.js:1079-1256` | **+40 ~ +150 ms** | 形状 `Caps+V` |
| **R6** | **关键路径 3 次 `os.fsync()` + 4 次串行 UXP 写盘 + 64 次后同步删 24 个旧文件**：`tasks.json`（UI 历史，非崩溃恢复日志）在写前和写后各同步 `fsync` 一次（阻断 toast 返回）；UXP 在写 `probe-response.json` 之前先同步跑 `updateLayerContext()`，每满 64 步还同步删 24+ 个旧文件 | `backend/tasks.py:71-82`, `backend/uxp_bridge.py:465`, `uxp/offline-probe/main.js:334-365,721` | **+20 ~ +120 ms** | 所有修改命令与长会话 |
| **R7** | **纯文件轮询 IPC 固有下限 + `ClipboardChoicePanel` 首帧锁定**：`16 ms` UXP `setInterval` + 文件锁 + 多次 `glob`/`read_heartbeat`；选择圆环首帧 `if (drawn && hovered >= 0)` 强行多等 1 帧（+16.7 ms） | `backend/uxp_bridge.py:140,148,503`, `uxp/offline-probe/main.js:769`, `native/ClipboardChoicePanel.h:158` | **+30 ~ +65 ms** | 全软件所有操作 |

---

## 1. 实施批次（`SPD-1` → `SPD-5`，由快到深逐批闭环）

### SPD-1：键位解耦（`Tab` 唤菜单 + `Caps+D / C / D+C / V` 零弹窗直出剪贴板）与架构瘦身

#### S1-1 零弹窗直出剪贴板快捷键（`Caps+D` / `Caps+C` / `Caps+D+C` / `Caps+V`）
- **用户 2026-12-08 最终确认键位约定**：
  - **`Caps+D`**（D = 底色/填充）→ 直接复制**形状填充**（`shape.copyFill`）；之后按 `Caps+V` 一直粘贴形状填充；
  - **`Caps+C`** → 直接复制**图层样式**（`copyStyle`）；之后按 `Caps+V` 一直粘贴图层样式；
  - **`Caps+D+C`**（按住 `CapsLock` 期间同时或依次按下 `D` 与 `C`，支持 `D→C` 与 `C→D`）→ 直接一起复制**形状填充 + 图层样式**（`shape.copyFillStyle`）；之后按 `Caps+V` 一直同时粘贴形状填充与图层样式；
  - **`Caps+V`** → 直接按最近一次有效复制模式**零弹窗持续粘贴**（粘贴后不清空剪贴板，可连续贴到任意多个目标图层，不再先跑 `inspect(clipboard_options)`，也不弹出 `ClipboardChoicePanel`）。
  - **剪切移动图层键位保留**：`CapsLock+X` 继续保留给「剪切标记图层移动（`cutMove`）」不变；描边复制/粘贴等其他既有入口在菜单或快捷键设置中保留，不误删。
- **涉及文件**：[native/HotkeyHost.cpp](../native/HotkeyHost.cpp)、[backend/settings.py](../backend/settings.py)、[backend/main.py](../backend/main.py#L378-L445)、[backend/uxp_bridge.py](../backend/uxp_bridge.py)、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L17-L91)、[uxp/offline-probe/main.js](../uxp/offline-probe/main.js)
- **实施要点**：
  1. **零等待延迟实现 `Caps+D+C` 自动升级（无消歧卡顿）**：
     - 在 `HotkeyHost.cpp` 跟踪单次按住 `CapsLock` 会话内按过的 `D` 与 `C` 状态（松开 `CapsLock` 即清零）：
     - 首次按下 `D` → **0 ms 立即派发** `copyShapeFill`（`shape.copyFill`，纯只读无副作用）；
     - 首次按下 `C` → **0 ms 立即派发** `copyStyle`（纯只读无副作用）；
     - 若在同一轮按住 `CapsLock` 期间又按下另一个键（`D` 后按 `C`、或 `C` 后按 `D`、或近乎同时按下）→ 立即升级派发 `copyFillStyle`（`shape.copyFillStyle`），覆盖剪贴板最近模式为 `shape.pasteFillStyle` 并弹出统一提示「已复制形状填充与图层样式」。
  2. **彻底消除 Roundtrip #1（`inspect`）**：
     - `copyShapeFill` / `copyStyle` / `copyFillStyle` 全部直接单次往返执行，不再调用 `inspect(clipboard_options='copy')`；
     - 后台和 UXP 同步记录最近一次有效复制类型 `last_paste_command`（`shape.pasteFill` / `pasteStyle` / `shape.pasteFillStyle` / 其他已复制项），`Caps+V` 直接按该命令单次往返直贴（若目标不兼容如对普通像素层贴形状填充，在单次调用内快速返回明确中文提示）。
  3. **配置与旧版兼容**：[backend/settings.py](../backend/settings.py) 扩展快捷键项（`copyShapeFill: "capslock+d"`、`copyStyle: "capslock+c"`、`pasteStyle: "capslock+v"`、`cutMove: "capslock+x"`），旧配置文件加载时自动迁移且遇自定义冲突安全回退不报错。

#### S1-2 默认唤出主菜单改为 `Tab` + `CapsLock` 纯组合前缀解耦
- **涉及文件**：[backend/settings.py](../backend/settings.py#L15-L21)、[native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L159-L391)、[backend/desktop.py](../backend/desktop.py#L1454-L1468)
- **实施要点**：
  1. **默认键位解耦**：新默认 `shortcuts["toggle"] = "tab"`，使 `Tab` 专注 0 ms 瞬开主菜单，`CapsLock` 彻底解放为纯组合前缀（按 `CapsLock` 永不触发 `HoldBegin` 弹菜单或抢跑 `observeShape`，根除 `Caps+C/X/V/F/W/S/A/D` 与主菜单的冲突和闪烁）。
  2. **严格放行 `Tab` 的全部系统与输入场景（绝不误抢）**：
     - `Alt+Tab`（切 Windows 窗口）、`Ctrl+Tab` / `Ctrl+Shift+Tab`（切 PS 文档标签页）、`Shift+Tab`（PS 隐藏/显示右侧面板）100% 原样放行；
     - 任意文字编辑、图层重命名、数值输入框、表格/排版编辑器及对话框内的 `Tab` 100% 放行（走既有非输入保护与焦点校验）。
  3. **保留双向自由切换**：设置页支持用户一键将唤菜单键切回 `CapsLock`；当用户手动切回 `CapsLock` 时，将 `HoldBegin` 的重量级 `request_menu_context`（`observeShape`）自动延迟 **35–45 ms** 派发（不延迟菜单视觉弹出），兼容老习惯的同时防撞车。

#### S1-3 将纯只读复制脱离重型写事务管线 + 修复 `readOrder()` 分组 PSD 性能 Bug
- **涉及文件**：[backend/photoshop_bridge.py](../backend/photoshop_bridge.py)、[backend/uxp_bridge.py](../backend/uxp_bridge.py)、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L1079-L1194)、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L2176-L2268)
- **实施要点**：
  1. **只读复制轻量化**：`shape.copyFill`、`shape.copyStroke`、`shape.copyStrokeColor`、`shape.copyPaint` 完全不修改 Photoshop 文档，标记为只读操作——**跳过 `PendingUxp.begin()` (`uxp-pending.json` `fsync`)、跳过 `TaskStore` 同步 `fsync`、跳过 `result-<id>.json` accepted 写盘、跳过 `updateLayerContext()`，且无需进 `executeAsModal`**（保持当前会话、文档、目标和锁定校验）。
  2. **修复 `readOrder()` 顶层数 Bug（`labels.js:2185`）**：
     - `copyStyle` 不修改任何图层顺序，直接移除其前后两次全文档 `readOrder()` 遍历（仅核验 `document_id` 与目标选层身份）；
     - `pasteStyle` 同样只写 `layerEffects` 不改层序，改用 `numberOfLayers` + 目标 `layerID`/`itemIndex` 核验替代 2 次全树遍历；
     - 对真正改层序的操作（`moveUp/Down`、`moveDocumentTop/Bottom`、`layer.moveToTarget`），将 `doc.layers.length >= 64` 修正为通过轻量 `batchPlay get numberOfLayers` 判断总层数（含分组内层）`>= 32` 即走快速原生 `capsTree`，彻底消除分组大 PSD 跌回慢速 DOM 递归的问题。

#### S1-4 精简 `shape.paste*` 单层快照开销
- **涉及文件**：[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L1079-L1256)
- **实施要点**：
  1. 对于单层 `shape.pasteFill / Stroke / StrokeColor / Paint / FillStyle`：用靶向 `multiGet`（仅读取该层 `layerID / layerKind / itemIndex / layerLocking / adjustment / AGMStrokeStyleInfo / vectorMaskFeather / vectorMaskDensity / hasVectorMask` 与文档 `numberOfLayers`）替代全文档 2 次 `creationTree(doc)` + 2 次完整 `pathContents` 贝塞尔矢量全量导出 + 4 次递归排序 `JSON.stringify`！
  2. 仅在多图层粘贴或确实涉及矢量路径变更的路径上保留完整结构核验；写后依然精确核对目标填充/描边/蒙版参数与单次 `suspendHistory` 一次撤销及失败回滚。
  3. 若其他路径仍保留使用 `ClipboardChoicePanel.h`，顺手移除第 158 行首帧 `drawn` 硬锁（已有 `initialOption` + `moved` 守卫防误触发）。

#### S1-5 角落无遮挡快捷键小 Tip（`CapsLock` 速查 + 当前剪贴板状态）
- **交互设计**：
  - 在 Photoshop 画布不影响操作的角落（默认文档画布右下角，自动避开图层面板、底部渐变停靠栏与左上角图层隔离提示）增加一个极紧凑的**非激活、鼠标点击穿透**（`WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW`）快捷键速查小 Tip（复用既有黄色 `menuTipBackground` / `MenuTextRole::Shortcut` 或 `Secondary` 视觉契约）。
  - **触发时机**：
    - 按住 `CapsLock` 时轻量浮现（松开 `CapsLock` 立即淡出/隐藏），**零延迟、零 PS 查询、不抢焦点、不阻挡鼠标**；
    - 展示当前生效的组合键速查及当前剪贴板模式（实时反映用户自定义快捷键），例如：`D 复制填充 · C 复制样式 · D+C 一起复制 · V 粘贴[填充] · X 移动 · F 样式窗 · W/S 选层`（剪贴板为空时显示 `V 粘贴`）；
    - 同时在「设置 → 常用/快捷键」提供开关（默认开启，熟手可随时关闭），并在 `MenuHost` 静止/隐藏态下保持 0 CPU 占用。
- **涉及文件**：`native/HotkeyHost.cpp`（按住/松开 `CapsLock` 前缀状态通知）、`native/MenuHost.cpp`（新增轻量角落 Tip 窗口/渲染，仿 `IsolationHintPanel.h` 定位逻辑避让渐变栏与隔离提示）、`backend/settings.py`（可选开关 `shortcut_corner_tip: true`，旧配置默认兼容为 `true`）。

---

### SPD-2：消灭全链路轮询量化、冗余 `fsync()` 与 UXP 写盘尾延迟（全面提速所有工具）

#### S2-1 用 Win32 目录变更通知（`ReadDirectoryChangesW` / `FindFirstChangeNotificationW`）替代 `15.6 ms` / `46.9 ms` 盲睡
- **涉及文件**：[backend/uxp_bridge.py](../backend/uxp_bridge.py#L140-L155)、[backend/uxp_bridge.py](../backend/uxp_bridge.py#L365-L388)、[backend/uxp_bridge.py](../backend/uxp_bridge.py#L503-L524)、[backend/desktop.py](../backend/desktop.py#L1102-L1125)
- **实施要点**：
  1. 在 Python 侧封装轻量级 `PluginDataWatcher`（使用 Win32 `FindFirstChangeNotificationW(..., FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE)` + `WaitForMultipleObjects` 同时等待目录变更事件与取消/唤醒事件，超时兜底如 25 ms）：
     - `UxpTransport.call()` 等待 `probe-response.json` / `result-<id>.json` / `legacy-prepared` 从 **15.6 ms 量化轮询**降到 **`< 0.5 ms` 事件唤醒**！
     - `_monitor_layer_context` 等待 `menu-context-result.json`（`basic` + `completed`）从 **46.9 ms × 2** 降到 **`< 1 ms` 事件唤醒**（仅在打开 Caps 菜单、或处于 `layer_move` 活跃态时监听）！
  2. 缓存活跃 UXP 会话的 `PluginData` 目录路径（仅在会话失效/文件缺失时重新 `glob`），消除每次 `call()` 和 `request_menu_context()` 重复 `glob` + 双重 `read_heartbeat()` + 重复读 `uxp-config.json`。

#### S2-2 解耦 `TaskStore` 同步 `fsync()` 与 UXP 响应后置清理
- **涉及文件**：[backend/tasks.py](../backend/tasks.py#L71-L90)、[backend/photoshop_bridge.py](../backend/photoshop_bridge.py#L288-L300)、[backend/uxp_bridge.py](../backend/uxp_bridge.py#L457-L467)、[uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L334-L365)、[uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L719-L730)
- **实施要点**：
  1. **保留 `PendingUxp.begin()` 的 `os.fsync()`** 作为修改命令的权威防崩溃凭据；`TaskStore`（64 条 UI 历史）改为异步批量/防抖写盘（去 `deepcopy` 热点、常规推进不再在派发前与 toast 返回前阻塞等待 `os.fsync()`，仅在应用退出和故障核对时同步 flush）。单次修改操作立省 **10–50 ms**。
  2. **重排 UXP 响应顺序（`uxp/offline-probe/main.js:719-730`）**：
     - 命令执行校验完成后，**第一时间写出最终 `result-<id>.json` 与 `probe-response.json`** 让 Python 立即唤醒并弹出结果提示；
     - 将 `updateLayerContext()` 与超过 64 条时的历史临时文件批量删除（`main.js:343-365`，改为每次最多异步清理 4 个旧请求，避免一次性同步删 24+ 个文件卡住 `running=true` 80 ms）**全部挪到响应送出之后的 `setTimeout(..., 0)` 中执行**！
  3. 合并 `desktop._open()` 的 3 次同步 `SendMessageTimeout`（`0x8011`/`0x8017`/`WM_COPYDATA`）为单次原子开窗数据包，并按前台变化缓存 `home_visible` / `palette` 拓扑避免每次按 Caps 跑两次 `EnumChildWindows`。

---

### SPD-3：本机环回 WebSocket 主通道（可选加速引擎，从 ~35 ms 再压到 ~1 ms，保留文件回退与崩溃收据）

- **架构原理**：Adobe UXP `manifestVersion: 5`（最低 PS 23.3.0）原生支持仅限本机环回的 WebSocket：
  - 在 `uxp/offline-probe/manifest.json` 的 `requiredPermissions` 增加 `"network": {"domains": ["ws://127.0.0.1:15151"]}`（严格仅 loopback、无任何外网域名、复用现有随机 `token` 握手鉴权）；
  - 复用 Python 后端现有的 Tornado `127.0.0.1:15151` 服务增加 `/uxp-ws` 端点。
- **关键设计（确保 100% 保留原有安全与离线能力）**：
  1. **只读与实时推送走 WebSocket（`< 1 ms` 往返）**：`inspect`、`menu-context`、`layer-context` 推送、`input-tool-state` 推送、只读 `Caps+C`、实时预览坐标/状态全部零磁盘读写、零轮询；
  2. **修改命令走 WebSocket 派发 + 保留 `PendingUxp` / `result-<id>.json` 崩溃恢复**：派发与回执通过 WebSocket 毫秒级送达，仅在写前留存轻量崩溃恢复凭据，彻底消除 16 ms 定时器和文件竞争；
  3. **自动无缝回退**：若本机端口被拦截或旧版 UXP 未连接 WebSocket，自动无感回落到 `SPD-2` 的 `ReadDirectoryChangesW` 文件信箱通道，零破坏兼容。

---

### SPD-4：修复不同 DPI 下文本预览比例与宽度偏差（文档像素统一坐标）

- **实锤根因**（已在 `0.4.600` [native/tools/TypesetCanvas.h](../native/tools/TypesetCanvas.h) 复核确认仍存在）：
  1. `native/tools/TypesetCanvas.h` 渲染排版画布时，`layoutHeight = canvasSourceHeight`、`draftEm = canvasEm * layoutHeight`、`boxHeight = (draftFrame[3] - draftFrame[1]) * layoutHeight` 均在**PS 文档原始像素坐标系**，但 **`boxWidth = (draftFrame[2] - draftFrame[0]) * visibleSize.x`** 误用了**屏幕缩放与 Windows DPI 下的显示宽度**，导致传给 DirectWrite 的折行宽度错乱，且 `factor = {(textEnd.x - textAt.x)/localDraftWidth, (textEnd.y - textAt.y)/localDraftHeight}` 产生 `factor.x != factor.y` 非等比拉伸！
  2. [backend/text_tools.py](../backend/text_tools.py) 计算 `box_font_pixels` 未乘入 `textKey.transform`（`Ctrl+T` 自由变换倍率），且 `TypesetCanvas.h` 用首字字号反推 `pt → px` 在混排或继承字号下会产生漂移。
- **实施要点**：
  1. 将 `boxWidth` 修正为 `(textBox[2] - textBox[0]) * layoutWidth`（`layoutWidth = canvasSourceWidth > 0 ? canvasSourceWidth : thumbnailSize.x`），确保 DirectWrite 排版全程使用**文档原始像素**；
  2. 渲染到屏幕时统一乘以**单一等比视图缩放** `uniformScale = visibleSize.x / layoutWidth`（若智能对象存在非等比外部变换，明确使用对象置入矩阵），严禁 X/Y 各自除不同基准导致字形拉扁或挤瘦；
  3. 后端直接下发权威 `doc_px_per_pt = (resolution / 72.0) * transform_scale`（按 `textShape.bounds` 真实 `_unit` `pointsUnit`/`pixelsUnit` 换算到文档像素），消除 72 / 150 / 300 ppi 与 Windows 100% / 125% / 150% / 200% DPI 下的预览宽度和字号偏差。

---

### SPD-5：跨 Photoshop 版本画布背景稳定加载与全自动安装

- **实锤根因**：[tools/install_text_canvas.py](../tools/install_text_canvas.py) 未接入后台自动安装管线（多 PS 版本或换机漏装、路径/token 不匹配或未勾「启用生成器」）；[backend/text_canvas.py](../backend/text_canvas.py#L43) 强校验 `node.exe` 同目录；[generator/text-canvas/main.js](../generator/text-canvas/main.js#L143) 纯靠 `fs.watch` 丢事件直卡 13 秒超时；且 PS 24.2+ 未优先走免装的原生 `ps.imaging.getPixels`。
- **实施要点**：
  1. **PS 24.2+ / 25 / 26+（免装优先）**：检测到宿主具备 `ps.imaging.getPixels` 时，直接通过 UXP 原生接口获取排除目标文字层的画布背景像素，**零额外插件、不依赖 Generator 与“启用生成器”开关、无需管理员目录写入**。
  2. **PS 23.3 ~ 24.1（如 24.0.1，全自动安装与健康自检）**：
     - 新增 `backend/canvas_install.py`（复用 [backend/filter_install.py](../backend/filter_install.py) 架构与独立安装锁，**严禁占用 `operation_lock`**）：自动枚举本机所有已安装 Photoshop 目录，核对 `Plug-ins/Generator/151500px-menu-text-canvas` 文件哈希与 `connection.json`；
     - 在 Photoshop 正常关闭后自动静默安装/升级，目录拒绝写入时统一走 Windows UAC 授权流程，并在后台「概览 / 插件管理」透明显示安装与连接状态；
     - 给 [generator/text-canvas/main.js](../generator/text-canvas/main.js#L143) 增加 150 ms 目录兜底轮询彻底根治 13 秒丢事件超时，放宽对不同 PS 目录结构下 Generator Node 进程的合法性校验；检测到 PS 未开启「启用生成器」时，在排版窗清晰提示一步开启路径且保持正文随时可编辑。

---

## 2. 门禁测试与实机性能验收标准

```powershell
# 1. 原生与后端专项回归
.\tools\build-hotkey-host.ps1
.\tools\build-menu-host.ps1
.\native\HotkeyHost.exe --self-test
.\native\MenuHost.exe --self-test

python -m unittest tests.test_paint_clipboard tests.test_caps_input tests.test_uxp_bridge tests.test_uxp_recovery tests.test_task_history tests.test_layer_context tests.test_menu_reopen tests.test_menu_responsiveness

# 2. UXP Node 专项回归
node tools/test-caps-clipboard.cjs
node tools/test-paint-clipboard.cjs
node tools/test-menu-context-slow.cjs
node tools/test-uxp-file-probe.cjs
node tools/test-uxp-recovery.cjs
node tools/test-receipt-retention.cjs
```

### Photoshop 24.0.1 前后对照实测（先双核 `Below Normal`，再正常配置，每项热态 n ≥ 5 取中位与 P95）
1. **剪贴板与快捷键专项（小 PSD 5 层 + 分组大 PSD ≥12 组、≥150 层）**：
   - **`Caps+D` 直接复制形状填充** → 连续 2 次 `Caps+V` 粘贴到不同形状层（零弹窗、一次撤销）；
   - **`Caps+C` 直接复制图层样式** → 连续 2 次 `Caps+V` 粘贴到不同图层（验证分组大 PSD 不再走两遍 DOM 遍历）；
   - **`Caps+D+C`（分别测试同时按、`D→C`、`C→D`）直接一起复制形状填充+图层样式** → 连续 `Caps+V` 同时粘贴两项并一次撤销；
   - **`Tab` 唤出主菜单** 0 ms 瞬开，核对 `Alt+Tab`、`Ctrl+Tab`、`Shift+Tab` 及文字/重命名/数值/表格输入框内 `Tab` 100% 放行，核对 `CapsLock` 组合键永不误弹菜单，核对设置页切回 `CapsLock` 仍正常；
   - 原剪切标记移动图层继续保留 **`Caps+X`** 正常触发并完成一次撤销。
2. **跨 DPI 文本预览验收（`SPD-4`）**：
   - 在 72 ppi 与 300 ppi 隔离文档（含未缩放与 `Ctrl+T` 放大 200% 点文字、段落框文字），分别于 Windows 100% / 150% / 200% DPI 或不同缩放倍率下比对排版预览与 Photoshop 实际画布宽度、换行和字号比例。
3. **画布背景自动安装与加载验收（`SPD-5`）**：
   - 验证独立安装锁不阻塞 `operation_lock`、PS 关闭后自动写入并核验哈希、Generator 连续 10 次取图零 13 秒超时；PS 24.2+ 能力分支用 Node 专项测试覆盖 `ps.imaging.getPixels` 路径。
4. 保留 `0.4.557` 改前基线与改后同样本原始 JSON 落盘于 `.runtime/speed-clipboard-20261207/`，如实记录中位数、P95、失败/未知数与一次撤销核验。
