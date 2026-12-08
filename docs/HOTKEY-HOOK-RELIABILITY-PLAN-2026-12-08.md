# 按键 Hook 反复失效：根因与修复计划

- **基线版本**：主程序 `0.4.619`／UXP `0.3.212`，流畅度基线 `0.4.481`
- **制定日期**：2026-12-08
- **状态**：已实施（`0.4.623` 落地 H-1–H-6 主体，`0.4.624` 补齐诊断页展示，`0.4.626` 补齐 H-3 经桌面 Explorer 普通权限重启按钮与父进程诊断；其中 H-4 渐变 `SetForegroundWindow` 保留 `!IsHungAppWindow` 防卡死守护以维持 `0.4.481` 首键 Z/F/R/Space 直达）。自动化测试与原生自检全部通过；第 6 节物理键盘长测矩阵仍待实机验收。
- **关联**：[Hook 迁移与验收](HOOK-COMPATIBILITY.md) · [输入法 Hook 稳健性计划](IME-HOOK-HARDENING-PLAN-2026-12-06.md) · [技术栈精简计划](TECH-STACK-SIMPLIFICATION-PLAN-2026-12-06.md)

---

## 0. 现有证据（2026-12-08 只读核查）

数据来自本机 `%LOCALAPPDATA%\PhotoshopMenu\service.log*`，覆盖 23:01–23:57。期间后台启动 4 次（23:01、23:16、23:29、23:48）。

| 项目 | 结果 |
| --- | --- |
| Caps 按下到达钩子 | 659 次，全部由本程序处理，没有一次放行给 Photoshop |
| 钩子续装 | 967 条健康上报，失败 0 次；324 次在输入期间按规则跳过 |
| 消息线程计时间隔 | 全部约 1000 ms，没有超过 1.5 s 的卡顿 |
| 本程序回调峰值 | 键盘最高 1221 µs，鼠标最高 1889 µs |
| `CallNextHookEx` 峰值（含后续其他软件的钩子） | 最高 93581 µs，另有多次 10–25 ms |
| 系统 Caps 状态被切换而钩子未收到 | 0 次 |
| 空闲但续装被持续阻止（≥6 s） | 0 次 |

**结论**：这段时间没有抓到钩子层面的失效现场。日志每 2 秒写一行健康状态，1 MB 就轮换，只能回看约一小时，事后无法定位间歇性失效。以下根因来自代码审查，仍需按第 6 节的验收复现确认。

## 1. 根因（按可能性排序）

### R1 丢失松键后状态卡住（最可能，未复现）

