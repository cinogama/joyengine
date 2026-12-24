# 编辑器 MCP 问题清单

本文记录 JoyECS 编辑器 MCP 相关代码的审阅发现、处理建议与处理状态。设计约定见 `doc/editor/mcp.md`（总览）及 `doc/editor/mcp/` 下的分主题文档。

优先级：

- **P0**：可能导致崩溃或数据损坏，合入 main 前必须处理
- **P1**：工具返回的结果不正确，合入 main 前必须处理
- **P2**：边界情形下的错误，或应当调整的设计
- **P3**：可维护性与使用体验层面的改进建议

处理完一项后，把对应条目的 `[ ]` 改为 `[x]`，并在总览表中更新状态。

## 审阅记录

### 2026-12-22：`abafa9f6..ba8151ad`（11 个提交）

范围：`abafa9f6`（含）到 `ba8151ad`（含）的全部提交，目的为改进 MCP/Tools 使用体验。下文条目中的行号均对应 `ba8151ad`。

方式：

- 通读全部 diff（约 5500 行新增），并对照引擎 C++ 实现核实（ToWoo 注册/注销、类型管理、动态解析器、日志格式）。
- `baozi check builtin/editor/main.wo` 通过（No syntax errors detected）。
- 按项目约定没有启动引擎；运行期结论来自代码阅读，未在引擎内实机复现。

结论：**不建议按现状合入 main。** 整体方向与分层合理，但 ISSUE-01（P0）与 ISSUE-02（P1）需要先修复；其余为设计调整与改进建议。

问题总览：

| 编号 | 级别 | 问题 | 状态 |
| --- | --- | --- | --- |
| ISSUE-01 | P0 | 已注册 ToWoo 脚本的重编译不经冻结 | 已处理（2026-12-22，49882eed；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-02 | P1 | 调试运行期常驻 / 启动系统判定重叠 | 已处理（2026-12-22，19ba3123；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-03 | P2 | 纹理通道号对数字串直接 `as int` | 已处理（2026-12-22，87fb454e；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-04 | P2 | 批量创建的结果文本缺少 EUID | 已处理（2026-12-22，e1156be4；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-05 | P2 | 调试运行启动系统缓存以 `world` 句柄为键并持有 `typeinfo` | 已处理（2026-12-22，d9544e5f；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-06 | P2 | 批量设置成员中途失败时未交代未尝试的成员 | 已处理（2026-12-22，542b8e32；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-07 | P2 | 类型重载时自动改写用户的 `types.wo` | 已处理（2026-12-22，245debcc；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-08 | P3 | 框架层按字符串键从 `dynamic` 取值，`warning` 语义共用 | 未处理 |
| ISSUE-09 | P3 | 编译错误信息靠解析日志文本还原 | 未处理 |
| ISSUE-10 | P3 | 核心视口结构体里的 MCP 专用字段 | 未处理 |
| ISSUE-11 | P3 | 预设默认值按中文菜单标签匹配 | 未处理 |
| ISSUE-12 | P3 | UI 专属逻辑进入 `Shared.wo`，静态说明文字进入返回载荷 | 未处理 |
| ISSUE-13 | P3 | UI 配置检查结果写入引擎日志 | 未处理 |
| ISSUE-14 | P3 | `editor_world_get` 输出膨胀且没有开关 | 已处理（2026-12-23，666bd9e2；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-15 | P3 | 零散的可维护性问题 | 已处理（2026-12-23，01676045、47bad2db、457e227e、879561ab、c7f68105；仅 `baozi check` 通过，未在引擎内实机验证） |
| ISSUE-16 | P3 | VFS 重生成扩到了系统脚本路径 | 未处理 |

## 一、正确性问题

