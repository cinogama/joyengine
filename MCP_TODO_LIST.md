# 编辑器 MCP 工具清单

本文整理 JoyECS 编辑器当前已有的能力，以及逐步实现全部编辑器能力 MCP 调用支持所需的工具清单。设计约定见 `doc/editor/mcp.md`（总览）及 `doc/editor/mcp/` 下的分主题文档。

当前已有工具：

| 工具 | 作用 |
| --- | --- |
| `woolang_repl_open` / `woolang_repl_eval` / `woolang_repl_close` | Woolang REPL 会话 |
| `editor_log_query` | 查询最近的普通引擎日志（序号/时间/最新在前/增量/截断） |
| `editor_compile_error_query` | 查询脚本/着色器编译失败事件（摘要 + 按需展开完整输出） |
| `editor_panic_query` | 查询正在展示的 Panic 窗口 |
| `editor_status_get` | 编辑器整体状态（项目就绪、冻结/调试运行、窗口/世界计数、忙碌守卫） |
| `editor_type_list` / `editor_type_get` | 查询注册的组件/系统类型及其成员 |
| `editor_project_get` | 项目路径映射、editor 脚本、模块与 ToWoo 清单 |
| `editor_resource_list` | 列出项目/引擎目录条目、资产种类与伴生文件 |
| `editor_world_list` / `editor_world_get` | 已打开世界的句柄、状态与视口编辑器状态 |
| `editor_entity_list` / `editor_entity_get` | 实体列表（层级/组件/预设体）与实体详情（成员值/变换/材质摘要） |
| `editor_world_create/open/save/save_as/save_all/close/rename` | 世界创建/打开/保存/另存/保存全部/关闭/重命名 |
| `editor_world_undo/redo`、`editor_world_system_add/remove/move` | 世界撤销重做与系统管理 |
| `editor_entity_presets_list`、`editor_entity_create/create_preset/instantiate_prefab` | 实体预设清单与创建/实例化 |
| `editor_entity_destroy/rename/copy/paste/attach/detach/set_transform` | 实体编辑与层级 |
| `editor_component_add/add_preset/remove/set_member/set_members` | 组件与成员编辑 |
| `editor_material_set_shape/add_shader/remove_shader/move_shader/set_uniform/set_texture` | 材质编辑 |
| `editor_prefab_save/update/update_data/unlink/get` | 预设体 |
| `editor_resource_mkdir/rename/move/delete/create` | 项目资源文件操作与创建 |
| `editor_diagnostics_get`、`editor_shader_update`、`editor_types_reload`、`editor_towoo_list`、`editor_towoo_register`、`editor_towoo_rescan`、`editor_towoo_recompile`、`editor_module_list` | 诊断/着色器/编辑器类型/ToWoo/模块清单 |
| `editor_texture_properties_get/set`、`editor_audio_properties_get/set`、`editor_audio_buses_get/set/reset` | 纹理/音频属性与音频总线 |

优先级：

- **P0**：只读查询与基础设施（先搞清楚世界/实体/组件/资源状态）
- **P1**：高频编辑闭环（实体、组件、世界保存、系统、材质、资源、属性）
- **P2**：专有资源编辑器与运行控制（动画、瓦片地图/图集、调试运行、相机/视口）
- **P3**：低频 / 高风险 / 强交互能力（Workflow 图编辑、外部程序、项目切换、退出编辑器等）

---

## 一、先决条件与编辑器侧缺口（不直接是工具，但必须先处理）

### 1. MCP 框架补强

- [x] **`Type.wo` 支持 `bool`**：`is_mcp_type` / `parse` / `schema_of` 已支持 `bool`（JSON Schema `"type": "boolean"`）。
- [x] **枚举与受控字符串约定**：动画 loop/interp/tangent、瓦片 kind/shadow mode/property type 等采用 string 字段 + 服务端逐项校验并返回明确错误信息（未扩展 JSON Schema enum）。
- [x] **动态值的统一表示**：已约定 JSON 值（bool/int/real/string/array）与 `dynamic_parser` 序列化文本的互转，实现在 `Editor/MCPTools/Shared.wo`：`serialized_member_to_json`（按成员类型解码 string/uuid/file_resource 并还原枚举/向量/扁平结构）、`serialized_to_json`、`json_to_serialized`。
- [x] **公共句柄与解析约定**：
  - 世界：编辑态已保存路径（`@/...`）或未保存世界的会话句柄 `session:<n>`；调试运行中所有世界（含同路径多实例）一律为唯一会话句柄 `session:<n>`；工具统一通过句柄解析 `WorldEditorViewport`，不依赖窗口标题。已实现 `Shared::worldHandle` / `findWorldByHandle` / `resolveWorld`（会话句柄缓存在视口、路径歧义检测）。
  - 实体：调试 EUID（整数）；**工具内绝不跨 `yield!` 持有 `entity` 句柄**，每次都用 EUID 重新查询。已实现 `Shared::findEntityByEuid`。
  - 资源：统一接受/返回 `@/`（项目内）与 `!/`（引擎内）运行时路径。已实现 `Shared::resolveResourcePath` / `runtimeResourcePath`。
- [x] **异步等待与忙碌守卫**（基础部分）：`Shared::busyReason()` 守卫冻结/恢复过渡与调试运行停止过渡（调试运行中允许直接编辑运行期临时世界，`freezeReason()` 守卫冻结/恢复过渡用于热更新/资源写入）；`Shared::waitActionOnViewport` 封装 `doActionTracked` + 逐帧等待 ticket（视口关闭时返回错误），并配有视图注册/关闭、实体出现/消失、组件存在性等待 helper；`editor_types_reload` / `editor_towoo_recompile` 已实现冻结→作业→解冻等待。模块构建等待随对应工具补齐。
- [x] **工具不使用模态窗口**：P0/P1/P2 工具路径均无弹窗；已抽出无 UI 入口：`WorldEditorViewport::tryCreateNewWorldToEdit` / `tryOpenWorldEditorViewportFromFile` / `saveWorldToResult` / `saveWorldAsToResult` / `renameWorldToResult`、`ShaderUpdater::tryUpdate`、`JEEditor::Saving::Entity::update_prefab_data_result`、`ToWooCollection::tryAppendComponent/tryAppendSystem`、`AudioBuses` 公共读写接口、动画/瓦片/图集 tryOpen 入口与编辑器状态访问器、`ModulePrepare` 隐藏任务轮询 API、`ModuleTypeCreator::createTypeFiles`。
- [x] **撤销/保存语义**：实体/组件/材质/预设体关联/世界系统与撤销重做走 Practice 动作并等待 ticket；资源文件写入、`editor_texture_properties_set`、`editor_audio_properties_set`、预设体文件本体写入、ToWoo 编译、音频总线设置等不可撤销写操作均在工具描述中注明。
- [ ] **权限与安全**（部分）：资源写工具限制只能操作项目目录（workpath）内路径、默认拒绝覆盖/删除 `.je4module`（需显式 force/overwrite）、关闭未保存世界须 discard=true；鉴权令牌/高风险确认机制仍未实现。
- [x] **工具文件组织**：共用逻辑在 `Editor/MCPTools/Shared.wo`；已按领域建立 `Status.wo`、`Types.wo`、`ProjectInfo.wo`、`Resource.wo`、`World.wo`、`Entity.wo`，由 `main.wo` 导入即注册。后续领域按同样方式追加。

### 2. 编辑器自身需补齐或抽出的能力

- [x] **实体解除挂接（detach / 回到根）**：已新增 `Action/DetachEntity.wo`（保持世界位置，undo 重新挂回原父锚点）。
- [x] **Practice 历史可查询**：已新增 `historyLength / historyIndex / operationQueueLength / historyDescriptionAt`，供 `editor_world_history_get` 使用。
- [ ] **材质面板逻辑抽公共 API**：`trySetShape / applyShadersChange / applyTextureChange / tryBindTexture` 等都在 `Material.wo` 私有函数里，MCP 工具需要可复用的数据入口。
- [x] **动画/瓦片编辑器的非 GUI API**：新增 `Animation/DocumentApi.wo` 与 `TilemapEditor/DocumentApi.wo`（文档级操作、撤销快照、保存、打开/切换冲突检查）；窗口未打开时按 path 打开，已有未保存修改的其它文件时返回错误。
- 说明（保持编辑器既有语义）：动画的 action 级操作不入撤销栈，关键帧/轨道/事件/精灵表生成走快照撤销；瓦片地图仅绘制笔划（单格/矩形/填充/图章）可撤销，图层/尺寸/逐格属性/图集编辑不可撤销。
- 说明（按设计不提供 MCP）：导出项目由开发者通过编辑器导出向导手动执行，不提供导出相关 MCP 工具与无 UI 导出入口。
- [x] **C++ 类型/模块代码生成抽公共 API**：新增 `ModuleTypeCreator::createTypeFiles / memberTypeIndex` 与 `MemberRow::createWithDefault`。
- [x] **旧式流程无弹窗化**：世界新建/打开/保存/另存/重命名、动画/瓦片/图集打开、模块构建/类型生成均已有返回错误的 headless 入口供 MCP 使用。
- [ ] **`Project` 单例与项目切换**：Project 在 `ProjectOpen` 关闭时才初始化，工作目录切换绑死启动流程；进程内切换项目需要专门评估，短期不宜直接工具化。
- [x] **碰撞体自动适配**：`editor_collider_autofit` 按 Inspector 同口径在 MCPTools 层实现（Box/Circle/Capsule，LocalScale×包围盒、下限 0.01）。

---

## 二、MCP 工具清单

> 命名建议统一 `editor_<domain>_<action>`，与现有 `editor_log_query` / `editor_panic_query` 一致。

### 2.1 编辑器状态、类型与诊断