- [HotkeyHost.cpp:53-62](../native/HotkeyHost.cpp#L53-L62) 的 `reconcileModifiers` 只用系统状态校正 Shift／Ctrl／Alt，而且跳过已被本程序吞掉的修饰键。`Caps`、`F`、`LWin`／`RWin` 不在校正范围内。`modified()` 却包含 `held[91]`／`held[92]`。
- 一旦漏掉一次松键：
  1. [:1504](../native/HotkeyHost.cpp#L1504) 的 `renewalAllowed` 认为仍有键按住，[:2525](../native/HotkeyHost.cpp#L2525) 不再续装钩子。
  2. 下一次 Caps 按下被当作重复（`repeat=keys.physical[...]`），不触发动作，用户看到的就是“失效一次”。
- 常见触发场景：Win+L 锁屏、Ctrl+Alt+Del、UAC 安全桌面、远程会话切换或断开、睡眠唤醒、按键中途钩子被系统摘除。
- R1 和 R2 叠加时，钩子可能一直处于未续装状态，只能重启后台恢复。

### R2 Windows 静默移除钩子

- 微软文档：Windows 7 起，低级钩子回调超过 `LowLevelHooksTimeout` 会被系统**静默移除**，不通知应用。
- 本程序每秒续装一次，因此总在钩子链首，回调耗时会计入后续软件钩子的耗时（已观察到 93 ms）。
- 键盘钩子线程同时承担 WinEvent 焦点回调、250 ms／1 s 定时器和配置应用。焦点回调会调用 `photoshopProcessWindow`，可能执行 `OpenProcess`／`QueryFullProcessImageNameW`（[:733](../native/HotkeyHost.cpp#L733)、[:738](../native/HotkeyHost.cpp#L738)）。
- 键盘回调里同步调用 `SetForegroundWindow`（[:914](../native/HotkeyHost.cpp#L914)），跨进程调用可能阻塞。
- 现有续装是盲装：程序无法判断钩子是否已被移除，只能在空闲时定时重装。

### R3 进程完整性级别不一致（已有一次实证）

- 324 版本：HotkeyHost／MenuHost 为 Low，Photoshop 为 Medium，UIPI 拦截了发往 Photoshop 的按键。日志只有系统 Caps 状态变化，钩子回调收不到按键（[RELEASES.md](../RELEASES.md) 324 记录）。
- 产品运行时不检查 HotkeyHost 与 Photoshop 的完整性级别。后台显示 ready，Caps 完全无效。Photoshop 以管理员身份运行时同理。

### R4 前台切换后的首键放行

- [:592-599](../native/HotkeyHost.cpp#L592-L599) 的 `photoshopKeyScope`：前台 HWND 与快照不一致时返回 false，按键交给 Windows，同时请求消息线程刷新快照。
- 低级钩子调用会先于队列中的 WinEvent 或刷新消息处理，所以切回 Photoshop 或其浮动窗口后立即按的 Caps 可能被放行。表现为“第一次没反应、系统大写被切换，第二次正常”。今天的日志没有出现。

### R5 可诊断性不足

- 健康上报约 2 秒一行，挤占 `service.log`。失效事件没有独立的保留记录。
- Python 端只记录 `hook.health`（[desktop.py:530](../backend/desktop.py#L530)），没有“收不到按键”的监控，也不会据此自动恢复。HotkeyHost 进程存活时不会被重启。

---

## 2. 修复红线

1. 键盘回调内不新增阻塞调用：不打开进程，不调用 COM／UIA，不读写文件，不发 `SendMessage`，不分配大块内存。新增判断只读原子快照或已核验的缓存。
2. **不提升权限、不修改系统安全设置或 `LowLevelHooksTimeout`**。完整性级别不一致时只提示，并通过已验证的桌面 Explorer 入口以普通权限重启。
3. `Ctrl+Alt+CapsLock` 原样交给 Windows 和 Photoshop。输入保护、前台限制、IME 临时禁用和 F 线程内消费的现有规则保持不变。
4. HotkeyHost 保持独立进程，不并入 MenuHost。
5. 自动恢复不重发任何已提交且结果未知的 Photoshop 写入。重启热键进程只影响输入通道。

---

## 3. 实施阶段

### H-1 键状态自愈（解决 R1）

| 步骤 | 内容 | 位置 |
| --- | --- | --- |
| 1 | 新增 `reconcileTracked(now)`：空闲 ≥250 ms 时，用 `GetAsyncKeyState` 校正所有 `physical[]` 为 true 的键，包括 Caps、F、Win 和已吞掉的修饰键。系统确认松开时清除 `physical`／`held`／`consumed`，并对未完成的手势执行 `cancelGesture()`，发出 `HoldCancel`，不触发动作 | `KeyMachine`（[:46](../native/HotkeyHost.cpp#L46)）、续装定时器分支（[:2520](../native/HotkeyHost.cpp#L2520)） |
| 2 | 已吞掉的键不会进入 Windows 异步状态，改用已注册的原始输入（`RIDEV_INPUTSINK`）松键事件作为第二证据。[:787](../native/HotkeyHost.cpp#L787) 的 `WM_INPUT` 目前只处理 F，扩展为记录全部被跟踪键的松开 | `frameProcedure` |
| 3 | 收到 `WM_WTSSESSION_CHANGE`（锁屏、解锁、远程连接或断开）、`WM_POWERBROADCAST` 唤醒、`EVENT_SYSTEM_DESKTOPSWITCH` 时，立即清除全部键状态并续装钩子 | 主循环；在 `WTSRegisterSessionNotification` 中注册 |
| 4 | 每次自愈上报 `hook.reconciled`，包含键、原因和持续时长 | 健康上报 |

**专项**：自测新增“按下后丢失松键”“锁屏前按住 Win”“吞掉的 Ctrl 丢失松键”“自愈后下一次 Caps 正常触发”“真实按住期间不得误清除”等用例。

### H-2 钩子失聪检测与分级恢复（解决 R2，兜底 R1／R3）

| 步骤 | 内容 | 位置 |
| --- | --- | --- |
| 1 | 键盘回调递增原子计数 `hookKeySeq`。原始输入每收到一次按下，就登记当时的 `hookKeySeq` 和时间 | `keyboard()`、`frameProcedure` |
| 2 | 消息线程每 100 ms 检查一次：原始输入已登记按下且超过 150 ms，`hookKeySeq` 仍未变化，即判定钩子失聪。只统计非注入的物理按键 | 新增 `checkDeafness()` |
| 3 | 第一级：立即续装钩子（不受输入期间限制，失聪时旧钩子已失效），上报 `hook.deaf`，包含前台类名、PID、Photoshop 判定和持续时长 | 主循环 |
| 4 | 第二级：续装后 2 s 内再次失聪，退出码为 4。Python 记录原因后按现有流程重启 HotkeyHost（[desktop.py:444](../backend/desktop.py#L444)） | HotkeyHost、`desktop.py` |
| 5 | 第三级：60 s 内重启 3 次仍失聪，停止自动重启，转入 H-3 的完整性级别检查，并在托盘及后台状态显示“快捷键通道被系统阻止” | `desktop.py` |

**专项**：用测试开关模拟“原始输入到达而钩子不回调”，覆盖三级恢复、计数回落，以及真实快速连按时不误判。

### H-3 完整性级别检查（解决 R3）

| 步骤 | 内容 | 位置 |
| --- | --- | --- |
| 1 | 后台启动 HotkeyHost／MenuHost 后读取各自令牌的完整性级别（`TokenIntegrityLevel`），可参考 [tools/thread-f-probe.py:67](../tools/thread-f-probe.py#L67) 的实现，移入 `backend/process_integrity.py` | 新文件、`desktop.py` |
| 2 | 每次识别到 Photoshop 进程（及 H-2 第三级触发时）比较两者。HotkeyHost 低于 Photoshop 时，状态显示“快捷键程序权限低于 Photoshop，按键会被 Windows 拦截”，并给出“通过桌面重新启动后台”按钮 | `desktop.py`、管理窗状态 |
| 3 | 重启按钮通过桌面 Explorer 的 `Shell.Application`／`ShellExecute` 启动已核验的后台 EXE，沿用 AGENTS.md 已验证的入口，保留原数据目录。Photoshop 以管理员运行时只提示，不自动提权 | `photoshop_launch.py` 或新函数 |
| 4 | 诊断导出包含三方完整性级别和启动链父进程 | `diagnostics.py` |

### H-4 钩子线程减负（降低 R2 概率）

| 步骤 | 内容 | 位置 |
| --- | --- | --- |
| 1 | 把 WinEvent（前台、焦点）回调、250 ms Caps 采样、配置应用和缩略图观察移到独立的“控制线程”。钩子线程只运行 `GetMessage` 和两个低级钩子，并处理续装与失聪检测 | 主循环（[:2460-2571](../native/HotkeyHost.cpp#L2460-L2571)） |
| 2 | 两个线程通过现有的原子前台快照和 `PostThreadMessage` 交换数据。`config` 改为由控制线程发布的不可变快照（原子指针或 SRW 读锁），钩子线程只读 | `Config` 发布 |
| 3 | 键盘回调内的 `SetForegroundWindow`（[:914](../native/HotkeyHost.cpp#L914)）改为投递到控制线程执行，当前按键仍按原规则吞掉或放行 | `keyboard()` |
| 4 | 健康上报新增 `hook_thread_gap_ms`（钩子线程两次泵消息的最大间隔），与 `next_hook_peak_us` 一起区分本程序阻塞与后续钩子阻塞 | 健康上报 |

**专项**：自测覆盖线程间配置发布、渐变 F／Z／R／Space 抢前台、前台快照的顺序语义。原生自测同时跑正常与双核低优先级两档。

### H-5 首键补判（解决 R4）

- `photoshopKeyScope` 在快照不一致时补判一次：`photoshop(foreground) && photoshopProcessWindowFast(foreground)`，或 `menuWindow(foreground) && photoshopProcessWindowFast(target)`。只用窗口类名和已核验的 PID 缓存，不打开进程。补判成功即放行原规则；缓存未命中仍保守返回 false，并请求刷新。
- 专项：Alt+Tab 切回 Photoshop 后 0／20／50 ms 内按 Caps，在浮动面板、文档窗口和对话框之间切换，以及 PID 复用和 Photoshop 重启后的首键。

### H-6 诊断与日志（解决 R5）

- 健康上报改为“状态变化或异常时立即上报，平时每 30 s 一次”。异常包括续装失败、失聪、自愈、丢事件，以及回调或 `next_hook_peak` 超过 50 ms。
- 新增 `hook-events.jsonl` 环形文件，保留最近 500 条失聪、自愈、重启、完整性级别不一致和 Caps 被放行事件，不随 `service.log` 轮换。
- 后台“诊断”页显示最近一次失聪或自愈的时间和原因，并支持导出。

---

## 4. 实施顺序与发布

| 批次 | 内容 | 依据 |
| --- | --- | --- |
| 第 1 批 | H-1 ＋ H-6 | 改动小、收益最大，先补上证据 |
| 第 2 批 | H-2 ＋ H-3 | 依赖 H-6 的事件记录 |
| 第 3 批 | H-5 | 独立、低风险 |
| 第 4 批 | H-4 | 线程结构改动，回归面最大，放在有失聪数据之后 |

每批按 AGENTS.md 闭环：专项 → 构建 → 更新本机实际后台和 HotkeyHost → 核对版本与三方完整性级别 → 真实 Caps 验收 → 按发布规则统一推送。

## 5. 不做的事

- 不用 `RegisterHotKey` 或改键驱动替代低级钩子，因为两者都做不到按前台与输入状态有条件吞键。
- 不修改注册表 `LowLevelHooksTimeout`，不要求以管理员身份运行，不关闭安全软件。
- 不取消定时续装。失聪检测上线并取得数据后，再评估是否降低续装频率。

## 6. 验收矩阵

| 场景 | 通过标准 |
| --- | --- |
| Win+L 锁屏后解锁，立即按 Caps | 第一次即唤出菜单；日志有 `hook.reconciled`，原因为 session |
| 按住 Caps 时 Ctrl+Alt+Del 后取消、触发 UAC 后取消 | 回到 Photoshop 后第一次 Caps 正常，不出现卡在长按 |
| 按住 Win 时锁屏 | 解锁后 Caps 和 Caps 组合键正常，`modified()` 不残留 |
| 模拟钩子失聪（测试开关） | 150–250 ms 内续装，下一次按键恢复；重复失聪时进入第二、三级并有记录 |
| Low 完整性启动后台（受限启动链） | 状态和托盘明确提示，经桌面重启后为 Medium 且 Caps 可用 |
| Alt+Tab 切回 Photoshop 后立即按 Caps、在浮动面板之间切换 | 不放行给 Photoshop，系统大写状态不变 |
| 渐变叠加编辑中按 F／Z／R／Space（H-4 后） | 首键响应与 0.4.481 基线同口径对照，不退化 |
| 正常与双核低优先级各一轮连续 30 分钟操作 | 失聪、自愈、重启、丢事件数量如实记录；`hook_thread_gap_ms` 与回调峰值不高于基线 |
| `Ctrl+Alt+CapsLock`、输入框和重命名中的 Caps、中文输入法 | 行为与现状一致 |

实体键盘与合成输入分开记录。睡眠唤醒、远程会话和其他电脑未实测的部分单独列为待验，不标为通过。
