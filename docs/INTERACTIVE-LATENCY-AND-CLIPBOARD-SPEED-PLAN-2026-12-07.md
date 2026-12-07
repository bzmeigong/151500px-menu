# 全链路响应提速与 `Caps+C` / `Caps+V` 去卡顿专项实施计划

- **基线版本**：`codex/w1-557-unified`（`0.4.557` / UXP `0.3.172`）与 `codex/wave2-unified`（`0.4.556`）合流基线
- **制定日期**：2026-12-07
- **问题背景**：Phase 1–3 解决了表格 `app.refresh()` 1.15s、HKCR 全扫和 WARP 静止 CPU 等单点大头，但**高频日常交互底座**（普通 Caps 唤出、`Caps+C` / `Caps+V` 复制粘贴、各类单步命令）仍普遍存在 **150–700 ms** 体感卡顿。
- **核心目标**：在不破坏一次撤销、`PendingUxp` 未知保护、目标校验和 `AGENTS.md` 剪贴板/读层规则的前提下，将：
  - `Caps+C` 直接复制压至 **`< 45–95 ms`**（接入环回 IPC 后 **`< 15–35 ms`**）；
  - `Caps+C` 形状选择圆环唤出压至 **`< 35–75 ms`**，悬停后完成压至 **`< 25–60 ms`**；
  - `Caps+V` 粘贴压至 **`< 55–130 ms`**（接入环回 IPC 后 **`< 25–65 ms`**）；
  - 普通 Caps 菜单读层 `basic` 就绪压至 **`< 35–65 ms`**（接入环回 IPC 后 **`< 15–35 ms`**）。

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

## 1. 实施批次（`SPD-1` → `SPD-3`，由快到深逐批闭环）

### SPD-1：`Caps+C` / `Caps+V` 架构瘦身（不改通信协议，立降 60%–75% 延迟）

#### S1-1 合并 `Caps+C` / `Caps+V` 为单往返智能路由（消除第 1 次 `inspect` 往返）
- **涉及文件**：[backend/main.py](../backend/main.py#L378-L445)、[backend/uxp_bridge.py](../backend/uxp_bridge.py)、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L17-L91)、[uxp/offline-probe/main.js](../uxp/offline-probe/main.js)
- **实施要点**：
  1. **单往返 `clipboard.smartCopy`**：
     - 后台直接发 1 次请求到 UXP；UXP 在单次调用内检查当前选层可用项：
       - 若 `commands.length === 0`：立即返回空原因；
       - 若 `commands.length === 1`：在**同一次调用内直接完成复制**并返回 `{executed: true, command, ...}`，彻底消灭 Roundtrip #2！
       - 若 `commands.length > 1`（如矢量形状同时有填充/描边/样式）：UXP 将刚刚读到的 `(fill, stroke, effects, target)` 按 `(session, docId, layerId, historyId)` 短暂缓存在内存中（TTL 10 秒），返回 `{chooser: true, commands, target, cache_token}`；当用户悬停选择某项发 `clipboard.choice` 时，若目标/历史未变，纯形状复制（`shape.copyFill/Stroke/StrokeColor/Paint`）直接消费该内存缓存写入 UXP 剪贴板（**0 次重复 `batchPlay` 读取**！）。
  2. **单往返 `clipboard.smartPaste`**：
     - 绝大多数 `Caps+V` 粘贴唯一最近复制项（`lastPasteCommand`）。当后台/UXP 已知唯一可粘贴类型时，直接走单次目标校验 + 粘贴执行，不再先跑一次无意义的 `inspect(clipboard_options='paste')`；仅在确实存在歧义或多选圆环需求时才返回 `chooser`。
  3. **严守 `AGENTS.md` 剪贴板让行规则**：仅在实际切入剪贴板圆环时取消原 Caps 菜单读取；保留普通 Caps 菜单读层与所有前台/会话/目标校验。

#### S1-2 将纯只读 `Caps+C` 脱离重型写事务管线 + 修复 `readOrder()` 分组 PSD 性能 Bug
- **涉及文件**：[backend/photoshop_bridge.py](../backend/photoshop_bridge.py)、[backend/uxp_bridge.py](../backend/uxp_bridge.py)、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L1079-L1194)、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L2176-L2268)
- **实施要点**：
  1. **只读复制轻量化**：`shape.copyFill`、`shape.copyStroke`、`shape.copyStrokeColor`、`shape.copyPaint` 完全不修改 Photoshop 文档，标记为只读操作——**跳过 `PendingUxp.begin()` (`uxp-pending.json` `fsync`)、跳过 `TaskStore` 同步 `fsync`、跳过 `result-<id>.json` accepted 写盘、跳过 `updateLayerContext()`，且无需进 `executeAsModal`**（保持当前会话、文档、目标和锁定校验）。
  2. **修复 `readOrder()` 顶层数 Bug（`labels.js:2185`）**：
     - `copyStyle` 不修改任何图层顺序，直接移除其前后两次全文档 `readOrder()` 遍历（仅核验 `document_id` 与目标选层身份）；
     - `pasteStyle` 同样只写 `layerEffects` 不改层序，改用 `numberOfLayers` + 目标 `layerID`/`itemIndex` 核验替代 2 次全树遍历；
     - 对真正改层序的操作（`moveUp/Down`、`moveDocumentTop/Bottom`、`layer.moveToTarget`），将 `doc.layers.length >= 64` 修正为通过轻量 `batchPlay get numberOfLayers` 判断总层数（含分组内层）`>= 32` 即走快速原生 `capsTree`，彻底消除分组大 PSD 跌回慢速 DOM 递归的问题。