- [x] **P0** `editor_status_get` — 已实现：项目是否就绪、冻结/恢复过渡、调试运行/停止过渡、编辑器 UI 是否可见/沉浸模式、窗口数、世界数、运行期临时视口数、聚焦世界句柄、`busy` / `editable`。
- [x] **P0** `editor_type_list` — 已实现：`kind`（component/system/all）与 `name_filter`（不区分大小写子串）过滤，返回 name/id/kind/script_name/editor_internal。
- [x] **P0** `editor_type_get` — 已实现：返回 kind/id/script_name/editor_internal、成员名、成员类型（name、script_name、type_id）。
- [x] **P1** `editor_diagnostics_get` — 已实现（结构化 JSON + 文本，不含剪贴板操作）。
- [x] **P1** `editor_entity_presets_list` — 已实现：分组返回实体预设（menu_label、entity_name、components、default_shader）与常用组件组合（name、components）。
- [x] **P1** 增强 `editor_log_query` — 已实现 `level`/`contains` 过滤、缓冲 10000 条、全局日志序号 `seq`、`after_seq`/`since_time` 增量过滤、`tail`/`latest_first`（默认最新在前）、单条消息截断（`max_message_length`）；并新增 `editor_compile_error_query` 将脚本/着色器编译失败分离为独立事件流（文件/行号/消息摘要 + `detail=true` 展开原始输出）。
- [ ] 已有 `editor_panic_query` 保留；REPL 工具的 `println` 输出回传是框架缺口，暂不列工具。

### 2.2 项目与资源（文件浏览器能力）

- [x] **P0** `editor_project_get` — 已实现：项目路径映射、`project.je4project` 及存在性、`resource/editor/{types,editor}.wo` 是否存在、声明的模块表、已装载模块、ToWoo 组件/系统清单（名称与路径）。`Project::isLoaded()` 提供未创建项目时的只读判断。
- [x] **P0** `editor_resource_list` — 已实现：`path`（缺省 `@/`，支持 `@/` / `!/` / 绝对/相对）、`include_hidden`；返回目录/文件、`asset_type`（world/animation/tilemap/tileset/entity/workflow/module/workflow_set/shader/image/audio/font/model/woolang/cpp/cache/texture_config/audio_config/project/file 等）、size、extension、hidden、`satellites`（实际存在的 .je4cache/.je4texture/.je4audio）。
- [x] **P1** `editor_resource_mkdir` — 已实现（限制项目目录内）。
- [x] **P1** `editor_resource_rename` — 已实现：连同伴生文件移动、已打开 `.je4world` 重定向并等待新视口就绪；动画/瓦片编辑器打开文档的联动未实现（需后续文档级 API）。
- [x] **P1** `editor_resource_move` — 已实现（包括目录移入自身的保护、伴生文件、世界路径重定向）。
- [x] **P1** `editor_resource_delete` — 已实现：递归删除与伴生文件；默认拒绝 `.je4module`（需 force=true）、拒绝删除项目根目录。
- [x] **P1** `editor_resource_create` — 已实现以下种类（按种类创建项目资产）：
  - `shader`（从内置着色器模板复制）
  - `animation`（`.je4animation`，version=2 空文档）
  - `tilemap`（`.je4tilemap`，默认尺寸/tile_px 与默认图层着色器可参数）
  - `tileset`（`.je4tileset`）
  - `physics_config`（`.je4physics.wo`）
  - `towoo_component`（`.je4component.wo`，落盘后自动注册编译；`overwrite=true` 会用空白模板覆盖并清空已有内容）
  - `towoo_system`（`.je4system.wo`，同上）
  - 统一处理后缀补全、覆盖确认（`overwrite` 参数）与已存在错误；`register_only=true` 仅注册已存在的 ToWoo 脚本、不改文件内容。
- [x] **P2** `editor_resource_open` — 已实现：.je4world → 世界视口（等待视口注册并返回 handle）；.je4animation / .je4tilemap / .je4tileset → 对应编辑器（无弹窗 tryOpen 入口，解析失败或现有编辑器有未保存修改时返回错误）；图片（png/jpg/jpeg/bmp/tga）→ 图片属性窗口；.wav → 音频属性窗口；*.je4workflows 目录 → Workflow 编辑器集。不打开外部程序。
- [x] **P3** `editor_resource_create_workflow` — 已实现：创建 <path>.je4workflows 目录与骨架（.gitattributes、editor.wo、runtime.wo、nodes/types/.gitkeepme、nodes.wo 清单）；可选 eval_nodes / flow_nodes / types 按 `Template::Type::WORKFLOW_*` 模板替换 `$NODE_NAME$` / `$TYPE_NAME$` 生成节点/类型声明并写入 `export import nodes::...` 清单；名称校验与去重。
- [ ] **P3** `editor_resource_reveal` / `editor_resource_open_external` — 系统资源管理器展示路径、VS Code 打开、系统默认程序打开（副作用在编辑器进程外，工具化价值低）。

### 2.3 项目编译/热更（ToWoo、模块、着色器、编辑器类型）

- [x] **P1** `editor_shader_update` — 已实现：`path` 更新单个或省略更新全部（递归项目目录），基于 `ShaderUpdater::tryUpdate`，不弹窗，`failed` 返回逐项原因。
- [x] **P1** `editor_types_reload` — 已实现：直接 freeze → `Project::updateEditorTypesDuringFreeze` → restore（无模态窗口），等待恢复完成。
- [x] **P1** `editor_towoo_list` — 已实现：`components`/`systems`（以及文本）逐项返回 `name`、`path`、`kind`、`status`（`ok`/`failed`/`stale`/`pending`）与 `last_compile_time_ms`（Unix 毫秒，未编译为 null）。
- [x] **P1** `editor_towoo_register` — 已实现：注册单个已存在的 `.je4component.wo`/`.je4system.wo` 并立即编译（不修改文件内容；已注册同路径则重新编译）。
- [x] **P1** `editor_towoo_rescan` — 已实现：扫描项目内未注册的 ToWoo 脚本（先组件后系统、已注册跳过、不动文件内容），返回新注册清单、`failed`（含错误）与计数；失败不中断其余文件。
- [x] **P1** `editor_towoo_recompile` — 已实现：冻结世界 → 后台线程 `Project::recompileToWooDuringFreeze`（ToWooCollection::updateAll）→ 解冻恢复；失败返回错误并提示查看日志；只重编译已注册脚本，不扫描新文件。
- [x] **P1** `editor_module_list` — 已实现：声明/装载模块合并列表、目录存在性、`.runtime` 下动态库路径。
- [x] **P1/P2** `editor_module_build` — 已实现：新增 ModulePrepare 无弹窗轮询 API（`isFinished/errorMessage/takeMessages`）与 `installModuleDylib/initNewCppModuleDir`；编译在隐藏 ModulePrepare 工作线程执行（不阻塞编辑器、不弹窗），debug 配置成功后经冻结→背景线程 `reloadModuleWhileWorldsFreezed` 热重载→解冻；release 仅编译不装载；失败附带最近构建日志。实机 CMake 编译与热重载验证通过。
- [x] **P2** `editor_module_create` — 已实现：校验模块名（合法 C++ 标识符），创建 `<name>.je4module` 目录并调用 `ModulePrepare::initNewCppModuleDir` 生成模板，可选是否立即 DEBUG 构建并热重载（缺省 true）；build=false 只创建文件。
- [x] **P2** `editor_module_type_create` — 已实现：新增无窗口 `ModuleTypeCreator::createTypeFiles` / `memberTypeIndex` 与 `MemberRow::createWithDefault`；kind=component/system，按 members（类型名 + 默认表达式）生成源文件并做标识符/重名/成员类型校验；可选是否立即构建并热重载。
- [x] **P3** `editor_towoo_vfs_generate` — 已实现（调用 `Project::generateVFS` 落盘 `.temp/vfs`）。

### 2.4 世界管理与编辑器状态

- [x] **P0** `editor_world_list` — 已实现：handle（编辑态已保存世界为 `@/` 路径、未保存世界与调试运行中所有世界为唯一 `session:<n>` 句柄）、name、path（运行期临时为 null）、dirty、focused、runtime_editing、entity_count（不含 Editor::Invisible）、always_system_count（常驻系统数）、play_system_count（启动系统数）、can_undo / can_redo、selected_euid。
- [x] **P0** `editor_world_get` — 已实现：世界基本信息与 undo 状态、always_systems（常驻系统）/ play_systems（启动系统）、selected_euid、editor.camera（position/rotation/rotation_euler_deg/is_2d/light_2d/orthographic_scale/perspective_fov）、editor.gizmo（mode/space/layer）、lock_mouse、key_entities（关键渲染/UI/相机实体概要，roles/components，最多 80 个）；文本同步列出常驻/启动系统、调试相机与关键实体。
- [x] **P1** `editor_world_create` — 已实现（`tryCreateNewWorldToEdit` + 等待视口注册）。
- [x] **P1** `editor_world_open` — 已实现（`tryOpenWorldEditorViewportFromFile`）。
- [x] **P1** `editor_world_save` — 已实现（`saveWorldToResult` / 未保存世界走 `saveWorldAsToResult` 并返回新句柄）。
- [x] **P1** `editor_world_save_as` — 已实现（含可选 overwrite 保护）。
- [x] **P1** `editor_world_save_all` — 已实现，返回 saved/failed/unsaved。
- [x] **P1** `editor_world_close` — 已实现（dirty 需 discard=true；程序化关闭绕过 AskBox；等待视口移除）。
- [x] **P2** `editor_world_rename` — 已实现（`renameWorldToResult`，句柄保持不变）。
- [x] **P1** `editor_world_undo` / `editor_world_redo` — 已实现（undoTracked/redoTracked + waitActionOnViewport）。
- [x] **P2** `editor_world_history_get` — 已实现：Practice 新增 `historyLength/historyIndex/operationQueueLength/historyDescriptionAt`；返回 dirty/can_undo/can_redo、history_length/index、pending_operations 及 entries（index/description/applied）。
- [x] **P1** `editor_world_system_add` — 已实现。
- [x] **P1** `editor_world_system_remove` — 已实现（group 缺省自动判断）。
- [x] **P2** `editor_world_system_move` — 已实现（SwitchSystemGroup）。
- [ ] （世界系统列表与类型由 `editor_world_get` + `editor_type_list` 提供，不单列工具）