- [x] **ISSUE-01（P0）已注册 ToWoo 脚本的重编译不经冻结**
  - 位置：`builtin/editor/Editor/MCPTools/ProjectTools.wo:421`（`editor_towoo_register`）、`builtin/editor/Editor/MCPTools/ResourceEdit.wo:556`（`editor_resource_create` 的 `register_only` / `overwrite`）；底层路径见 `builtin/editor/Editor/Project/ToWooCollection.wo:142`（`tryAppendComponent` / `tryAppendSystem` → `ToWooCollectionTemplate::update`）。
  - 现象：对已注册的路径，`tryAppendTowooComponent / tryAppendTowooSystem` 中的 `append` 返回 `AlreadyExist`（同路径），随后走 `update` → `je::towoo::update_system / update_component`，在主线程直接重编译，世界没有冻结。
  - 引擎侧行为：系统重注册先调用 `je_towoo_system_unregister`（`src/jeecs_woolang_towoo_script_basic.cpp:896`），最终 `delete tinfo`（`src/jeecs_basic_type_mgr.cpp:330`）；组件重声明走 `typing::reset_type`（`src/jeecs_woolang_towoo_script_basic.cpp:1411`），就地改写 `m_size / m_align` 并释放成员表（`src/jeecs_basic_type_mgr.cpp:135`）。
  - 影响：有存活世界持有该类型（系统实例、archetype、选择器、`m_play_systems`）时，会得到悬空的 typeinfo，或与旧布局不一致的组件数据。这些工具在调试运行中是明确放行的（“调试运行中允许并提示热更新”），此时游戏逻辑正在使用这些类型。
  - 与现有约定的冲突：编辑器的其它重编译路径（`checkToWooUpdated`、`recompileAllToWoo`、`editor_towoo_recompile`）全部只在冻结内执行；`recompileToWooDuringFreeze` 的注释写明“必须在世界冻结期间调用”。
  - 来源：`append → update` 原本只用于浏览器原地覆盖已注册文件（`ToWooCollection.wo:100`）。`editor_resource_create` 的 `overwrite` 路径在本次范围之前已经存在；`editor_towoo_register` 与 `register_only` 由 0adb8feb 新增；98ceaad2 起这些工具在调试运行中放行，并把“同路径已注册则重新编译”写进了工具描述。
  - 建议：已注册的路径改走 `submitFreezeJob`（与 `editor_towoo_recompile` 相同的冻结 → 重编译 → 重建流程，可增加单脚本版本），或直接拒绝并提示改用 `editor_towoo_recompile`；只有全新注册才走直接 append。浏览器原地覆盖流程是否一并收口，可单独决定。
  - 处理（2026-12-22）：
    - 根因收口在 `ToWooCollection.wo`：四个 `append*`（`appendComponent` / `appendSystem` / `tryAppendComponent` / `tryAppendSystem`）只做全新注册，删掉“同路径已注册 → 直接 `update`”的分支（无 UI 版对此返回“已注册，重新编译须经世界冻结”）；新增 `ToWooCollection::update(path)`（按后缀分派到 `updateComponent` / `updateSystem`），注明只能在冻结期间调用。
    - `Project.wo` 新增单脚本重编译：`recompileToWooDuringFreeze(path)`（无 UI，冻结期内调用）与 `recompileToWoo(path)`（带 FreezeWorldsTodo 窗口）；原全量版 `recompileToWooDuringFreeze()` 改名 `recompileAllToWooDuringFreeze()`，两个带窗口的入口共用 `recompileToWooWithFreezeTodo`。
    - `editor_towoo_register` 改注册为 `WorldAccess::FREEZE`。同路径已注册 → `submitFreezeJob` 内重编译该脚本（组件变更后连同全部系统，与原 `updateComponent` 语义一致），结果 `effect=freeze_rebuild`；全新注册在工具内手动持有反·冻结租约后直接 append。改 access 的原因：工具缺省整段持有租约，而冻结 worker 要等租约归零才开工，持租约投冻结任务会互锁。
    - `editor_resource_create` 对已注册的 ToWoo 路径在任何写盘之前拒绝（`overwrite` / `register_only` 均不可），指向 `editor_towoo_register`。该工具全程持租约且还要写其它种类资源，无法投冻结任务。
    - 浏览器“新建 → 确认覆盖已注册文件”一并收口：`Project::appendTowooComponent / appendTowooSystem` 遇已注册路径转交 `recompileToWoo(path)`。行为变化：覆盖后会弹“请稍等”窗口并重建世界（此前是不冻结的静默重编译；文件改动后 ≤5 秒自动热更本来也会再走一次冻结重建）。
    - 附带：全新注册的调试运行提示文案改为“新增类型不影响运行中的世界”（`editor_towoo_register` 全新分支、`editor_towoo_rescan`、`editor_resource_create`），不再套用“系统实例与 Context 会重建”；同步 `doc/editor/mcp/tools.md`，并更正“冻结类工具”一段里已不存在的 `freezeAllWorlds/restoreAllWorlds`（实际为 `submitFreezeJob`）。
    - 验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。

