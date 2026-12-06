# 输入法 Hook（IMM32 / TSF 临时禁用）稳健性重构实施计划

- **基线版本**：主程序 `0.4.531` / UXP `0.3.164`（历史修复基线 `0.4.456`）
- **制定日期**：2026-12-06
- **实证来源**：`.runtime/ime-456/first-key.jsonl`、`.runtime/hook-return/policy-trace.json` & `current.json` & `live.jsonl`、`tools/ime-probe/results/REPORT.md`、`tools/ime-probe/results/q7/REPORT-Q7.md`、`.runtime/ime-312/REPORT-stage2.md`
- **关联计划**：[CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md](CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md) · [CORE-TOOLS-UI-UX-PLAN-2026-12-06.md](CORE-TOOLS-UI-UX-PLAN-2026-12-06.md)
- **面向对象**：供 Codex 按阶段闭环实施、构建、单元测试与 Photoshop 24.0.1 实机压力验收。

---

## 0. 不可违反的产品红线与安全约束

1. **保留当前中文输入法，严禁以切换键盘布局替代**：
   - 必须在 Photoshop 非输入区域**临时禁用 IME**（保留用户选定的中文输入法与 HKL），进入画布文字编辑、图层重命名、数值输入框、保存/搜索对话框时**恢复原先可用状态**。
   - **严禁**使用 `WM_INPUTLANGCHANGEREQUEST` 切换美式英文键盘布局来替代临时禁用。
2. **手动切换中文不等于关闭保护**：
   - 在已核验的 PS 非输入区域内，用户手动按 `Shift` / `Ctrl+Space` 或任务栏切回中文输入法时，保留其所选输入法/布局，但不得让非输入区永久让行至下一轮编辑。
   - 必须核对当前真实 TSF 上下文与实际禁用值，**严禁**在 `ITfContext == nullptr` 或持有过期指针时假报已保护。
3. **保护范围与只读观察边界**：
   - 保护仅限 Photoshop 前台非输入区域，绝不修改其他应用的输入法状态；`Ctrl+Alt+CapsLock` 保持原样透传给 Windows 和 Photoshop。
   - 对只读工具观察记录（`input-tool-pending.json`）的解毒释放，严格遵守 `AGENTS.md` 中的“本机只读状态观察归档释放规则”：完整归档旧身份、请求、响应与诊断证据，保留原记录为“未知”，确认旧生产者已退出或无效后再释放读取槽位，**不重发原观察、不伪造终态**。
   - 对原生 IME 写入/恢复异常沿用“原生 IME 未知正常退出例外”，不伪造恢复成功，不向文档写入路径扩散。

---

## 1. 阶段总览与依赖顺序

| 阶段 | 主题 | 涉及核心文件 | 解决的核心故障 |
| --- | --- | --- | --- |
| **IME-1** | `InputContextTsf` + `InputContext.cpp` 底层自愈与时序重构 | `native/InputContextTsf.h`, `native/InputContext.cpp`, `backend/input_context.py` | 消除切回 PS 首键被吞（null-TSF 假阳性 + 切回空窗）、消除 TSF `restore()` 永久僵尸锁死（8,123 次重试）、消除 7 标签页上限与手动 `Shift`/换同语言 IME 漏防 |
| **IME-2** | 窗口保护范围重构 + `canvasTextEditing` 状态机重写 | `native/InputContext.cpp`, `native/InputContextFrame.h`, `backend/input_method.py`, `backend/input_tool.py`, `uxp/offline-probe/main.js` | 消除点浮动文档/其他面板失效、消除双击画布/空格平移误入、消除鼠标点 `✓`/切图层永久卡死、覆盖 4 种文字工具、消除点画布打不出中文的 500–1500 ms 盲区、消除 `compositionActive` 粘滞 |
| **IME-3** | 后端编排解毒、去重与最小故障黑盒 | `backend/input_tool.py`, `backend/input_method.py`, `backend/input_focus.py`, `backend/desktop.py`, `native/HotkeyHost.cpp`, `backend/input_service.py` | 消除 `input-tool-pending.json` 永久毒化卡 `unknown`、消除 `focus_policy` 脑裂、合并双 UIA/重复轮询、清理废弃 `verify_reply` 与残损 `InputService` 探测、补齐可定位根因的环形黑盒 trace |

