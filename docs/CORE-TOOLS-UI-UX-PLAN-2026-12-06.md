# 文本、表格与渐变叠加 UI 美观度与人性化交互优化实施计划

- **基线版本**：主程序 `0.4.531` / UXP `0.3.164`（流畅度基线 `0.4.481`）
- **制定日期**：2026-12-06
- **配套性能与稳健性计划**：[CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md](CORE-TOOLS-OPTIMIZATION-PLAN-2026-12-06.md)（建议 UI 改动与对应原生渲染优化协同或紧随其后落地）
- **面向对象**：供 Codex 按阶段闭环实施、构建、跑通 UI 契约与实机视觉/交互验收。

---

## 0. 必须严格遵守的 UI 契约与红线（构建门禁硬约束）

本仓 [tests/test_menu_ui_contract.py](../tests/test_menu_ui_contract.py) 会在 `tools/build-menu-host.ps1` 与 GitHub CI 中自动阻断违规改动，实施前务必牢记：

1. **禁止局部硬编码颜色与控件样式**：
   - 所有 `native/*Panel.h` **严禁出现** `ImGui::Button / Selectable / InputText* / Checkbox / DragScalar`、`ImGui::PushStyleVar`、`IM_COL32(`、`ImVec4(`；必须统一封装到 [native/MenuControls.h](../native/MenuControls.h)。
   - [native/MenuControls.h](../native/MenuControls.h) 内也**严禁出现** `IM_COL32(` 或 `ImVec4(`；所有颜色色板（含新增主按钮、弱化文本、错误提示、滚动条颜色）必须集中定义在 [native/MenuHost.cpp](../native/MenuHost.cpp) 的 `theme()` 中（通过 `ImGuiCol_*` 槽位），覆盖 Photoshop **四套明暗主题**（极暗、深灰、浅灰、最亮）。
2. **保留现有 `Emphasis` 契约签名**：
   - `tests/test_menu_ui_contract.py:81` 精确断言 `enum class Emphasis {Accent,Neutral}` 存在；新增主确认按钮样式时，优先在 `MenuControls` 中新增独立封装 `MenuControls::primaryButton(...)`（或 `ButtonTone`），不破坏现有 `Emphasis` 枚举签名。
3. **字体与度量唯一入口**：
   - 严禁出现 `GetFontSize() * ...`、`SetWindowFontScale(非1.f)`、`menuFonts[...]`；文字角色严格使用 [native/MenuTypography.h](../native/MenuTypography.h)（`Body / Control / Secondary / Shortcut`），尺寸与间距走 [native/MenuUiMetrics.h](../native/MenuUiMetrics.h) 并随 DPI 缩放。
4. **保留已交付的锚点与核心交互**：
   - 不移动 Caps 圆环既有锚点与按钮位置；不改变剪贴板圆环、羽化/密度默认展开位置、叠加渐变移入才激活预览、中文输入法临时禁用、`Ctrl+Alt+CapsLock` 透传、一次撤销与未知结果保护。
5. **实屏验收要求**：
   - 任何配色/布局修改必须在当前 PS 明暗主题及至少 1080p 与 200% DPI 工作区下做离屏/实屏检查，并沿用双核 `Below Normal` + 正常配置验证交互流畅度。

---

## 1. 实施阶段总览

| 阶段 | 主题 | 涉及主要文件 | 预期体验收益 |
| --- | --- | --- | --- |
| **UI-1** | 共享设计系统升级（一次改好，三工具共受益） | `native/MenuHost.cpp` (`theme()`), `native/MenuControls.h`, `native/MenuUiMetrics.h`, `native/PaintHistoryPanel.h` | 建立主/次操作视觉层级、弱化辅助文字、清晰三态反馈、收细滚动条、统一提示气泡 |
| **UI-2** | 文本工具（画布排版窗口）美观与顺手升级 | `native/MenuToolsPanel.h`, `native/MenuControls.h`, `native/FontSampleRaster.h` | 齐平顶栏、消除右栏高危误触与长篇文字墙、数值滑拖微调、字体下拉自动聚焦、补齐键盘流与禁用原因提示 |
| **UI-3** | 表格工具（独立与同画布）视觉与电子表格手感 | `native/MenuToolsPanel.h`, `native/MenuControls.h` | 补回独立表格顶栏（背景/缩放/撤销）、属性清晰分组不跳动、列宽线与空标签可见、合并撤销防冲栈、支持直打/清空/Esc/Space 平移 |
| **UI-4** | 渐变叠加与形状颜色面板精致化与防误触 | `native/GradientPanel.h`, `native/GradientCanvasPanel.h`, `native/ShapeColorEditor.h`, `native/PerceptualPicker.h`, `native/MenuHost.cpp` | 释放已写好但被隐藏的操作提示、新增本地 `Ctrl+Z/Y` 撤销、放大控制柄命中热区+删标警示、美化只读占位卡与取色器、修复羽化/密度盲拖 |