### 2.5 视口、相机、选择与编辑模式

- [x] **P2** `editor_viewport_camera_set` — 已实现：position、rotation（四元数或欧拉角）、is_2d、light_2d（CameraPostPass + Renderer::Shaders 默认合成着色器）、orthographic_scale、perspective_fov、lock_mouse；按 2D 规则增删 Ortho/Perspective 组件、归零旋转与环视累积量并解锁鼠标；组件命令落地后重新查询调试相机再返回状态。
- [x] **P2** `editor_viewport_gizmo_set` — 已实现（mode/space/layer/lock_mouse，非法取值报错）。
- [x] **P2** `editor_viewport_select` — 已实现（按 EUID 选中或省略清空；返回 selected_euid）。
- [x] **P3** `editor_viewport_ui_view_set` — 已实现：zoom（1..16）、offset（[x,y] >=0；zoom==1 强制清零）、edit_locked。
- [ ] 说明：视口拾取、gizmo 手柄拖拽、2D 网格、hover 提示等属于鼠标交互，不直接工具化；其编辑结果由组件/属性工具覆盖。

### 2.6 实体与层级

- [x] **P0** `editor_entity_list` — 已实现：euid、name、parent_euid、is_root、child_euids、components（默认排除 Editor::*）、prefab、hidden；默认过滤 Editor::Invisible，支持 include_internal / name_filter / component_filter / offset / limit 分页。无 EUID 的内部实体不列出。
- [x] **P0** `editor_entity_get` — 已实现：EUID/名称/隐藏/父名称与 EUID/子 EUID/预设体路径、组件列表（每成员 name/type/serialized/value，按类型解码；文本逐成员列出序列化值，可用 include_members=false 精简）、局部/世界变换（位置/四元数/欧拉角/缩放）、材质摘要（shape 路径或内置顶点、shaders 路径与 uniform（含 JE_ 内部标记、texture 的 sampler_pass）、textures pass 与路径）；无法序列化的成员返回 null。
- [x] **P1** `editor_entity_create` — 已实现（省略 position 时生成在该世界调试摄像机前方）。
- [x] **P1** `editor_entity_create_preset` — 已实现（按 menu_label 或唯一 entity_name；预设查询在 `MCPTools::Presets`）。
- [x] **P1** `editor_entity_instantiate_prefab` — 已实现。
- [x] **P1** `editor_entity_destroy` — 已实现（等待实体消失）。
- [x] **P1** `editor_entity_rename` — 已实现。
- [x] **P1** `editor_entity_copy` — 已实现（`EntityClipboard::copy`）。
- [x] **P1** `editor_entity_paste` — 已实现（缺省生成在调试摄像机前方）。
- [x] **P2** `editor_entity_duplicate` — 已实现：保存源实体快照（保留 prefab 差异数据）经 CreateEntity 可撤销动作生成新实体并选中；支持 position 或 offset（世界偏移，需 Translation）与省略保持原位。
- [x] **P1** `editor_entity_attach` — 已实现。
- [x] **P1/P2** `editor_entity_detach` — 已实现：新增 `Action/DetachEntity.wo`（保持世界位置，undo 重新挂回原父锚点）。
- [x] **P1** `editor_entity_set_transform` — 已实现（position 支持 local/world 换算；rotation 支持四元数或欧拉角；每项一条 ModifyComponentMember 撤销记录）。
- [ ] **P2** 实体列表右键的"添加常用组件"由组件预设工具覆盖。

### 2.7 组件与成员

- [x] **P1** `editor_component_add` — 已实现（初始化成员值未内联支持，可接 editor_component_set_member / set_members；类型不存在/非组件/重复/Editor::* 报错）。
- [x] **P1** `editor_component_add_preset` — 已实现（支持 group 消歧）。
- [x] **P1** `editor_component_remove` — 已实现：Renderer 三件套走专用 Action；最后一个可见组件拒绝移除并提示使用 editor_entity_destroy。
- [x] **P1** `editor_component_set_member` — 已实现：`dynamic` JSON 值按成员类型校验/转换（`Shared::json_to_serialized_for_type`）后走 ModifyComponentMember；返回旧/新解码值与序列化原文。
- [x] **P2** `editor_component_set_members` — 已实现（逐项 Action，每项独立撤销记录）。
- [x] **P1/P2** `editor_collider_autofit` — 已实现：同 Inspector 口径（LocalScale×模型包围盒，下限 0.01）；Box 设 size、Circle 按 circle_fit（circumscribed/max_half/min_half）设 radius、Capsule 设 radius/height；要求 LocalScale，拒绝 Mesh；每个成员一条 ModifyComponentMember 撤销记录。
- [ ] 说明：碰撞体/2D 光源/粒子/音频/UI 的 gizmo 手柄编辑，本质上都是设置对应组件成员（如 `Box.size`、`Range.shape`、`Emitter.direction/shape_*`、`ReverbZone.size/fade`、`Portal.normal`、`Source.max_distance`、UI Element 的 offset/size/angle 等）；通用成员工具 + 类型信息即可覆盖，专门的数值 setter 只在需要世界/局部坐标换算或批量操作时补充。

### 2.8 预设体（Prefab）

- [x] **P1/P2** `editor_prefab_save` — 已实现（`JEEditor::Saving::Entity::save_prefab` + ModifyPrefab）。
- [x] **P2** `editor_prefab_update` — 已实现（无弹窗，等待实例同步动作队列清空）。
- [x] **P2** `editor_prefab_update_data` — 已实现（新增 `JEEditor::Saving::Entity::update_prefab_data_result` 无弹窗版本）。
- [x] **P2** `editor_prefab_unlink` — 已实现。
- [x] **P2** `editor_prefab_get` — 已实现：返回 prefab_parent、raw 与 expanded 的 JSON 表示。

### 2.9 材质（Renderer 专用资源）

`Renderer::Shape / Shaders / Textures2D` 大部分数据不是反射成员，需要专门工具：

- [x] **P0/P1** `editor_material_get` — 由 `editor_entity_get` 的 `material` 字段承担（模型路径/内置顶点、shader 路径与 uniform 含 JE_ 标记与 texture sampler_pass、纹理通道 pass/路径）；Textures2D 的 tiling/offset 通过组件成员给出。
- [x] **P1** `editor_material_set_shape` — 已实现（缺少 Renderer::Shape 时自动添加组件）。
- [x] **P1** `editor_material_add_shader` — 已实现。
- [x] **P1** `editor_material_remove_shader` — 已实现（index 或 clear=true）。
- [x] **P2** `editor_material_move_shader` — 已实现。
- [x] **P1** `editor_material_set_uniform` — 已实现（禁止 JE_ 与 texture；按当前 uniform 类型校验转换）。
- [x] **P1** `editor_material_set_texture` — 已实现（校验扩展名并加载纹理）。
- [ ] 说明：`Renderer::Textures2D` 的 tiling/offset 等反射成员通过通用成员工具设置，无需单独工具。

### 2.10 调试运行与冻结

- [x] **P2** `editor_debug_run_start` — 已实现：等待视口关闭/恢复帧数后返回运行状态；无世界、冻结/恢复中、已运行/停止过渡中均返回错误。
- [x] **P2** `editor_debug_run_stop` — 已实现：等待停止过渡完成，冻结已生效或未运行时返回错误；说明运行期改动全部丢弃。
- [x] **P2** `editor_debug_run_status` — 已实现（running/transitioning/active/ui_visible/worlds_frozen/world_count/viewport_count/runtime_editing_world_count）。
- [x] **P3** `editor_debug_run_set_ui_visible` — 已实现（按目标值与当前状态差异调用 toggleDebugRunUI；仅运行中有效）。
- 说明：冻结窗口（`FreezeWorldsTodo`）不直接暴露；直接编辑世界/实体/组件/材质/预设体/世界系统的写工具经 `Shared::busyReason()` 在冻结/恢复过渡或调试运行停止过渡期间返回明确错误；**调试运行中允许直接编辑运行期临时世界**（唯一 `session:<n>` 句柄，同一路径可打开多个实例；`editor_world_create/open` 创建运行期临时世界，保存/另存/重命名视口仍拒绝，停止后运行期改动丢弃）。资源写入与热更新/模块构建工具经 `Shared::freezeReason()` 仅在冻结/恢复过渡期间拒绝，调试运行中允许并带 `warning`。

### 2.11 纹理属性、音频属性与音频总线

- [x] **P1** `editor_texture_properties_get` — 已实现（附图片 width/height）。
- [x] **P1** `editor_texture_properties_set` — 已实现（保留 TOML 其它键、失效共享纹理资源缓存；无弹窗）。
- [x] **P1** `editor_audio_properties_get` — 已实现（.je4cache 存在时返回解码信息，否则 cache_ready=false 并说明）。
- [x] **P1** `editor_audio_properties_set` — 已实现（写盘并提示缓存下次加载按校验码重建；未主动生成缓存）。
- [x] **P1** `editor_audio_buses_get` — 已实现。
- [x] **P1** `editor_audio_buses_set` — 已实现（先校验全部键/范围再应用；save 可选立即写盘）。
- [x] **P1** `editor_audio_buses_reset` — 已实现（save 可选）。

### 2.12 动画编辑器（`.je4animation`）