- [x] **ISSUE-02（P1）调试运行期常驻 / 启动系统判定重叠**
  - 位置：`builtin/editor/Editor/WorldEditorViewport/WorldSaving.wo:64`（`hasAlwaysSystem`）；使用处为 `builtin/editor/Editor/MCPTools/World.wo:150`（`alwaysSystemNames`）与 `:296`（`always_system_count`）、`builtin/editor/Editor/MCPTools/WorldEdit.wo:66`（`systemNameArray`）与 `:571`、`:660`、`:677`、`:765`、`:778`、`builtin/editor/Editor/SystemList.wo:415`。
  - 现象：`hasAlwaysSystem` 的定义是“系统在当前世界的系统列表里”。调试运行时启动系统已经 `add_system` 进世界（`DebugRun.wo:131`、`WorldOpen.wo:188` / `:299`、`FreezeWorlds.wo:477`），于是每个启动系统同时被判为常驻。
  - 影响：
    - `editor_world_get` 的 `always_systems` 同时列出启动系统，与 `play_systems` 重叠；
    - `editor_world_system_remove` 不带 `group` 时，任何启动系统都报“同时在 always 与 play 两组中”；
    - `editor_world_system_add(group=always)` 对启动系统误报“已在常驻系统列表中”；
    - `editor_world_system_move` 的 play → always 被拒为“已在 always 分组中”；
    - 系统列表面板中同一个系统出现在两组。
  - 来源：1cfbd76c 引入的回归。此前运行期视口的 play 列表为空，不存在重叠。
  - 建议：在视口上集中定义“常驻系统 = 世界系统 − play 列表”（例如 `getAlwaysSystems`），让 `hasAlwaysSystem`、`systemNameArray`、`alwaysSystemNames` 与 SystemList 共用。
  - 处理（2026-12-22）：
    - `WorldSaving.wo`：旧的 `hasAlwaysSystem`（“是否已 add_system 进世界”）保留为 `hasWorldSystem`；新增 `getAlwaysSystems` = 世界中的系统 − 启动系统列表，`hasAlwaysSystem` 改为按它判定。
    - 共用点全部改掉：SystemList 的常驻组、`alwaysSystemNames` / `always_system_count`（`World.wo`）、`systemNameArray`（`WorldEdit.wo`）。审阅列出的五处影响随之消失。
    - `AddAlwaysSystem` 的幂等判定与瓦片地图拖入处的检查改用 `hasWorldSystem`：这两处关心的是系统是否物理上在世界里，语义不变。
    - MCP 系统工具按“两组互斥”收口：`editor_world_system_add` 对已在另一分组的系统返回错误并指向 `editor_world_system_move`（此前 `add(always)` 对启动系统在调试运行期误报“已在常驻”、编辑态下会把系统同时放进两组；`add(play)` 对常驻系统同样会造出两组并存）；`editor_world_system_remove` 省略 `group` 时按所属分组自动判断，删掉“同时在两组”的分支。
    - 连带修复一个既有缺陷：`AddAlwaysSystem::redo` 在“系统已在世界”的幂等分支里现在会刷新世界快照。否则调试运行中把启动系统转为常驻后撤销，`undo` 会按空快照还原，销毁世界全部可见实体。此前经系统列表面板右键“转为常驻系统”即可触发；MCP 路径是被那条误报碰巧挡住的。
    - 遗留（未改，另行决定）：`Shared.wo` 的 UI 诊断 `uiWorldWarnings` 用“系统在世界里”当作 `has_ui_always`，调试运行中 play-only 的 UI 管线 / Translation 不会给出“只在启动系统中”的提示，属同类判定，建议随 ISSUE-12 拆分 UI 逻辑时处理。另一既有行为：调试运行中把系统移出启动列表只改列表，系统要到下次重建才离开世界，在那之前按定义会被报告为常驻。
    - 验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。

- [x] **ISSUE-03（P2）纹理通道号对数字串直接 `as int`**
  - 位置：`builtin/editor/Editor/MCPTools/EntityEdit.wo:286`（`parseTexturePass`）
  - 现象：`textures` 对象的通道号以字符串给出时，校验完全部是数字后直接 `text as int`。Woolang 运行期对带前导零的数字串按八进制语义解析：`"09"` 得 0，`"010"` 得 8。
  - 说明：`Log.wo` 的时间解析已为此专门写了逐位累加的 `parseDecimal`，这里没有复用。
  - 建议：改为逐位累加，或把 `parseDecimal` 提到 `Shared.wo` 共用。
  - 处理（2026-12-22）：`parseDecimal` 提到 `Shared.wo`（`Shared::parseDecimal`，可带正负号），`Log.wo` 的本地副本删除、8 处调用改引共享版本；`parseTexturePass` 改用它。顺带修掉同类的一处：`Shared::serialized_to_json` 对序列化文本里的整数字面量原本也是 `s as int`（`isIntegerLiteral` 只做校验），现走 `parseDecimal`，`isIntegerLiteral` 随之删除。MCP 工具里其余 `as int` 均已确认作用在先判过 `is int` 的 JSON 整数上。验证：`baozi check` 通过；未实机运行。

- [x] **ISSUE-04（P2）批量创建的结果文本缺少 EUID**
  - 位置：`builtin/editor/Editor/MCPTools/EntityEdit.wo:770`（`editor_entities_create_batch`）
  - 现象：文本只有“已批量创建 N 个实体（EUID 列表见结构化结果 euids）”，EUID 仅出现在 `structuredContent`。
  - 影响：EUID 是后续操作的关键值。客户端不向模型透出结构化内容时拿不到，只能再调 `editor_entity_list` 反查。
  - 建议：文本直接列出 EUID；数量多时可折行或截断并注明总数。
  - 处理（2026-12-22）：文本按输入顺序逐个列出“序号. #EUID 名称”（名称为空显示 `<匿名实体>`），超过 100 个（`BATCH_TEXT_LIMIT`）只列前 100 个并注明总数与结构化字段位置；工具描述与 `doc/editor/mcp/tools.md` 同步。验证：`baozi check` 通过；未实机运行。

