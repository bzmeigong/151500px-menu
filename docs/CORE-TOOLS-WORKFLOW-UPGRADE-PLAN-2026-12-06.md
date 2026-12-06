# 表格、文本与叠加渐变窗口功能与交互升级实施计划

- **基线版本**：主程序 `0.4.531` / UXP `0.3.164`（流畅度基线 `0.4.481`）
- **制定日期**：2026-12-06
- **配套计划文档**：
  - 性能与稳健性底座：[CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md](CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md)
  - 视觉设计与基础 UI 升级：[CORE-TOOLS-UI-UX-PLAN-2026-12-06.md](CORE-TOOLS-UI-UX-PLAN-2026-12-06.md)
  - 输入法 Hook 加固：[IME-HOOK-HARDENING-PLAN-2026-12-06.md](IME-HOOK-HARDENING-PLAN-2026-12-06.md)
- **定位说明**：本文档聚焦三大核心工具的**设计师高频功能补齐与核心交互工作流升级**，按“低成本快赢 → 高频成品率跃升 → 深度专业能力”分批推进，供 Codex 逐批闭环实施与实机验收。

---

## 0. 必须严格遵守的兼容性与工程红线

1. **XMP 可编辑源向后兼容**：
   - `backend/text_object.py` 中 `schema: 1/2/3` 已写入历史 PSD 的图层 XMP **必须 100% 向后兼容**；表格新增样式字段（如 `header`、`font`、`font_size`、`text_color`、`border`、`border_color`、`border_width`、`tag_gap`、`row_weights`、`wrap` 等）全部设计为 `schema: 3` `style` 的**可选字段**，缺省时精确回落到 `0.4.531` 既有行为，确保旧 PSD 重开、校验 SHA-256 与原层更新不受影响。
2. **UI 契约硬门禁**：
   - 所有新增原生控件严格遵守 [tests/test_menu_ui_contract.py](../tests/test_menu_ui_contract.py)：`*Panel.h` 与 `MenuControls.h` 禁止 `IM_COL32(`/`ImVec4(`，`*Panel.h` 禁止裸 `ImGui::Button/InputText/DragScalar/Checkbox`，保留 `enum class Emphasis {Accent,Neutral}`，新增色板统一放在 `MenuHost.cpp::theme()`。
3. **一次撤销与未知结果保护**：
   - 所有写入 Photoshop 的新路径（含普通文字直接写回、新建文字普通层、`GrFl` 渐变叠加、`GRADIENTMAP` 渐变映射）必须满足单次原生撤销、写前目标/会话/历史校验、失败回滚核验以及 `PendingUxp` 未知不重发。
4. **分批闭环验收**：
   - 每完成一个批次（`WF-1` ~ `WF-6`），跑通对应自动化测试与原生构建，切换本机运行入口并在 Photoshop 24.0.1（先双核 `Below Normal`，再正常配置）完成该批隔离文档验收后，再推进下一批；未经实机验收项严禁标为通过。

---

## 1. 实施批次总览（按投入产出比与依赖关系排序）