数据模型：actions（name/loop/duration/events/tracks）；track 目标为组件成员或 uniform，类型 `int/float/vec2/vec3/vec4/quat4`（`quat4` 存三个欧拉角、单位度）；key 有 `time/value/interp(constant|linear|hermite)/tangent(auto|linear|free)`，`free` 带每通道 in/out 切线；`HERMITE` 仅支持 float/vec2/3/4；事件 `(time,name)`。注意动画编辑器撤销仅覆盖部分操作，且编辑状态在窗口实例里。

- [x] **P2** `editor_animation_get` — 读取文件/窗口中的动画文档：actions 列表（名称、loop、duration）、tracks、keys、events；支持按 action 名过滤与截断。 — 已实现：path 指定时从文件读取（source=file）；省略读取打开的动画编辑器状态（source=editor，含 dirty/can_undo/can_redo 与 selected_action）；支持 action 过滤与 max_keys_per_track 截断。
- [x] **P2** `editor_animation_status_get` — 编辑器动画窗口是否打开、当前文件、当前 action、dirty、是否可 undo/redo（或由窗口会话提供）。 — 已实现（open/path/selected_action/dirty/can_undo/can_redo/action_count）。
- [x] **P2** `editor_animation_action_create` — 新建 action（名称、可选 loop/duration）。 — 已实现（loop 缺省 none、duration 缺省 0；创建后自动选中并清空撤销栈）。
- [x] **P2** `editor_animation_action_delete` — 删除 action（含确认/保护参数）。 — 已实现（删除当前选中动作时清空选中/选区/撤销栈；无确认框）。
- [x] **P2** `editor_animation_action_rename` — 重命名 action。 — 已实现（非空/不重名校验；同步选中名并清空撤销栈）。
- [x] **P2** `editor_animation_action_update` — 修改 loop 模式与 duration（空表示自动）。 — 已实现（loop 与 duration 至少一项；duration 不可为负；快照撤销）。
- [x] **P2** `editor_animation_action_duplicate` — 复制 action（`名称_副本`）。 — 已实现（缺省名 源名_副本，可指定 new_name；重名报错）。
- [x] **P2** `editor_animation_action_import` / `editor_animation_action_export` — 合并导入其他动画文件的 actions（冲突加 `_导入`）/导出单个 action 到新文件。 — 已实现：导入冲突追加 `_导入`；导出写单动作 v2 文件（不改变源 dirty）。
- [x] **P2** `editor_animation_track_add_component` — 添加组件成员轨道（组件类型、成员名、t=0 初始值；按成员类型决定 track type、验证可动画类型）。 — 已实现：校验组件/成员存在且类型可动画（Editor::* 拒绝），初始值按成员类型校验（省略零值），t=0 关键帧，记录撤销。
- [x] **P2** `editor_animation_track_add_uniform` — 添加 uniform 轨道（uniform 名、类型 int/float/vec2/vec3/vec4、初始值）。 — 已实现：名称非空，类型 int/float/vec2/vec3/vec4（拒绝 quat4），初始值校验，t=0 关键帧，记录撤销。
- [x] **P2** `editor_animation_track_remove` — 删除轨道。 — 已实现（快照撤销）。
- [x] **P2** `editor_animation_track_set_additive` — 设置/取消 additive 模式。 — 已实现（值变化时快照撤销，未变化 changed=false）。
- [x] **P2** `editor_animation_key_add` — 给某个轨道添加关键帧（时间、值；省略值则按当前轨道采样）；内部按时间排序插入，默认 `LINEAR`/`AUTO`。 — 已实现：time>=0，value 按轨道类型校验或省略采样；按时间排序插入 LINEAR/AUTO；快照撤销。
- [x] **P2** `editor_animation_key_add_all` — 在指定时间给所有轨道补关键帧（相当于工具栏"+关键帧"）。 — 已实现（所有可采样轨道补关键帧；返回 added，记录撤销）。
- [x] **P2** `editor_animation_key_set` — 修改关键帧：时间、值（按轨道类型）、插值模式、切线模式、free 模式的 in/out 切线数组；修改后重排；校验 HERMITE 等约束。 — 已实现：time/value/interp/tangent/tangent_in/out 至少一项；校验 HERMITE 限制与 free 切线通道数；切到 free 自动初始化计算切线；时间修改重排并返回新下标。
- [x] **P2** `editor_animation_key_delete` — 删除一个或多个关键帧（时间/索引定位；清理多选状态）。 — 已实现：支持 targets 批量（按删除前原始下标解析，同轨降序删除）或单条 track_index+key_index/time；time 匹配容差 1e-4；清理选区。
- [x] **P2/P3** `editor_animation_keys_copy` / `editor_animation_keys_paste` — 关键帧剪贴板能力（对应 UI 内部复制粘贴），如需完整覆盖。 — 已实现：复制到编辑器内置 m_key_clipboard（记录轨道标签/相对偏移/副本）；按轨道标签粘贴到 time（负时间钳 0）并恢复撤销。
- [x] **P2** `editor_animation_event_add` / `editor_animation_event_set` / `editor_animation_event_delete` — 动画事件增改删（时间、名称；校验非空名称）。 — 已实现：非空名称与 time>=0 校验；增改删均记录快照撤销并维护事件选区。
- [x] **P2** `editor_animation_spritesheet_generate` — 按行列生成精灵表轨道：清空当前 action 的所有轨道，创建 `Renderer::Textures2D.offset/tiling` 常量关键帧轨道。 — 已实现：清空轨道生成 Renderer::Textures2D.offset/tiling constant 轨道（从上到下、左到右），记录撤销并重置播放头。
- [x] **P2** `editor_animation_save` — 保存动画文档（先 flush 正在进行的连续值编辑；写 TOML；清 dirty）。 — 已实现：flush 挂起值编辑、save_result 写 TOML、清 dirty（失败返回原因）。
- [x] **P3** `editor_animation_undo` / `editor_animation_redo` — 仅当复用已打开窗口的 `EditorState` 时有意义；注意 action 级操作不在撤销栈中。 — 已实现（无操作时报错）。
- [ ] 说明：预览播放控制（play/pause/time/speed）、timeline 缩放/吸附、dope/curve 视图切换、精灵图预览等属于纯 UI 状态，不建议工具化。

### 2.13 瓦片地图与图集编辑器（`.je4tilemap` / `.je4tileset`）

数据模型：地图 `width/height/tile_px`、tileset 引用路径数组、layers（name/visible/locked/z/rend_queue/selfshadow/blockshadow/factors/shader/style_textures/style_uniforms/grid）、稀疏 `cell_properties`；图集（name/next_tile_id/sources/extras/schema properties/tiles 元数据）。图集和地图为 TOML 源文件，保存后引擎按 CRC 重建 `.je4cache`；撤销仅覆盖绘制笔划，结构/属性编辑不可撤销。

