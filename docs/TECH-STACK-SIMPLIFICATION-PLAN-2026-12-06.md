# 技术栈精简与模块化架构演进计划（保留 Python + 纯 C++17 单 UI + 模块化宿主层）

- **基线版本**：主程序 `0.4.531` / UXP `0.3.164`（流畅度基线 `0.4.481`）
- **制定日期**：2026-12-06
- **架构决策结论**：
  - **坚定保留**：**Python 3.11**（状态机、安全校验、PDF/XMP 编排、更新管理与 80+ 套单测）、**C++17**（唯一桌面原生 UI / DirectWrite / 键鼠钩子 / IME 进程内 Hook）、**UXP**（PS 主力执行层，短期保留兼容 PS 24.0.1 所需的精简 JSX、Generator 与 `filter_install` 诊断滤镜）。
  - **坚决淘汰**：**C# / .NET Framework 4.x（`ControlHost.exe` WinForms + WPF）**、**`InputService.dll`**（失效 TSF TIP）、**`msedge.exe` 无头浏览器 PDF 渲染**、**残留 WebView2 DLL**、**重复的 `frontend/` SolidJS+Vite+npm 管理前端**（先迁入原生 ImGui 管理窗再下线），以及**双 `MenuHost.exe` 子进程**。
  - **不做的事**：不重写 Python 后台、不把 C++ 改写为 Rust（避免撞墙 Dear ImGui / DirectWrite / Adobe C++ SDK 生态并引入高回归风险）。
- **关联计划**：[CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md](CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md) · [CORE-TOOLS-UI-UX-PLAN-2026-12-06.md](CORE-TOOLS-UI-UX-PLAN-2026-12-06.md) · [IME-HOOK-HARDENING-PLAN-2026-12-06.md](IME-HOOK-HARDENING-PLAN-2026-12-06.md) · [CORE-TOOLS-WORKFLOW-UPGRADE-PLAN-2026-12-06.md](CORE-TOOLS-WORKFLOW-UPGRADE-PLAN-2026-12-06.md)

---

## 0. 精简红线与迁移原则（先替代验证，再删除旧组件）

1. **零功能丢失原则**：每淘汰一个组件前，其替代实现必须先通过全部等价单元测试、原生自测与 Photoshop 24.0.1 实机验收，确认所有已有入口、配置字段、旧 PSD 兼容性和撤销行为 100% 保留后，才删除旧代码与构建步骤。
2. **保留 `AGENTS.md` 明文要求的已交付组件**：
   - 保留 `tools/photoshop-filter-probe/`（`.8bf` + `.8li` + UXP 接收端）及 `backend/filter_install.py`（后台升级自动检查与独立 `filter_lock`，`tests.test_filter_install` 必须持续通过）。
   - 保留现有用户配置文件与旧设置字段向后兼容（`backend/settings.py`、`backend/typeset_settings.py`）。
   - 保留托盘入口、更新红点、悬停版本号、所有 Caps 快捷键与 `tests/test_menu_ui_contract.py` 契约门禁（若下线 `frontend/`，同步更新该测试中仅面向 `frontend/src` 的断言，原生契约完整保留）。
   - 保留 Photoshop 24.0.1 兼容性（短期保留精简 JSX 与 Generator 背景取图，待未来提升最低宿主至 PS 24.2+ 后再自然退役）。
3. **不把 `HotkeyHost.exe` 合进 `MenuHost.exe`**：`HotkeyHost.exe` 保持独立轻量进程，确保 UI 渲染卡顿绝不会触发 Windows 摘除全局低级键鼠钩子。

---

## 1. 精简前后对比与阶段总览

| 维度 | 当前现状 | 精简完成后（SIM-1 ~ SIM-4） |
| --- | --- | --- |
| **编程语言** | 6 种（Python / C++ / C# / JS-UXP / Node / ES3 JSX） | **3 种主力**（Python / C++17 / JS），**彻底去 C#/.NET 与前端 npm 构建链** |
| **桌面 UI 框架** | 4 套（ImGui + WinForms + SolidJS + 残留 WebView2） | **1 套唯一引擎（C++ Dear ImGui + `MenuControls.h`）** |
| **核心常驻进程** | 6–7 个（双 MenuHost、ControlHost、双 Python、HotkeyHost） | **3 个**（Python 主控 + 单 `MenuHost.exe` 多窗 + `HotkeyHost.exe`） |
| **扩展性** | 3 个数千行单体文件耦合所有工具 | **按工具域模块化 + 统一宿主能力表（Capability Matrix）** |