| 批次 | 主题 | 工具范围 | 核心交付 |
| --- | --- | --- | --- |
| **WF-1** | 表格快赢交互 | 表格工具 | Excel/WPS/飞书 TSV 多格粘贴与复制、上方插行/左侧插列、画布四边/角缩放手柄与一键自适应内容 |
| **WF-2** | 文本快赢补齐 | 文本工具 | 修复「新建文字」缺失的排版能力标志 + 继承 PS 前景色/字体、接入仓库现成吸管取色（文本+表格）、修复双击/三击 DirectWrite 选区与 `typeset` 下 `Tab` 列表缩进、合并打字撤销并扩至 64 步 |
| **WF-3** | 渐变快赢与手感修复 | 叠加渐变 | 本地 `Ctrl+Z/Y` 撤销 + `还原初始` + `\` 原图对比、画布获焦时 `←/→`/`Ctrl+A` 转发、`Alt+拖动` 复制色标与拖过互换、`15°` 角度吸附、HEX 读写、接入 `perceptual::mix()` 修复预览失真、修通历史预设跨面板兼容 |
| **WF-4** | 表格成品样式升级 | 表格工具 | 表头行独立样式（底色/加粗/字色/底线）、可选字体/基准字号/字色、边框预设（网格/仅横线/三线表/仅外框/无边框 + 粗细/颜色）、现代无框/自适应胶囊标签 + 表格样式预设 |
| **WF-5** | 文本效率与渐变直操跃升 | 文本 + 渐变 | 文本：画布实时查找高亮 + 上/下一个/单替换、统一字符+段落预设管理（删/改/覆盖）、局部选区列表与中英文加空格、字体收藏/最近 + `↑/↓` 预览 + LRU 缓存；渐变：独立起终点自由拖拽 + 拖轴平移 + 时间轴中点与就地位置、等距分布/反转/透明淡出、多选色标 `ΔH/ΔS/ΔL` 批量调色、安全吸管与 CSS 渐变复制粘贴 |
| **WF-6** | 深度专业能力扩展 | 表格 + 文本 + 渐变 | 表格：多行自动换行单元格 + 行高拖拽 + 整行/整列/区域多选与拖拽调序（放宽上限至 24×12）；文本：点文字 ↔ 段落框互转 + 溢文 `+` 标记 + 格式刷 + 普通文字层直接写回；渐变：扩展支持图层样式 `GrFl`、渐变映射调整层、窗口内填充↔描边互换、PS 原生渐变预设与画布多点取样拟合 |

---

## WF-1：表格工具快赢交互（多格粘贴、完整插行列、画布缩放）

### W1-1 Excel / WPS / 飞书 / Notion TSV 多格粘贴与复制
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1465-L1481) (`editTableCell`)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1850-L1859)
- **现状问题**：粘贴时把 `\t`/`\r`/`\n` 全部替换为空格并挤进单格截断至 128 字。
- **实施要点**：
  1. 在表格单元格选中态及行内编辑态拦截 `Ctrl+V`：读取系统剪贴板 UTF-8 文本，若包含 `\t` 或多行 `\n`（支持标准引号包裹的 TSV/CSV 单元格清洗）：
     - 解析为二维字符串矩阵 `R × C`，从当前选中单元格 `(curRow, curCol)` 起逐格填入；
     - 若 `curRow + R` 或 `curCol + C` 超出当前表格尺寸，在当前行列上限内自动扩展表格行/列（新列继承平均列权与 `inherit` 对齐）；超出上限部分安全截断并在状态区给出清晰提示（如 `"已粘贴 12×8，超出上限部分已截断"`）；
     - 整个批量粘贴记为**单次**撤销点（`checkpointDraft`）。
  2. 支持在表格选中态按 `Ctrl+C` 复制当前格/选中区域（整表提供「复制为 TSV」入口），按 `\t` 分列、`\r\n` 分行写入剪贴板。
- **单测**：在 `MenuHost.exe --self-test` 增加 TSV 多行多列粘贴、自动扩行列、超限截断、单步撤销与 TSV 复制往返用例。

### W1-2 上方插行 / 左侧插列 & 补齐选中态键盘操作
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1577-L1604)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1850-L1859)
- **实施要点**：
  1. 补齐「上方插入行」「下方插入行」「左侧插入列」「右侧插入列」及删除当前行/列（在右栏结构区与行列标右键菜单均可直达）；插入列同步维护 `tableWeights` 与 `tableAlignments` 并保持当前选中格随语义移动。
  2. 选中单元格（未激活输入框）时支持直接键入文字进入编辑、`Delete`/`Backspace` 清空内容、`Esc` 退出行内编辑并恢复本次编辑前文本。

### W1-3 表格画布四边/四角缩放手柄 & 一键自适应内容
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1623-L1629)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1748-L1995)
- **实施要点**：
  1. 复用段落框调框手柄交互，在表格画布外框提供右边、底边、右下角（及左边/顶边，固定对边位置）拖拽缩放手柄，拖动实时更新 `tableWidth` / `tableHeight` 并按比例更新列宽显示；按住 `Shift` 保持原宽高比。
  2. 将右栏 `宽度`/`高度` 从裸文本输入升级为支持拖调的 `MenuControls::number`，并新增「**自适应内容**」按钮（按当前所有单元格文本渲染宽度、列权与内边距自动计算紧凑且不挤字的最佳宽高）。

---

## WF-2：文本工具快赢补齐（新建文字完整能力、吸管取色、选区与列表修复）

### W2-1 补齐「新建文字」全部排版能力与默认继承
- **涉及位置**：[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L3192-L3203)、[backend/text_tools.py](../backend/text_tools.py#L656-L658)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L68-L69)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2385-L2499)
- **实施要点**：
  1. 在 `labels.js:3192-3203` 的 `new_text` 读取快照中补齐当前宿主实际支持的能力标志（`advanced_typography`、`extended_typography`、`paragraph_alignment_supported`、`paragraph_indents_supported`、`opentype_supported`、`kerning_supported`），同时读回当前 **Photoshop 前景色**（作为新建文字初始颜色，替代硬编码 `#202020`），并在前端记忆上次新建使用的字体族/字号。
  2. 允许在新建文字画布上直接**单击定起点建点文字**，或**拖拽拉出矩形框直接建段落文本框**（无需先点顶栏 `文字起点` 按钮再点画布；保留按钮作显式重定位）。
  3. 放开新建文字对颜色、对齐、固定行距、粗斜体/下划线、列表与同画布建表的完整支持。