---

## UI-1：共享原生视觉设计系统升级（基础前置，必先实施）

### U1-1 建立主次层级：`primaryButton`、弱化文字色与语义错误色
- **涉及位置**：[native/MenuHost.cpp](../native/MenuHost.cpp#L1804-L1837) (`theme()`)、[native/MenuControls.h](../native/MenuControls.h#L104-L107)、[native/MenuControls.h](../native/MenuControls.h#L158)、[native/MenuControls.h](../native/MenuControls.h#L211)、[native/MenuControls.h](../native/MenuControls.h#L334)
- **现状问题**：主提交按钮与普通工具按钮外观完全一致；`theme()` 中已定义弱化灰 `ImGuiCol_PlotLines`，但 `sectionHeading`、单位后缀（`pt / % / ‰ / px`）和 `detailLine` 仍用全亮 `ImGuiCol_Text`，界面缺乏视觉层次。
- **实施要点**：
  1. 在 `MenuHost.cpp::theme()` 为四套 PS 主题（dark / dark-gray / light-gray / light）校准以下现有 ImGui 槽位：
     - 确认主色按钮槽位（如 `ImGuiCol_HeaderActive` / `ImGuiCol_CheckMark` 搭配高对比按钮文字槽位 `ImGuiCol_NavWindowingHighlight` 或独立预留槽位，确保四套主题下文字对比度均 ≥ 4.5:1）；
     - 语义错误/警示文字槽位（如 `ImGuiCol_PlotHistogramHovered` 映射为适配明暗主题的柔和警示红，替代普通灰字报错）；
     - 校准滚动条 `ImGuiCol_ScrollbarBg / ScrollbarGrab / ScrollbarGrabHovered / ScrollbarGrabActive` 融入 PS 面板灰，并将 `style.ScrollbarSize` 设为 `8.f`（`ScaleAllSizes` 之前），告别 200% DPI 下粗重滚动条。
  2. 在 `MenuControls.h` 新增 `MenuControls::primaryButton(const char* label, float width = 0.f, bool enabled = true, const char* disabledTip = nullptr)`：
     - 启用态使用主题强调主色填充 + 高对比文字 + 悬停微亮 + 按下微暗；
     - 禁用态回落中性弱化外观，且当 `disabledTip` 非空、鼠标悬停于禁用按钮时通过 `MenuControls::tip(...)` 解释不可用原因（同时满足 `ImGuiHoveredFlags_AllowWhenDisabled`）。
  3. 在 `MenuControls.h` 中将 `sectionHeading`（:211）、`propertyInput` 单位后缀（:158）及非报错 `detailLine`（:334）改用 `ImGuiCol_PlotLines` 弱化色绘制；报错态 `detailLine` 使用主题警示色。

### U1-2 明确区分选中 / 悬停 / 按下三态，修复无边框漂浮按钮
- **涉及位置**：[native/MenuControls.h](../native/MenuControls.h#L354)、[native/MenuControls.h](../native/MenuControls.h#L406-L407)、[native/MenuControls.h](../native/MenuControls.h#L511-L526)
- **现状问题**：
  - `textSegments(..., inlineGroup=true)` 在 `:511`、`:526` 跳过 `surface()` 和 `outline()`，使工具栏、查找栏和渐变顶栏按钮平时呈无框裸字；
  - `textSegments`（:519）与 `iconSegments`（:406）把选中态和悬停态都涂成 `ImGuiCol_ButtonHovered`，`iconButton`（:354）按下态也未用 `ImGuiCol_ButtonActive`。
- **实施要点**：
  1. 去掉 `textSegments` 中 `if(!inlineGroup)` 跳过 `surface()`/`outline()` 的分支，使所有分组分段控件拥有统一圆角底板、细描边与内部分隔线。
  2. 统一三态配色：按下用 `ImGuiCol_ButtonActive`，选中用选中强调底色（并可在底边或边框加 1px `CheckMark` 细提示），悬停用 `ImGuiCol_ButtonHovered`。
  3. 统一为 `iconGroup`、`resultRow`（`MenuControls.h:371-473`）补充 `buttonCursor()` 手型光标；将 `textPreview` 行步进（:294）由 `GetFontSize()` 改为 `ImGui::GetTextLineHeight()` 改善中文行距。

### U1-3 统一 `PaintHistoryPanel.h` 弹窗与本地化风格
- **涉及位置**：[native/PaintHistoryPanel.h](../native/PaintHistoryPanel.h#L108-L167)
- **实施要点**：
  1. 将 `:145-146` 原生黑底 `ImGui::SetTooltip` 替换为 `MenuControls::tip`，将 `:122` `ImGui::SeparatorText` 替换为 `MenuControls::sectionHeading`。
  2. 将渐变类型英文（`linear / radial / angle / reflected / diamond`）映射为中文（`线性 / 径向 / 角度 / 对称 / 菱形`）。
  3. 渐变历史色块底层补棋盘格并反映不透明度节点；非 RGB 色块加内边距防裁切；悬停提示补充 `"右键收藏 / 取消收藏"` 引导文案。

---

## UI-2：文本工具（画布排版窗口）人性化与美观调整

### U2-1 顶部工具栏齐平分组 & 标题栏双击最大化
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2780-L2799)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2873-L2964)、[native/MenuControls.h](../native/MenuControls.h#L248-L257)
- **实施要点**：
  1. 解决 `iconSegments`/`iconGroup`（30px）与相邻 `textSegments`/`button`（24px）顶对齐导致的 6px 锯齿台阶：在工具栏中统一使用垂直居中对齐（或让工具栏内共享按钮统一高度），按「缩放与视图 | 背景 | 旋转与聚焦 | 撤销重做」以细竖线分区。
  2. 修复 `:2937` `joinToolbar` 对撤销/重做的宽度估算（将 `scopedStyles` 条件修正为与渲染一致的 `!revision.empty()`），消除 1080p 下的意外双行折行。
  3. 给 `windowDragBar`（`MenuControls.h:248-257`）补上 1px 底部分割线、轻悬停反馈，并在 [native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2784) 支持标题栏**双击切换最大化/还原**。

### U2-2 右栏大瘦身：移走高危误触按钮、精简说明书墙、预留滚动条
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2558-L2725)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2980-L2985)
- **实施要点**：
  1. **降级高危覆盖按钮**：把右栏最顶部的全宽按钮 `"重新读取文字（覆盖草稿）"`（:2615）改为图层名称右侧的紧凑图标按钮（图标 `88`，悬停提示 `"重新读取 Photoshop 文字（将覆盖当前草稿）"`），大幅降低误点风险并释放首屏空间。
  2. **清理常驻大段说明文字**：将拆分（:2690）与列表（:2716）下方的 4–6 行常驻段落文字压缩为 1 行简洁弱化提示（如 `"留空按行拆分，最多 64 组"` / `"Tab / Shift+Tab 调级，最多 6 级"`），完整细则移入同行的 `?` 悬停提示或控件自身 `MenuControls::tip`，确保「应用列表到文字框」等操作按钮无需滚动即露出。
  3. **右栏对齐与视觉区分**：参照左栏（:2980-2981）为右栏预留 `ScrollbarSize`；整理区中选项开关与下方执行按钮「整理文本框」拉开小间距并明确视觉层级；拆分自定义输入框的占位提示缩短避免被右缘截断。
  4. **主确认按钮高亮 + 禁用原因提示**：底部主确认动作（:2558-2593）改用 `MenuControls::primaryButton(...)`，禁用时悬停明确说明原因（如 `"等待预览结果计算完成"`、`"请先确认或移开字体试用"`、`"正文不能为空"`）。