- [x] **ISSUE-05（P2）调试运行启动系统缓存以 `world` 句柄为键并持有 `typeinfo`**
  - 位置：`builtin/editor/Editor/WorldEditorViewport/ClosingWorldChecker.wo:52`（`s_debug_play_systems`；写入见 `:55` 的 `cachePlaySystemsForDebugRun`，读取见 `debugPlaySystemsOf`）
  - 现象：该表只在开始调试运行时清空重填；世界消亡时不移除对应条目；值是 `array<typeinfo>`。
  - 影响：
    - `world` 句柄会被引擎复用（同文件对 `s_runtime_edit_dismissed` 的注释已说明）。运行中游戏逻辑关闭世界后再新建世界，新世界可能拿到别的世界的启动系统列表；
    - `typeinfo` 句柄在模块 / ToWoo 热重载后失效。
  - 说明：同目录的 Action（`AddAlwaysSystem`、`AddPlaySystem` 等）都明确“只保存系统类型名，避免 typeinfo 句柄在类型热重载等情况下失效”，这里没有遵守。
  - 建议：改存类型名（使用时再 `typeinfo::load`），并在视口因世界消亡而关闭时移除对应条目。
  - 处理（2026-12-22）：`s_debug_play_systems` 改存类型名，`debugPlaySystemsOf` 使用时按名 `typeinfo::load`（已卸载的跳过并记日志，与冻结重建处的处理一致）。移除时机没有放在“视口因世界消亡被关闭”那一处，而是由每帧前置任务按“世界是否存活”统一清理：世界可能在临时视口建出来之前就已消亡，那种情况没有视口可触发；停止运行（`closeAllRuntimeEditingViewports`）时整体清空。说明：若引擎在同一逻辑更新内就复用刚消亡世界的句柄，按存活清理仍会漏掉（视口意外关闭检查本身在这种情形下同样失效），属既有前提，未在本次处理。验证：`baozi check` 通过；未实机运行。

- [x] **ISSUE-06（P2）批量设置成员中途失败时未交代未尝试的成员**
  - 位置：`builtin/editor/Editor/MCPTools/EntityEdit.wo:1828`（`editor_component_set_members` 写入循环的失败分支）
  - 现象：某个成员写入失败时，结果里的 `failed` 只包含失败的那一项。排在它之后、尚未尝试的成员既不在 `applied`，也不在 `failed`。
  - 影响：调用方无法区分“未尝试”与“不存在”，`failed_count` 也不等于未应用的成员数。
  - 建议：把未尝试的成员一并列入 `failed`（标注未尝试），或单独返回 `skipped` 列表。
  - 处理（2026-12-22）：采用前者。写入中途失败仍然中止，但 `failed` 同时列出失败项与其后未尝试的成员，每项带 `attempted`（失败项 true，未尝试 false；校验阶段的失败项统一为 false），`applied` ∪ `failed` 覆盖全部成员，`failed_count` 即未应用数；失败文本点名未尝试的成员。工具描述与 `doc/editor/mcp/tools.md` 同步。验证：`baozi check` 通过；未实机运行。

## 二、设计问题

审阅时对照了三类“为了达到目的写出的丑陋代码”：长链传递的非框架动态类型、裸指针乱飞、对非 MCP 部分代码的魔改。Woolang 层面没有裸指针问题；问题集中在后两类。

- [x] **ISSUE-07（P2）类型重载时自动改写用户的 `types.wo`**
  - 位置：`builtin/editor/Editor/Project/Project.wo:520`（`updateEditorTypesDuringFreeze` 开头，55053406 引入）
  - 现象：发现文件里没有 `namespace UserInterface::Text::wrap_mode` 时，把一段硬编码的 Woolang 源码追加到用户项目文件 `resource/editor/types.wo` 的末尾。类型重载从此带有“修改用户源码”的副作用。
  - 根因：项目的 `types.wo` 整个替换内建脚本槽位（`src/jeecs_editor_woolang_api.cpp:125` 的 `_je_dynamic_parser_update_script`），解析表只从这个环境查找 `<类型>::parser::saving / restoring`（同文件 `:67` 的 `_je_dynamic_parser_refresh`）。引擎每新增一个序列化器，旧项目都会缺。
  - 问题：这是针对系统性漂移的一次性补丁，只覆盖一个类型；硬编码的源码与 `!/builtin/script/types.wo` 中的定义重复；改动了用户文件，提交说明没有提及。
  - 建议：解析表查找回退到内建环境（项目脚本里没有时用内建的），或在项目打开时做显式的、有提示的一次性迁移；不要在重载路径里改写用户文件。
  - 决定（用户，2026-12-22）：不打这种补丁——不改写用户文件，也不做迁移或静默回退。中途做的“检测缺少的序列化器并报错”（`missing_parsers`）同样被否定；最终只把追加动作本身去掉，不另加检测。
  - 处理（2026-12-22）：
    - 删除 `updateEditorTypesDuringFreeze` 开头向项目 `types.wo` 追加 `UserInterface::Text::wrap_mode` 解析器的代码（`builtin/editor/Editor/Project/Project.wo`，55053406 引入的 36 行）。函数现在只做它本职的事：装载 `types.wo` 与 `editor.wo`。
    - 没有其他代码或文档依赖这个追加动作。模板 `builtin/script/types.wo` 自 55053406 起已含该解析器，新建项目不受影响；在此之前建的项目若自己的 `types.wo` 里没有它，`UserInterface::Text.wrap` 成员照旧不能存读、不能在检视面板与 MCP 中编辑，需用户自行补上。
    - 验证：`baozi check builtin/editor/main.wo` 通过。未完整构建，未实机运行。

