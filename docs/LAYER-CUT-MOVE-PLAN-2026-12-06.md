# 新功能实施计划：快捷剪切标记图层 → 选目标图层 B → 点击上方/下方移动

- **基线版本**：主程序 `0.4.531` / UXP `0.3.164`（流畅度基线 `0.4.481`）
- **制定日期**：2026-12-06
- **对应待办来源**：[TODO.md](../TODO.md) 第 6 项「标记图层，到目标位置粘贴移动」与 [TODO-IMPLEMENTATION.md](TODO-IMPLEMENTATION.md#6-标记图层到目标上方或下方移动) 的完整交互细化方案
- **核心交互目标**：在 Photoshop 中选中 1 个或多个图层/组 → 按剪切标记快捷键（默认 **`CapsLock+X`**；与 `Caps+D` 复制形状填充、`Caps+C` 复制图层样式、`Caps+D+C` 一起复制、`Caps+V` 持续粘贴构成左手完整键位组，设置页可自定义）进入临时标记状态 → 自由点选另一个目标图层 B → 基于图层 B 的位置立即浮出「**↑ 上方** / **↓ 下方**」定位选项（悬停带插入线预览）→ 点击即把已标记图层一次性移动到目标 B 的上方或下方，保留原对象身份与相对顺序，支持一次 Photoshop 撤销。

---

## 0. 产品红线与交互不变量（实施全程必须遵守）

1. **原对象移动，严禁复制删除伪造**：底层只允许通过 UXP `Layer.move(anchor, PLACEBEFORE / PLACEAFTER)` 移动真实图层/组，保证图层 ID、子树结构、样式、蒙版、剪贴关系与智能对象链接身份不变。
2. **单次历史事务与严格回滚**：整个移动在单一 `executeAsModal` + `suspendHistory` 内完成，Photoshop 按一次 `Ctrl+Z` 精确恢复原父组、原顺序与原选区；写后全树读回核验不符立即回滚；回滚异常标记 `resultUnknown = true`，严格遵守 `PendingUxp` 未知不重发。
3. **非侵入、不抢焦点、不阻断 PS 选层**：临时状态胶囊与基于图层 B 弹出的「上方 / 下方」选择控件均为 `WS_EX_NOACTIVATE` 非激活浮窗（仿 [IsolationHintPanel.h](../native/IsolationHintPanel.h)），绝不抢走 Photoshop 焦点，不遮挡图层 B 名称与眼睛列，允许用户反复改选不同目标图层直至确认或取消。
4. **遵循 UI 契约与既有入口**：
   - 新增原生面板 [native/LayerMovePanel.h](../native/LayerMovePanel.h) 严格遵守 [tests/test_menu_ui_contract.py](../tests/test_menu_ui_contract.py)（使用 `MenuControls::PanelStyle`、`surface`/`outline`/`segment`/`iconText`、`MenuTypography` 语义字号与 `MenuHost.cpp::theme()` 主题色，禁止 `IM_COL32`/`ImVec4`/裸 ImGui 控件）。
   - 保留现有全部 Caps 快捷键、普通 Caps 读层顺序、剪贴板圆环、中文输入法临时禁用、`Ctrl+Alt+CapsLock` 透传与 `filter_lock` 独立锁。
   - 默认快捷键 **`CapsLock+X`** 接入既有快捷键配置体系（[backend/settings.py](../backend/settings.py)），允许用户在设置中自定义或清空，且对历史配置文件自动补齐默认值不破坏旧配置加载。

---

## 1. 完整用户交互流与状态机设计

```text
[Idle]
  │  在 PS 选中 1..N 个可移动图层/组，按 CapsLock+X（或在 Caps 图层菜单点“剪切移动”）
  ▼
[Armed / 等待选目标]
  │  - 后台内存中保存：(ps_session, document_id, source_ids[从上到下顺序], source_summary)
  │  - 浮出紧凑状态胶囊：「已标记 N 个图层待移动 · 请选择目标图层 · Esc 取消」
  │  - 此时不改 PS 文档、不产生历史
  │  - 若再次按 CapsLock+X：直接改标当前新选中的图层（支持快速重选源）
  │  - 若按 Esc / 点击胶囊 × / 切换文档 / 关闭文档 / UXP 失联：退出回到 [Idle]
  ▼  用户点选了不同于源集合的目标图层 B（通过图层面板点击、画布选层或 Caps+W/S）
[TargetReady / 目标 B 就绪]
  │  - 后台校验目标 B 可用性（上方可用 / 下方可用 / 不可用原因）
  │  - 基于图层 B 弹出非激活悬浮「↑ 上方 / ↓ 下方」双段定位气泡：
  │      · 首选锚点：复用 GradientLayerTint 行检测定位图层 B 在图层面板中的真实行矩形 rowRect，
  │        贴合图层 B 左侧边缘（或安全避让右侧/行旁）垂直呈现「↑ 上方」「↓ 下方」，
  │        悬停「上方」时在 rowRect 顶边画主题强调色插入指示线，悬停「下方」时在 rowRect 底边画插入指示线。
  │      · 回退锚点：当图层 B 滚出面板可视区、多选、图层面板隐藏或主题行检测未命中时，
  │        自动在当前鼠标位置附近（受 PS 工作区与屏幕边界约束）或图层面板内安全区呈现同一组「↑ 上方 / ↓ 下方」。
  │  - 若用户改选了图层 C：气泡自动平滑跟随到图层 C
  │  - 若点击「↑ 上方」或「↓ 下方」（或触发对应确认）：进入 [Executing]
  ▼
[Executing / 事务移动]
  │  - 立刻隐藏定位气泡，经 operation_lock + PendingUxp 派发 layer.moveToTarget
  │  - PS 单次 suspendHistory 内完成移动与全树读回校验
  ▼
[Idle] + 2 秒轻量结果提示（如「已将 3 个图层移到「图层 B」上方」）
```

### 关键边界规则（必须全部覆盖）

| 边界场景 | 预期行为 |
| --- | --- |
| **源包含背景层 / 位置锁定 / 全锁 / 父组锁定** | 按 `CapsLock+X` 时直接拒绝并弹出轻量提示（如「背景层不可移动」「请先解锁图层或父组」），不进入临时状态 |
| **源同时选中父组及其子层** | 进入临时状态与执行前均自动归一化，**仅保留最外层选中对象**，子树随父组整体移动，不拆分父子关系 |
| **源来自跨父组多选** | 允许标记（按当前文档树自上而下顺序记录相对堆叠）；执行时全部移入目标 B 所在父组并严格保持该相对顺序 |
| **目标 B 与源完全相同** | 保持 `[Armed]` 状态，不弹出「上方 / 下方」气泡 |
| **目标 B 与源部分重合，或目标 B 位于任一源组子树内部** | 气泡显示禁用原因（如「不能移动到自身或组内」），保持标记供用户改选其他目标 |
| **目标 B 为背景层** | 「↑ 上方」可用、「↓ 下方」禁用并提示「不能移动到背景层下方」 |
| **目标 B 为多选** | 若多个目标属于同一父组：「↑ 上方」锚定最上方目标、「↓ 下方」锚定最下方目标；若目标跨父组：禁用并提示「请选择同一父组内的目标图层」 |
| **目标 B 所在父组被锁定** | 禁用并提示「目标父组已锁定，请先解锁」 |
| **等待期间某个源图层在 PS 中被删除或文档切换** | 切换文档时自动取消临时状态并提示；源图层缺失时执行前核验拒绝、保留原文档零改动并清理失效标记 |
| **文字编辑 / 重命名 / 对话框 / 非 PS 前台** | `CapsLock+X` 与临时态 `Esc` 严格遵守既有输入保护，不拦截重命名/文字/对话框的按键；切出其他应用时自动隐藏浮窗，切回 PS 且文档未变时自动恢复显示 |

---

## 2. 分阶段实施路线（`M-1` → `M-4`）

### M-1：UXP 事务执行器 `layer.moveToTarget` + 后端命令契约
- **涉及文件**：
  - [uxp/offline-probe/labels.js](../uxp/offline-probe/labels.js#L1866-L2125)（复用 `moveDocumentTop/Bottom` 所在 `createCapsActions` 的树快照、锁校验、历史事务与回滚框架）
  - [backend/commands.py](../backend/commands.py#L23-L110)（注册 `layer.moveToTarget` 契约与参数校验）
  - [backend/uxp_bridge.py](../backend/uxp_bridge.py)（将 `layer.moveToTarget` 及其 `params` 透传给 UXP，走既有 `PendingUxp` 持久保护）
- **实现要点**：
  1. **参数校验（`commands.py` + `labels.js` 双端校验）**：
     - `params` 结构：`{"source_ids": [int, ...], "target_ids": [int, ...], "placement": "before" | "after"}`。
     - 校验 `source_ids`（1..512 个唯一正整数）、`target_ids`（1..512 个唯一正整数）、`placement in ("before", "after")`。
  2. **UXP `executeAsModal` + `suspendHistory` 事务逻辑**：
     - 写前 `capture()` 核对 `session` 与 `document_id` 与调用方传入目标一致；
     - 遍历整棵文档树构建 `byId`、`parentId(layer)`、`ancestors(layer)`、`flatOrder`（自上而下）；
     - 核对全部 `source_ids` 与 `target_ids` 均存在；
     - 归一化 `sources`：过滤掉“其祖先也在 `source_ids` 中”的子层，并按 `flatOrder` 自上而下排序得到 `orderedSources`；
     - 校验每个 `source` 非背景层、未锁定（`allLocked || positionLocked`）、所有祖先父组未锁定；
     - 校验 `targets` 全部拥有相同的目标父组 `destParent`（允许根级 `null`），`destParent` 及其祖先未锁定；
     - 校验任意 `target` 不在 `orderedSources` 及其子树集合 `movingSubtree` 中；
     - 按 `flatOrder` 在 `destParent` 子列表下取锚点：`anchor = (placement === 'before') ? topMostTarget : bottomMostTarget`；若 `placement === 'after' && anchor.isBackgroundLayer` 拒绝；
     - 执行移动：
       - `placement === 'before'`：按 `orderedSources` **正序**依次 `await layer.move(anchor, ps.constants.ElementPlacement.PLACEBEFORE)`；
       - `placement === 'after'`：按 `[...orderedSources].reverse()` **逆序**依次 `await layer.move(anchor, ps.constants.ElementPlacement.PLACEAFTER)`；
       - 每步检查 `context.isCancelled`。
     - **写后全树读回核验**：
       - 重建整棵文档树 `now = tree(doc.layers)`；
       - 断言总层数与 ID 集合不变；
       - 断言 `destParent` 下 `orderedSources` 紧邻 `anchor` 的对应侧且内部相对顺序完全等于 `orderedSources.map(l => l.id)`；
       - 断言所有 `movingSubtree` 内非顶层子层的 `parent` 未变，所有非移动层的 `parent` 与相对顺序未变；
       - 尝试恢复选区为 `orderedSources`（便于用户立刻看到移动后的图层），若多选恢复失败不误损文档并按实际选区回传 `selection_context`；
       - 核验不通过立即 `resumeHistory(history, false)` 回滚并抛错；回滚失败标 `resultUnknown = true`。
  3. **只读评估辅助（用于目标 B 实时预览按钮可用性）**：
     - 后端可基于已读取的图层上下文或新增轻量只读检查，在进入 `[TargetReady]` 时准确判断 `can_before`、`can_after` 及禁用原因，避免用户点完才报错。
- **自动化测试**：
  - 新增 `tools/test-layer-cut-move.cjs`（参照 [tools/test-document-sort.cjs](../tools/test-document-sort.cjs)）：覆盖单层/多层/整组、同组/跨组移到上方与下方、父子同选归一化、不连续多选相对顺序保持、背景层上方允许/下方拒绝、目标在源组内拒绝、跨父组多选目标拒绝、源或目标父组锁定拒绝、源缺失拒绝、读回失败回滚、回滚异常 `resultUnknown=true`。

### M-2：后端标记状态机、快捷键 `CapsLock+X` 与热键路由
- **涉及文件**：
  - 新增 [backend/layer_move.py](../backend/layer_move.py)（集中维护临时标记状态机，避免膨胀 `main.py`/`desktop.py`）
  - [backend/settings.py](../backend/settings.py#L15-L21)（在 `DEFAULTS["shortcuts"]` 新增 `"cutMove": "capslock+x"`，并在 `validate()` 中对缺少 `cutMove` 的旧用户配置自动兼容回填默认键或空键避免冲突）
  - [native/HotkeyHost.cpp](../native/HotkeyHost.cpp#L15-L45) & `parse()`（新增 `CutMove` 动作绑定；并在临时标记激活期间，当 Photoshop 非输入区域按 `Esc` 时向后台发出 `layer.move.cancel` 消费并退出临时态）
  - [backend/desktop.py](../backend/desktop.py)（监听 `layer_context` 变化回调通知 `LayerMoveManager`、把状态同步给 `MenuHost` 和 `HotkeyHost`）
  - [backend/main.py](../backend/main.py)（接入 `layer.move.mark`、`layer.move.execute`、`layer.move.cancel` 路由）
- **实现要点**：
  1. **`LayerMoveManager` 状态（纯内存，不落盘污染配置）**：
     - 字段：`active`、`session`、`document_id`、`source_ids`、`source_names`、`source_count`、`target_ids`、`target_name`、`can_before`、`can_after`、`reason`、`mark_epoch`。
     - `mark()`：在 PS 非输入前台触发 `CapsLock+X` 时，读取当前已核验的选中目标（若缓存过期则做一次轻量只读 `capture`/检查），校验非空、非背景、非锁定后写入标记，递增 `mark_epoch`，向 `MenuHost` 发送 `layer.move.state` 事件，向 `HotkeyHost` 同步 `layer_move_active = true`。
     - `on_layer_context(snapshot)`：每当 `Desktop._monitor_layer_context` 收到更新时自动驱动状态流转：
       - 若 `session` 或 `document_id` 变化 → 自动 `cancel(reason="文档已切换")`；
       - 若选区仍等于 `source_ids` → 保持 `phase="waiting"`；
       - 若选区变为新目标 `B` → 计算 `can_before / can_after / reason`，向 `MenuHost` 推送 `phase="target"` + 目标名 + 可用状态。
     - `execute(placement)`：校验 `active`、`mark_epoch`、`placement`、`can_before/can_after` 与当前实时选区一致后，经 `operation_lock` 调 `layer.moveToTarget`；成功后自动 `clear()` 并向 `MenuHost` 发送完成提示；失败时视情况保留标记或安全清空（若目标失效/文档变化则清空，若仅临时忙碌则可保留）。
     - `cancel()`：立即清空内存状态、关闭浮窗、`layer_move_active = false`，不向 PS 发送任何命令。
  2. **热键防冲突与兼容**：
     - `settings.py:validate()` 读取旧配置文件若缺少 `cutMove` 字段，检查 `capslock+x` 未被用户占用时自动填入 `"capslock+x"`，若已被其他动作占用则安全置 `""` 并保留原配置不报错。
     - 临时状态下在 PS 非输入区按 `Esc` 优先退出临时标记态（不误触发 PS 原生取消或影响文字编辑/重命名/对话框里的 `Esc`）。
- **自动化测试**：
  - 新增 `tests/test_layer_move.py`（覆盖状态流转、`mark` 校验、二次按 `Caps+X` 改标、文档切换自动取消、选区回源隐藏按钮、背景层单侧禁用、跨父组目标禁用、忙碌/未知结果保护、旧配置缺 `cutMove` 自动兼容）。
  - 更新 `HotkeyHost.exe --self-test` 覆盖 `cutMove` 组合键与临时态 `Esc` 路由。

### M-3：原生悬浮 UI —— 状态胶囊 + 基于图层 B 锚定的「↑ 上方 / ↓ 下方」选择面板
- **涉及文件**：
  - 新增 [native/LayerMovePanel.h](../native/LayerMovePanel.h)
  - 复用 [native/GradientLayerTint.h](../native/GradientLayerTint.h#L53-L182) 的图层面板查找与选中行矩形检测逻辑（提取共享行定位辅助 `LayersPanelRowLocator` 供渐变高亮与图层移动面板共同复用，避免重复实现）
  - [native/MenuHost.cpp](../native/MenuHost.cpp)（接收 `layer.move.state` 事件并驱动 `LayerMovePanel` 生命周期与渲染）
  - [native/MenuControls.h](../native/MenuControls.h)（按需复用现有 `surface`、`outline`、`segment`、`iconText`、`tip`）
- **交互与视觉设计细节**：
  1. **双组件结构（均为 `WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE` 非激活浮窗，归属 PS 主窗 `owner`）**：
     - **顶部状态胶囊**（类似 `IsolationHintPanel.h`，位置在图层面板顶部外缘或文档画布左上角避让隔离提示）：
       - 文案：`已剪切 N 层 · 选目标后点上方/下方`（选中目标后变为 `移动 N 层到「图层B」`），右侧附轻量 `×` 取消按钮；
       - 仅在 PS 处于前台且启用时可见，切到其他应用自动隐藏，切回 PS 自动恢复。
     - **基于图层 B 的「↑ 上方 / ↓ 下方」定位气泡**（仅在 `phase == "target"` 时出现）：
       - **首选定位（贴合图层 B 行）**：调用共享 `LayersPanelRowLocator::row(owner, theme, ...)` 获取图层 B 在图层面板中的真实屏幕矩形 `rowRect` 与面板矩形 `panelRect`。将两枚纵向共享外框按钮（「↑ 移到上方」「↓ 移到下方」，共用 `MenuControls::segment` 与细线分隔）贴靠在 **`rowRect` 紧左侧外缘**（与 `rowRect` 垂直居中对齐，绝不遮挡图层 B 自身眼睛图标、缩略图和名称；若左侧贴屏边则自动避让到面板内右缘安全区）。
       - **所见即所得插入预览线**：当鼠标悬停在「↑ 移到上方」且可用时，在 `rowRect.top` 沿图层面板整行宽度绘制一条 `2*scale` 高的**主题强调色插入指示线**（两端带小圆点/三角锚）；悬停在「↓ 移到下方」且可用时，在 `rowRect.bottom` 绘制插入指示线！鼠标离开即消失。
       - **安全回退定位**：若 `rowRect` 为空（例如图层 B 已滚动出可视区、目标为多选、图层面板隐藏或主题未命中），自动将同一组「↑ 上方 / ↓ 下方」气泡锚定在**上次点击/当前光标安全偏移处**（受 PS 工作区与屏幕边界约束），保证在任何布局和主题下 100% 可用。
       - **禁用反馈**：某侧禁用（如背景层下方）或双侧禁用（如目标在源组内）时，灰显对应项并在悬停时用黄色 `MenuControls::tip` 显示后端给出的明确原因。
       - **点击派发**：`WM_LBUTTONUP` 命中可用项时立即隐藏气泡并向后端输出 `{"type":"action","action":"layer.move.execute","params":{"placement":"before"|"after","epoch":...}}`，绝不触发二次点击。
  2. **性能约束（2 核 Below Normal / WARP）**：
     - 仅在 `layerMove.active == true` 时启用行定位采样（复用 `GradientLayerTint` 的 300 ms 缓存 + 仅在选区变化/滚动/面板移动时刷新），非临时状态下**零 CPU、零 GDI 占用**。
     - 遵循 `MenuHost` 既有 UI 契约，三档字号（小/中/大）、四套主题与 1080p / 200% DPI 全部同步缩放。

### M-4：Caps 菜单辅助入口 & 设置页集成（可选顺手补齐）
- 在设置界面快捷键列表增加「剪切标记图层移动（`cutMove`，默认 `CapsLock+X`）」配置项（确保前端/原生设置校验与中英翻译同步）。
- （可选）在普通 Caps 图层菜单的排序组旁提供轻量图标/提示，或在已进入临时状态时于普通 Caps 菜单提示当前待移动状态，不移动既有 Caps 按钮锚点。

---

## 3. 自动化门禁与构建命令

```powershell
# 1. 原生组件构建与自测
.\tools\build-hotkey-host.ps1
.\tools\build-menu-host.ps1
.\native\HotkeyHost.exe --self-test
.\native\MenuHost.exe --self-test

# 2. UI 契约与后端专项单测
python -m unittest tests.test_menu_ui_contract tests.test_layer_move tests.test_commands tests.test_caps_input tests.test_backend

# 3. UXP Node 专项测试（含新增与既有排序防回归）
node tools/test-layer-cut-move.cjs
node tools/test-document-sort.cjs
node tools/test-menu-context-slow.cjs
node tools/test-caps-clipboard.cjs

# 4. 完整冻结构建
.\build-exe.ps1
```

---

## 4. Photoshop 24.0.1 实机验收矩阵（双核 `Below Normal` + 正常配置）

打包并按 `AGENTS.md` 切换本机运行入口（核对主程序版本、新 `MenuHost.exe` / `HotkeyHost.exe` 哈希、UXP 实际加载版本与 `Medium` 完整性级别）后，在隔离多层含组 PSD 上逐项实测：

| 编号 | 实机验收场景 | 核对要点 |
| --- | --- | --- |
| **L1** | **单层同组移到上方 / 下方** | 选中图层 A 按 `CapsLock+X` → 选图层 B → 确认「↑ 上方 / ↓ 下方」准确锚定在 B 行旁且悬停显示插入线 → 点击后 A 精确落位、ID 不变、一次 `Ctrl+Z` 完整还原 |
| **L2** | **不连续多选 + 整组跨组移动** | 选中源组外不连续两层（或一个含子层的组）按 `CapsLock+X` → 选另一图层组内的图层 B → 分别测试移到 B 上方与下方，核对相对顺序、子树完整、父组正确与一次撤销 |
| **L3** | **父子同选归一化** | 同时选中某组及其内部子层按 `CapsLock+X` → 移动到目标图层 B 上方，确认整组及子层保持原结构移动、不拆散 |
| **L4** | **背景层与非法目标保护** | 源含背景层或锁定层时 `CapsLock+X` 直接拒绝不入临时态；目标选背景层时仅「↑ 上方」可用、「↓ 下方」禁用并提示；目标选源组内部子层时禁用并保持标记可改选 |
| **L5** | **取消、改标、失焦与回退定位** | 测试 `Esc` 取消、点击胶囊 `×` 取消、切文档自动取消、再次按 `CapsLock+X` 直接改标新选层、切到外部应用浮窗自动隐藏再切回恢复；测试图层 B 滚出可视区时优雅回退到光标安全区 |
| **L6** | **输入保护与回归检查** | 在图层重命名/文字编辑态按 `CapsLock+X` 和 `Esc` 不误抢；核对普通 Caps、剪贴板圆环与已有 `Caps+C/V/F/W/S` 无回归；1080p 与 200% DPI 均无遮挡裁切 |