| 阶段 | 主题 | 主要交付 | 风险 |
| --- | --- | --- | --- |
| **SIM-1** | 零痛清理死链路与残留二进制 | 淘汰 `InputService.dll`、淘汰 `msedge.exe` 无头渲染（旧 `schema: 2` 平滑迁移）、清理 `native/control/` 残留 WebView2 DLL | 低 |
| **SIM-2** | 淘汰 C# / .NET（`ControlHost.exe`） | 用 C++ DirectWrite 轮廓提取替换 `TableGlyphs.cs`（WPF）；用原生 ImGui 管理窗替代 WinForms `ControlHost.cs`；彻底移除 `.NET csc` 编译链 | 中 |
| **SIM-3** | 统一唯一 UI（下线 `frontend/`）+ 单进程 `MenuHost` | 将剩余后台管理页完整落入原生 ImGui 管理窗并移除 SolidJS/Vite/npm 构建链；合并 `--gradient-window` 为单 `MenuHost.exe` 多 HWND 窗口；精简 `text_plan._Evaluator` 第二 Python 子进程 | 中 |
| **SIM-4** | 面向长期扩展的模块化拆分 + 能力表 + 静态检查 | 拆分 `MenuHost.cpp`、`MenuToolsPanel.h`、`labels.js` 为按工具域组织的模块；建立统一 `Capability Matrix`；接入 `ruff`/静态检查门禁；明确未来 PS 24.2+ 退役 JSX/Generator 路径 | 中 |

---

## SIM-1：零痛清理死链路与残留二进制

