# 核心工具（文本、表格、渐变叠加与共享底座）稳健性与性能优化实施计划

- **基线版本**：主程序 `0.4.531`（[backend/version.py](../backend/version.py)） / UXP 插件 `0.3.164`（[uxp/offline-probe/manifest.json](../uxp/offline-probe/manifest.json)）
- **制定日期**：2026-12-06
- **性能参照基线**：
  - 交互流畅度基线：`0.4.481`（双核、低于正常优先级 `Below Normal` 与正常资源对照）
  - 文字与表格写回耗时基线：`0.4.531` 实测（详见 [PERFORMANCE.md](../PERFORMANCE.md#文字与表格写入) 及 `.runtime/delivery-531/after-normal.json`、`after-low.json`）
- **面向对象**：供 Codex 按批次闭环实施、测试、构建与实机验收。
- **配套 UI/UX 升级计划**：[CORE-TOOLS-UI-UX-PLAN-2026-12-06.md](CORE-TOOLS-UI-UX-PLAN-2026-12-06.md)（共享视觉设计系统 `UI-1`、文本 `UI-2`、表格 `UI-3`、渐变与形状 `UI-4`，建议与 Phase 3 协同或在 Phase 1–3 完成后按阶段实施）
- **配套输入法 Hook 加固计划**：[IME-HOOK-HARDENING-PLAN-2026-12-06.md](IME-HOOK-HARDENING-PLAN-2026-12-06.md)（`IME-1` ~ `IME-3`：底层 TSF/IMM 自愈与时序重构、窗口保护范围与画布文字状态机重写、后端解毒与去重）
- **配套功能与交互升级计划**：[CORE-TOOLS-WORKFLOW-UPGRADE-PLAN-2026-12-06.md](CORE-TOOLS-WORKFLOW-UPGRADE-PLAN-2026-12-06.md)（`WF-1` ~ `WF-6`：表格 TSV 粘贴/表头/边框/换行、文本新建补全/吸管/查找高亮/互转、渐变撤销/独立拖端点/批量调色/`GrFl`/取样拟合）
- **配套技术栈精简与模块化计划**：[TECH-STACK-SIMPLIFICATION-PLAN-2026-12-06.md](TECH-STACK-SIMPLIFICATION-PLAN-2026-12-06.md)（`SIM-1` ~ `SIM-4`：保留 Python + 纯 C++17 单 UI，淘汰 `InputService.dll`、`msedge.exe`、C# `ControlHost.exe`、`frontend/` SolidJS 与双 `MenuHost` 进程，拆分大单体并建立统一能力表）
- **新功能计划（快捷剪切移动图层）**：[LAYER-CUT-MOVE-PLAN-2026-12-06.md](LAYER-CUT-MOVE-PLAN-2026-12-06.md)（`M-1` ~ `M-4`：`CapsLock+X` 剪切标记单/多图层进入临时状态 → 选目标图层 B 自动在 B 旁浮出「↑ 上方 / ↓ 下方」与插入预览线 → 点击一次历史移动）
- **全链路极速响应与 `Caps+C/V` 专项提速计划**：[INTERACTIVE-LATENCY-AND-CLIPBOARD-SPEED-PLAN-2026-12-07.md](INTERACTIVE-LATENCY-AND-CLIPBOARD-SPEED-PLAN-2026-12-07.md)（`SPD-1` ~ `SPD-3`：单往返智能剪贴板、只读复制脱离重型写事务、修 `readOrder()` 分组大 PSD Bug、去 `HoldBegin` 抢跑、`ReadDirectoryChangesW` 替代 `15.6/46.9 ms` 盲睡、异步 `TaskStore` 与本机环回 WebSocket 主通道）

---

## 0. 全局不可破坏的约束与红线（所有批次必须遵守）

1. **Photoshop 一次撤销与状态完整**：所有写回操作（普通文字、矢量文字智能对象、独立矢量表格、渐变与形状预览提交）必须保持单次原生撤销，并恢复原选层与文档已保存状态；失败回滚必须核验真实历史与内容。
2. **未知结果保护（Fail-Closed）**：不得重发任何结果未知的修改请求，不得伪造终态或静默清除 `PendingUxp`；任何性能优化不得跳过写前目标/会话校验与最终回读核验。
3. **锁与隔离边界**：
   - `filter_lock` 必须继续与 `operation_lock` 完全解耦。
   - 普通 Caps 菜单读层与剪贴板圆环的既有抢占/让行语义保持不变。
   - 不得通过切换美式英文键盘布局（`WM_INPUTLANGCHANGEREQUEST`）替代中文输入法临时禁用；保留 `Ctrl+Alt+CapsLock` 透传。
4. **分批闭环交付**：每批只做该批范围内的文件改动，通过对应的专项自动化测试、原生构建、实际运行入口切换（核对版本号、UXP 加载版本、进程完整性级别）以及受影响范围的 Photoshop 隔离文档验收（先双核 `Below Normal`，再正常配置）后，再推进下一批。
5. **诚实记录测量口径**：每个优化项须在相同隔离样本上记录改前/改后数据；未覆盖宿主、DPI 或实体键鼠范围必须如实保留待验说明。

---

## 1. 批次总览与推荐顺序

| 批次 | 主题 | 核心目标 | 预期收益 | 风险等级 |
| --- | --- | --- | --- | --- |
| **Phase 1** | 共享底座提速 + 高危缺陷修复 | 消除全链路固定开销（HKCR 全扫、冗余 `fsync`、每 3 秒全量哈希、热键正则编译）及预热锁死/F 键竞态/临时文件泄漏 | 全工具普遍降耗 **100–400 ms**，消除预热永久失效与 F 键竞态 | 低 |
| **Phase 2** | 表格与矢量文字写回提速 + 稳健性修复 | 消除表格奇数改尺寸时的 `app.refresh()` 1.2s 停顿、消除每次冷启 `ControlHost.exe`、优化嵌入 PDF 重复读写与大文档 O(N) 遍历、修补表格基线与边界异常 | 表格更新 **2.3–2.5s → ~1.0–1.2s**；新建 **1.4–1.6s → ~0.8–1.0s**；大 PSD 不再线性卡顿 | 中 |
| **Phase 3** | 原生 UI（WARP/CPU）与渐变/形状流畅度优化 | 事件驱动重绘、停止 31Hz 缩略图空转截屏、表格按格增量排版、渐变/形状缓存与 80ms DWM/GDI 节流、混合 DPI 与导航键焦点补洞 | 双核 `Below Normal` 下静止 CPU 大降，渐变/滑条拖动与表格打字显著更跟手，修复 125%/150% DPI 拒绝对齐 | 中 |
| **Phase 4** | 文本外排扩展与原生回退减半（中期架构） | DirectWrite 轮廓提取替代 WPF 辅助进程并扩展 `point_text_pdf.py` 覆盖任意字体/自定义字距/混排；合并 PS 原生 PDF 两阶段 COM 调用 | 自定义字距与常规点文字更新 **3.4–5.0s → ~0.9–1.2s**；段落原生回退 **3.4–5.0s → ~1.8–2.5s** | 中高 |

---

## Phase 1：共享底座提速与高危缺陷修复（P0，优先闭环）

> **本批范围**：Python 后端调度/缓存/并发修复、`HotkeyHost.cpp` 配置解析、UXP 清理清单与重试保护。不改写 UI 布局、不改 PDF 渲染引擎。

### P1-1 修复 `GradientEditor.prewarm()` 失败永久锁死
- **问题根因**：[backend/gradient_editor.py](../backend/gradient_editor.py#L308-L313) 第 310 行条件为 `not pending.done() or pending.exception() or pending.result()[0].returncode is None`。当 `prepare_window()` 偶发异常后，`pending.exception()` 恒为真，导致 `prewarm()` 永久直接 `return`，该 PS 窗口后续每次悬停 `offer()` 均重复抛出缓存异常。
- **实施步骤**：
  1. 将第 310 行改为：仅当 `not pending.done()`，或 `pending.done() and not pending.cancelled() and pending.exception() is None and pending.result()[0].returncode is None` 时复用旧 standby；否则移除/丢弃并重建 `prepare_window()`。
  2. 在 `offer()`（第 327 行）增加对 standby 异常的安全捕获与日志记录，避免把单次预热失败变成未处理异常打断菜单。
- **单测**：在 [tests/test_gradient_editor.py](../tests/test_gradient_editor.py) 增加用例：首次 `prepare_window` 抛错后，再次调用 `prewarm()` 必须创建新任务并成功恢复。

### P1-2 修复 `F` 键聚焦与 `GradientEditor` / `view_task` 的并发竞态
- **问题根因**：
  - [backend/main.py](../backend/main.py#L733-L740) 处理 `F` 键时未获取 `gradient.lock` 就取消 `gradient.preview`、等待 `gradient.task` 并修改 `resume_preview_after_view`，与 [backend/gradient_editor.py](../backend/gradient_editor.py#L416-L450) 的 `read_window()` 并发冲突。
  - `read_window()` 收到 `gradient.cancel` 时跳过等待 `view_task`（第 419–424 行），`request_view()` 可能在取消后仍继续执行甚至自动重启预览（第 545 行）。
  - `request()`（第 738–742 行）在同时持有 `self.lock` 和 `app.operation_lock` 时调用 `await self.read_view()`（最长 2s 超时），超时后后台 COM 线程仍占用唯一 `bridge.executor`。
- **实施步骤**：
  1. 在 `GradientEditor` 新增 `async def suspend_for_frame(self)`（持 `self.lock` 取消当前预览、等待预览任务收敛、安全置位 `resume_preview_after_view`），`main.py:733-740` 改为调用该方法。
  2. 收到 `gradient.cancel` 时，递增 `view_generation`（或显式 cancel `view_task` 并在 `request_view()` 启动预览前再次检查 `phase == 'active'` 及代数匹配），防止取消后误重启预览。
  3. 检查 `request()` 中的 `read_view()` 路径：避免在持锁期间无限期堆叠并发 `read_view` 请求。
- **单测**：在 [tests/test_gradient_editor.py](../tests/test_gradient_editor.py) 增加 `F` 键与 `gradient.update` 并发、以及 `gradient.view` 进行中收到 `gradient.cancel` 不会误重启预览的回归用例。

### P1-3 缓存 `photoshop_com_default.py` 的 `HKEY_CLASSES_ROOT` 枚举与 JSX 源码
- **问题根因**：
  - [backend/photoshop_com_default.py](../backend/photoshop_com_default.py#L38-L86) 的 `running_application()` 每次都调用 `versions()`，枚举整个 `HKEY_CLASSES_ROOT`（5,000–15,000+ 键）并读盘解析 EXE 版本，每次 COM 调用平白增加 **50–300 ms**。
  - [backend/uxp_bridge.py](../backend/uxp_bridge.py#L866) 调用 `running_application(self._application)` 未传入 `expected_pid`。
  - [backend/legacy_preview.py](../backend/legacy_preview.py#L23) 与 [backend/text_object_native.py](../backend/text_object_native.py#L115) 每次调用都从磁盘重新读取 57 KB / 65 KB JSX 脚本。
- **实施步骤**：
  1. 在 `photoshop_com_default.py` 中增加模块级缓存 `_COM_CACHE`，以 `(resolved_exe_path, exe_mtime_ns)` 缓存 `(expected_version_tuple, choices_prog_ids)`；在 `switch_default_com` / `restore_default_com` 或所有缓存 `choices` 均报 `MK_E_UNAVAILABLE` (`-2147221021`) 时自动失效并重扫一次 `versions()`（保持原有容错语义）。
  2. 尽量合并 `running_application()` 内两次 `photoshop_process_ids()` 检查（保留绑定后一致性二次校验，或复用 `expected_pid`）。
  3. 在 `uxp_bridge.py:866` 传入当前会话核验过的 `expected_pid`（如可用）。
  4. 为 `legacy_preview.py` 和 `text_object_native.py` 的 JSX 文件读取增加基于 `(path, mtime_ns, size)` 的内存缓存。
- **单测**：更新 [tests/test_photoshop_com_default.py](../tests/test_photoshop_com_default.py) 验证缓存命中不重复调 `versions()`、失败时自动失效重扫，以及 [tests/test_legacy_preview.py](../tests/test_legacy_preview.py)。

### P1-4 消除 `HotkeyHost.cpp:parse()` 每帧动态编译 38+ 个 `std::regex` 与 `desktop.py` 冗余序列化
- **问题根因**：
  - [native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L1185-L1239) 的 `parse()` 每次收到配置行就在堆上重新构造 38+ 个 `std::regex`（单次 2–10 ms），阻塞 `open_menu_tools`、`register_gradient_window`、`prepare_preview_input_guard` 的 500 ms 同步回执等待。
  - [backend/desktop.py](../backend/desktop.py#L348-L366) 的 `_native_config()` 在第 348 行多执行了一次未使用的 `json.dumps(value)`。
- **实施步骤**：
  1. 将 `HotkeyHost.cpp:parse()` 改为使用项目已引入的 [native/vendor/json/json.hpp](../native/vendor/json/json.hpp)（`nlohmann::json::parse(line)`），保留完全一致的字段校验、必填报错、范围检查（`0 <= key < 256`、`count <= 6`）与默认值。
  2. 如编译体积或编译时间有顾虑，也可改为零正则的手写轻量 JSON 字段提取器（或 `static const std::regex`），优先 `nlohmann::json`（与 `MenuHost.cpp` 一致、最稳健且 `<0.05 ms`）。
  3. 删除 `desktop.py:348` 无用的 `json.dumps(value)`。
- **验证**：构建 [tools/build-hotkey-host.ps1](../tools/build-hotkey-host.ps1)，运行 `native/HotkeyHost.exe --self-test` 与 [tests/test_caps_input.py](../tests/test_caps_input.py)、[tests/test_preview_input_guard.py](../tests/test_preview_input_guard.py)。

### P1-5 消除 `UxpManager.status()` 每 3 秒 3 次 304 KB 文件哈希与大状态包广播抖动
- **问题根因**：[backend/uxp_management.py](../backend/uxp_management.py#L89-L118) 在每 3 秒一次的 `poll_status()` 中重复读取并 SHA-256 哈希 `labels.js`（304 KB）与 `main.js`（48 KB），同时 [backend/main.py](../backend/main.py#L582-L622) 全量序列化 40+ 命令契约与 64 条历史发给 `MenuHost.exe`。
- **实施步骤**：
  1. 在 `UxpManager` 中为 `digest()` / manifest 读取增加 `(path, mtime_ns, size) -> (manifest, sha256)` 记忆化缓存，文件未变更时不重读不重算 SHA-256。
  2. 在 [backend/desktop.py](../backend/desktop.py#L666-L691) 中对发往 `MenuHost.exe` 的状态包做字段指纹比对：若 `status` 关键字段（版本、主题、字号、最近文档、设置、连接状态等）相对上次无变化，跳过重复 `stdin` 发送，避免 `MenuHost.exe` 每 3 秒解析大 JSON。
  3. 缓存 `UxpTransport` 对 `uxp-config.json` token 的读取（按 `mtime_ns, size` 失效，[backend/uxp_bridge.py](../backend/uxp_bridge.py#L132)），并在 `UxpTransport.call()` 中复用 `_discover()` 已读到的心跳字典避免重复读 `probe-last.json` 两次（第 133、139 行）。
- **单测**：[tests/test_uxp_management.py](../tests/test_uxp_management.py)、[tests/test_status_cache.py](../tests/test_status_cache.py)、[tests/test_uxp_bridge.py](../tests/test_uxp_bridge.py)。

### P1-6 减少热路径 `TaskStore` 同步 `os.fsync()` 次数 & 渐变拖动防抖落盘 & `MaskPreview` 及时唤醒
- **问题根因**：
  - [backend/tasks.py](../backend/tasks.py#L71-L90) + [backend/photoshop_bridge.py](../backend/photoshop_bridge.py#L275-L283) 在一条修改命令送出前执行 3 次整文件 `indent=2` 重写 + `os.fsync()`（加上 `PendingUxp.begin()` 共 4 次）。
  - [backend/gradient_editor.py](../backend/gradient_editor.py#L675-L679) 在每次 `gradient.update`（30 Hz）都同步阻塞写盘 `atomic_json`。
  - [backend/mask_preview.py](../backend/mask_preview.py#L69) 对 `immediate=False` 的滑条更新不唤醒 `publish_wake`，导致 `pump()`（第 235 行）干等最多 **80 ms**；且 [backend/mask_preview.py](../backend/mask_preview.py#L165) 忽略 `current.update()` 返回 `False`。
- **实施步骤**：
  1. `TaskStore._write` 改用紧凑序列化 `separators=(',', ':')`；对于修改型命令，将 `create` → `capturing` → `running` 合并为**进入 `running` 派发前的一次持久化落盘**（并保持终态 `succeeded/failed/result-unknown` 必落盘），只读/取消/预检被拒状态可跳过 `os.fsync()`（`PendingUxp.begin()` 的 `fsync` 保持不动）。
  2. `GradientEditor.request()` 中立即更新内存 `self.draft`、推送 `MaskPreview` 并回 `ack=True`；磁盘草稿 `atomic_json` 改为防抖落盘（例如 300 ms 定时合并），在 `pointerReleased` / `gradient.apply` / `gradient.cancel` / 失焦 / 异常收尾时强制立即同步落盘。
  3. `MaskPreview.update()` 在非 `commit` 更新时同样触发 `publish_wake.set()`（或在 `pump()` 中将等待上限由 `0.08` 改为 `0.016`，同时以最低 16 ms 节流合并连续更新），并在 `dispatch_preview`（第 165 行）检查 `current.update()` 返回值，若预览已结束则返回明确状态而非假成功。
  4. 将 [backend/desktop.py](../backend/desktop.py#L637) 对高频 `mask.preview.update` 的日志级别从 `logging.info` 降为 `logging.debug`。
- **单测**：[tests/test_tasks.py](../tests/test_tasks.py)、[tests/test_task_history.py](../tests/test_task_history.py)、[tests/test_mask_preview.py](../tests/test_mask_preview.py)、[tests/test_gradient_editor.py](../tests/test_gradient_editor.py)。

### P1-7 修复明确的代码缺陷、临时文件泄漏与锁/超时边界
- **具体项**：
  1. **修复 schema 2 绿色通道 Bug**：[backend/text_object_render.py](../backend/text_object_render.py#L88) 读取 `'grain'`（兼容回退 `'green'`），补充单测于 [tests/test_text_object_render.py](../tests/test_text_object_render.py)。
  2. **修复 `SetDllDirectoryW` 全局竞态**：[backend/text_object_render.py](../backend/text_object_render.py#L165-L173) 使用专用线程锁保护 `SetDllDirectoryW` 临界区（或仅在独立进程/无需改全局搜索路径时避免修改）。
  3. **修复临时文件与日志泄漏**：
     - [uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L329) 的 64 条清理数组补全：`text-object-hash-request-${id}.json`、`text-object-hash-response-${id}.txt`、`text-object-before-hash-request-${id}.json`、`text-object-before-hash-response-${id}.txt`、`text-object-before-current-${id}.pdf`、`text-object-rollback-${id}.pdf`。
     - [backend/uxp_bridge.py](../backend/uxp_bridge.py#L283-L286)：`publish_request` 失败时清理已写的 `text-object-input-<id>.json`。
     - [backend/text_canvas.py](../backend/text_canvas.py#L124)：将 session 校验移入 `try...finally` 清理范围内，避免提前抛错遗留 16 MiB `.rgba`。
     - [backend/uxp_recovery.py](../backend/uxp_recovery.py#L73-L77)：`PendingUxp.clear()`（仅确认终态后）清理对应的 `uxp-execution-exit-<id>.json`。
     - [backend/desktop.py](../backend/desktop.py#L570)：启动 `MenuHost` 时若 `runtime/overlay.log` 超过 1 MiB 则轮转为 `.1` 备份，避免无限增长。
     - [backend/gradient_editor.py](../backend/gradient_editor.py#L78)：保存新草稿时按修改时间清理超过上限（如 128 份）的最旧草稿文件。
  4. **加固锁、超时与非原子读**：
     - [backend/uxp_recovery.py](../backend/uxp_recovery.py#L159) 与 [backend/main.py](../backend/main.py#L373) 读 `probe-last.json` 统一改用带共享冲突重试的 `read_heartbeat()`。
     - [backend/desktop.py](../backend/desktop.py#L945-L946) 等持有 `window_lock` 的 `SendMessage` 统一改为 `SendMessageTimeoutW(..., SMTO_ABORTIFHUNG, 500, ...)`。
     - 对齐 [backend/photoshop_bridge.py](../backend/photoshop_bridge.py#L35) 的 `operation_timeout` 与 [backend/uxp_bridge.py](../backend/uxp_bridge.py#L83) 的 `response_timeout`：传入 `call(timeout=...)` 使底层轮询截止时间与上层 `asyncio.wait_for` 保持一致（或略短 1s），避免上层判未知后唯一 `executor` 线程被多占 75s。
     - [backend/menu_tools.py](../backend/menu_tools.py#L70-L86) `open_text_thumbnail`：复用已校验通过的 `TextTools.read()` 快照，避免开窗后立即重复发一次完全相同的 `text.read`。

### Phase 1 门禁与验收命令
```powershell
# 1. 原生构建（仅改动 HotkeyHost.cpp）
.\tools\build-hotkey-host.ps1
.\native\HotkeyHost.exe --self-test

# 2. 后端 Python 专项测试
python -m unittest tests.test_photoshop_com_default tests.test_gradient_editor tests.test_mask_preview tests.test_legacy_preview tests.test_tasks tests.test_task_history tests.test_uxp_bridge tests.test_uxp_management tests.test_status_cache tests.test_text_object_render tests.test_caps_input tests.test_preview_input_guard tests.test_menu_tools

# 3. UXP Node 专项测试
node tools/test-uxp-file-probe.cjs
node tools/test-uxp-recovery.cjs
node tools/test-receipt-retention.cjs
node tools/test-menu-context-slow.cjs
```
- **实机验收**：打包切换本机运行入口，在 Photoshop 24.0.1（先双核 `Below Normal`，再正常）核对：
  - 普通 Caps 唤出与图层标签/填充写入 + 一次撤销；
  - 从另一窗口切回 Photoshop → Caps 打开带草稿的叠加渐变 → 验证首个 `F`、`Z`、`R`、`Space`、拖动色标与取消恢复；
  - 验证 `text_object_render` 绿色通道及清理后 `PluginData/` 无 `text-object-hash-*` 残留。

---

## Phase 2：表格与矢量文字写回大提速 + 稳健性修复（P0/P1）

> **本批范围**：`jsx/text_object.jsx`、`backend/table_pdf.py`、`native/TableGlyphs.cs`、`backend/text_object_native.py`、`backend/uxp_bridge.py`、`uxp/offline-probe/main.js`、`uxp/offline-probe/labels.js`、`generator/text-canvas/main.js`、`native/MenuToolsPanel.h`（表格校验小修）。
> **重点依据**：0.4.531 实测显示表格更新（2.3–2.5s）比新建（1.4–1.6s）多出的 **~1.15s** 几乎全部来自 `correctReplacementSnap()` 中的 `app.refresh()`。

### P2-1 消除表格/文字智能对象更新时的 `app.refresh()` 1.15s 停顿
- **问题根因**：[jsx/text_object.jsx](../jsx/text_object.jsx#L383-L421) 中，当新旧宽高变化量为奇数像素（如 `401×186 → 438×213`），替换前的 `transformPdf` 将 `.5 px` 中心偏移取整，导致 `placedLayerReplaceContents` 边缘吸附产生 0.5–1.5 px 偏差，触发 `correctReplacementSnap()` 并无条件调用 `app.refresh()`（第 396、414、418 行），单次同步全画布重绘耗时 **1,100–1,240 ms**。
- **实施步骤**：
  1. **前置预补偿**：在调用 `placedLayerReplaceContents` 前（第 485–496 行），根据新旧尺寸奇偶性与 `beforeFrame` 像素网格位置预计算精确的替换前偏移，减少进入 `correctReplacementSnap()` 的概率。
  2. **验证并移除纯平移路径的 `app.refresh()`**：在 Photoshop 24.0.1 隔离文档实测确认仅执行 `movePdf(dx, dy)`（第 396、414 行）时，去掉 `app.refresh()` 后读回的四角坐标与可见像素是否 100% 精确一致；若实测确认 `movePdf` 本身已更新变换矩阵而无需全画布重绘，则移除第 396、414 行的 `app.refresh()`（仅在确实需要缩放矩阵刷新的极端回退分支保留）。
  3. **放宽旋转对象纯平移校正**：若表格/文字在 PS 中被旋转过且更新后仅发生微小平移漂移，`correctReplacementSnap` 第 395 行已支持仿射纯平移，但第 403 行对 `positiveRect` 的限制过死；检查并确保旋转对象的无缩放更新不因 `0.01 px` 浮点抖动误报 `Text object placement readback mismatch`。
- **实机对照**：复跑 0.4.531 同款 1500×1200（72 / 300 dpi）2×2 新建 → 2×3 标签更新（401×186 → 438×213）和点文字奇数尺寸更新，对比 `placement_ms` 与四角坐标、视觉像素、一次撤销。

### P2-2 精简嵌入 PDF 重复读写、`backendRenderHash` 双重读盘与 UXP 40ms 轮询
- **问题根因**：
  - [jsx/text_object.jsx](../jsx/text_object.jsx#L64-L114)：`backendRenderHash` 在 ES3 中把同一份导出的 PDF 完整读入字符串两次（第 64、89 行）；`finalMetadata()`（第 95 行）还额外把本地源 PDF 读入 ES3 做 `===` 比较（0.4.531 命中率 0%）。
  - [jsx/text_object.jsx](../jsx/text_object.jsx#L704)：外部表格更新失败回滚时调用纯 ES3 `sha256(restored)`，而不是直接对比已导出的 `renderFile('before')`。
  - [uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L647)：等待 `legacy-exited` 每次 `setTimeout(resolve, 40)` 且每轮调 `publishHeartbeat()`。
  - [backend/text_object_native.py](../backend/text_object_native.py#L112-L125) 重复校验已在 `uxp_bridge.py:783-817` 校验过的 `model/xmp` 并二次读取哈希同一 PDF；[backend/uxp_bridge.py](../backend/uxp_bridge.py#L819) 写出未被引用的 `text-object-expected-<id>.json`。
- **实施步骤**：
  1. 在 `backendRenderHash`（`jsx/text_object.jsx:64-91`）中，利用 Python 侧 `locked_pdf_digest` 已持有 `FILE_SHARE_READ` 文件锁且校验 `%PDF-` 与字节长度的特性，改为 JSX 仅传递 `file.length`（不再用 ES3 全量读取整份二进制 PDF 字符串两次），并将 JSX 轮询从 `$.sleep(15)` 缩至 `5`，Python `hash_worker` 从 `10ms` 缩至 `4ms`（[backend/text_object_native.py](../backend/text_object_native.py#L73)），异常时记录明确错误而非静默吞错跌入 ES3 `sha256`。
  2. 在 `finalMetadata()`（第 95 行）中先比较 `file.length === pdf.length`，不等时直接跳过 `pdfBytes(pdf)` 全量读取，交由 `backendRenderHash` 哈希。
  3. 在回滚核验（第 704 行）中，若 `renderFile('before').exists`，优先直接比对文件字节或走 `hash_worker`，避免 ES3 纯 JS `sha256` 冻结 Photoshop。
  4. 将 `main.js:647` 轮询间隔由 `40ms` 缩至 `10ms`，`publishHeartbeat()` 改为距离上次超过 1000 ms 才触发。
  5. `uxp_bridge.py` 获取一次 `locked_pdf_digest` 后将锁与摘要透传给 `text_object_native.invoke`，避免二次哈希与重复校验；确认 `text-object-expected-<id>.json` 无消费者后移除该无效写盘。

### P2-3 消除每次提交冷启动 `ControlHost.exe` + 增加字形轮廓缓存 + 优化折线容差
- **问题根因**：[backend/table_pdf.py](../backend/table_pdf.py#L40-L57) 每次新建/更新表格或快路径点文字都 `subprocess.run` 冷启动 .NET WPF 进程 `ControlHost.exe`（消耗 125–280 ms），无跨请求字形缓存；[native/TableGlyphs.cs](../native/TableGlyphs.cs#L25) 容差 `0.001` 过于精细，且用反射式 `JavaScriptSerializer` 序列化。
- **实施步骤**：
  1. **Python 侧字形缓存**：在 `table_pdf.py` 增加内存 LRU 缓存（如 512 项），键为 `(mode, family, text)`，仅把未命中的文本集合发给 `TableGlyphs`。
  2. **常驻轻量 Worker**：在 [native/ControlHost.cs](../native/ControlHost.cs) / [native/TableGlyphs.cs](../native/TableGlyphs.cs) 增加 `--table-glyphs-daemon`（按行读 UTF-8 JSON 请求、按行写 JSON 响应，收到 EOF 或空闲超时 60s 自动退出），`table_pdf.py` 按需懒启动并复用该常驻子进程（进程异常退出时自动单次重建并回退一次性调用，不泄露僵尸进程，应用退出时正常关闭）。
  3. **精简序列化与轮廓密度**：将 `TableGlyphs.cs:25` 的 `GetOutlinedPathGeometry` 容差从 `0.001` 调整为 `0.02` 或 `0.05`（100pt 坐标下对应 12pt 渲染仅 `0.0024–0.006 pt`，视觉无损但显著缩小 PDF 与提速 PS 导入）；用 `StringBuilder` 替代 `JavaScriptSerializer` 输出固定 JSON 结构。
  4. **错误提示清晰化**：`table_pdf.py:46` 捕获 `FileNotFoundError` 返回明确的组件缺失提示。

### P2-4 替换 `canUpdateOriginal()` 的大 PSD O(N) DOM 遍历 + 历史满格回滚保护
- **问题根因**：
  - [jsx/text_object.jsx](../jsx/text_object.jsx#L307-L327) 的 `canUpdateOriginal()` 用 ExtendScript DOM 递归全文档所有图层和组，200+ 层 PSD 上显著卡顿。
  - [jsx/text_object.jsx](../jsx/text_object.jsx#L698) 回滚核验要求 `historyIds()` 与 `placementBaseline.histories` 完全相等，当文档历史本已达到上限（如 50/50）时，临时步骤会挤出第 1 条历史，回滚成功后反而因队首消失被误判 `result_unknown = true`。
- **实施步骤**：
  1. 将 `canUpdateOriginal()` 改写为 ActionManager 索引扫描：读取文档 `numberOfLayers`，循环 `1..N`（考虑背景层偏移 `hasBackgroundLayer`），仅在 `layerKind === 5` 时才读取 `smartObjectMore.ID` 计数。
  2. 优化 `placementBaseline` 历史核验：若写前历史条数已等于上限，核验当前活动历史 ID 精确等于写前活动历史 ID，且末尾历史序列为写前历史的后缀匹配（允许队首被 PS 正常挤出 1 条），不再误报 `result_unknown`。

### P2-5 修复表格边界稳健性与排版一致性
- **具体项**：
  1. **Unicode / 零宽字符 / 增补平面修复**：
     - [native/TableGlyphs.cs](../native/TableGlyphs.cs#L64-L67)：将 `foreach (char ch in cell)` 改为 UTF-32 码点遍历（`char.ConvertToUtf32`），支持 CJK 扩展区 B–G。
     - [native/TableGlyphs.cs](../native/TableGlyphs.cs#L21-L23) 与 [backend/table_pdf.py](../backend/table_pdf.py#L70)：对仅含零宽不可见字符（`\u200b-\u200d`, `\ufeff`）的单元格过滤或按空单元格处理；对彩色 Emoji 等 `bounds.IsEmpty` 给出清晰可读错误提示（而非裸 `InvalidDataException`）。
  2. **前后端校验统一**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1450-L1465) 的 `editTableCell` 在粘贴/输入时将 `< 0x20` 控制字符（如 Excel 复制来的 `\t`）替换为空格或移除；第 1853、2506 行标签空值判断与 Python `str.strip()`（含 `\u3000`/`\u00a0`）对齐。
  3. **同排文字统一基线对齐**：[backend/table_pdf.py](../backend/table_pdf.py#L135-L137) 改用 `TableGlyphs.cs:45` 已返回的 `baseline` / 统一行高盒进行垂直居中（保留单格溢出时的等比缩小），消除同行 `"-"`、`"a"`、`"g"`、`"中文"` 上下跳动，与 DirectWrite 画布预览一致。
  4. **几何与矩阵防御**：
     - [backend/table_pdf.py](../backend/table_pdf.py#L108-L111)：绘制内部网格线前加上与外框圆角一致的裁剪路径（`W n`），防止大圆角下内线探出角外。
     - [backend/table_pdf.py](../backend/table_pdf.py#L126-L131)：对 `scale` 增加下限保护（如 `>= 1e-4`），防止极端列权生成奇异矩阵 `0 0 0 0 cm`。
     - [native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1568-L1616)：列宽拖拽比例计算先在 `double` 中防除零与 clamp 再转 `int`；新增列采用当前列权平均值而非硬编码 `1024`；`loadTableStyle`（第 1475–1484 行）补齐数组越界保护。
  5. **Generator 13 秒 `fs.watch` 丢失兜底**：[generator/text-canvas/main.js](../generator/text-canvas/main.js#L143) 在 `fs.watch` 之外增加轻量兜底扫描（例如每 150 ms 检查一次目录或仅在收到请求窗口期检查），消除 Windows 丢通知引发的 13 秒超时。
  6. **修补 `text.proof` 表格列数变更崩溃 / 核实去留**：[backend/text_tools.py](../backend/text_tools.py#L614-L618) 同步透传 `style`/`layout` 或确认无调用后保持安全降级。

### Phase 2 门禁与验收命令
```powershell
# 1. 原生组件构建（ControlHost + MenuHost）
.\tools\build-control-host.ps1
.\tools\build-menu-host.ps1
.\native\MenuHost.exe --self-test

# 2. Python 与 Node 专项回归
python -m unittest tests.test_table_pdf tests.test_point_text_pdf tests.test_text_object tests.test_text_tools tests.test_text_list tests.test_text_plan tests.test_menu_tools
node tools/test-text-tools.cjs
node tools/test-text-object-in-place.cjs
node tools/test-text-canvas.cjs
```
- **实机验收（Photoshop 24.0.1，先双核 `Below Normal`，再正常）**：
  - 复跑 `0.4.531` 同款 1500×1200（72 / 300 dpi）点文字新建+原层替换、2×2 表格新建 → 2×3 标签表格更新，核对耗时、四角坐标、同行文字基线、圆角裁剪、可编辑源回读与一次撤销；
  - 额外测试：**200 层隔离 PSD** 上更新表格的 `canUpdateOriginal` 耗时；**满 50 条历史**的文档内触发回滚不误报 `result_unknown`；粘贴带 `\t` / 零宽字符 / CJK 扩展汉字的单元格。

---

## Phase 3：原生 UI（WARP/CPU）与渐变 / 形状流畅度优化（P1）

> **本批范围**：`native/MenuHost.cpp`、`native/MenuToolsPanel.h`、`native/FontSampleRaster.h`、`native/TextThumbnailObserver.h`、`native/TextThumbnailHit.h`、`native/GradientPanel.h`、`native/GradientCanvasPanel.h`、`native/GradientLayerTint.h`、`native/PerceptualPicker.h`、`native/ShapeColorEditor.h`、`native/HotkeyHost.cpp`、`jsx/legacy_shape_preview.jsx`、`uxp/offline-probe/labels.js`。

### P3-1 `MenuHost.exe` 静止态事件驱动渲染（WARP CPU 减负核心）
- **问题根因**：[native/MenuHost.cpp](../native/MenuHost.cpp#L3386-L3509) 在窗口可见时无论是否有动画或交互，都持续满帧执行软件 DX11（WARP）光栅化与 `Present(1, 0)`，并每帧调用 `requireText()` 扫描全部状态字符串。
- **实施步骤**：
  1. 引入 `bool frameDirty` 与 `activeAnimation()` 判断（覆盖饼菜单入场动画、悬停过渡、输入框光标闪烁、拖动、待处理异步消息、进度指示器旋转）。
  2. 当无动画、无拖动且 `!frameDirty` 时，主循环通过 `MsgWaitForMultipleObjectsEx` 休眠等待新消息或低频心跳（如 100–250 ms），收到任何输入消息、IPC 消息、窗口尺寸变化或定时器变化即置 `frameDirty = true` 立即绘制一帧。
  3. 对 `document`、`notice`、`taskName`、`search`、`gradientPanel.message`、`shortcuts` 缓存上次扫描指纹，仅字符串变更时执行 `requireText()`。

### P3-2 停止 `TextThumbnailObserver` 的 31 Hz 空转 `BitBlt`
- **问题根因**：[native/TextThumbnailObserver.h](../native/TextThumbnailObserver.h#L43-L108) 在选中文字智能对象时每 32 ms 重建 `HDC`/`DIBSection` 并执行屏幕 `BitBlt + GdiFlush` 与三档缩放扫描，即使鼠标静止不动；且 [native/TextThumbnailHit.h](../native/TextThumbnailHit.h#L54) 硬拒绝 `dpi > 288`。
- **实施步骤**：
  1. 在观察线程内复用 `HDC` 与按需调整尺寸的 `DIBSection` 缓冲，避免每 32 ms 分配/释放 GDI 内存。
  2. 记录上次采样的 `(cursorPos, layerPanelRect, selectionKey)`；鼠标静止且窗口/选区未变时直接跳过 `BitBlt`（仅在光标进入图层面板或发生移动/点击前兆时采样）。
  3. 放开 `dpi > 288` 硬限制，按当前 DPI 动态计算缩放因子。

### P3-3 `MenuToolsPanel` 表格按格增量排版 + D2D `PushAxisAlignedClip` + 字体索引缓存
- **问题根因**：
  - [native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1910-L1938)：编辑 1 格或拖动列宽每帧重建最多 96 格 `IDWriteTextLayout`（每次新建/销毁 `IDWriteTextFormat` 与画刷）。
  - [native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L898-L950)：`drawGlyphs` 每帧新建画刷、矩形几何和离屏 `PushLayer`。
  - [native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2313-L2318)：字体下拉每帧每行 O(N) 线性扫描最多 4096 条字体。
  - [native/FontSampleRaster.h](../native/FontSampleRaster.h#L98-L149)：下拉样本每行重建 WIC 位图与 D2D 渲染目标，且只查系统字体未查 `findPhotoshopFace()`。
- **实施步骤**：
  1. 表格布局改为按单元格/列增量脏标记：单格编辑仅重排该格，拖动第 `k` 条列分隔线仅重排第 `k-1` 与 `k` 列；在 `FontSampleRaster` / `CanvasGlyphTarget` 中缓存复用的 `IDWriteTextFormat` 与常用色 `ID2D1SolidColorBrush`。
  2. `drawGlyphs` 在 `canvasAngle == 0`（无旋转）时用零分配的 `PushAxisAlignedClip` / `PopAxisAlignedClip` 替代 `CreateRectangleGeometry` + `PushLayer`；缓存 `IWICImagingFactory` 单例（第 1001 行）。
  3. 收到 `text.fonts` 后构建 `unordered_map<std::string, size_t>` 家族索引表，消除 `familyFace()` 的每帧线性扫描；在 `FontSampleRaster::render` 中复用工作线程内的 WIC 位图/D2D 目标并加入 `findPhotoshopFace()`，让 PS 内置字体也能渲染下拉样本。
  4. 修复 [native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L801) 本地预览 `point` 缩放基准（改用图层明确字号或当前段基准而非仅依赖第 0 字符）；为表格连续输入增加 300 ms 撤销合并，避免每键深拷贝整个 `TableDraft` 到 `undoDrafts`。

### P3-4 渐变叠加与形状颜色面板每帧计算/DWM 节流 + 旧版预览提速
- **问题根因**：
  - [native/ShapeColorEditor.h](../native/ShapeColorEditor.h#L1180-L1181) 无节流每帧发 `mask.preview.update`；第 435–442 行 `drawGradientBar` 每帧重算 50–80 段 OKLCH 感知插值。
  - [native/PerceptualPicker.h](../native/PerceptualPicker.h#L150-L169) 每帧画 192 个色相四边形并算 4 次 24 轮二分 `wheelColor`。
  - [native/GradientCanvasPanel.h](../native/GradientCanvasPanel.h#L536-L545) 每帧做 `nlohmann::json` 深对比判断重绘，且 `surfaceBitmap` 只增不减（最高 64 MB）。
  - [native/MenuHost.cpp](../native/MenuHost.cpp#L577-L615) 的 80 ms 定时器反复执行 [native/GradientLayerTint.h](../native/GradientLayerTint.h#L95-L126) 的 `BitBlt + GdiFlush()` 和 `stackGradientWindows()` 的全桌面 `DwmGetWindowAttribute`。
  - [jsx/legacy_shape_preview.jsx](../jsx/legacy_shape_preview.jsx#L317-L365) 单帧 4 次 `target()` + 4–5 次强制 `progress()` 写盘；`rollback()` 重复解码 `raw(baseline)` 两遍且无条件 `slct`；批量蒙版每帧 3 次 4096 层 `nativeTree()`。
- **实施步骤**：
  1. `ShapeColorEditor` 拖动期间按 25–33 ms 节流发射 `mask.preview.update`（松手/确认立即发送）；为 `drawGradientBar` 增加基于 `(stops, method, width)` 的采样色带缓存。
  2. `PerceptualPicker` 将 4 个和谐标记色缓存到 `layout()`，色相条从 192 段降至 48 段（线性顶点插值下肉眼无差，顶点减少 75%）。
  3. `GradientPanel` 维护单调递增 `uint64_t paintRevision`，`GradientCanvasPanel` 改用版本号比对替代每帧 JSON 深对比，并将 `MenuControls::PanelStyle` 移到脏检查之后；画布尺寸大幅缩小时允许释放超大 `surfaceBitmap`。
  4. `GradientLayerTint` 仅在图层面板窗口矩形/可见性变化或降低空闲采样间隔（如 300 ms）时采样，并为颜色匹配增加 ±2 RGB 通道容差（兼容 HDR/WCG）；`stackGradientWindows` 仅在前台窗口/工作区变化事件时触发 Z 序检查，不再每 80 ms 无条件跨进程遍历 `DwmGetWindowAttribute`。
  5. 优化 [jsx/legacy_shape_preview.jsx](../jsx/legacy_shape_preview.jsx)：
     - 启动时缓存 `baselineRaw = raw(baseline)`，`rollback()` 直接复用；
     - `restoreSingleSelection()`（第 355 行）先检查活动层与选层是否已匹配，匹配则跳过 `executeAction('slct')`；
     - `apply()` 合并冗余 `target()`（4→2 次），中间状态 `progress()` 走 100 ms 节流（`force=false`），保留 `ready/restore/commit` 的 `force=true`；
     - `applyBatch()` 精简 `app.refresh()` 后的重复全树扫描。
  6. [uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L1593) 与第 2236 行将 UXP 原生预览帧后固定 `40 ms` 改为自适应 `Math.max(8, 20 - frameMs)`，提高高刷/快速拖动流畅度；在回滚核验（第 1706–1709 行及 `legacy_shape_preview.jsx:365`）严格字节相等失败时，允许经完整语义核验（`samePaint` + `maskClose` + `pathStream` + `parent/order` + `pixelMask`）通过，避免 PS 浮点规范化误触发 `result_unknown`。

### P3-5 补齐导航键焦点空窗与混合 DPI / 多屏对齐精度
- **实施步骤**：
  1. **焦点空窗修补**：[native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L846-L869) 在 `foreground == config.gradient` 且通过窗口属性确认 `!WantTextInput` 时，放行并协助将焦点交回 PS 画布，消除退出角度输入框后 350 ms 冷却期内按 `F/Z/R/Space` 失效的问题。
  2. **清除粘滞 `gradientCanvasClick`**：[native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L1054-L1061) 在前台切走、`config.gradient` 变更或 `!IsWindowVisible(gradientCanvasClick)` 时自动清空，防止 UAC/Alt+Tab 丢 `WM_LBUTTONUP` 后误吞下一次全局鼠标松开。
  3. **混合 DPI 与负坐标副屏**：[native/GradientCanvasPanel.h](../native/GradientCanvasPanel.h#L43-L86) 对 `PSViewC` 与 UXP `globalBounds` 匹配允许 `±2 px` 舍入容差（仍要求唯一窗口匹配与图像核验）；将第 355、380、444 行的 `LONG(p.x)` 改为 `std::lround(p.x)` 修复负坐标副屏 1px 偏移；评估放宽 16MP 视口上限以支持 5K/6K 屏幕。
  4. **多文档加载占位定位**：[native/MenuHost.cpp](../native/MenuHost.cpp#L1007-L1017) 复刻 `GradientCanvasPanel::View::bind` 的文档窗口识别逻辑，支持浮动 `OWL.DocumentWindow`。

### Phase 3 门禁与验收命令
```powershell
# 1. 原生构建与自测（MenuHost + HotkeyHost）
.\tools\build-menu-host.ps1
.\tools\build-hotkey-host.ps1
.\native\MenuHost.exe --self-test
.\native\HotkeyHost.exe --self-test

# 2. UI 契约与专项回归
python -m unittest tests.test_menu_ui_contract tests.test_render_mode tests.test_gradient_editor tests.test_shape_paint tests.test_batch_masks tests.test_legacy_preview tests.test_menu_responsiveness
node tools/test-shape-paint.cjs
```
- **实机验收（以 `0.4.481` 流畅度为基线，双核 `Below Normal` + 正常对照）**：
  - 从其他窗口切回 Photoshop → Caps 打开带草稿的叠加渐变 → 验证首个 `F`、`Z`、`R`、`Space`、退出角度输入框立即按 `F/Z/R/Space`、色标拖动、取消耗时与撤销恢复；
  - 分别在 4K/200% 与 1080p 工作区验证形状颜色、羽化/密度滑条拖动、表格输入/调列宽帧耗时与静止态 CPU 占用。

---

## Phase 4：文本外排覆盖扩展与原生 PDF 两阶段合并（中期架构，P2）

> **本批范围**：新/扩展 DirectWrite 轮廓提取、扩展 `backend/point_text_pdf.py` 适用范围、重构 `jsx/text_object.jsx` + `backend/text_object_native.py` 合并双 COM 阶段、合并 `text.split` 批量 `batchPlay`。

### P4-1 DirectWrite 轮廓提取替代 WPF 进程并扩展 `point_text_pdf.py`
- **目标**：把“改用自定义字距后的原生更新”（目前 **3.4–5.0s**）以及任意字体/混排点文字纳入快速外排路径，压缩至 **~0.9–1.2s**。
- **实施要点**：
  1. 复用 [native/FontSampleRaster.h](../native/FontSampleRaster.h) 已有的 DirectWrite 字体解析（含 `findPhotoshopFace()` 支持 PS 私有字体），通过 `IDWriteFontFace::GetGlyphRunOutline` 导出真实字形轮廓与度量。
  2. 扩展 [backend/point_text_pdf.py](../backend/point_text_pdf.py#L55-L121) 支持：任意已定位到的字体（不再限于 6 款硬编码常规体）、`tracking`、手动 `kerningRange`、粗斜体、多样式横向点文字运行。
  3. **严格守边界**：弯曲文字、竖排、复杂段落断行/东亚避头尾/标点挤压、缺字回退继续安全回落至 Photoshop 原生 PDF 路径；所有新增覆盖能力必须通过与 Photoshop 原生输出的逐像素比对和可编辑源回读验收后才放开。

### P4-2 合并 Photoshop 原生 PDF 两阶段 COM（`prepare` + `place`）为单次 COM 调用
- **目标**：为无法外排的段落文字和复杂排版降耗（**3.4–5.0s → ~1.8–2.5s**）。
- **实施要点**：
  1. 在 [backend/text_object_native.py](../backend/text_object_native.py#L138-L180) 与 [jsx/text_object.jsx](../jsx/text_object.jsx#L608-L908) 中，仿照现有 `hash_worker` 模式增加后台 `crop_worker` 线程：JSX 在单次 `DoJavaScript` 内导出原位临时 PDF 并撤销准备步骤后，通知 `crop_worker` 完成 `pypdf` 裁切、加锁与哈希，随后在同一 COM 调用内直接进入 `place` 阶段。
  2. 消除第 2 次 COM `DoJavaScript` 往返、消除更新时的重复 `before-current` 导出和 2–3 次重复全树 `proofStamp(true)`。
  3. 保持原位准备撤销校验、`suspendHistory` 一次撤销、失败回滚核验及 `before_render` 防篡改语义完整不变。

### P4-3 合并 `text.split` 串行 `batchPlay` & 解耦 `MenuTools` 只读请求
- **实施要点**：
  1. [uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L3587-L3646)：将 64 组拆分每组的多次独立 `batchPlay` 合并为批量描述符调用，并将完整 `stylesMatch` 校验收敛到每组落位后一次执行，预计可将低 CPU 64 组拆分（~55s）压降 **40–50%**。
  2. [backend/menu_tools.py](../backend/menu_tools.py#L37-L225)：不跨越 120s UXP `capture` 持有 `panel_lock`；在 `text.read` 返回后由后端立刻异步预启动 `text.canvas`（同时允许编辑草稿与本地 `text.preview` 不被背景读取阻塞）；优化 [generator/text-canvas/main.js](../generator/text-canvas/main.js#L106-L135) 的像素格式交接（直接交 BGRA 给 DX11 避免 JS 419 万像素逐像素交换）。

### Phase 4 门禁与验收命令
```powershell
python -m unittest tests.test_point_text_pdf tests.test_table_pdf tests.test_text_object tests.test_text_tools tests.test_menu_tools
node tools/test-text-tools.cjs
node tools/test-text-split.cjs
node tools/test-text-object-in-place.cjs
```
- **实机验收**：复用 [backend/text_object_acceptance.py](../backend/text_object_acceptance.py) 与 `0.4.531` 同款 72 / 300 dpi 隔离样本（含自定义字距、中英混排、多样式、段落文字、64 组拆分），核对逐像素差异、一次撤销、PSD 重开回读与耗时前后对照。

---

## 2. 给 Codex 的执行交接规范

1. **一次只推进一个 Phase（或其中一个独立子项）**，每完成一个 Phase 必须先跑通该 Phase 的所有自动化测试、原生构建和本机 Photoshop 隔离验收，再决定是否进入下一 Phase。
2. **完整构建与切换入口**：涉及 Python/JSX/UXP/原生任意改动后，按 [build-exe.ps1](../build-exe.ps1) 完成打包，正常退出旧后台并从桌面 Explorer 启动新入口，核对：
   - 运行中的 `151500px-menu.exe` 版本号、原生 `MenuHost.exe` / `HotkeyHost.exe` / `ControlHost.exe` 哈希一致；
   - 若改动了 `uxp/offline-probe/*`，更新插件并确认 Photoshop 实际加载了对应 UXP 版本；
   - 核对后台、`MenuHost`、`HotkeyHost` 与 Photoshop 均为一致的 Windows 完整性级别（`Medium`）。
3. **证据与基准留档**：每批将实测对比数据（正常 + 双核 `Below Normal`、样本尺寸/DPI、前/后中位数与 P95、失败/未知数）写入 `.runtime/` 独立目录，并在全部验收通过后按项目规则更新 [PERFORMANCE.md](../PERFORMANCE.md) 与发布流程；**未经实机复验的项目严禁标为通过**。