### U2-3 左栏排版控件顺手化：数值拖调、字体搜索直达、消除行距跳动
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2167-L2395)、[native/MenuControls.h](../native/MenuControls.h#L162-L204)、[native/FontSampleRaster.h](../native/FontSampleRaster.h#L98-L149)
- **实施要点**：
  1. **支持拖动微调（Scrub）**：为左栏 11 个数值属性（字号、行距、字距、基线偏移、水平/垂直缩放、段前/段后距、左/右/首行缩进、手动字偶）的前置小图标增加水平拖拽调值（悬停显示 `IDC_SIZEWE` 光标，拖动按合理步进实时修改，按住 `Shift` 精细调整；单击输入框仍可精确键入，输入框聚焦时支持 `↑/↓` 步进微调）。
  2. **修复下拉框 Bug 与搜索体验**：
     - [native/MenuControls.h](../native/MenuControls.h#L172) 增加 `emptyText` 参数，彻底修复空「样式预设」错误显示 `"正在读取字体…"` 的缺陷；
     - 字体族/字重/预设下拉打开首帧（`ImGui::IsWindowAppearing()`）自动聚焦过滤框 `##filter` 并滚动定位到当前选中项；
     - 候选行高由裸 `GetTextLineHeight()` 改为增加上下留白（如 `+ 6*scale`），中文样本不再上下贴边。
  3. **稳定行距与颜色读数**：行距切换「自动 / 固定」保持固定两列占位不撑开额外行高；文字颜色修改后继续展示 `#RRGGBB` 十六进制值（移除 `:2364` 隐藏条件），并在文字属性组顶部或同行右侧统一放置恢复图标，不再占独立整行。

### U2-4 底部查找栏、画布状态与标准快捷键补齐
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2594-L2612)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2997-L3085)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L3193-L3381)
- **实施要点**：
  1. **底部查找替换栏**：顶部增加 1px 分隔线并修正 `:2998` 多余的 `2*WindowPadding.y` 空隙；在「查找内容」旁显示实时匹配计数胶囊（如 `3 处匹配`）；支持在查找框按 `Enter` 确认/跳转。
  2. **画布视觉增强**：画布顶部状态条在 `canvasAngle != 0` 时追加当前旋转角度（如 `本地草稿 · 100% · 15°`），旋转罗盘（:3356-3368）旁实时显示角度读数；段落框调框手柄（:3193, :3260）改为带外白/内深双色对比描边的清晰方块（悬停放大）。
  3. **标准键盘流**：
     - `Esc` 分层处理：正在画布输入正文 → 退出正文输入返回浏览态（可立即用 `F/Z/R/Space`）；正在取点/框选放大/拆分预览 → 退出对应子模式；完全空闲且无修改或确认关闭时收起窗口；
     - `Ctrl+F` 聚焦底部查找框；`Ctrl+Enter` 触发主确认写回；`Ctrl+0` 适合窗口、`Ctrl+=` / `Ctrl+-` 放大/缩小画布。