### S1-1 彻底淘汰 `InputService.dll`（失效的 HKLM TSF TIP）
- **清理依据**：在保留用户中文输入法的前提下，Windows 不会自动加载未选中的键盘 TIP，且 `InputService.cpp` 存在 `controlMessage == 0`、无消息钩子、64 位 nonce 溢出与跨线程全局窗口等硬伤，生产路径已全面走 `InputContext.dll`。
- **实施步骤**：
  1. 在 [backend/input_context.py](../backend/input_context.py#L30-L39) 中移除默认自动接管 `InputService` 通道的逻辑，统一使用 `InputContext.dll` 进程内 Hook 通道。
  2. 将 [backend/input_service.py](../backend/input_service.py) 精简为**仅保留一次性安全卸载旧 HKLM 注册表项的清理辅助**（若历史上注册过可清理，不再触发安装/注册新 TIP），或确认无需兼容旧注册后移除测试依赖并归档。
  3. 从 [build-exe.ps1](../build-exe.ps1#L15) 与 [151500px-menu.spec](../151500px-menu.spec#L20) 中移除 `build-input-service.ps1` 与 `native/InputService.dll`（减少 ~767 KB 打包体积与 1 个编译目标），随后移除 `native/InputService.cpp`、`native/InputService.dll`、`tools/build-input-service.ps1`。
- **验收**：更新 [tests/test_input_service.py](../tests/test_input_service.py) / [tests/test_packaging.py](../tests/test_packaging.py)，通过 [tests/test_input_context.py](../tests/test_input_context.py)、[tests/test_input_method.py](../tests/test_input_method.py) 与打包校验。

### S1-2 淘汰 `msedge.exe` 无头浏览器 PDF 渲染（迁移旧 `schema: 2`）
- **清理依据**：[backend/text_object_render.py](../backend/text_object_render.py#L149-L226) 仅为早期 `schema: 2`（`renderer: 'list-v1'`）存在，依赖拉起外部 `msedge.exe` + Chrome DevTools WebSocket，且带有全局 `SetDllDirectoryW` 竞态与绿色通道 Bug。
- **实施步骤**：
  1. 保留 [backend/text_object.py](../backend/text_object.py#L61) 对旧 `schema: 2` PSD 的只读识别与可编辑源读取（确保用户历史 PSD 仍能无损打开编辑）。
  2. 在 [backend/uxp_bridge.py](../backend/uxp_bridge.py#L813-L815) 中，当用户明确更新旧 `schema: 2` 对象时，无缝升级并路由至现行 `schema: 1` 原生 PDF（或符合条件的外排路径）完成写回与一次撤销。
  3. 确认全仓无其他调用点后，移除 `backend/text_object_render.py` 中的 `msedge.exe` / DevTools WebSocket 启动代码（或整文件精简退役）并更新 [tests/test_text_object_render.py](../tests/test_text_object_render.py) 与 [tests/test_text_object.py](../tests/test_text_object.py) 覆盖 `schema: 2 → schema: 1` 迁移回归。

### S1-3 清理 `native/control/` 下未使用的 WebView2 残留文件
- **实施步骤**：核对 `native/control/Microsoft.Web.WebView2.Core.dll`、`Microsoft.Web.WebView2.WinForms.dll`、`WebView2Loader.dll`、`WebView2-LICENSE.txt`、`WebView2-NOTICE.txt` 已无任何源码、测试或 `151500px-menu.spec` 引用（已核实 `spec` 仅打包 `ControlHost.exe`），统一清理并同步检查 `THIRD_PARTY_NOTICES.md`。

---

## SIM-2：淘汰 C# / .NET Framework（`ControlHost.exe`）

### S2-1 用 C++ DirectWrite 轮廓提取完全替换 `native/TableGlyphs.cs`（WPF）
- **架构收益**：消除每次表格/点文字写回冷启动 .NET CLR + WPF（125–500 ms）；统一“画布 DirectWrite 预览”与“导出矢量 PDF”的字形、基线和 PS 私有字体解析，直接打通 [CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md](CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md) 的 `Phase 4`（任意字体、自定义字距外排）。
- **实施步骤**：
  1. 在 `native/` 新增（或并入 `MenuHost.exe --glyph-outlines` 模式）基于 `IDWriteFontFace::GetGlyphRunOutline` 的 C++17 轮廓提取器，直接复用 [native/FontSampleRaster.h](../native/FontSampleRaster.h) 已验证的字体查找（含 `findPhotoshopFace()`）与 DirectWrite 布局引擎，输出与现行 `table_pdf.py` / `point_text_pdf.py` 等价的 PDF 路径指令（`m/l/c/h`）、精确 `bounds` 与 `baseline`（支持按行常驻 stdin/stdout 守护模式 + Python LRU 缓存）。
  2. [backend/table_pdf.py](../backend/table_pdf.py#L40-L57) 与 [backend/point_text_pdf.py](../backend/point_text_pdf.py) 切换至新的 C++ DirectWrite 轮廓器，并用同一组中英文/标点/CJK 扩展字样本对照验证输出 PDF 轮廓、视觉一致性、体积与耗时。

### S2-2 用原生 C++ ImGui 管理窗口替换 WinForms `ControlHost.exe`
- **涉及位置**：[backend/control_window.py](../backend/control_window.py)、[native/ControlHost.cs](../native/ControlHost.cs)、[native/ControlClient.cs](../native/ControlClient.cs)、[native/ControlLayout.cs](../native/ControlLayout.cs)、[native/GlobalSettingsPanel.h](../native/GlobalSettingsPanel.h)
- **实施步骤**：
  1. 在 `MenuHost.exe` 新增原生管理窗口模式（或共享 `native/ManagerPanel.h`，遵循 `MenuControls.h` 契约与 PS 四主题），完整承接 `ControlHost.cs` 的 4 个管理页（`概览 / 设置 / 插件 / 更新与诊断`），直接复用后端既有本地 HTTP/IPC 状态与动作接口，保留窗口标题 `"151500px-menu — 后台管理"`、中英双语切换、高 DPI 缩放、父进程退出自动关闭和单实例聚焦语义。
  2. 更新 [backend/control_window.py](../backend/control_window.py#L47) 改启动原生 `MenuHost` 管理窗口，保留全部接口契约与 [tests/test_control_window.py](../tests/test_control_window.py) 通过。
  3. 验收通过后，彻底移除 `native/ControlHost.cs`、`ControlClient.cs`、`ControlLayout.cs`、`TableGlyphs.cs`、`native/control/ControlHost.exe`、[tools/build-control-host.ps1](../tools/build-control-host.ps1)，以及 [build-exe.ps1](../build-exe.ps1#L16) 和 [151500px-menu.spec](../151500px-menu.spec#L21) 中的构建/打包条目。
- **阶段里程碑**：至此，全仓**彻底摆脱 C# 与 .NET Framework 4.x 依赖**。

---

## SIM-3：统一唯一 UI 引擎（下线 `frontend/`）+ 单进程 `MenuHost`

### S3-1 下线重复的 `frontend/`（SolidJS + Vite + Node/npm）前端构建链
- **前提条件**：`SIM-2` 的原生 C++ ImGui 后台管理窗口已通过全部功能、中英文、四套主题、DPI 与用户实机验收，确认所有设置项、插件安装/诊断、版本健康与自动更新操作均可在原生管理窗内独立完成（无需打开外部浏览器）。
- **实施步骤**：
  1. 将图标资源（`icon.ico`、`tray.ico`、`tray-update.ico`）与英文本地化词表迁入 `native/assets/`（或 `backend/assets/`），解除 `151500px-menu.spec` 对 `frontend/public` 与 `frontend/dist` 的路径依赖。
  2. 精简 [backend/main.py](../backend/main.py) 中仅服务浏览器的静态文件托管和前端广播负担（保留自动化测试或 CLI 所需的轻量化本地 JSON API 端点，确保 `tests/test_backend.py`、`tools/service-control.py` 等脚本继续工作）。
  3. 从 [build-exe.ps1](../build-exe.ps1#L17-L28)、[151500px-menu.spec](../151500px-menu.spec#L13) 移除 `npm ci && npm run build` 与 `frontend/dist`；更新 [tests/test_menu_ui_contract.py](../tests/test_menu_ui_contract.py#L39-L63) 与 `.github/workflows/ui-contract.yml`，保留并强化原生 UI 契约，移除 `frontend/` 目录及 Node 构建依赖。
- **阶段里程碑**：全项目彻底收敛为 **唯一 UI 引擎（C++ Dear ImGui）**，桌面端构建不再依赖 `npm` / `Vite`。

### S3-2 合并双 `MenuHost.exe` 为单进程多窗口 + 评估收拢 `text_plan._Evaluator`
- **实施步骤**：
  1. **合并 `--gradient-window` 进入单 `MenuHost.exe`**：
     - 在 `MenuHost.exe` 中将渐变停靠窗口、画布叠加层（`visual`/`hit`）与主 Caps/排版窗口置于同一进程内，共享同一个 `ID3D11Device`、共享字体图集与主题资源，各自持有独立 `HWND` 与按需创建的 `IDXGISwapChain`（关闭渐变窗时销毁其 SwapChain 释放显存，不再常驻第二个 150–400 MiB 的 `MenuHost` 进程）。
     - 简化 [backend/gradient_editor.py](../backend/gradient_editor.py#L230-L345)：移除独立子进程 `standby` / `prewarm` / `discard_window` 进程生命周期状态机，改通过现有 `MenuHost` 通信通道直接发 `gradient.offer` / `gradient.open` / `gradient.close`。
  2. **精简 `text_plan._Evaluator` 第二 Python 子进程**（按实测收益决策）：
     - 评估将 [backend/text_plan.py](../backend/text_plan.py#L254-L348) 的常见字面查找/整理/列表计算直接改为进程内纯线性时间执行；仅对用户勾选自定义正则表达式时使用有界/线性正则库（或 C++ RE2/有限回溯），从而省掉常驻的第二个 PyInstaller 自身拉起子进程与 700 ms 冷启动。

---

## SIM-4：面向未来持续加功能的模块化重构与静态门禁

### S4-1 拆分三大巨石文件，建立“新增工具 = 新增独立模块”的扩展骨架
- **现状痛点**：[native/MenuHost.cpp](../native/MenuHost.cpp)（6,787 行）、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h)（3,408 行）、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js)（3,972 行）高度耦合，持续加新工具极易相互误伤。
- **实施步骤（纯结构重构，每步零行为变更，单测全程绿灯）**：
  1. **拆分 `native/MenuToolsPanel.h`**：拆为 `native/tools/TypesetCanvas.h`（画布绘制/DirectWrite 命中/背景）、`native/tools/TypesetInspector.h`（左栏字体与字符/段落属性）、`native/tools/TypesetSidebar.h`（右栏整理/拆分/列表/查找）、`native/tools/TablePanel.h`（表格画布与属性）、`native/tools/ToolsPanelHost.h`（顶层窗口壳与调度）。
  2. **拆分 `native/MenuHost.cpp`**：将 Caps 饼菜单布局绘制（`CapsPieView.h`）、DX11/SwapChain/窗口底座（`HostWindow.h`）、协议分发（`HostProtocol.h`）、主题与字体表（`HostTheme.h`）拆出，把 `MenuHost.cpp` 收敛到 `< 1,000` 行的清晰主入口。
  3. **拆分 `uxp/offline-probe/labels.js`**：在源码目录按域拆分为 `uxp/offline-probe/src/`（`core.js`、`layer-context.js`、`labels-sort.js`、`shape-gradient.js`、`clipboard.js`、`text.js`、`table.js`、`search.js`），打包或通过 UXP `require('./src/...')` 直接加载（无需引入重型 bundler，UXP 原生支持 CommonJS `require`），并保持 `manifest.json` 校验与 `UxpManager` 哈希清单同步更新。

### S4-2 建立统一宿主能力表（Capability Matrix）与 Python 静态检查门禁
- **实施步骤**：
  1. **统一 `Capability Matrix`**：将分散在 `labels.js`、`backend/uxp_bridge.py`、`backend/gradient_editor.py`、`backend/text_canvas.py`、`native/MenuHost.cpp` 的 Photoshop 版本/接口差异收拢到一个集中声明的 `capabilities` 对象（如 `redraw_document`、`imaging_get_pixels`、`extended_label_colors`、`native_text_pdf`、`uxp_hybrid`、`com_available`），所有现有与未来新工具一律按能力位开启/降级，禁止散落硬编码 PS 版本号。
  2. **补齐 Python 静态防错门禁**：在开发/CI 流程中引入轻量 `ruff check backend tests`（针对未定义名、类型/返回值明显错配、无用导入、常见 Bug 模式如 `B`/`F`/`E` 规则），在零运行成本下大幅压低 Python 侧低级回归率。
  3. **记录中长期宿主收敛条件（不立即实施）**：当未来决定将最低支持宿主从 PS 24.0.1 提升至 **PS 24.2+** 时，依据 `Capability Matrix` 即可一次性优雅退役 `generator/text-canvas/`（由 `ps.imaging.getPixels` 接管）与 `jsx/legacy_shape_preview.jsx`（由 `ps.core.redrawDocument` 接管），将 Photoshop 侧最终收敛为单一 UXP 插件。

---

## 2. 每阶段门禁与实机验收清单

```powershell
# 1. 原生构建与自测（SIM-2 完成后不再需要 build-control-host.ps1；SIM-1 完成后不再需要 build-input-service.ps1）
.\tools\build-hotkey-host.ps1
.\tools\build-menu-host.ps1
.\tools\build-input-context.ps1
.\native\HotkeyHost.exe --self-test
.\native\MenuHost.exe --self-test

# 2. UI 契约、打包与后端回归
python -m unittest tests.test_menu_ui_contract tests.test_packaging tests.test_control_window tests.test_filter_install tests.test_table_pdf tests.test_point_text_pdf tests.test_text_object tests.test_gradient_editor tests.test_input_context tests.test_input_method

# 3. UXP Node 专项回归
node tools/test-menu-context-slow.cjs
node tools/test-text-tools.cjs
node tools/test-shape-paint.cjs
node tools/test-caps-clipboard.cjs

# 4. 完整冻结构建验证
.\build-exe.ps1
```

### 实机验收硬指标（Photoshop 24.0.1，先双核 `Below Normal`，再正常配置）
- **SIM-1**：打包产物不含 `InputService.dll` 与 `msedge` 依赖；旧 `schema: 2` 样本可打开并平滑升级写回 + 一次撤销；`filter_install` 自动检查与独立锁正常。
- **SIM-2**：无 `.NET csc` 编译步骤、无 `ControlHost.exe` 产物；DirectWrite 轮廓提取下点文字与表格（72 / 300 dpi）创建/更新耗时优于 `0.4.531` 基线且字形一致；托盘「后台管理」正常唤起原生管理窗并完成全部设置/插件/更新操作。
- **SIM-3**：无 `frontend/` 与 `npm` 构建步骤；单 `MenuHost.exe` 进程同时承载 Caps 菜单、排版/表格窗与叠加渐变窗，测量常驻私有内存对比双进程基线显著下降；叠加渐变 `F/Z/R/Space`、拖动、取消恢复符合 `0.4.481` 流畅度基线。
- **SIM-4**：全仓模块化拆分后功能零回归，新增工具注册路径清晰，静态检查与全套测试绿灯。