- [ ] **ISSUE-08（P3）框架层按字符串键从 `dynamic` 取值，`warning` 语义共用**
  - 位置：`builtin/editor/McpServer/Tool.wo:34`（`structuredString`）、`:65`（`textWithEffect`）、`:92`（`Response::success`）
  - 现象：`Response::success` 按键名 `"effect_note"`、`"warning"` 到结构化结果（`dynamic`）里取字符串，追加到文本末尾。
  - 问题：
    - 框架层与工具结果的键名耦合；
    - `warning` 被两种语义共用：`Shared::warnIfDebugRun` 的调试运行提示，与 `attachUiWarnings` / `editor_entity_get` 的 UI 配置提示。同一结果两者都写时，后者覆盖前者；
    - `success_with_image`（`:109`）没有走这条追加。
  - 建议：改为 `Response` 上的类型化字段（例如生效时机与警告列表），由工具显式提供。

- [ ] **ISSUE-09（P3）编译错误信息靠解析日志文本还原**
  - 位置：`builtin/editor/Editor/MCPTools/Log.wo:353`（`detectCompileHeader`）、`parseCompileErrors`、`parseLogTimestamp`、`:614`（`timeReached`）。文件由 166 行增至 1185 行。
  - 现象：`editor_compile_error_query` 通过匹配日志文本来识别编译失败，依赖三类外部格式：
    - 8 条日志头，来自 `src/jeecs_woolang_towoo_script_basic.cpp`、`src/jeecs_graphic_api_basic.cpp`、`src/jeecs_graphic_api_impl_metal.cpp`、`src/jeecs_core_physics_system.cpp`、`src/jeecs_basic_internal_scripts.cpp`、`src/jeecs_startup.cpp` 与 `Project.wo`；
    - woolang 的诊断输出格式（`In file: '`、`error (行,列)`），见 `3rd/woolang/src/wo_api_impl.cpp:670`；
    - 引擎日志的 `[HH:MM:SS.mmm]` 前缀，见 `src/jeecs_basic_log.cpp:85`。
  - 已核实：这些格式当前与引擎源码一致。
  - 问题：
    - 任何一处日志措辞、编译器输出格式或日志前缀改动，都会让识别静默失效；
    - `since_time` 只有时分秒、没有日期，靠跨午夜启发式（`timeReached`）处理。编辑器运行超过 24 小时或日志时间乱序时结果不可靠；
    - 时间戳解析不出来时，`since_time` 过滤静默返回空，而不是报错。
  - 建议：短期把日志头常量与生产方共用，并在工具描述里引导用 `after_seq` 做增量；长期由编译入口（ToWoo 更新器、着色器加载、动态解析器）提供结构化的失败信息，日志解析只作兜底。

- [ ] **ISSUE-10（P3）核心视口结构体里的 MCP 专用字段**
  - 位置：`builtin/editor/Editor/WorldEditorViewport/Definition.wo:59`（`m_session_handle`，存取器在 `:889`–`:896`）、`builtin/editor/Editor/WorldEditorViewport/WorldSaving.wo:296`（`reopenWith` 中的搬运）
  - 问题：字段、存取器和 `reopenWith` 里的一行都只服务 MCP 的 `session:<n>` 句柄，核心结构体因此带上了工具层的概念。
  - 建议：映射放到 `MCPTools/Shared.wo`，以世界实例为键。`reopenWith` 本来就保留 `m_world_instance`，重命名 / 另存后句柄依然稳定。

- [ ] **ISSUE-11（P3）预设默认值按中文菜单标签匹配**
  - 位置：`builtin/editor/Editor/EntityClipboard.wo:270`（`presetDefaultMembers`）
  - 现象：用 `preset.menu_label == "基本UI文本"` / `"基本UI摄像机"` 决定默认成员值，注释里引用了 MCP 工具名 `editor_component_set_member`。
  - 问题：显示文本参与逻辑判断，改标签就静默失效；非 MCP 代码里出现了 MCP 概念。
  - 来源：55053406。同一提交还改变了编辑器 UI 的既有行为：新增“UI摄像机”预设（`ComponentPresets.wo:69`、`EntityClipboard.wo:107`），“基本UI文本”预设默认写入字体路径。提交说明没有提及。
  - 建议：给 `EntityPreset` 增加 `default_members` 字段，在预设表里直接声明；预设变更在提交说明里写明。