---

## UI-3：表格工具（独立表格 & 同画布表格）视觉与电子表格手感

### U3-1 补齐独立表格顶部工具栏与布局完整性
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2804-L2818)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1676-L1715)
- **现状问题**：`standaloneTable == true` 直接跳过了顶部工具栏，丢失了 [UI-GUIDE.md](../docs/UI-GUIDE.md#L25) 要求的文档/透明/纯色背景切换、缩放/适合窗口和撤销/重做入口；且画布与 210px 右栏间缺少分隔线、右下主按钮未右对齐。
- **实施要点**：
  1. 在独立表格顶部复用共享的精简画布工具栏（缩放 `- / + / 适合窗口`、背景 `文档 / 透明 / 纯色`、撤销/重做），画布左上角显示缩放比例状态（如 `原画布 · 100%`）。
  2. 在画布与右侧表格属性栏之间补上 1px 竖分隔线；右下角主按钮（「创建独立表格」/「更新独立表格」）改为右对齐的 `MenuControls::primaryButton(...)` 并附带禁用原因提示（例如标签模式全空时明确提示 `"请先输入至少一个标签"`）。

### U3-2 右侧表格属性清晰分组、消除选格跳动与文案统一
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1534-L1648)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L2967-L2978)
- **实施要点**：
  1. 用 `MenuControls::sectionHeading` 清晰划分四组：
     - **结构**：`网格 | 标签` 模式切换、紧凑加减行列图标组（清晰分成“行 +/-”与“列 +/-”两组，带中文悬停提示）、并排 `行数 / 列数` 数值拖调；
     - **尺寸与对齐**：并排 `W` / `H` 数值输入（替代两行占满宽度的只读感长条，支持拖调与输入），表级对齐使用**图标分段**（左/中/右图标 `50/51/52`）；
     - **当前列**：**常驻固定位置**（不再因 `tableCell == -1` 整块消失导致下方样式上下跳动；未选中列时标题显示 `"当前列（请先点选单元格）"` 并原位禁用），列对齐用**图标分段**（`继承 + 左/中/右` 一行容纳，彻底消除“左对齐 vs 靠左”文案割裂和 3+1 折行）；
     - **外观**：`填充色`、`交替填色`、`自定内边距`、`圆角`，勾选填色后同行右侧直接展示可点击颜色色块预览。