### W2-2 接入仓库现成吸管取色（文字颜色 + 表格填色）
- **涉及位置**：[native/MenuControls.h](../native/MenuControls.h#L205-L207)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1654)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2387)、[native/ScreenSample.h](../native/ScreenSample.h)、[native/MenuHost.cpp](../native/MenuHost.cpp)
- **实施要点**：
  1. 封装共享颜色选择控件（复用 [native/ScreenSample.h](../native/ScreenSample.h) 与 [native/PerceptualPicker.h](../native/PerceptualPicker.h)），支持：
     - 从当前排版/表格画布背景直接吸色或调用屏幕吸管取色（`Esc` 取消不改原色）；
     - 弹窗与色块旁直显并可编辑 `#RRGGBB` 十六进制色值；
     - 展示最近使用的 8 个常用色块。
  2. 接入文字颜色、表格填充色/交替色/表头色/边框色及画布纯色背景。

### W2-3 修复双击选词 / 三击选段、修复 `typeset` 下 `Tab` 列表缩进、合并打字撤销
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L233)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L646-L656)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2029-L2037)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L3344-L3361)
- **实施要点**：
  1. **DirectWrite 接管双击/三击选区**：不再把 `GetMouseClickedCount(0) >= 2` 漏给隐藏的无样式 `InputTextMultiline`。在 DirectWrite 命中点处：双击按词边界扩展选区（兼顾英文单词与中文标点/词块），三击选中整段；在旋转画布（`canvasAngle != 0`）下同样先逆变换鼠标坐标到画布文档空间再走同一套命中。
  2. **修复 `Tab / Shift+Tab` 列表缩进**：解除 `draftCallback`（:655-656）对 `panel.textTab == 4` 的过时限制，改为当选中行/光标所在段处于列表状态或列表模式已激活时，`Tab`/`Shift+Tab` 即生效（无列表时保持原文本输入行为），不移走焦点、可一次本地撤销。
  3. **撤销栈扩容与合并**：将 `undoDrafts` 上限从 24 扩至 64，对同一光标连续输入（如间隔 < 600 ms 且无样式/结构变更）合并为单条撤销记录，避免输入一句话冲光前面的样式修改历史。

---

## WF-3：叠加渐变快赢交互与手感修复