- [x] **P2** `editor_tilemap_get` — 读取地图文档：尺寸、tile_px、tileset 引用、图层列表、可选读取图层网格矩形区域、cell 属性摘要；避免一次返回超大网格。 — 已实现：尺寸/tile_px/layers（属性、shader 路径、用户 uniforms、textures）/tilesets/cell_property 摘要；layer+grid（region 读取，默认上限 65536 格）。
- [x] **P2** `editor_tilemap_create` — 新建 `.je4tilemap`（宽/高/tile_px、可选初始图层与图层着色器、默认 `TilemapUnlitBlend.shader`）。 — 已实现：后缀补全、overwrite、默认 32×32/tile_px=32、TilemapUnlitBlend 或指定 shader、可选 layer_name 重命名默认层。
- [x] **P2** `editor_tilemap_save` — 保存地图及所有在该地图会话中被修改的图集（要求图集有路径）；写 TOML、`bind_path`；不生成缓存。 — 已实现：save_to + 保存地图会话内修改过的关联图集（要求有路径）、写 TOML 并 bind_path、不生成缓存。
- [x] **P2** `editor_tilemap_save_as` — 另存为路径并重绑。 — 已实现：另存并重绑，overwrite 保护。
- [x] **P2** `editor_tilemap_resize` — 调整地图尺寸（1..65536；按现有规则裁剪/补零、丢弃越界 cell 属性、清空撤销栈）。 — 已实现：1..65536 校验；resize 后清空撤销栈并置脏。
- [x] **P2** `editor_tilemap_layer_add` — 添加空图层（指定名称，按 API 默认 z/rend_queue，可指定默认着色器）。 — 已实现：自定义名称/着色器（空串不指定、缺省 TilemapUnlitBlend），设为活动层。
- [x] **P2** `editor_tilemap_layer_remove` — 删除图层（保持至少一层；关联 cell 属性与网格移除）。 — 已实现：至少保留一层；活动层跟随调整。
- [x] **P2** `editor_tilemap_layer_move` — 上下移动图层顺序。 — 已实现：活动层跟随。
- [x] **P2** `editor_tilemap_layer_set` — 设置图层属性：name、visible、locked、z、rend_queue、selfshadow/blockshadow 模式与 factor。 — 已实现：name/visible/locked/z/rend_queue/selfshadow/blockshadow 与 factor（0..1 校验）。
- [x] **P2** `editor_tilemap_layer_set_shader` — 设置图层样式着色器路径及用户 uniform（保留/设置 uniform 值）。 — 已实现：shader 省略保持、空串清除；uniforms 对象按声明类型写入 shader 实例（纹理采样器走 set_texture）。
- [x] **P2** `editor_tilemap_layer_set_texture` — 设置/清除图层样式纹理槽（slot ≥ 1）。 — 已实现：slot>=1；path 省略/空串清除；图片加载失败报错。
- [x] **P2** `editor_tilemap_tileset_ref_add` / `remove` — 添加/移除图集引用；移除时按引擎规则清掉引用该图集的格子并重映射索引。 — 已实现：添加校验文件存在并打开图集；移除按引擎规则清理网格；均清空画笔块。
- [x] **P2** `editor_tilemap_get_cell` — 读取格子：编码值、解码后的 (tileset_index, tile_id, is_auto)、可走性、属性解析链结果。 — 已实现：raw_value、解码、walkable、tile 元数据、resolved_properties（override→瓦片默认→schema 默认）与 overrides。
- [x] **P2** `editor_tilemap_set_cell` — 设置单格（图层、x、y、编码值或 `tileset+id+auto` / 清空）；走可撤销笔划。 — 已实现：clear/value/tileset_index+tile_id+auto 规格；走 EditorState 笔划可撤销；值未变不写撤销。
- [x] **P2** `editor_tilemap_draw_rect` — 矩形区域批量填充/绘制（可撤销笔划）。 — 已实现：矩形边界校验；单条可撤销笔划。
- [x] **P2** `editor_tilemap_flood_fill` — 连通域填充（可撤销笔划）。 — 已实现：4 邻接 DFS 填充；同值直接返回 changed=0；单条可撤销笔划。
- [x] **P2** `editor_tilemap_stamp` — 从图集源网格框选 N×M 块绘制到地图（支持 auto 模式；可撤销笔划；对应调色板块绘制）。 — 已实现：从图集源网格框选 N×M（越界裁剪）按原样/auto 编码绘制；可撤销笔划。
- [x] **P2** `editor_tilemap_get_cell_properties` — 查询指定格子的解析属性（override → 瓦片默认 → schema 默认）。 — 已实现：resolved 与 overrides（按解码瓦片所属图集 schema）。
- [x] **P2** `editor_tilemap_set_cell_property` — 批量设置多个格子的属性 override（属性名、类型、值）；无撤销（提示）。 — 已实现：批量 cells，校验属性类型与值；无撤销；置脏。
- [x] **P2** `editor_tilemap_clear_cell_property` — 批量清除格子的属性 override。 — 已实现：指定 name 清单项或省略清全部覆盖；无撤销。
- [x] **P2** `editor_tilemap_undo` / `editor_tilemap_redo` — 仅绘制笔划可撤销；结构/属性修改不支持撤销。 — 已实现：仅绘制笔划可撤销；结构/属性修改不入撤销栈；无操作时报错。
- [x] **P2** `editor_tileset_get` — 读取图集文档：名称、next_tile_id、sources（路径/tile_px/网格/tex 尺寸/逐格 id/extras）、schema properties、tiles 元数据（可按 tile_id 过滤或分页）。 — 已实现：文档/源（含 cell_ids、extras）/schema properties/tiles 元数据；支持 tile_id 单查与 offset/limit 分页。
- [x] **P2** `editor_tileset_create` / `editor_tileset_save` / `editor_tileset_save_as` — 新建、保存、另存图集；设置名称。 — 已实现：创建（name/overwrite/后缀补全）、保存（要求已有路径）、另存（overwrite 保护）。
- [x] **P2** `editor_tileset_source_add` / `remove` — 添加/删除源纹理（加载纹理、计算网格、分配新 tile id；删除源留下悬空瓦片 id 需说明）。 — 已实现：添加源加载纹理并计算网格与分配 id；移除源保留悬空 tile id 说明。
- [x] **P2** `editor_tileset_source_extra_add` / `remove` / `set_pass` — 源纹理附加层（法线/遮罩等，pass ≥ 1）。 — 已实现：pass>=1、纹理加载/尺寸/通道冲突由引擎校验；返回更新后的源信息。
- [x] **P2** `editor_tileset_property_add` / `remove` / `set_default` — 图集属性 schema（bool/string/int/float/vec2/vec3/vec4 与默认值）。 — 已实现：类型 bool/string/int/float/vec2..4、可选默认值；set_default 通过移除并重新添加实现（属性顺序移至末尾，已在工具描述注明）；remove 校验存在。
- [x] **P2** `editor_tileset_tiles_set` — 批量设置瓦片元数据（tile_ids + name/walkable/kind/normal/audio_occlusion/audio_muffle；按组件批量语义）。 — 已实现：tile_ids 批量设置 name/walkable/kind/normal/audio_occlusion/audio_muffle；先校验全部 id 与参数。
- [x] **P2** `editor_tileset_tile_variants_clear` / `add` — 清除/添加自动图块变体（API 已支持 `tile_add_variant`；UI 当前仅显示/清空）。 — 已实现：校验瓦片 id；返回变体计数与列表。
- [x] **P2** `editor_tileset_tile_set_property` / `clear_property` — 批量设置/清除瓦片默认属性值。 — 已实现：批量设置/清除瓦片默认属性；校验 schema 属性与瓦片 id。
- [ ] **P3** `editor_tilemap_editor_state_get/set` — 活动图层、工具、画笔、缩放/平移等纯编辑器 UI 状态（只在需要与用户界面联动时实现）。

### 2.14 导出项目

导出是无控制台向导 + 后台 `ModulePrepare` 线程，默认输出到 `<项目>/.export/`（fimg 索引/镜像、RELEASE 模块、可执行文件与运行库、licenses），并**先删除重建 `.export`**。导出内容涵盖全部非隐藏项目文件；所选启动世界决定生成启动脚本中的世界加载列表。

- 说明（按设计不提供 MCP）：导出由开发者通过编辑器导出向导手动执行，不提供导出相关 MCP 工具与无 UI 导出入口。

### 2.15 Workflow 编辑器

- [x] **P3** `editor_workflow_set_open` — 已由 `editor_resource_open` 覆盖（*.je4workflows 目录经 `Workflow::openWorkflowSet` 加载集内 editor.wo 打开 Workflow 编辑器）。
- [x] **P3** `editor_workflow_list` / `editor_workflow_get` — 已实现：直接读写 `.je4workflow` 的 TOML 原始图数据（不依赖当前进程注册的节点类型）。`list` 递归扫描 Workflow 集目录下的 `.je4workflow` 并按路径排序，返回 path/name/dispatch_wo/node_count/link_count/error；`get` 返回 graph（nodes 含 typename/uid/inputs/outputs/node_data，links 为 [输出引脚UID, 输入引脚UID] 对）与 extra 的 JSON 及计数。
- [x] **P3** `editor_workflow_save` / `create` — 已实现：`create` 创建空 `.je4workflow`（`graph.nodes=[]` / `graph.links=[]` / `extra={}`，后缀自动补全，overwrite 保护，父目录须存在，不修改 `nodes.wo`）；`save` 可整体替换 graph（须含 nodes/links 数组）和/或 extra（JSON 对象递归转 TOML，省略项保留原值），直接写盘不刷新已打开的 Workflow 编辑器窗口。
- [x] **P3** `editor_workflow_graph_edit` — 已实现（原始 TOML 图数据语义，不经 GraphEditor）：`remove_node`（同时清理相关连线）、`clone_node`（复制 typename/输入输出定义/saved_data/node_data，全部生成全新 GUID/引脚 UID，位置取原 extra 位置偏移 (40,40) 或 position 指定）、`connect` / `disconnect`（校验输出/输入引脚归属与重复连线；类型兼容性由引擎重新打开时校验，不兼容连线会被丢弃）、`set_input_data`（saved_data 原文优先，否则 value 经 `json_to_serialized` 写入，均省略则清除）、`set_node_data`、`set_position`（写 extra [x,y]）。全部直接写盘、无撤销；不提供按节点类型新增节点（节点类型注册表在集内 `editor.wo` 的独立 dumpling 程序实例中，主进程不可见），可用 `editor_workflow_save` 手写完整节点或 `clone_node` 复制现有节点。

### 2.16 视觉捕获（2026-12-20）

- [x] **P2** `editor_viewport_screenshot` — 已实现：通过世界视口 `m_editor_walk_camera_frame_buffer` 的异步回读（RGBA8）抓取当前画面（含场景、世界网格与视口 gizmo，不含 ImGui 工具栏/面板），经 `pkg::image` 的 `from_pixels` / `encode_png` 编码 PNG，默认保存到项目 `@/.temp/screenshots/viewport.png`（`output` 可指定项目内路径，项目外路径拒绝）；等待两帧让最近编辑/相机设置落地后请求回读并轮询至就绪；默认在 MCP `content` 中返回标准 `image` 内容块（base64 PNG）与 `structuredContent` 元数据（world/path/width/height/bytes/mime_type/image_included），`include_image=false` 时仅保存文件。依赖客户端/模型支持 MCP image content。

### 2.17 现有工具与不建议工具化的部分

现有：

- `woolang_repl_open` / `woolang_repl_eval` / `woolang_repl_close` — 万能逃生口
- `editor_log_query`
- `editor_compile_error_query`
- `editor_panic_query`

不建议 MCP 化（保持 REPL/GUI 即可）：

- 窗口显示/隐藏/停靠/布局/主题/字体、About/许可证、状态栏提示、主菜单本身、快捷键分发
- 拖放交互、鼠标拾取、gizmo 手柄逐像素拖拽、hover 提示、tooltip
- 动画播放预览、时间线缩放/吸附/曲线视图、瓦片画布缩放/平移/调色板 UI、纹理/音频预览图
- Panic 窗口手动关闭、日志浏览器面板（数据由 `editor_log_query` 覆盖）
- 退出编辑器（`requestExit` / Shutdown 流程）、进程内切换项目（受启动期单例约束）：若必须提供，作为 P3 单独设计并在鉴权后开放

### 2.18 ImGui 窗口位置与尺寸控制（已实现，2026-12-20）

2026-12-20 已实现编辑器 ImGui 窗口位置/尺寸查询与调整（`GUI/Windows.wo` 几何快照/请求队列、`je::gui` 的 `IsWindowDocked` 绑定、`WindowTools.wo` 两个工具；见第八节实现记录与验证状态）：