---

## IME-1：底层 TSF/IMM 监听重构、事后复核与僵尸锁死根治

### I1-1 将 TSF 线程级监听与单次上下文禁用解耦，修复 null-context 假阳性
- **故障实证**：`.runtime/ime-456/first-key.jsonl` 显示 `focus: "PSViewC"`、`reason: 2`、`residual: false`、`tsf_disabled: false`，首个 `M` 键被中文输入法拦截。
- **问题根因**：
  - [native/InputContextTsf.h](../native/InputContextTsf.h#L104-L119)：`start()` 在 `current(&thread)` 返回 `nullptr` 时于第 106 行直接 `return true`，**未激活 TSF 客户端、未注册 `ITfThreadMgrEventSink`、未注册 `ITfInputProcessorProfileActivationSink`**。
  - [native/InputContextTsf.h](../native/InputContextTsf.h#L92-L103)：`currentDisabled()` 在 `!context` 时返回 `focused == nullptr`（为 `true`），而在 `context != nullptr` 时也把 `!focused` 判作 `same = true`，彻底掩盖了 TSF 尚未禁用或焦点已漂移的事实。
  - [native/InputContextTsf.h](../native/InputContextTsf.h#L38)：`OnChange` 仅监听当前单上下文的 `GUID_COMPARTMENT_KEYBOARD_DISABLED`，未监听线程级 `GUID_COMPARTMENT_KEYBOARD_OPENCLOSE`（`Shift` 切中英文）。
- **实施步骤**：
  1. **分离生命周期为两层**：
     - **常驻观察层（`watchThread()` / `unwatchThread()`）**：在 `attach()` 成功且 `focusPolicy` 开启时，通过 `TF_GetThreadMgr(&threadMgr)` **立即**常驻注册 `ITfThreadMgrEventSink`（捕获 `OnSetFocus`、`OnPushContext`、`OnPopContext`）与 `ITfInputProcessorProfileActivationSink`（捕获微信/搜狗/微软拼音等同语言 TIP 切换），并监听线程级 `GUID_COMPARTMENT_KEYBOARD_OPENCLOSE`（若当前 `ITfThreadMgr` 支持 `ITfCompartmentMgr`）。即使当前 `GetFocus()` 为 `NULL`，观察层也始终在线。
     - **上下文禁用层（`disableCurrentContext()` / `restoreContext()`）**：专门负责对当前真实存在的 `ITfContext` 读写 `GUID_COMPARTMENT_KEYBOARD_DISABLED` 并注册该上下文的 `ITfCompartmentEventSink`。
  2. **修正 `currentDisabled()` 与状态报告**：
     - 显式区分三个状态：`DisabledVerified`（当前存在 `focused` 上下文且已核验 `KEYBOARD_DISABLED == 1`）、`NoTsfContext`（当前 `focused == nullptr`，已挂线程级 `OnSetFocus/OnPushContext` 监听待命）、`NotDisabled`（当前存在 `focused` 上下文但与已禁用上下文不一致或值不为 `1`）。
     - `tsf_disabled` 仅在 `DisabledVerified` 时为真；`policy_residual` 在 `NotDisabled` 时必须为真（不再被 `!context` 假阳性掩盖）。
  3. **修复部分失败残留**：[native/InputContextTsf.h](../native/InputContextTsf.h#L110) 将 `changed = true` 移到 `keyboard->SetValue(client, &value)` 成功之后，避免中途失败留下半初始化状态。

### I1-2 消除 `WH_CALLWNDPROC` 抢跑 CUAS 的时序空窗（事后复核机制）
- **问题根因**：
  - [native/InputContext.cpp](../native/InputContext.cpp#L261-L264)、[native/InputContext.cpp](../native/InputContext.cpp#L732-L760)：`WH_CALLWNDPROC` 在 `DefWindowProc` / CUAS（`msctfime.ime`）处理 `WM_SETFOCUS`、`WM_ACTIVATE`、`WM_INPUTLANGCHANGE`、`WM_IME_SETCONTEXT(TRUE)` **之前**运行；且 `disableFocus()` 在 `changing = true` 下调 `ImmAssociateContext(window, nullptr)` 时丢弃了 CUAS 同步触发的 TSF 回调（第 130 行）。
  - 切回 PS 时，`WM_ACTIVATE`（第 739–753 行）仅处理 `canvasTarget(GetFocus())`，跳过 `root`、图层面板与浮动文档，形成 0–100 ms 真空期。
- **实施步骤**：
  1. 在 `WM_SETFOCUS`、`WM_ACTIVATE`（激活 PS）、`WM_INPUTLANGCHANGE`、`WM_IME_SETCONTEXT`（`wParam == TRUE`）以及 TSF `OnSetFocus` / `OnPushContext` / `OnActivated` / `OPENCLOSE OnChange` 触发时：
     - 先做当前同步保护（若目标已是受保护非输入窗口且不在文字编辑/组合态）；
     - 同时通过单次合并的 `PostMessageW(control, recheckMessage, ...)`（排在当前 `DefWindowProc` 完成之后、并配合 16 ms 一次短校验定时器兜底）执行**消息后复核**，确保 CUAS 建立新 `ITfContext` 或切换完新输入法后在下一帧前完成 TSF 禁用。
  2. 将 `WM_ACTIVATE` 的切回检查范围由 `canvasTarget(target)` 扩展为所有 `protectedFocus(target)`（覆盖 `root`、画布、图层面板、浮动文档），并在 `GetFocus() == NULL` 且 `GetForegroundWindow() == root` 时同样安排立即事后复核。
  3. 对齐 [native/InputContext.cpp](../native/InputContext.cpp#L234-L239) `policyTsfForeground()` 与 `policyForeground()`：在 `MenuHost` 交还焦点给 PS 的过渡瞬间允许进入复核，避免漏挂 TSF 保护。

### I1-3 根治 `InputContextTsf::restore()` 永久僵尸锁死、扩容 `focusEntries` 与修复重入
- **故障实证**：`.runtime/hook-return/policy-trace.json` 记录了 **8,123 次**连续 `PolicyOff` 重试，新后台全部报 `RuntimeError` 锁死直到重启 PS。
- **问题根因**：
  - [native/InputContextTsf.h](../native/InputContextTsf.h#L127-L171)：旧 `ITfContext` 被 PS/CUAS 销毁返回 `E_UNEXPECTED` / `TF_E_DISCONNECTED` 后，`restoreValue()` 返回 `false`，`restore()` 在第 156 行提前退出，跳过所有 `UnadviseSink`、`Deactivate()` 与 `Release()`；第 160 行 `profileCookie` 同样未容忍 `E_UNEXPECTED`。
  - [native/InputContext.cpp](../native/InputContext.cpp#L521)、[native/InputContext.cpp](../native/InputContext.cpp#L623)、[native/InputContext.cpp](../native/InputContext.cpp#L791-L792)：`policyRestoreFailed` 阻断 `DestroyWindow(control)`，导致旧控制窗常驻并拒绝新后台附着。
  - [native/InputContext.cpp](../native/InputContext.cpp#L81)：`focusCapacity = 8` 且永不淘汰旧文档标签；第 250–269 行 `disableFocus()` 跨 COM/Imm 调用缓存局部 `index` 存在重入越界风险；第 626–638 行 `WM_DESTROY` 与第 806–812 行 `attach()` 未清零全局状态与窗口属性。
- **实施步骤**：
  1. 重写 `InputContextTsf::restore(bool forceRelease = false)`：
     - 当 `GetCompartment` / `GetValue` / `ClearCompartment` 返回 `E_UNEXPECTED` 或 `TF_E_DISCONNECTED`（上下文对象已被销毁）时，判定该上下文已随宿主消失、记录 trace 码（区分“正常恢复”与“上下文已销毁释放”），**继续执行完**全部 `UnadviseSink`（容忍 `CONNECT_E_NOCONNECTION` 与 `E_UNEXPECTED`）、`Deactivate()` 和 COM `Release()` 并清零指针，绝不泄漏或死循环。
     - 即使真遇到其他意外失败，也限定 `WM_TIMER` 下的 `PolicyOff` 重试次数（例如最多 5 次 / 3 秒）后归档状态并允许销毁控制窗，防止永久锁死后续后台；并在 `WM_DESTROY` 与 `attach()` 彻底重置全部全局标志与 `RemovePropW` 清理窗口属性。
  2. 将 `focusCapacity` 从 `8` 扩至 `64`，并在 `disableFocus()` 与 `verifyContext()` 中自动淘汰 `!IsWindow(entry.window)` 以及最久未聚焦的非当前标签项（淘汰前先恢复其原 HIMC）；若原 HIMC 已失效且需恢复时，安全使用 `ImmAssociateContextEx(hwnd, nullptr, IACE_DEFAULT)`。
  3. 消除 `disableFocus()` 的 `index` 重入隐患：在 `ImmAssociateContext` 失败分支通过 `focusIndex(window)` 重新查找索引，不依赖跨 COM 调用前缓存的局部下标；且 `ImmAssociateContext` 失败时同步回退本次新加的 TSF 禁用。
  4. 修复 [backend/input_context.py](../backend/input_context.py#L50-L56) `self.hooks` 随 PS 重启泄漏旧 `HHOOK`：在新进程附着或检测到旧 `(pid, thread)` 退出时及时 `UnhookWindowsHookEx` 并清理字典。
  5. 优化 UI 线程钩子性能：[native/InputContext.cpp](../native/InputContext.cpp#L89-L110) 缓存 `ownMenu` 判定结果（按 HWND/进程 PID 轻量判定，避免每条消息 `WaitForSingleObject`）；[native/InputContextFrame.h](../native/InputContextFrame.h#L9-L28) 缓存 `frameLayerList` 判定结果（按 HWND + `GetTickCount64()` TTL 250 ms 或窗口销毁失效），避免每次点击/按键同步 `EnumChildWindows` 256 个子窗。

---

## IME-2：窗口范围重构与 `canvasTextEditing` 状态机重写

### I2-1 从“窄白名单”升级为“明确输入黑名单 + 全非输入 PS 保护”
- **问题根因**：[native/InputContext.cpp](../native/InputContext.cpp#L220-L228) 的 `protectedFocus()` 与第 303–308 行的 `canvasTarget()` 仅覆盖主窗直系 `PSViewC` 和硬编码 PS 24.0.1 ID 的图层面板，导致浮动文档（`OWL.DocumentWindow` → `PSViewC`）以及属性、颜色、工具栏等非输入 OWL 面板点击后直接恢复中文输入法。
- **实施步骤**：
  1. 在 `InputContext.cpp` 中封装 `isExplicitTextInputWindow(HWND window)`：识别明确需要输入法的控件——`Edit`、`RichEdit*`、`ComboBox`（及其子 Edit）、位于模态对话框（`#32770` / `PSFloatC` 对话框类）内的输入控件、带活动 Win32 光标（`GUITHREADINFO::hwndCaret == window`）的窗口，以及 UXP/CEF 面板内部输入态（若焦点落在网页/Chrome 容器类上保守放行）。
  2. 扩展 `canvasTarget(HWND window)`：支持主窗口 `root` 下的 `PSViewC` **以及**属于同一 PS 进程的浮动文档 `OWL.DocumentWindow` 下的 `PSViewC`（同时排除图层列表与其他浮动对话框 `PSFloatC`）。
  3. 扩展 `protectedFocus(HWND window)`：对同 PS 进程内、非 `isExplicitTextInputWindow` 的 `root`（`Photoshop`）、`canvasTarget`、图层面板 `PSViewC` 及纯容器类非输入 OWL 窗口（`OWL.Document`、`OWL.DocumentWindow`、`OWL.Dock`、`OWL.Palette`、`OWL.TabPane`、`OWL.ControlBar`、`OWL.ApplicationBar`）保持保护；一旦焦点切入 `isExplicitTextInputWindow`（如重命名 `Edit`、羽化/不透明度数值框、保存对话框），立即 `restoreFocus(PolicyRestoreOther)` 恢复中文输入法。

### I2-2 重写 `canvasTextEditing` 进出条件，覆盖 4 种文字工具并消除卡死与盲区
- **问题根因**：
  - 误入：[native/InputContext.cpp](../native/InputContext.cpp#L699-L700) 无条件响应任意工具的 `WM_LBUTTONDBLCLK`，且 `WM_LBUTTONDOWN` 未排除 `Space`（平移）与 `Ctrl`/`Alt` 修饰键。
  - 退不出：[backend/input_method.py](../backend/input_method.py#L325-L336) 在 `canvas_modal_seen == True` 后，用户用鼠标点选项栏 `✓` 或点图层退出打字但仍停在文字工具时，两个条件均不满足导致永不发 `canvas_correct(False)`；[uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L80) 与 [backend/input_tool.py](../backend/input_tool.py#L163) 硬编码 `tool === 'txBx'` 遗漏竖排与蒙版文字工具。
  - 点画布打不出中文：[native/InputContextFrame.h](../native/InputContextFrame.h#L41-L43) 按 `T` 清零 `typeToolActive` 且仅宽限 500 ms，而 [uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L58) 有 1500 ms 去重静默，导致 500–1500 ms 盲区；`InputContext.cpp:534` 用严格 `>` 丢弃同毫秒回执。
  - 晚到 `enter` 反向重开：[native/InputContext.cpp](../native/InputContext.cpp#L354-L365) 在切入隐藏 `Edit` 时误把 `canvasExitWallMs` 设在编辑开始时刻，导致晚到的 UXP `enter` 事件在编辑结束后又把 `canvasTextEditing` 置回 `true`。
  - 组合态粘滞：[native/InputContext.cpp](../native/InputContext.cpp#L679-L689) 未限域 `WM_IME_STARTCOMPOSITION`，漏掉 `ENDCOMPOSITION` 或 `IMN_CLOSECANDIDATE` 会永久堵死 `Esc`/`Ctrl+Enter` 退出。
- **实施步骤**：
  1. **收紧画布进入条件（`InputContext.cpp:699-702`）**：
     - 排除 `GetKeyState(VK_SPACE) < 0`（抓手平移）、`control`、`alt`；
     - `WM_LBUTTONDBLCLK` 仅在 `(typeToolActive || frameTypePending())` 时立即进入 `canvasEntry`，避免画笔/移动/缩放工具双击画布误开输入法（双击文字层且当前非文字工具的场景由 UXP `toolModalStateChanged` 立即纠偏进入）。
  2. **修复 `InputContextFrame.h` 按 `T` 与时间戳比较**：
     - 在非输入区按裸 `T` 键时，将 `typeToolActive` **乐观置为 `true`**（并记录 `frameTypeUntil = now + 2000`），按其他非文字工具键（`V/M/B/...`）时置 `false`；同时将 `InputContext.cpp:534` 的 `stamp > toolIntentWallMs` 改为 `stamp >= toolIntentWallMs`。
     - 在 [uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L58) 中，将 `input-tool-state.json` 的同态去重静默时间从 `1500 ms` 缩减到 `400 ms`，并在收到工具切换或模态变化通知时立即刷新写入（绕过去重）。
  3. **全覆盖 4 种文字工具 + 修复 `canvas_tick()` 鼠标提交死锁**：
     - 在 [uxp/offline-probe/main.js](../uxp/offline-probe/main.js#L80) 与 [backend/input_tool.py](../backend/input_tool.py#L163) 中，将 `tool === 'txBx'` 扩展为覆盖横排、竖排、横排蒙版、竖排蒙版全部 4 种文字工具 ID（先实测确认 PS 24.0.1 `toolModalStateChanged` 中四种工具的实际 `tool.id` / `classID` 并写入白名单集合）。
     - 修复 [backend/input_method.py](../backend/input_method.py#L325-L336)：当 `editing == True` 且收到更新鲜的 `tool_state` 报告 `isModal is False`、且非组合态时，**只要满足以下任一条件即下发 `canvas_correct(False)`**：
       - ① `self.canvas_modal_seen` 曾为 `True`（明确表示刚从文字模态退出，哪怕当前仍是文字工具！）；
       - ② `isinstance(classID, str) and not type_tool(classID)`（已切离文字工具）；
       - ③ `sample.get('canvas_entry_pending')` 且持续超过 `0.8s` 仍未进入模态（假进入超时回收）；且不强依赖 `sequence > canvas_entry_tool_seq` 阻塞超时回收（只要拿到了时间晚于 `canvas_entry_wall_ms + 400ms` 的有效新鲜 `isModal is False` 快照即可回收）。
     - 修复 [backend/input_method.py](../backend/input_method.py#L344-L350) 漏进入纠偏：只要 `tool_state.get('isModal') is True and type_tool(classID) and not editing`，即使没有单独的 `canvas_modal_state` 事件，也允许发 `canvas_correct(True)` 补救。
  4. **彻底消除 `compositionActive` / `candidateLists` 粘滞与 `canvasExitApply` 半失败**：
     - [native/InputContext.cpp](../native/InputContext.cpp#L679-L689)：`WM_IME_STARTCOMPOSITION` 仅在 `canvasTextEditing && canvasTarget(event.hwnd)` 时置 `compositionActive = true`；在 `compositionBusy(focus)` 中增加实时核验：若 `compositionActive` 或 `candidateLists` 非零，用 `ImmGetContext` + `ImmGetCompositionStringW(ctx, GCS_COMPSTR, nullptr, 0)` 及 `InputContextTsf::composition()` 交叉确认，若两者均明确空闲则自动自愈清零并记 trace。
     - `canvasExitApply()`（:331-348）中先清 `canvasTextEditing = false; entryPending = false;`，再执行 `disableFocus()` + 安排事后复核，绝不因单次 TSF 瞬态失败而把 `canvasTextEditing` 永久留在 `true`。
     - 切到隐藏 `Edit` 时区分“进入子编辑窗”与“退出文字编辑”，防止晚到的 UXP `enter` 在真正退出后反向置回 `canvasTextEditing = true`。

---

## IME-3：后端解毒、状态机收拢与最小故障黑盒

### I3-1 解毒 `input-tool-pending.json` 与修复时钟偏差误判
- **故障实证**：`.runtime/hook-return/current.json` & `live.jsonl` 中，`input-tool-pending.json` 报 `original-readonly-envelope-unavailable` 后永久锁死 `InputFocus` 为 `unknown`。
- **实施步骤**：
  1. [backend/input_tool.py](../backend/input_tool.py#L72-L99)：严格按 `AGENTS.md` 只读观察归档释放规则修改 `retire_previous()`——当原 `input-tool-pending.json` 属于已结束的旧 PS 会话或已超时（> 5s），即使旧 `input-tool-request.json` 已被覆盖缺失，也完整归档 `input-tool-pending.json` 与当前 `probe-last.json` 诊断证据到 `.runtime/ime-readonly-archive/`（保留原观察“未知”记录），再移除过期 `input-tool-pending.json` 释放槽位，**不重发原请求、不伪造终态**。
  2. [backend/input_tool.py](../backend/input_tool.py#L318)：将严格 `stamp > time.time()*1000` 放宽为 `stamp > time.time()*1000 + 250`（兼容 JS `Date.now()` 与 Python `time.time()` 毫秒取整偏差），并确保任何抛错分支都正确清理或归档不再有效的只读 pending。

### I3-2 修复 `focus_policy` 脑裂、合并双 UIA / 重复轮询并清理死代码
- **实施步骤**：
  1. **修复脑裂与返回类型 Bug**：
     - [backend/input_method.py](../backend/input_method.py#L405)：修复 `sync_focus_policy()` 返回 `bool` 而非 `sample` dict 的错误。
     - [backend/input_method.py](../backend/input_method.py#L414-L425)：当原生已开启 `focusPolicy`（`status & 0x100`）但存在瞬态 `policy_residual`（`0x200`）时，保持 `self.focus_policy = True` 并记录 `policy_residual=True` 触发受控复核，保证 `canvas_tick()`、`type_tool` 推送及退出时的 `stop_focus_policy()` 正常执行，不再每 50 ms 空转重发 `set_policy(True)`。
  2. **合并双 UIA 客户端与减少 `unknown` 抖动**：
     - 在 [backend/input_focus.py](../backend/input_focus.py) 与 [backend/input_method.py](../backend/input_method.py) 之间共享同一份带短 TTL（如 80 ms）的只读焦点/UIA 快照，消除两线程各自跑 500 ms 超时 MTA UIA 客户端并争抢 `ToolObservation.lock` 的问题。
     - 当 `focus_policy == True` 时，`InputMethod.run()`（:511-643）跳过不再使用的旧版 `ImePolicy` 租约与冗余 UIA 轮询；缩减切出外部应用后的唤醒延迟（依赖 WinEvent 立即 `wake.set()` 唤醒，避免 2 秒睡眠滞后）。
  3. **清理已退役的死链路**：
     - 清理 [native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L26)（及 `:904, 1202-1218`）中从未被读取的 `imeReady / imeRoot / imeFocus / imeEpoch` 及 Python 侧废弃的 `verify_reply` 残留；
     - 在 [backend/input_context.py](../backend/input_context.py#L30-L39) 中移除默认尝试接管残损 `InputService.dll` 的自动路径（明确统一使用进程内 Hook 通道，保留显式诊断或卸载旧注册的清理入口，避免 `controlMessage == 0` 导致静默失灵）。

### I3-3 最小可观测黑盒（用于长时稳定性追踪）
- 在 `InputContext.cpp` 的有界环形 trace（不记录任何正文或候选字）中补充字段：`tsf_state`（`DisabledVerified / NoTsfContext / NotDisabled`）、`tsf_sinks_advised`、`openclose_val`、`focus_class_hash`、`canvas_editing_reason`、`composition_healed`。
- 暴露到现有只读诊断接口，后续任何一次偶发拦截都能在单份 trace 内直接还原毫秒级因果链。

---

## 2. 自动化门禁与构建命令

每完成一个阶段（`IME-1` → `IME-3`），必须依次跑通以下门禁：

```powershell
# 1. 构建原生 InputContext.dll 与 HotkeyHost.exe
.\tools\build-input-context.ps1
.\tools\build-hotkey-host.ps1
.\native\HotkeyHost.exe --self-test

# 2. 输入法与热键全套 Python 专项测试
python -m unittest tests.test_input_context tests.test_input_method tests.test_input_focus tests.test_input_tool tests.test_input_canvas tests.test_input_language tests.test_caps_input tests.test_preview_input_guard

# 3. UXP 与菜单读取防回归专项
node tools/test-menu-context-slow.cjs
node tools/test-uxp-file-probe.cjs
```

> **注意**：改动 `InputContext.cpp` 后须同步更新/扩充 [tests/test_input_context.py](../tests/test_input_context.py) 与 [tests/test_input_method.py](../tests/test_input_method.py)，重点覆盖：
> - `InputContextTsf` 在 `GetFocus() == nullptr` 时常驻线程监听在线且不假报 `tsf_disabled=True`；
> - `InputContextTsf::restore()` 遇到 `E_UNEXPECTED` / `TF_E_DISCONNECTED` 后完整释放 COM/sink 且允许销毁控制窗；
> - `focusEntries` 超过 8 个窗口（如 12 个标签页）正常轮转不失效；
> - `canvas_tick()` 在“鼠标点 ✓ 提交但仍停在文字工具”时正确下发 `canvas_correct(False)`；
> - `input-tool-pending.json` 旧会话残留按只读归档规则释放且不重发原请求。

---

## 3. Photoshop 24.0.1 实机 6 组压力验收矩阵

每次打包（`build-exe.ps1`）并切换本机运行入口（核对主程序版本、新 `InputContext.dll` 哈希、UXP 实际加载版本及 `Medium` 完整性级别）后，**先双逻辑处理器 + `Below Normal` 优先级，再正常配置**，保留中文输入法（如微软拼音中文态，禁止切换美式英文布局），在隔离文档上连续验证以下 6 组场景：

| 编号 | 实机验收场景 | 样本次数 | 通过标准 |
| --- | --- | --- | --- |
| **S1** | **切出再切回首键**：切到外部应用停 0.35s / 2s，再点回 PS（分别覆盖停靠画布、图层面板、浮动文档 `OWL.DocumentWindow`），50–80 ms 内立即按 `M` / `B` / `V` / `F` | 每配置 20 轮 | 0 次中文候选框拦截；工具正确切换；trace 确认 `tsf_disabled` 或 `NoTsfContext+HIMC=NULL` 且无 `residual` |
| **S2** | **画布文字编辑完整往返**：按 `T`（及鼠标点工具栏文字图标）→ 点击画布 → 中文拼音上屏 → 分别用 `Ctrl+Enter`、`Esc`、点选项栏 `✓`、点图层面板结束 → 立即按 `M` / `V` | 每种退出各 5 轮（共 20 轮） | 每次均正常上屏中文（无点画布打不出中文）；4 种退出后首个快捷键 100% 生效 |
| **S3** | **竖排与蒙版文字工具**：切换竖排文字工具、蒙版文字工具重复“点画布中文上屏 → 提交 → 立刻按快捷键” | 每配置各 5 轮 | 正常输入中文，退出后不再永久滞留 `canvasTextEditing=true` |
| **S4** | **手动切中英文 & 换输入法**：在 PS 非输入画布按 `Shift` / `Ctrl+Space` 或切其他中文输入法，立即按 `M` / `B` | 每配置 10 轮 | 保留用户所选输入法不切英文布局；非输入区快捷键不被拦截；随后进入重命名/文字仍可打中文 |
| **S5** | **非画布输入控件往返**：图层重命名、不透明度/羽化数值框、保存对话框输入中文 → 回车/Esc 退出 → 立即按 `M` / `V`；另测画笔/移动工具**双击画布**与文字工具下 **`Space` 拖动平移** | 每配置 10 轮 | 输入框内正常中文组字；退出后快捷键立即恢复；双击画布/空格平移不误锁 `canvasTextEditing` |
| **S6** | **多标签页 & 后台热重启**：同时打开 10 个隔离 PSD 标签页来回切换测试保护；随后正常退出并重启后台服务（不重启 PS） | 每配置 1 轮 | 第 8–10 个标签页保护不失效；重启后台后无需重启 PS 即可无报错重新附着且 `focus_policy: true` |

所有实测日志、失败次数、首次偏离事件与资源恢复核验写入 `.runtime/ime-hardening/`，未覆盖的第三方输入法（微信/搜狗/小狼毫）或其他 PS 版本在交付说明中如实列为待验。