- [ ] **ISSUE-12（P3）UI 专属逻辑进入 `Shared.wo`，静态说明文字进入返回载荷**
  - 位置：`builtin/editor/Editor/MCPTools/Shared.wo:578`（`uiEnumParseToSerialized`）、`:685`（`uiWorldWarnings`）及同文件的 UI 枚举、颜色函数；`builtin/editor/Editor/MCPTools/Entity.wo:268`（`uiLayoutInfo`，静态说明字段在 `:306`、`:308`、`:310`、`:401`）
  - 问题：
    - `Shared.wo` 文件头约定“只放不依赖具体工具的通用逻辑”，现在混入了 UI 管线诊断、UI 枚举等专属逻辑；
    - UI 枚举以类型名字符串加硬编码数值判断（`LEFT=1 RIGHT=2 TOP=4 BOTTOM=8` 等），与 `include/jeecs/components.hpp` 重复，引擎改值时不会报错。审阅时对照一致；
    - `ui_layout` 每次都带 `coordinate_space`、`offset_sign_hint`、`unit_kind_hint`、`font_px_note` 这些固定不变的说明文字，占输出篇幅，且不是数据。
  - 说明：typeinfo 没有枚举反射，硬编码在当前是务实的选择。
  - 建议：UI 相关逻辑拆到独立文件；固定说明移到工具描述或 skill 文档。

- [ ] **ISSUE-13（P3）UI 配置检查结果写入引擎日志**
  - 位置：`builtin/editor/Editor/MCPTools/EntityEdit.wo:156`（`attachUiWarnings`）
  - 现象：每次创建实体、按预设创建、添加组件后，只要涉及 UI 实体，就把检查提示以 `logwarn` 写进引擎日志。
  - 问题：检查结果是场景配置建议，不是引擎告警。同一组世界级提示会随每次操作重复写入，污染日志流，也会混入 `editor_log_query` 的 WARNING 过滤结果。
  - 建议：只通过结果返回（`ui_warnings` 与 `warning`），不写引擎日志。

- [x] **ISSUE-14（P3）`editor_world_get` 输出膨胀且没有开关**
  - 位置：`builtin/editor/Editor/MCPTools/World.wo:405`（`key_entities` 收集）及其后的 `ui` 诊断
  - 现象：无条件附带最多 80 个关键实体的完整组件名列表和 UI 诊断，文本与结构化内容各一份；请求参数只有 `world`。
  - 问题：这是高频读操作（取选中实体、相机状态等），每次调用都要付出这部分输出成本。对比之下，`editor_entity_get` 提供了 `include_members` 开关。
  - 建议：增加 `include_key_entities` / `include_ui` 之类的开关，或拆成单独的查询工具。
  - 处理（2026-12-23）：
    - 复核：问题成立。`WorldGetRequest` 只有 `world`；`key_entities` 与 `ui` 无条件附带，且各自都要遍历一遍世界全部实体。另有一处审阅时未列出的重复：`uiWorldDiagnosticsJson` 内部已调用 `uiWorldWarnings`，`editor_world_get` 为生成文本又调用一次，同一次调用把世界多扫了一遍。
    - 采用开关方案（与 `include_internal` / `include_members` / `include_hidden` / `include_image` 同一命名约定），不拆成新工具，避免工具表继续变长：`editor_world_get` 新增 `include_key_entities` / `include_ui`，两者缺省 `false`。缺省调用只返回世界与视口状态（句柄、名称、路径、dirty、撤销/重做、两组系统名、选中 EUID、调试相机、gizmo、锁鼠标），不遍历实体；关闭时结构化结果不含 `key_entities` / `key_entity_count` / `key_entities_truncated` / `ui`，文本也不带对应段落。
    - 缺省取 `false`，没有沿用 `editor_entity_get` 的 `include_members` 缺省 `true`：本工具的高频用途是取选中实体与相机状态，缺省仍附带的话高频调用照旧付出这部分输出，问题没有解决。`include_members` 缺省 `true` 是因为展开成员正是 `editor_entity_get` 的目的，两者情形不同。
    - 两段概要从工具函数体抽成 `keyEntitiesSection` / `uiSection`（`World.wo`）：结构化字段写入结果对象并返回文本段，只在对应开关开启时调用。开启后的输出与此前一致，只有一处文本变化：`include_ui=true` 且没有配置提示时明确输出“UI 配置提示：无”（此前没有提示时不输出该行）。
    - `Shared::uiWorldDiagnosticsJson` 改名 `uiWorldDiagnostics`，同时返回结构化对象与警告列表，`editor_world_get` 不再为文本第二次调用 `uiWorldWarnings`。它只有这一个调用方。
    - 行为变化：只传 `world` 的调用不再得到 `key_entities` 与 `ui`，需要时显式传开关。工具描述、`doc/editor/mcp/tools.md` 与 skill 文档（`references/tools.md`、`engine-render.md`、`workflow.md` 的 UI 配方、`SKILL.md`）已同步。
    - 未改：`keyEntitiesSection` 里的 `vec<(int, entity, array<string>)>` 位置元组属 ISSUE-15；`uiWorldDiagnostics` 内部仍先调 `uiWorldWarnings` 再自己遍历一遍（开启 `include_ui` 时共两遍，此前三遍），合并成单次扫描更适合随 ISSUE-12 拆分 UI 逻辑时处理。
    - 验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。