- [x] **P3** `editor_window_list` — 列出已注册的编辑器 ImGui 窗口：标题/显示标题、modal、unique、docked、当前是否渲染、position [x,y]、size [w,h]、movable、resizable、size_constraints。
- [x] **P3** `editor_window_set_geometry` — 设置浮动、可移动/可缩放的 ImGui 窗口位置和/或尺寸；等待窗口下一帧应用后返回实际几何；拒绝未知/歧义标题、模态、docked、AutoSize/NO_RESIZE/NO_MOVE 及沉浸模式隐藏窗口。
- 详细分阶段计划见第八节。

---

## 三、建议实施顺序

> 进度（2026-12-19）：Phase 1（P0）、Phase 2（P1）与 Phase 3（P2 专有编辑器与运行 + 部分 P3）已实现：在前两阶段基础上新增视口相机/gizmo/选择/UI 视图、调试运行控制、世界历史、实体复制与碰撞体自动适配、资源打开与 Workflow 集创建、模块构建/创建/类型生成与 VFS 生成、动画编辑器全套、瓦片地图与图集编辑器全套、Workflow 原始图读取/创建/保存与节点/连线编辑、世界视口 PNG 截图（MCP image 内容块）、ImGui 窗口几何查询与调整（已构建并在隔离副本实机验证）；清单中已勾选项为已完成内容。已在隔离副本中实际启动编辑器并通过 MCP HTTP 调用逐项验证（含实机 CMake 模块编译与热重载、Workflow 图编辑、DX11/OpenGL 视口截图），详见 `doc/editor/mcp.md` 与本文件第六、七节。

1. **Phase 1（基础设施 + P0）**：修 `bool` / 动态值 schema；实现句柄解析、异步等待、忙碌守卫、无弹窗错误返回；落地 `editor_status_get`、`editor_type_list/get`、`editor_project_get`、`editor_resource_list`、`editor_world_list/get`、`editor_entity_list/get`。
2. **Phase 2（P1 核心闭环）**：世界 create/open/save/close、undo/redo、系统增删；实体 CRUD/copy/paste/attach；组件 add/remove/set_member、transform；材质 set_shape/add/remove shader/set_uniform/set_texture；预设体保存/实例化/解除；资源 mkdir/rename/move/delete/create；shader update、types reload、ToWoo list/recompile、module list/build；纹理/音频属性与音频总线。
3. **Phase 3（P2 专有编辑器与运行）**：动画全套、瓦片地图/图集全套、调试运行 start/stop、视口相机/gizmo/选择、预设体更新/同步、collider 自动适配。
4. **Phase 4（P3 与缺口补齐）**：detach Action、Workflow 图编辑、外部程序打开/定位、编辑器退出/项目切换（严格鉴权后）。

---

## 四、Phase 1 实现备注（2026-12-19）

- 新增文件：`builtin/editor/Editor/MCPTools/Shared.wo`、`Status.wo`、`Types.wo`、`ProjectInfo.wo`、`Resource.wo`、`World.wo`、`Entity.wo`；`main.wo` 导入注册。
- `Editor/McpServer/Type.wo`：`is_mcp_type` / `parse` / `schema_of` 增加 `bool`。
- `Editor/Project/Project.wo`：新增 `isLoaded()` 只读标记与 `getDeclaredModuleEntries()` / `getLoadedModuleEntries()` 访问器。
- 测试记录：以隔离的 `out/run_root`（复制预构建二进制 + 当前脚本，不打乱项目 `build/`）启动编辑器，经 `/mcp` 验证 `tools/list`（bool schema）、`editor_status_get`、`editor_type_list/get`、`editor_project_get`、`editor_resource_list`（含 hidden、satellites、`@/` 与 `!/` 根路径）、`editor_world_list/get`（已保存世界与未保存世界 `session:1` 句柄）、`editor_entity_list/get`（父子层级、组件成员与材质摘要、过滤/分页/错误参数）；另验证了未知世界句柄/未知类型/未知 EUID/非法参数均返回工具 `isError`。

---

## 五、Phase 2 实现备注（2026-12-19）

- 新增 MCP 工具文件：`WorldEdit.wo`、`Presets.wo`、`EntityEdit.wo`、`MaterialEdit.wo`、`PrefabEdit.wo`、`ResourceEdit.wo`、`AssetProps.wo`、`ProjectTools.wo`；`Shared.wo` 增加写操作辅助（`waitActionOnViewport`、`actionResultEuid`、view/entity/component 等待、`json_to_serialized_for_type`、向量序列化、项目内路径判断）。
- `McpServer/Type.wo`：`mcp_object!` 新增 `dynamic` 字段支持（任意 JSON 值，schema 为空对象）。
- 编辑器无 UI 公共入口抽取：`WorldEditorViewport::tryCreateNewWorldToEdit` / `tryOpenWorldEditorViewportFromFile` / `saveWorldToResult` / `saveWorldAsToResult` / `renameWorldToResult`；`Project::isLoaded` / `getDeclaredModuleEntries` / `getLoadedModuleEntries` / `updateEditorTypesDuringFreeze`（public）/ `recompileToWooDuringFreeze` / `tryAppendTowooComponent` / `tryAppendTowooSystem`；`ShaderUpdater::tryUpdate`；`JEEditor::Saving::Entity::update_prefab_data_result`；`ToWooCollection::tryAppendComponent/tryAppendSystem`；`AudioBuses::audioBusInfos/setAudioBusGainByKey/resetAudioBusGainsNow/saveAudioBusSettingsNow`；`Browser::notifyFileSystemChanged`；`Practice::hasPendingOperations`；`EntityClipboard` 公开 `ENTITY_PRESET_GROUPS` 与 `hasCopiedEntity/createPasteAction/createPresetAction`。
- 新增 Action：`Editor/Action/DetachEntity.wo`（解除挂接并保持世界位置，undo 重新挂回原父锚点）。
- 实际测试（隔离 `out/run_root`，复制预构建二进制 + 当前源码脚本 + 测试副本 `Reply.wo` 的 nil→null 兼容补丁；不碰 `build/`）：验证世界创建/打开/保存/另存/重命名/保存全部/关闭/未保存世界保存路径转换；实体创建/预设创建/预设体实例化/重命名/销毁/复制粘贴/挂接/解除挂接/变换设置；组件添加/组合添加/移除/成员设置/批量设置；材质 shader 添加/移动/移除/uniform（float/vec3/color，拒绝 JE_ 与 texture）/纹理绑定解绑/模型清除；预设体保存/更新/仅数据更新/解除/读取；资源 mkdir/create（7 种 kind）/rename（含伴生文件）/move/delete（含 `.je4module` 保护与项目根保护）；纹理属性读写；音频属性读写（i8/vorbis 等）；9 条音频总线 get/set/reset/save；diagnostics、ToWoo 清单、模块清单、着色器更新、日志等级/文本过滤；`editor_types_reload` 冻结→重载→恢复；`editor_towoo_recompile` 后台线程重编译与恢复流程。全部测试临时文件已清理。

---

## 六、Phase 3 实现备注（2026-12-19）

### 新增文件与核心改动

- MCP 工具：`MCPTools/ViewportEdit.wo`（相机/gizmo/选中/UI 视图）、`DebugRunTools.wo`、`ModuleTools.wo`、`AnimationTools.wo`、`TilemapCommon.wo`、`TilemapTools.wo`、`TilesetTools.wo`、`WorkflowTools.wo`；`main.wo` 注册。
- 动画：`Animation/DocumentApi.wo`（文档级 API）并在 `Animation.wo` 导出；`DataModel.wo` 公开模型字段、DataValue 工厂/JSON/类型名辅助、`save_result`；`EditorState.wo` 增加 `is_dirty/can_undo/can_redo/record_for_action/discard_undo_and_selection` 并使 `m_context` 公开；`Window.wo` 增加 `getOpenAnimationEditorState` 与 `tryOpenAnimationEditorFromFile`（此前已加）。
- 瓦片地图/图集：`TilemapEditor/DocumentApi.wo`（状态解析/保存/图集保存辅助）并在 `TilemapEditor.wo` 导出；`DataModel.wo` 公开 `m_path/m_map`；`EditorState.wo` 增加 `is_dirty/can_undo/can_redo/map_doc/map_doc_path/tileset_doc/active_layer/set_active_layer/clear_undo`；`Window.wo` 增加 `getOpenTilemapEditorState/getOpenTilesetEditorState`（及此前的无关弹窗 tryOpen 入口）。
- 模块：`ModulePrepare.wo` 新增轮询 API（`isFinished/errorMessage/takeMessages`）、`installModuleDylib`、`initNewCppModuleDir`；`ModuleTypeCreator.wo` 新增 `MemberRow::createWithDefault`、`createTypeFiles`、`memberTypeIndex`；`ProjectTools` 公开 freeze 辅助并新增 `editor_towoo_vfs_generate`。
- 导出：按设计不提供导出相关 MCP 工具，开发者使用编辑器导出向导手动导出；此前为导出 MCP 增加的 `ExportProject` 无 UI 导出/取消接口与 `ExportTools.wo` 已一并移除。
- Workflow：`WorkflowTools.wo` 直接读写 `.je4workflow` TOML 原始数据，实现 `editor_workflow_list/get/create/save/graph_edit`（`remove_node/clone_node/connect/disconnect/set_input_data/set_node_data/set_position`）；JSON↔TOML 递归转换、GUID/引脚 UID 重新生成、节点/连线/额外数据校验。
- 其它：`Practice.wo` 增加历史查询访问器；`ResourceEdit.wo` 增加 `editor_resource_open` 与 `editor_resource_create_workflow`；`Animation/Window.wo`、`TilemapEditor/Window.wo` 的 tryOpen 无弹窗入口与 `pkg::try` 导入；`ViewportEdit.wo` 相机命令落地后重新查询相机（组件迁移会使旧实体句柄失效，命令缓冲落地前新加组件的 get 不可见——直接在新组件句柄上写 scale/angle）。