### U3-3 电子表格级画布交互与视觉引导
- **涉及位置**：[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1450-L1465)、[native/MenuToolsPanel.h](../native/MenuToolsPanel.h#L1721-L1967)
- **实施要点**：
  1. **按编辑会话合并撤销栈**：修改 `editTableCell`（:1455-1462），仅在开始编辑某单元格或切换单元格时记录一次 `checkpointDraft`（或 500 ms 合并同一格连续输入），避免输入 25 字冲光整个 24 步撤销栈。
  2. **完善键盘操作**：
     - 选中单元格（未进入输入态）时：直接输入字符立即进入编辑并写入该字符；按 `Delete` / `Backspace` 清空该格内容；
     - 正在编辑单元格时：按 `Esc` 撤销本次单元格内改动并退回选中态；按 `Tab` / `Shift+Tab` 顺/逆移格（在末格按 `Tab` 可选自动跳回首格或提示新增行），`Enter` 下移一行；
     - 画布支持 `Space + 左键拖动` 平移（与文本画布一致，不再强依赖鼠标中键）。
  3. **画布视觉精致化**：
     - 给 `A/B/C` 列标和 `1/2/3` 行标画出清晰细边框及可拖拽列分隔线（悬停高亮为强调色竖线），修复左上角移动抓手图标拉伸问题（按 `controlIconSize` 居中绘制 + 悬停高亮）；
     - 在表格最右列外缘与最底行外缘提供轻量的快捷 `+` 按钮（悬停高亮，一键增列/增行）；
     - **标签模式**下空单元格绘制淡虚线外框（不再完全透明盲点）；
     - **无填充色透明底**时，根据画布背景明暗自适应预览文字颜色，避免深色画布上黑字看不清；
     - 尽量让行内 `gridCellInput` 与单元格 DirectWrite 渲染的字号、内边距和对齐保持一致，大幅减轻点击编辑时的文字跳动。

---

## UI-4：渐变叠加与形状颜色面板精致化与防误触

### U4-1 释放已隐藏的操作提示、补齐拖移把手与本地撤销栈
- **涉及位置**：[native/GradientPanel.h](../native/GradientPanel.h#L656-L757)、[native/MenuHost.cpp](../native/MenuHost.cpp#L755)、[native/MenuHost.cpp](../native/MenuHost.cpp#L1112-L1124)、[native/MenuHost.cpp](../native/MenuHost.cpp#L1490-L1504)
- **实施要点**：
  1. **显示常态操作提示**：放开 [GradientPanel.h](../native/GradientPanel.h#L743) 仅 `phase == "error"` 才渲染 `message` 的限制——报错态用主题警示色，普通态（如 `"空格平移 · Z 缩放 · R 旋转 · Enter 应用 · Esc 取消"`、`"等待 Photoshop 更新画布位置"`、`"点击画布取色 · Esc 取消"`）以弱化 `Secondary` 轻提示展示在底栏/顶栏，让用户一眼知道所有快捷手势。
  2. **本地 `Ctrl+Z / Ctrl+Y` 撤销重做**：在 `GradientPanel` 中增加轻量本地草稿历史栈（最多 32 步，记录每次增/删/移色标、改色、切类型、粘贴与画布取色；拖动过程按松手合并为 1 步），在编辑窗口与 PS 画布叠加期间支持 `Ctrl+Z` / `Ctrl+Y` 撤回误操作并同步刷新实时预览。
  3. **可视拖移把手 & 控件清晰度**：
     - 在顶栏 `moveGrip` 区域绘制精致 6 点拖移抓手，并在 `MenuHost.cpp` 的 `WM_SETCURSOR` 悬停时返回 `IDC_SIZEALL`；
     - 把 `"参数"`/`"时间轴"` 翻转按钮改为清晰的 2 项分段切换（`时间轴 | 参数`）；
     - `"应用"` 改用 `MenuControls::primaryButton`，并与右侧关闭按钮 `×` 之间增加明确安全间距（如 `8*scale` 替代 `3*scale`）；
     - 加载态（:658）集成现有的 `activity::draw`（[ActivityIndicator.h](../native/ActivityIndicator.h)）旋转加载指示器。

### U4-2 美化只读占位卡、时间轴、不透明度条与取色器
- **涉及位置**：[native/GradientPanel.h](../native/GradientPanel.h#L284-L453)、[native/GradientPanel.h](../native/GradientPanel.h#L590-L618)、[native/PerceptualPicker.h](../native/PerceptualPicker.h#L116-L169)、[native/MenuHost.cpp](../native/MenuHost.cpp#L386-L403)
- **实施要点**：
  1. **精修只读占位卡（`awaitingPointer`）**：收紧占位卡底部多余的空白死区，让缓存时间轴垂直居中，左上角提示改用轻巧的胶囊徽标（如 `"移入编辑渐变"`）配细强调外框。
  2. **悬浮面板立体分离**：给渐变停靠主面板与右侧取色面板加清晰的对比外框（或扩展窗口裁剪区域复用 [MenuShadow.h](../native/MenuShadow.h) 柔影），确保浮在亮色或暗色画布上都有干净的边界层次。
  3. **时间轴更易读易控**：
     - 叠加模式下适当增高色标轨间距（避免 PS 大字号下 `0%..100%` 刻度与透明度色标打架），画出淡色透明度/颜色双轨基线；
     - 悬停任意色标或透明度节点显示手型光标与精细提示（`颜色标 · 50% · #3A6B9C` / `透明度 · 50% · 100%`）；全览缩放条主体悬停显示移动光标与提示。
  4. **不透明度滑轨 & 取色器精修**：
     - 不透明度条补 `0% / 50% / 100%` 细刻度，把裸 2px 竖线滑块（:614）升级为带白黑反差描边的清晰拉手（在纯白 100% 端也清晰可见）；
     - 取色器在 `R / G / B` 通道旁补齐快捷 `HEX` 输入与当前/原始色对比小色块；给 SV 方块补十字光标、色相条补横向指示刻度与手型光标，并支持按住 `Shift` 精细拖动。

### U4-3 渐变画布控制柄手感与防误操作
- **涉及位置**：[native/GradientCanvasPanel.h](../native/GradientCanvasPanel.h#L272-L393)、[native/GradientCanvasPanel.h](../native/GradientCanvasPanel.h#L540-L729)
- **实施要点**：
  1. **扩大命中热区 + 悬停反馈**：保持色标（4.8px 半径）和中点（3.45px 半径）精致视觉尺寸，但命中测试增加 `+3.5*dpi` 容错半径；记录当前 `hoveredHandle`，悬停时绘制柔和外高亮圈并按手柄类型显示清晰提示与光标（色标 / 中点 / 中心点 / 半径 / 旋转）。
  2. **选中态双色对比环**：选中色标与控制点外侧绘制白+主题强调色双环，在任意复杂底图上都清晰突出。
  3. **拖出删除的明确视觉警示**：当拖动色标垂直偏离轨道超过删除阈值（`24*dpi`，:272）时，实时将该色标变半透明并在旁绘制 `×` 警示标记（拖回轨道立即恢复），彻底消除“松手才发现色标被删了”的惊吓。
  4. **降低空白画布误点取色风险**：保留快捷取色的同时，在取色触发后给出轻量反馈（并在本地撤销栈记 1 步，允许立即 `Ctrl+Z` 恢复原色）。

### U4-4 形状颜色面板：消除羽化/密度盲拖 & 补齐图案搜索
- **涉及位置**：[native/ShapeColorEditor.h](../native/ShapeColorEditor.h#L198)、[native/ShapeColorEditor.h](../native/ShapeColorEditor.h#L344-L376)、[native/ShapeColorEditor.h](../native/ShapeColorEditor.h#L1003-L1131)、[native/MenuHost.cpp](../native/MenuHost.cpp#L2088-L2097)、[native/MenuHost.cpp](../native/MenuHost.cpp#L2701)
- **实施要点**：
  1. **解决羽化/密度拖动期间盲拖**：修改 `MenuHost.cpp:2701` 及 `ShapeColorEditor.h:1124-1131`，当用户**正在拖动**羽化或密度滑轨（`IsItemActive()`）时，在滑轨上方/旁侧持续显示当前实时数值与单位（如 `羽化 12.5 px` / `密度 75%`），并在未拖动悬停时保留 `"双击可输入数值"` 提示。
  2. **128 项图案选择器补搜索框**：参照 `MenuControls::listChoice` 为图案下拉补过滤输入框，并为加载中的图案缩略图绘制规整占位框。
  3. **统一描边宽度与 Hex 校验反馈**：将描边宽度（:1099）迁移到标准 `MenuControls` 数值控件；Hex 输入格式未完整时以柔和警示边提示，不再静默回弹。

---

## 2. 门禁测试与实屏验收清单

每次完成一个子阶段（`UI-1` → `UI-4`），依次执行以下验证后再进入下一阶段：

```powershell
# 1. UI 契约静态门禁（强制，不得绕过）
python -m unittest tests.test_menu_ui_contract tests.test_theme tests.test_render_mode

# 2. 原生编译与自测（build-menu-host.ps1 内置运行 UI 契约）
.\tools\build-menu-host.ps1
.\native\MenuHost.exe --self-test

# 若涉及 HotkeyHost（如 UI-4 的光标/快捷键透传）
.\tools\build-hotkey-host.ps1
.\native\HotkeyHost.exe --self-test

# 3. 关联功能回归
python -m unittest tests.test_menu_tools tests.test_typeset_draft tests.test_gradient_editor tests.test_shape_paint tests.test_paint_clipboard
```

### 实机视觉与交互验收矩阵（Photoshop 24.0.1，先双核 `Below Normal`，再正常）

| 验收维度 | 检查要点 |
| --- | --- |
| **主题与字号矩阵** | 覆盖 Photoshop 暗色（dark-gray）与浅色（light-gray）主题，以及小 / 中 / 大三档字号，检查主按钮对比度、弱化标题清晰度、滚动条与提示框不裁切不重叠 |
| **分辨率与 DPI** | 覆盖 4K/200% DPI 与 1080p 工作区（含屏幕右缘、窄窗口 520px），验证顶栏不意外折行、表格/文本右栏与渐变压底板完整可见 |
| **文本工具体验** | 图标拖调数值、字体下拉自动聚焦搜索、禁用按钮悬停原因、`Esc`/`Ctrl+F`/`Ctrl+Enter`、关闭无新增历史、提交后一次撤销 |
| **表格工具体验** | 独立表格顶栏（三种背景+缩放+撤销）、连续输入合并撤销、直打/Delete/Esc/Space 平移、列宽分隔线拖拽、标签模式空格虚线与提交一次撤销 |
| **渐变与形状体验** | 占位卡收紧居中、移入前无画布控制柄、常态快捷提示可见、`Ctrl+Z/Y` 本地撤销、放大热区拖拽色标/中点、拖出删除 `×` 警示、切出返回后首键 `F/Z/R/Space`、羽化/密度拖动实时数值显示 |
| **性能回归守门** | 对照 `0.4.481` 流畅度基线与 Phase 3 静止 CPU，确认新增视觉反馈与悬停高亮未在 WARP/CPU 模式下引起拖动掉帧 |