- [x] **ISSUE-15（P3）零散的可维护性问题**（五个子项各自单独提交）
  - [x] 字符串当枚举：`ToWooItemStatus.m_status`（`ok / failed / stale / pending`）、`TowooRegisterItem.m_kind`、`CompileEvent.m_kind / m_severity`。项目约定枚举用 `UPPER_SNAKE_CASE` 的枚举类型，输出到 JSON 时再转字符串。
    - 处理（2026-12-23）：
      - `ToWooCollectionTemplate.wo`：新增 `ToWooCompileStatus { OK, FAILED, STALE, PENDING }`，`ToWooItemStatus.m_status` 改用它，`getAllEntryStatuses` 不再拼字符串。
      - `ProjectTools.wo`：新增文件内枚举 `TowooScriptKind { COMPONENT, SYSTEM }`，`TowooRegisterItem.m_kind` 改用它。同一文件里原本也用字符串传 `kind` 的几处（`towooKindForPath` / `towooNameForPath` / `towooItems` / `towooEntryLine` / `tryAppendToWooScript`）一并换成枚举，否则只改字段会留下一半字符串；文件后缀、JSON 名（component / system）与文本称呼（组件 / 系统）各由一个小函数给出。`towooStatusText` 的参数改为枚举，另加 `towooStatusName` 给出 JSON 名。
      - `Log.wo`：新增文件内枚举 `CompileKind`（9 个来源）与 `CompileSeverity { ERROR, INFOM }`，`CompileEvent.m_kind` / `CompileErrorItem.m_severity` 改用它们；`detectCompileHeader` 返回 `(CompileKind, string)`，输出处经 `compileKindName` / `compileSeverityName` 转成字符串。
      - 输出不变：JSON 的 `status` / `kind` / `severity` 与文本里仍是原来的小写名字。
      - 未改：`Shared::putEffect` 的 `effect` 参数仍是字符串常量（`EFFECT_APPLIED` 等）。它适合随 ISSUE-08（`Response` 上的类型化字段）一起改，这次没有动。
      - 验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。
  - [x] 位置元组当记录：`EntityEdit.wo` 中的 `vec<(int, string, typeinfo, string)>`（批量设置成员的待写入项）与 `vec<(string, Toml, option<vec3>)>`（批量创建的预备项）、`World.wo:405` 的 `vec<(int, entity, array<string>)>`。写成小结构体更易读。
    - 处理（2026-12-23）：三个位置元组改为小结构体。`EntityEdit.wo`：批量创建的预备项改为 `PreparedEntityCreate`（显示名、实体内容、生成点），批量设置成员的待写入项改为 `PreparedMemberWrite`（请求下标、成员名、成员类型、新序列化值），循环里原来按 `.0` / 解构取值的地方都改为按字段名取；`World.wo`：`keyEntitiesSection` 的候选改为 `KeyEntityCandidate`（EUID、实体、非内部组件类型名），排序比较从元组解构改为 `\l, r = l.m_euid < r.m_euid`。行为不变。验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。
  - [x] `ToWooCollectionTemplate.wo` 中 `info.m_last_compile_time_ms = option::value(time::point::utc_now()->stamp())` 重复 8 处（`:98`、`:104`、`:133`、`:139`、`:164`、`:170`、`:195`、`:200`），应收成一个“记录编译结果”的小函数。
    - 处理（2026-12-23）：`ToWooItemInfo` 增加 `recordCompileResult(compile_ok)`，一次写入 `m_compile_ok` 与完成时刻；`append` / `update` / `updateAll` / `updateAllUpdated` 里的 8 处改为调用它。行为不变。验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。
  - [x] `WorldOpen.wo:172` 的调试运行分支重复写了默认启动系统列表（`:175`–`:176` 与 `:211`–`:214`）。
    - 处理（2026-12-23）：`WorldOpen.wo` 用一个 `DEFAULT_PLAY_SYSTEM_TYPES` 列出新建世界的默认启动系统（`Animation::AnimatorSystem`、`Audio::AudioUpdatingSystem`）。调试运行分支直接把它传给 `createRuntimeEditingViewportForWorld`；编辑态分支改为在 `create` 时传入同一列表，不再启动视口后逐个 `addPlaySystem`（`create` 本来就是把传入的列表存进视口，最终状态相同，与从文件打开世界的路径一致）。只在这两处使用的 `ANIMATION_SYSTEM_TYPE` / `AUDIO_SYSTEM_TYPE` 常量随之删除。验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。
  - [x] `putEffect` 的说明文本出现嵌套括号且语义矛盾，例如“已生效（实体创建已等待落实并生效（引擎结构性变更在下一帧应用））”。
    - 处理（2026-12-23）：
      - 复核：“语义矛盾”出在措辞，不在时机标记。写这句说明的 13 个调用点（实体创建、批量创建、预设创建、预设体实例化、复制、粘贴、销毁、清空、挂接、解除挂接、组件添加、组合添加、组件移除）在返回前都等到了变更可观察（`waitEntityPresent` / `waitEntityGone` / `waitComponentPresent` 等），`applied` 是真的；括号里那句是在解释“为什么要等”，读起来却像还没生效。
      - `putEffect` 的 `effect_note` 改为“<时机>，<说明>”，不再给说明整体套括号。清单只举了一处，实际说明里带括号补充的有二十多种（如“材质组件已更新（画面下一帧呈现）”），套起来全部嵌套，所以在 `putEffect` 一处解决。
      - 13 处矛盾的说明改为直接陈述返回时的状态（“实体已创建并进入世界”“组件已从实体移除”等）。
      - 同类的另一处：`freeze_rebuild` 的时机标签原为“将触发/已触发冻结重建”。核对了全部 8 个调用点，都在重建完成之后才写（`submitFreezeJob` 等到世界解冻才返回，调试运行停止等待过渡完成），标签改为“世界已重建”；7 处说明里重复的“已冻结世界并重建…” / “触发冻结重建”随之删去，只留本次操作本身的结果。
      - 行为变化只在 `effect_note` 与文本的“生效时机：”一行，`effect` 字段取值不变。`doc/editor/mcp/tools.md`、`development.md` 与 skill 文档（`references/tools.md`、`workflow.md`）已同步。
      - 未改：`editor_world_undo` / `redo` 标的是 `next_frame`，它们返回前不等结构性变更落地，与实体工具（等到落地、标 `applied`）做法不同但各自属实。`warnIfDebugRun` 写的 `warning`（“将触发…热更新/冻结重建”）同样是事后写的却用“将触发”，属 ISSUE-08 的范围。
      - 验证：`baozi check builtin/editor/main.wo` 通过；未在引擎内实机运行。