### 实机验证记录（隔离 `out/run_root`，不碰 `build/`）

- 视口/世界/实体：相机 position/rotation/2D/light_2d/ortho_scale/fov、gizmo、选择/清空、世界历史、实体复制（offset）、Box/Circle/Capsule 碰撞体自动适配、UI 视图状态；调试运行 start/status/set_ui_visible×2/stop（停止后快照恢复，未保存世界句柄由 session:1 变为 session:2）。
- 动画：文件读取、打开编辑器、动作创建/更新/复制/导出/导入/重命名/删除、组件与 uniform 轨道、关键帧采样添加/按值添加/校验/设置（含 hermit 切换 free 自动切线、时间重排）、add_all、copy/paste、按时间删除、事件增改删、精灵表生成、undo/redo、保存后文件读取验证。
- 瓦片地图/图集：图集创建/源添加（16×16 纹理 tile_px=8 → 2×2 格）/附加层增改删/属性 schema 增删改默认/瓦片元数据批量修改/变体/默认属性；地图创建/图集引用/图层增删改移动/着色器/纹理槽/区域读取/单格/矩形/填充/图章(auto)/逐格属性覆盖/undo-redo/尺寸调整/保存/另存。
- 模块：`module_create(build=false)` + `type_create(build=false)` 文件生成与校验；真实调用 `editor_module_build` 经 CMake 编译、安装 `.runtime/0/libTestMod.dll` 并热重载成功（日志确认 Module loaded）；`editor_module_type_create(build=true)` 追加组件后重建为 `.runtime/1/` 并热重载成功；`editor_module_list` 显示已装载。
- Workflow：`workflow_create` 建空图与 overwrite/父目录/后缀校验、`list/get` 读取原始 graph/extra、`save` 替换 graph/extra 与非法 graph 拒绝、`set_position` 写入 extra、`set_input_data`（value/saved_data/清除/未知输入拒绝）、`set_node_data`、`connect`（含重复/非输出引脚拒绝）、`clone_node`（新 GUID/引脚 UID、保留 node_data、位置取原位置偏移 (45,46) 验证）、`disconnect`（含不存在拒绝）、`remove_node`（清理相关连线）、未知操作拒绝；改子脚本后需清理测试副本的 `builtin/editor/main.wo.je4cache` 再重启编辑器，否则会继续运行旧脚本。
- 其它：`editor_resource_open` 打开图集/图片/workflow set/世界；`editor_resource_create_workflow` 生成骨架 + 节点/类型文件并成功打开 Workflow 编辑器；`editor_towoo_vfs_generate` 生成 `.temp/vfs`。
- 发现并修复的问题：动画/瓦片/图集编辑器窗口经 `Windows::show` 延迟创建，`resolveEditState` 需逐帧等待窗口注册（否则报“未能打开”）；相机组件命令落地后旧实体句柄失效需重查；新加组件同帧 get 不可见需在 add 返回的句柄上写 scale/angle；Workflow 节点清单导入路径须为 `nodes::X` / `nodes::types::X`；Workflow `clone_node` 需在替换 `graph.nodes` 之前读取源节点 UID 与旧 extra 位置（替换后旧 Toml 句柄失效，否则位置偏移会算成 (40,40) 而非源位置 +40）；测试副本需完整项目 `resource/editor/{types,editor}.wo` 否则 `dynamic_parser` 无法序列化成员。

---

## 七、视觉捕获实现备注（2026-12-20）

- 图像包：`C:\Cinogama\image` 新增 `image::from_pixels(width, height, pixels)`（原始 RGBA8 缓冲，行序与 `pixels()`/getpix/setpix 一致，y=0 为底行）与 `image::encode_png()`（内存 PNG 编码），提交 `012e0c7` 推送 master；引擎执行 `baozi install --update` 后 `baozi.lock.toml` 更新到该提交，pkg/image 安装新 `libimage.dll`。
- MCP 协议层：`McpServer/Tool.wo` 增加 `ImageContent` 与 `Response.images` / `Response::success_with_image`；`Mcp::tool_result` 在 `content` 数组中输出文本块与可选 `{"type":"image","data":"<base64>","mimeType":"image/png"}` 图片块（`structuredContent` 仍只放元数据）；`Mcp.wo` INSTRUCTIONS 增加截图工具指引。
- 工具：`MCPTools/ViewportEdit.wo` 新增 `editor_viewport_screenshot`（`world`、`output?`、`include_image?`），默认保存 `@/.temp/screenshots/viewport.png`。
- 文档：`doc/editor/mcp/tools.md` 工具表与视口截图约定；`doc/editor/mcp/transport.md` content 块说明；`doc/editor/mcp/limitations.md` 增加视觉捕获限制。
- 实机验证（隔离 `out/run_root`，重新配置并增量构建后）：DX11 与 OpenGL 3.3 后端均成功截取 440x134 世界视口（移动调试相机后可见网格，PNG 多色约 37KB），base64 解码字节与保存 PNG 逐字节一致，宽高/mimeType/path 元数据正确；`include_image=false` 仅保存文件且不返回 image 块；项目外 `output` 与未知世界句柄返回错误。Vulkan 后端本机无法创建实例（`VkResult=-9`），未做运行验证。新建世界默认调试相机位于原点沿 Z 轴观察时 XOZ 网格会呈现纯蓝画面（数据/视角现象），移动相机后正常。

---

## 八、ImGui 窗口位置与尺寸 MCP 支持实现计划与记录（2026-12-20）

### 现状核对

- 当前 MCP 工具中没有窗口几何相关工具：
  - `editor_status_get` 只返回 `window_count` / `immersive` / `debug_run_ui_visible`；
  - `editor_resource_open` 与动画/瓦片/Workflow 工具只能打开对应窗口；`editor_debug_run_set_ui_visible` 只切换沉浸模式。
- `builtin/editor/GUI/Windows.wo`：
  - `WindowsState` 只有 `m_is_unique` / `m_is_modal` / `m_title` / `m_closing_request`；
  - `IWindows` 只有创建期 `getSpawnPos`（`_show` 中首次 `SetNextWindowPos` 一次）与 `getSizeConstraints`，没有运行时位置/尺寸查询或请求接口；
  - `impl::getAllWindows()` 当前只被 `Status.wo` 取长度。
- `je/gui.wo` 有 `SetNextWindowPos/Size/SizeConstraints` 与 `GetWindowPos/Size`，但：
  - `GetWindowPos/Size` 只能在对应窗口的 `Begin/End` 上下文内读取；
  - `SetNextWindowPos/Size` 只作用于下一个 Begin 的窗口，不能按标题定向；
  - 编辑器启用了 ImGui Docking（主窗口 `Main DockSpace`），docked 窗口位置/尺寸由 dock 节点管理；
  - 多个窗口为 `AutoSize` / `NO_RESIZE` / `NO_MOVE` / 模态 / `NO_DOCKING`（如 PanicBox、OpenWorld、ProjectOpen 等）。
- 因此当前即使用 `woolang_repl_eval` 直接调 `SetNextWindowPos/Size` 也无法可靠地调整指定已有窗口。

### 目标

让 MCP 能查询已打开编辑器 ImGui 窗口的几何状态，并对**浮动且允许移动/缩放**的窗口设置位置和/或尺寸；不改变窗口内容、不绕过 ImGui 窗口属性/尺寸约束、不影响 docked/模态/固定尺寸窗口的既有规则。

### 阶段 1：基础几何状态与浮动窗口（建议先实现）

- [x] **`GUI/Windows.wo`：几何快照与请求队列**
  - 在 `WindowsState` 增加：
    - 当前快照：`position: ImVec2`、`size: ImVec2`、`docked: bool`、`rendered: bool`（最近一帧是否经过 `_engine_imgui_show_job`）；
    - 待处理请求：`pending_position: option<ImVec2>`、`pending_size: option<ImVec2>`，以及单调递增的请求序号/已应用序号（供 async 工具确认落地）。
  - 在 `_engine_imgui_show_job` 中：
    - 调用 `BeginAttrOpen` **之前**消费本窗口的 pending 请求，调用 `SetNextWindowPos` / `SetNextWindowSize`（每次请求只应用一次，之后由用户/ImGui 正常管理）；
    - `Begin` 之后记录 `GetWindowPos()` / `GetWindowSize()` / `IsWindowDocked()` 到 state；需要时在 `je/gui.wo` 增加最小 ImGui docking 查询绑定（`IsWindowDocked` / `GetWindowDockID`）。
  - 暴露辅助函数（由 `GUI/Windows` 单例管理，主线程访问）：
    - `listWindowSnapshots()`：返回 title/display_title、unique、modal、docked、rendered/visible、position、size、movable、resizable、size_constraints 描述；
    - `requestWindowGeometry(...)`：校验并排队 geometry 请求，返回请求标识/序号；拒绝条件在此统一校验。
  - 能力计算：
    - `movable = !(attrib & NO_MOVE)`；
    - `resizable = !(attrib & NO_RESIZE)` 且尺寸约束不是 `AutoSize`；
    - 模态窗口（ImGui 自动居中）不允许 set（请求报错）；`Unlimited` / `Limited` 约束窗口可调整，但最终仍由 ImGui 约束/最小尺寸裁决；
    - 请求尺寸必须 > 0、位置/尺寸为有限数；非法参数在工具层报错。