### W3-1 本地 `Ctrl+Z / Ctrl+Y` 撤销栈 + `还原初始` + `\` 原图对比
- **涉及位置**：[native/GradientPanel.h](../native/GradientPanel.h#L70-L160)、[native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L838-L870)、[native/MenuHost.cpp](../native/MenuHost.cpp#L1470-L1486)、[backend/gradient_editor.py](../backend/gradient_editor.py#L650-L715)
- **实施要点**：
  1. `gradient.open` 同时下发 `base`（PS 原始渐变）与 `draft`（草稿），`GradientPanel` 维护 48 步本地撤销/重做栈（拖动色标/取色器在指针松开时入栈 1 步，避免每帧刷爆栈）。
  2. `HotkeyHost.cpp:860` 在叠加编辑且非数值输入时，将 `Ctrl+Z`、`Ctrl+Shift+Z` / `Ctrl+Y` 转发给渐变窗口执行本地撤销/重做并立刻刷新实时预览。
  3. 顶栏新增「**还原初始**」图标/短按钮（回到 `base`，计入撤销栈可反悔）和「**对比原图**」按钮（并支持按住 `\` 键临时预览 `base`、松开回到 `draft`）。

### W3-2 修复画布焦点下 `←/→`/`Ctrl+A` 失效 + `Alt+拖动` 复制 + 拖过互换 + `15°` 吸附
- **涉及位置**：[native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L838-L870)、[native/GradientPanel.h](../native/GradientPanel.h#L233-L251)、[native/GradientPanel.h](../native/GradientPanel.h#L469)、[native/GradientPanel.h](../native/GradientPanel.h#L740-L747)、[native/GradientCanvasPanel.h](../native/GradientCanvasPanel.h#L396-L530)
- **实施要点**：
  1. `HotkeyHost.cpp` 在渐变叠加非输入态下，把 `VK_LEFT`、`VK_RIGHT`（含 `Shift`）与 `Ctrl+A` 像 `Delete` 一样转发给渐变窗口，使画布点选色标后方向键 `0.1% / 1%` 微调与全选立即可用。
  2. 时间轴与画布拖动色标时，按下 `Alt` 拖动即克隆原色标（保持原色与不透明度）到新位置；单选拖动时取消相邻色标硬阻挡（允许平滑越过相邻色标并实时重排索引）。
  3. 方向柄与角度盘的 `Shift` 吸附步进由 `45°` 改为 `15°`（兼容 `0/15/30/45/60/75/90...`）；拖动色标/中点按住 `Shift` 时吸附至 `0% / 25% / 50% / 75% / 100%` 及对侧轨道色标位置。

### W3-3 接入 HEX 读写 + 修复感知/线性色带预览失真 + 打通历史预设跨面板兼容
- **涉及位置**：[native/GradientPanel.h](../native/GradientPanel.h#L189-L206)、[native/GradientPanel.h](../native/GradientPanel.h#L277-L290)、[native/GradientPanel.h](../native/GradientPanel.h#L626-L644)、[native/PaintHistoryPanel.h](../native/PaintHistoryPanel.h#L64-L71)、[native/PaintHistoryPanel.h](../native/PaintHistoryPanel.h#L136-L142)
- **实施要点**：
  1. 在 `GradientPanel::colorValues()` 中复用 [native/ShapeColorEditor.h](../native/ShapeColorEditor.h#L344-L376) 的 `#RRGGBB` 输入框与一键复制/粘贴按钮。
  2. 在 `GradientPanel::rampColor()` 与 `sample()` 中调用已有的 [native/PerceptualColor.h](../native/PerceptualColor.h#L39-L44) `perceptual::mix(a, b, t, method)`（并反映 `options.reverse`），使时间轴/画布条颜色及新增色标初始色与 PS 实际画布一致。
  3. 放宽 `PaintHistory::compatible()`：允许在 Caps 紧凑面板与叠加渐变窗口之间互通历史与收藏渐变（缺失 `options`/`opacity_stops` 时按默认补齐，应用到紧凑面板时保留可用颜色标），并为缩略图补齐棋盘格透明度和真实中点渲染。

---

## WF-4：表格工具成品样式升级（表头行、字体/字号/字色、边框风格、现代标签与预设）

### W4-1 扩展 `schema: 3` 表格可选样式模型（向后兼容）
- **涉及位置**：[backend/text_object.py](../backend/text_object.py#L38-L55)、[backend/table_pdf.py](../backend/table_pdf.py#L60-L149)、[native/TableGlyphs.cs](../native/TableGlyphs.cs)（或 Phase 4 DirectWrite 轮廓器）、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1534-L1967)
- **可选字段设计**（全部省略时严格等价于 `0.4.531`）：
  - `header`: `bool`（启用首行表头）、`header_fill`: `[r,g,b]`、`header_text_color`: `[r,g,b]`、`header_bold`: `bool`
  - `font_family`: `str`（字体族/PostScript 名）、`font_size`: `int`（可选固定基准字号，px/pt，缺省自动计算）、`text_color`: `[r,g,b]`（缺省按底色明暗自动对比）
  - `border_style`: `'grid' | 'horizontal' | 'three-line' | 'outer' | 'none'`、`border_color`: `[r,g,b]`、`border_width`: `float`（0.5–12 px）
  - `tag_gap`: `int`（胶囊间距 px）、`tag_border`: `bool`（标签是否画描边）、`tag_auto_width`: `bool`（按内容自适应宽度的流式胶囊）
- **实施要点**：
  1. `text_object.py:table_style()` 对所有新字段做严格类型/范围校验，保持未知字段拒绝与 SHA-256 稳定性。
  2. `table_pdf.py:render()` 与 `MenuToolsPanel.h` DirectWrite 预览共享同一套布局与样式规则：
     - 统一使用 `font_size` 作为全表基准字号（同表单元格字号一致，不再大小参差），仅在单格溢出时等比微缩（或在 WF-6 换行）；
     - 正确渲染 5 种边框预设（尤其设计师高频使用的**仅横线**、**三线表**与**无边框**）以及**无描边胶囊标签**；
     - 在 [backend/typeset_settings.py](../backend/typeset_settings.py) 中增加 `table_presets`（支持保存/套用/重命名/删除表格风格预设，并内置 3–4 套常用起步样式参考如“电商参数三线表”“浅灰斑马纹”“极简无框标签”）。
- **单测**：扩充 [tests/test_table_pdf.py](../tests/test_table_pdf.py)、[tests/test_text_object.py](../tests/test_text_object.py)（含旧 `schema: 3` 零字段兼容性断言）与 [tests/test_typeset_draft.py](../tests/test_typeset_draft.py)。

---

## WF-5：文本效率工具 & 叠加渐变高级直操跃升

### W5-1 文本：画布实时查找高亮 + 逐个替换 + 统一预设管理 + 局部列表/整理 + 字体效率
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L400-L430)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L951-L997)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2106)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2622-L2640)、[backend/text_plan.py](../backend/text_plan.py#L103-L194)、[backend/typeset_settings.py](../backend/typeset_settings.py#L32-L59)
- **实施要点**：
  1. **画布实时查找高亮与逐个替换**：`typeset` 模式下输入查找词即触发轻量本地匹配，在 `drawCanvasSelection()` 同步高亮所有匹配片段（当前激活匹配项高亮加重），查找栏显示 `k / N` 及 `上一个`、`下一个`、`替换当前`、`全部替换`、`仅在选区替换`。
  2. **样式预设完整闭环**：`typeset_settings.py` 与下拉面板补齐预设的**删除、重命名、覆盖更新**，并新增「**字符 + 段落组合预设**」（一键同时应用字体/字号/字色与行距/对齐/段距）。
  3. **局部选区列表与实用整理**：`text_plan.py` 列表与整理支持传入当前选中段落/字符范围（缺省为全层），实现“同层标题 + 下方项目符号列表”；整理区新增**中英文/数字间自动加空格**、**全角/半角标点转换**、**行去重**。
  4. **字体发现与流畅滚动**：字体下拉顶部固定「当前文档/图层已用」「收藏 ★」「最近使用」分组；过滤时支持 `↑/↓` 键实时触发画布悬停预览；将 `fontSamples` 缓存（:2106）由超过 96 项整表 `.clear()` 改为 LRU 淘汰。

### W5-2 渐变：独立起终点自由拖拽 + 时间轴中点与就地数值 + 批量调色 + 安全吸管 + CSS 互通
- **涉及位置**：[native/GradientCanvasPanel.h](../native/GradientCanvasPanel.h#L353-L587)、[native/GradientPanel.h](../native/GradientPanel.h#L207-L453)、[native/HarmonyMarkers.h](../native/HarmonyMarkers.h)、[native/PerceptualColor.h](../native/PerceptualColor.h)
- **实施要点**：
  1. **画布独立起终点 & 拖轴平移**：线性渐变拖动起/终点时固定对侧端点并实时反算 `(offset_x, offset_y, angle, scale)`（按住 `Alt` 切回中心对称缩放）；支持按住渐变主轴空白段平移整个渐变；支持在画布上拖出框选框多选色标。
  2. **时间轴原地精调 & 高频色标操作**：
     - 在时间轴补画可拖拽中点菱形；在时间轴顶栏就地提供选中色标的 `位置 %`、`中点 %`（双击色标直接聚焦输入），无需整页切去「参数」；
     - 新增「**等距分布**」「**原地反转色标**」「**一键透明淡出**」「**对齐颜色标与透明度标**」。
  3. **多选色标整体调色（ΔH / ΔS / ΔL）**：当选中 `≥2` 个颜色标时，在右侧调色区提供**整体色相偏移、饱和度/色度偏移、明度偏移**三组微调滑轨（基于 OKLCH，实时保持各色标相对色差）；扩展和谐色标支持邻近 / 互补 / 分裂互补 / 三色并可一键套用到多标。
  4. **防误触画布吸管 & CSS 渐变互通**：画布吸管增加开关/模式（默认或可选需按住 `Alt`/开启吸管态，悬停预览放大色块，支持 3×3 平均采样），配合 `Ctrl+Z` 彻底告别手滑覆写；剪贴板支持识别与导出标准 CSS `linear-gradient(...)` / `radial-gradient(...)`。

---

## WF-6：深度专业能力扩展（大表格交互、文本互转与格式刷、渐变对象扩展与拟合）

### W6-1 表格：多行换行单元格、行高拖拽、多格选区与拖拽调序
- **涉及位置**：[backend/text_object.py](../backend/text_object.py#L13-L21)、[backend/table_pdf.py](../backend/table_pdf.py)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1450-L1967)
- **实施要点**：
  1. 单元格支持多行自动换行（及 `Alt+Enter` 手动换行），`table_pdf.py` 与 DirectWrite 预览按统一折行宽度排版并自动撑开或配合自定义行高；将表格上限由 `12×8` 平滑扩展至 `24×12`（保持 16 MiB PDF 体积保护）。
  2. 行标分隔线支持单独拖拽行高（新增可选 `row_weights`）；支持点击行标/列标整行/整列选中、拖选连续单元格矩形（批量清空/复制/设对齐与背景）；支持拖拽行标/列标重排顺序。

### W6-2 文本：点文字 ↔ 段落框互转、溢文 `+` 标记、格式刷与普通文字层直写
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2591-L2617)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L3217-L3258)、[backend/text_tools.py](../backend/text_tools.py)、[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L3434-L3529)
- **实施要点**：
  1. **点文字 ↔ 段落框互转 & 框控制增强**：提供一键切换开关（点转段落按当前渲染外包盒初始化段落框，段落转点保留换行）；补齐顶边/左上/右上调框柄、W/H 数值微调、「框贴合内容」按钮，以及内容溢出 `draftBoxSize[1]` 时的右下角红色 `+` 溢文标识。
  2. **格式刷**：支持「吸取样式 / 应用样式」（`Ctrl+Alt+C` / `Ctrl+Alt+V`）在同画布不同文字选区间快速复制字符+段落样式。
  3. **普通文字层直写选项**：编辑普通文字层或新建文字时，除主路径「生成/更新矢量智能对象」外，提供紧凑下拉/切换选项允许直接「**写回/新建普通文字层**」（复用已验证的 `text.replace` UXP 一次撤销路径）。

### W6-3 渐变：支持图层样式 `GrFl`、渐变映射调整层、填充↔描边互换与画布多点取样拟合
- **涉及位置**：[uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L1300-L1460)、[backend/shape_paint.py](../backend/shape_paint.py)、[backend/gradient_editor.py](../backend/gradient_editor.py)、[native/GradientPanel.h](../native/GradientPanel.h)、[native/GradientCanvasPanel.h](../native/GradientCanvasPanel.h)
- **实施要点**：
  1. **扩展目标对象**：
     - **图层样式「渐变叠加（`GrFl`）」**：读取/预览/写回任意图层（文字、智能对象、像素、组）的 `layerEffects.gradientFill`，保留混合模式、不透明度、角度、缩放、样式与对齐设置，失败完整回滚、确认一次撤销；
     - **「渐变映射（`GRADIENTMAP`）」调整层**：支持打开叠加时间轴与调色区实时编辑渐变映射色标（按灰度影调实时预览）；
     - **窗口内填充 ↔ 描边互换**：允许在叠加窗口内直接互换形状的填充与描边渐变，或为当前形状开启并编辑另一通道渐变。
  2. **读取 PS 原生渐变预设 & 画布多点取样拟合**：
     - 参照图案预设读取（`labels.js:1322-1333`）从 `presetManager` 读取 PS 已加载渐变预设供搜索选用；
     - 实现「**画布取样拟合**」模式：在画布上拉出一条采样线段（或多点路径），采集真实画布像素沿线亮度/色相拐点，自动拟合出精简的 2–8 个可编辑色标并载入时间轴微调（计入撤销栈）。

---

## 2. 自动化门禁与实机验收清单

每完成一个批次（`WF-1` ~ `WF-6`），按受影响组件依次执行：

```powershell
# 1. 原生组件构建与自测
.\tools\build-menu-host.ps1
.\tools\build-hotkey-host.ps1
.\tools\build-control-host.ps1
.\native\MenuHost.exe --self-test
.\native\HotkeyHost.exe --self-test

# 2. UI 契约与后端专项单测
python -m unittest tests.test_menu_ui_contract tests.test_table_pdf tests.test_point_text_pdf tests.test_text_object tests.test_text_tools tests.test_text_plan tests.test_text_list tests.test_typeset_draft tests.test_menu_tools tests.test_gradient_editor tests.test_shape_paint tests.test_paint_clipboard

# 3. UXP Node 专项测试
node tools/test-text-tools.cjs
node tools/test-text-object-in-place.cjs
node tools/test-shape-paint.cjs
node tools/test-paint-clipboard.cjs
```

### Photoshop 24.0.1 分批实机验收要点（先双核 `Below Normal`，再正常配置）

- **WF-1**：从剪贴板粘贴 4×5 中文 TSV 自动扩表与单步撤销；在首行上方插行、A 列左侧插列；画布拖角缩放表格与自适应内容后生成矢量对象并核对一次撤销与 PSD 重开。
- **WF-2**：空白画布「新建文字」验证继承 PS 前景色、选色/对齐/固定行距/拖拽建段落框；画布吸管取色到文字与表格；双击选词/三击选段（含旋转画布）与 `typeset` 下 `Tab`/`Shift+Tab` 列表缩进。
- **WF-3**：渐变叠加内连续修改色标后 `Ctrl+Z` / `Ctrl+Y`、`还原初始`、`\` 原图对比；画布焦点下按 `←/→` 微调与 `Ctrl+A` 全选；`Alt+拖动` 复制、`15°` 吸附、HEX 粘贴、感知渐变色带与 PS 画布一致性、Caps 与叠加窗历史互通。
- **WF-4**：表头行加粗+底色、三线表/仅横线/无边框、无描边胶囊标签与表格样式预设，核对 DirectWrite 预览与导出矢量 PDF 一致性，并复测旧 `0.4.531` `schema: 3` PSD 无损重开。
- **WF-5**：画布实时查找高亮与单步替换；字符+段落组合预设增删改；同层“标题+局部项目符号列表”写回与一次撤销；渐变独立拖起终点与拖轴平移、多选色标 `ΔH/ΔS/ΔL` 批量调色、CSS `linear-gradient` 粘贴。
- **WF-6**：多行换行表格+自定义行高写回与一次撤销；点文字 ↔ 段落框互转、溢文 `+` 标记与普通文字层直写；图层样式 `GrFl`（文字层/智能对象）与 `GRADIENTMAP` 调整层的实时预览、取消恢复与一次撤销，以及画布线段采样拟合渐变。