#### S1-3 精简 `shape.paste*` 单层快照开销
- **涉及文件**：[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L1079-L1256)
- **实施要点**：
  1. 对于单层 `shape.pasteFill / Stroke / StrokeColor / Paint`：用靶向 `multiGet`（仅读取该层 `layerID / layerKind / itemIndex / layerLocking / adjustment / AGMStrokeStyleInfo / vectorMaskFeather / vectorMaskDensity / hasVectorMask` 与文档 `numberOfLayers`）替代全文档 2 次 `creationTree(doc)` + 2 次完整 `pathContents` 贝塞尔矢量全量导出 + 4 次递归排序 `JSON.stringify`！
  2. 仅在多图层粘贴或确实涉及矢量路径变更的路径上保留完整结构核验；写后依然精确核对目标填充/描边/蒙版参数与单次 `suspendHistory` 一次撤销及失败回滚。

#### S1-4 消除 `HoldBegin` 抢跑冲突与 `ClipboardChoicePanel` 首帧锁定
- **涉及文件**：[backend/desktop.py](../backend/desktop.py#L1454-L1468)、[native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L374-L383)、[native/ClipboardChoicePanel.h](../native/ClipboardChoicePanel.h#L158-L163)
- **实施要点**：
  1. **不延迟普通 Caps 视觉弹出**，但将 `HoldBegin` 触发的重量级 `request_menu_context`（尤其是会进 `executeAsModal` 的 `observeShape`）延迟 **35–45 ms**（或直接先用新鲜的 `< 400 ms` `layer-context.json` 展示基础操作）：当用户在 40 ms 内按下 `C`/`V`/`X`/`F`/`W`/`S` 组合键时，根本不会启动竞态的 `refreshMenuContext`，彻底消灭 `Caps+C/V` 被菜单读层阻塞 15–150 ms 的卡顿！
  2. 当 `Caps+C/V` 组合键命中直接执行（无需弹出选择圆环）时，避免先发 `HoldPin` 做多余的同步 `SendMessageTimeout`。
  3. 解除 `ClipboardChoicePanel.h:158` 的 `drawn` 首帧硬锁（已有的 `initialOption` + `moved` 鼠标移动守卫已完全防止开窗误触发，去掉首帧白等立省 `16.7 ms`）。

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
1. **小平面 PSD（5 层）+ 分组大 PSD（≥12 个组、≥150 层）对照**：
   - `Caps+C` 直接复制图层样式（普通层）端到端耗时（从键按下到提示显示）；
   - `Caps+C` 形状触发剪贴板圆环出现耗时 + 悬停执行完成耗时；
   - `Caps+V` 粘贴图层样式与粘贴形状填充（单层 + 5 层多选）端到端耗时与一次撤销；
   - 实体节拍模拟（`CapsLock` 按下 50 ms 后紧接按 `C`/`V`），验证不再被 `refreshMenuContext` 阻塞卡顿；
   - 普通 Caps 从图层面板唤出到 `basic` 与 `completed` 就绪耗时。
2. 保留 `0.4.557` 改前基线与改后同样本原始 JSON 落盘于 `.runtime/speed-clipboard-20261207/`，如实记录中位数、P95、失败/未知数与一次撤销核验。