- [x] **MCP 工具：新增 `Editor/MCPTools/WindowTools.wo` 并在 `main.wo` 导入注册**
  - `editor_window_list`：
    - 无参数；返回全部已注册窗口快照与总数；
    - 字段：`title`、`display_title`（`$ID` 替换后实际 ImGui 标题或可读名称）、`unique`、`modal`、`docked`、`visible`/`rendered`、`position`（[x,y]）、`size`（[w,h]）、`movable`、`resizable`、`size_constraints`（unlimited/auto_size/limited）。
  - `editor_window_set_geometry`：
    - 参数：`title`（窗口标题；至少指定 `position` / `size` 之一）、`position?: [x, y]`、`size?: [w, h]`；
    - 流程：解析并校验窗口 → 校验非模态/未 docked/能力允许/数值合法 → 排队请求 → `yield!` 等待窗口在下一次 `_engine_imgui_show_job` 消费并完成 Begin（最多约 120 帧超时）→ 返回实际应用后的 position/size/docked 与是否应用；
    - 错误：未知标题、歧义标题、模态窗口、docked 窗口、`AutoSize`/`NO_RESIZE`（设置 size 时）、`NO_MOVE`（设置 position 时）、沉浸模式/窗口未渲染导致超时；
    - 说明：坐标为 ImGui 主视口客户区坐标（像素）；只影响当前会话的运行时窗口布局（ImGui 自己保存到用户数据目录的 `imgui.ini`），不写项目资源。
  - 工具为 `async!`，通过 `yield!` 等窗口协程应用请求，不阻塞 GUI 帧；不调用 Practice/世界操作，无需世界句柄。
  - 工具描述与 `Mcp.wo` INSTRUCTIONS 中补充窗口布局查询/调整说明。
- [x] **处理边界情况**
  - 非唯一窗口（标题含 `$ID`，如 `图片属性: ... $ID`、`音频属性: ... $ID`、`ModulePrepare` 等）在 `_show` 中会替换为 `##<JobID>`：`editor_window_list` 需返回可区分标识（如实际显示标题或模板标题 + 实例序号），`set_geometry` 对歧义匹配返回错误；阶段 2 再考虑稳定实例 ID。
  - 沉浸模式/调试运行期间常规窗口不 `Begin`：pending 请求不会被消费；工具应检测 `rendered`/沉浸状态并快速返回错误（而非等满超时）。
  - 窗口在请求排队后关闭：请求随窗口状态销毁安全丢弃；工具返回超时/已关闭错误。
  - Docking：阶段 1 拒绝 docked 窗口（错误提示“窗口已停靠，需先取消停靠”）；不对 dock 节点做隐式拆分/移动。
  - 主窗口 `Main DockSpace` 为宿主窗口，不可通过本工具移动/缩放；整个操作系统主窗口的位置/尺寸属于阶段 2 范畴。
- [x] **文档与清单**
  - `doc/editor/mcp/tools.md`：工具表增加两行 + “窗口几何”约定（坐标系、浮动/停靠限制、`$ID` 歧义、沉浸模式行为）；
  - `doc/editor/mcp/limitations.md`：记录不支持 docked/模态/固定尺寸窗口、主 OS 窗口、非唯一窗口稳定定位等限制；
  - 本清单勾选实现项并补充第八节实现/验证备注。
- [x] **实机验证（隔离 `out/run_root`）**
  - `editor_window_list` 返回实际打开窗口（检视/项目资源管理器/动画/瓦片/世界视口等）的正确 title、position、size 与能力标志；
  - 对浮动可调整窗口依次设置 position、size、两者同时设置，验证返回值与下一次 list 查询一致（可等待若干帧）；测试窗口内容仍可正常使用；
  - 错误路径：未知标题、非唯一/歧义标题、模态窗口、AutoSize/NO_RESIZE/NO_MOVE 窗口、docked 窗口、position/size 长度/类型/非正数/非有限数值、沉浸模式/调试运行隐藏窗口、请求后立即关闭窗口；
  - 确认所有测试临时修改/进程清理完毕。

### 实现记录（2026-12-20）

- `builtin/editor/GUI/Windows.wo`：
  - 新增 `WindowSizeKind`（`UNLIMITED` / `AUTO_SIZE` / `LIMITED`）与 `WindowGeometrySnapshot`；
  - `WindowsState` 新增运行时快照字段 `m_rendered` / `m_docked` / `m_position` / `m_size`，以及请求字段 `m_geometry_request_seq` / `m_geometry_applied_seq` / `m_pending_position` / `m_pending_size`；
  - `_engine_imgui_show_job` 在 `BeginAttrOpen` 前消费 pending 请求（`SetNextWindowPos` / `SetNextWindowSize`），`Begin` 后记录 `GetWindowPos()` / `GetWindowSize()` / `IsWindowDocked()` 并标记应用序号；模态窗口渲染与沉浸模式/模态挂起时同步更新 `rendered` 状态；
  - 新增辅助函数 `_displayTitle` / `_isFiniteReal` / `_windowCapabilities` / `_makeSnapshot`，以及公开接口 `listWindowSnapshots()` / `requestWindowGeometry(title, position?, size?)` / `isWindowGeometryRequestApplied(iw, seq)` / `getWindowGeometrySnapshot(iw)`；
  - 请求校验：空白/未知/歧义标题、模态窗口、未渲染（含沉浸模式与未完成首帧）、docked 窗口、`NO_MOVE` / `NO_RESIZE` / `AutoSize` 能力、位置/尺寸非有限值、尺寸 <= 0 均返回中文错误。
- `je/gui.wo` 与 `src/jeecs_gui_woolang_api.cpp`：新增 Woolang 绑定 `IsWindowDocked()`（`je_gui_is_window_docked` -> `ImGui::IsWindowDocked()`）。
- `builtin/editor/Editor/MCPTools/WindowTools.wo`（`main.wo` 导入注册）：`editor_window_list` 返回窗口快照数组与总数；`editor_window_set_geometry` 校验 `title`/`position`/`size`，排队请求并最多逐帧等待 120 帧，返回应用后的实际窗口几何（含结构化结果与文字摘要）。
- `builtin/editor/McpServer/Mcp.wo` INSTRUCTIONS、`doc/editor/mcp/tools.md`（工具表与“窗口几何”约定）、`doc/editor/mcp/limitations.md` 已同步更新。
- 边界现状：同一模板标题的多个非唯一窗口（如同时打开多个同名属性窗口）仍按歧义错误处理，稳定实例标识留到阶段 2；主窗口 `Main DockSpace` 与操作系统主窗口不在本工具范围。
- 验证状态（2026-12-20）：`baozi check builtin/editor/main.wo` 通过；已重新配置 `cmake_build`（prebuild 生成 `je_gui_is_window_docked` 绑定胶水）并成功构建 `jedriver`（RelWithDebInfo），随后在隔离 `out/run_root`（DX11 后端、独立 `APPDATA`、完整 `NewProject` 副本）完成实机验证：
  - `editor_window_list` 正确列出启动后的 7 个窗口（含标题/可见标题、`unique`/`modal`/`docked`/`rendered`、位置/尺寸、能力与 `size_constraints`）；
  - 浮动窗口位置、尺寸、两者同时设置均成功，返回值与后续 `editor_window_list` 一致（`检视` 位置 [120,130] / 尺寸 [450,250] / 越界尺寸 [99999,10] 被 ImGui 约束裁剪为 [600,200]；`世界视口：Main` 用 `display_title` 匹配成功）；
  - 非唯一窗口：`图片属性: Entity.png $ID` 单实例可用模板标题与 `display_title` 调整；打开第二个同模板窗口后两者返回歧义错误；
  - 错误路径：未知标题、空标题、缺少 position/size、数组长度错误、尺寸 <= 0 均返回工具错误；
  - 实机验证 docked 拒绝：在测试副本 `imgui.ini` 给 `检视` 注入 `DockId=0x28A50BDD`，列表显示 `docked=true`，设置返回“已停靠（docked）”错误；
  - 调试运行时（沉浸模式）：常规窗口 `rendered=false` 且设置位置被拒绝（未渲染错误）；`调试运行##debug_run_toolbar`（AutoSize）列表 `resizable=false`/`auto_size`，设置尺寸返回 AutoSize 错误，设置位置成功；
  - 测试副本探针窗口：模态窗口（列表 `modal=true, movable=false, resizable=false`，设置被拒绝）、`NO_MOVE`（拒绝位置、允许尺寸）、`NO_RESIZE`（拒绝尺寸、允许位置）、`AutoSize`（拒绝尺寸、允许位置）、`Unlimited`（位置+尺寸成功）全部符合预期。
  - 测试后已终止测试进程并清理 `out/run_root` 与临时脚本/日志。

### 阶段 2（可选扩展，按需求再评估）

- [ ] **非唯一窗口稳定寻址**：为每次 `Windows::show` 分配窗口实例标识（例如 `title` + 实例编号或内部 id），允许对多个同模板窗口（图片/音频属性）精确设置；`editor_window_list` 返回该标识。
- [ ] **Docked 窗口布局**：评估通过 ImGui docking API（`SetWindowDock`/`DockBuilder`）取消停靠或调整 dock 分栏；若内部 API 风险高则保持只支持浮动窗口。
- [ ] **主操作系统窗口**：新增平台层窗口位置/尺寸设置与查询（现有 `je::impl::set_window_size` 只有尺寸，无位置 API），必要时提供 `editor_main_window_set_geometry`，与 ImGui 窗口工具分开。
- [ ] **布局辅助**：`editor_window_focus`（聚焦/激活窗口）、恢复 `imgui.ini` 默认布局、按区域平铺等；按实际需求评估，不预先扩展。

### 约束与实现注意

- `GUI/Windows` 的窗口状态/几何只由编辑器主线程的窗口协程访问，MCP 工具函数同样运行在主线程协程中，统一通过现有 `Singleton::apply:<GlobalWindowsContextSingleton>` 协作，不引入跨线程共享。
- 不能从 REPL/工具外部直接 `SetNextWindowPos/Size`（只作用于“下一个 Begin 的窗口”，无法定向）；必须在目标窗口 `_show` 协程内消费请求。
- 不绕过 `IWindows` 的现有窗口属性与尺寸约束：`AutoSize`、`NO_MOVE`、`NO_RESIZE`、`NO_DOCKING`、模态窗口的既有行为保持不变。