- [ ] **ISSUE-16（P3）VFS 重生成扩到了系统脚本路径**
  - 位置：`builtin/editor/Editor/Project/ToWooCollection.wo:185`、`:196`（`tryAppendSystem`）、`:222`（`appendSystem`）、`:264`（`updateSystem`）
  - 现象：此前只有组件脚本的注册 / 更新会触发 `updateAndGenerateVFS()`，这次给系统脚本的路径也加上了。
  - 问题：这是非 MCP 路径（浏览器新建系统文件）上的行为变化，提交说明没有提及，也没有说明用意。
  - 建议：确认是否有意为之；是则在提交说明里写明，否则回退。

## 三、提交卫生

- [ ] 563d43c3、f5f85092、55053406 只有标题、没有正文说明。55053406 实际改了编辑器预设（ISSUE-11），并新增了改写用户文件的补丁（ISSUE-07）。
- [ ] 0adb8feb 混入了与 MCP 功能无关的依赖变更：`3rd/woort`（1.0.9.4）、`3rd/woodyn`、`pkg::std` 的版本升级，以及新增的原生依赖 `pkg::time`（`libtime.dll`，仅用于 `last_compile_time_ms` 取时间戳）。
- 建议：未推送前拆分或补充说明；新增原生依赖是否值得，可一并评估。

## 四、审阅中确认没有问题的部分

- 批量创建与清空世界做成了正规的、可复用的 `IAction`（`builtin/editor/Editor/Action/CreateEntitiesBatch.wo`、`builtin/editor/Editor/Action/ClearWorldEntities.wo`），符合 Practice 的失败重试语义。
- 实体句柄没有跨 `yield!` 持有。边界处的 `dynamic`（JSON 输入）都立即校验并转成 Toml 或类型化值，没有长链传递。
- 复用了既有的无 UI 入口，没有新增弹窗路径。
- world / runtime 改名 always / play（43a548dc）是机械重命名，保留了世界文件键 `systems` / `running_systems`。
- 重命名世界后标记未保存（`Practice::markDirty`）是合理的修正。
- `freezeReason` / `busyReason` 的守卫拆分，以及写操作结果的 `effect` / `effect_note` 生效时机标注，方向正确。
