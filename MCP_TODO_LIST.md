# 编辑器 MCP 工具清单

本文整理 JoyECS 编辑器当前已有的能力，以及逐步实现全部编辑器能力 MCP 调用支持所需的工具清单。设计约定见 `doc/editor/mcp.md`。

当前已有工具：

| 工具 | 作用 |
| --- | --- |
| `woolang_repl_open` / `woolang_repl_eval` / `woolang_repl_close` | Woolang REPL 会话 |
| `editor_log_query` | 查询最近的引擎日志 |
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
| `editor_diagnostics_get`、`editor_shader_update`、`editor_types_reload`、`editor_towoo_list`、`editor_towoo_recompile`、`editor_module_list` | 诊断/着色器/编辑器类型/ToWoo/模块清单 |
| `editor_texture_properties_get/set`、`editor_audio_properties_get/set`、`editor_audio_buses_get/set/reset` | 纹理/音频属性与音频总线 |

优先级：

- **P0**：只读查询与基础设施（先搞清楚世界/实体/组件/资源状态）
- **P1**：高频编辑闭环（实体、组件、世界保存、系统、材质、资源、属性）
- **P2**：专有资源编辑器与运行控制（动画、瓦片地图/图集、调试运行、相机/视口、导出）
- **P3**：低频 / 高风险 / 强交互能力（Workflow 图编辑、外部程序、项目切换、退出编辑器等）

---

## 一、先决条件与编辑器侧缺口（不直接是工具，但必须先处理）

### 1. MCP 框架补强

- [x] **`Type.wo` 支持 `bool`**：`is_mcp_type` / `parse` / `schema_of` 已支持 `bool`（JSON Schema `"type": "boolean"`）。
- [ ] **枚举与受控字符串约定**：如 `loop=none|loop|pingpong`、`interp=constant|linear|hermite`、`kind=plain|rpgmaker_xp|blob47|rpgmaker_vx`。可以暂用 string 字段 + 服务端校验，或扩展 JSON Schema enum。
- [x] **动态值的统一表示**：已约定 JSON 值（bool/int/real/string/array）与 `dynamic_parser` 序列化文本的互转，实现在 `Editor/MCPTools/Shared.wo`：`serialized_member_to_json`（按成员类型解码 string/uuid/file_resource 并还原枚举/向量/扁平结构）、`serialized_to_json`、`json_to_serialized`。
- [x] **公共句柄与解析约定**：
  - 世界：已保存路径（`@/...`）或未保存世界的会话句柄 `session:<n>`；工具统一通过句柄解析 `WorldEditorViewport`，不依赖窗口标题。已实现 `Shared::worldHandle` / `findWorldByHandle` / `resolveWorld`。
  - 实体：调试 EUID（整数）；**工具内绝不跨 `yield!` 持有 `entity` 句柄**，每次都用 EUID 重新查询。已实现 `Shared::findEntityByEuid`。
  - 资源：统一接受/返回 `@/`（项目内）与 `!/`（引擎内）运行时路径。已实现 `Shared::resolveResourcePath` / `runtimeResourcePath`。
- [x] **异步等待与忙碌守卫**（基础部分）：`Shared::busyReason()` 守卫冻结/恢复过渡与调试运行；`Shared::waitActionOnViewport` 封装 `doActionTracked` + 逐帧等待 ticket（视口关闭时返回错误），并配有视图注册/关闭、实体出现/消失、组件存在性等待 helper；`editor_types_reload` / `editor_towoo_recompile` 已实现冻结→作业→解冻等待。模块构建 / 导出等待随对应工具补齐。
- [ ] **工具不使用模态窗口**（大部分完成）：P0 只读工具与 P1 写工具均不弹窗；已抽出无 UI 入口：`WorldEditorViewport::tryCreateNewWorldToEdit` / `tryOpenWorldEditorViewportFromFile` / `saveWorldToResult` / `saveWorldAsToResult` / `renameWorldToResult`、`ShaderUpdater::tryUpdate`、`JEEditor::Saving::Entity::update_prefab_data_result`、`ToWooCollection::tryAppendComponent/tryAppendSystem`、`AudioBuses` 公共读写接口。仍余 `ModulePrepare::buildCppModuleDir`（内部使用 FreezeWorldsTodo 窗口）等后续缺口。
- [x] **撤销/保存语义**：实体/组件/材质/预设体关联/世界系统与撤销重做走 Practice 动作并等待 ticket；资源文件写入、`editor_texture_properties_set`、`editor_audio_properties_set`、预设体文件本体写入、ToWoo 编译、音频总线设置等不可撤销写操作均在工具描述中注明。
- [ ] **权限与安全**（部分）：资源写工具限制只能操作项目目录（workpath）内路径、默认拒绝覆盖/删除 `.je4module`（需显式 force/overwrite）、关闭未保存世界须 discard=true；鉴权令牌/高风险确认机制仍未实现。
- [x] **工具文件组织**：共用逻辑在 `Editor/MCPTools/Shared.wo`；已按领域建立 `Status.wo`、`Types.wo`、`ProjectInfo.wo`、`Resource.wo`、`World.wo`、`Entity.wo`，由 `main.wo` 导入即注册。后续领域按同样方式追加。

### 2. 编辑器自身需补齐或抽出的能力

- [ ] **实体解除挂接（detach / 回到根）**：目前只有 `Action::AttachEntity`（挂接保持世界位置），没有 detach Action 与 UI 入口；需要新增。
- [ ] **Practice 历史可查询**：目前只有 `isDirty / canUndo / canRedo`，没有动作描述列表；若要让 AI 查看/解释撤销历史，需要扩展 `Practice`。
- [ ] **材质面板逻辑抽公共 API**：`trySetShape / applyShadersChange / applyTextureChange / tryBindTexture` 等都在 `Material.wo` 私有函数里，MCP 工具需要可复用的数据入口。
- [ ] **动画/瓦片编辑器的非 GUI API**：大量操作（加关键帧、删关键帧、瓦片笔划、属性批量设置等）目前是 `UI.wo` / `PropertyPanel.wo` 私有函数，且编辑状态属于窗口实例；工具需要抽出文档级 API，并处理"同文件在编辑器窗口里已打开且有未保存改动"的冲突。
- [ ] **动画/瓦片撤销范围补齐**：动画的 action 新建/删除/改名/导入不入撤销栈；瓦片地图仅绘制笔划可撤销，图层/尺寸/属性/图集编辑均不可撤销。若 MCP 要提供一致的 undo，需先补。
- [ ] **导出流程无 UI 化**：`ExportProject` 的设置、步骤参数与 `runExportJob` 都在窗口实现里；需要抽出可编程的导出任务结构（并考虑进度/取消/状态查询）。
- [ ] **C++ 类型/模块代码生成抽公共 API**：`ModuleTypeCreator` 的 `generateComponentCode / generateSystemCode / buildTargets` 目前私有。
- [ ] **旧式流程无弹窗化**：世界新建/打开失败、保存失败、关闭未保存询问等当前走 `MsgBox / AskBox`，需要返回错误的 headless 版本。
- [ ] **`Project` 单例与项目切换**：Project 在 `ProjectOpen` 关闭时才初始化，工作目录切换绑死启动流程；进程内切换项目需要专门评估，短期不宜直接工具化。
- [ ] **碰撞体自动适配抽公共 API**：`Inspector::autoFitCollider` 目前私有。

---

## 二、MCP 工具清单

> 命名建议统一 `editor_<domain>_<action>`，与现有 `editor_log_query` / `editor_panic_query` 一致。

### 2.1 编辑器状态、类型与诊断

- [x] **P0** `editor_status_get` — 已实现：项目是否就绪、冻结/恢复过渡、调试运行/停止过渡、编辑器 UI 是否可见/沉浸模式、窗口数、世界数、运行期临时视口数、聚焦世界句柄、`busy` / `editable`。
- [x] **P0** `editor_type_list` — 已实现：`kind`（component/system/all）与 `name_filter`（不区分大小写子串）过滤，返回 name/id/kind/script_name/editor_internal。
- [x] **P0** `editor_type_get` — 已实现：返回 kind/id/script_name/editor_internal、成员名、成员类型（name、script_name、type_id）。
- [x] **P1** `editor_diagnostics_get` — 已实现（结构化 JSON + 文本，不含剪贴板操作）。
- [x] **P1** `editor_entity_presets_list` — 已实现：分组返回实体预设（menu_label、entity_name、components、default_shader）与常用组件组合（name、components）。
- [x] **P1** 增强 `editor_log_query` — 已实现 `level` 等级过滤、`contains` 文本过滤，缓冲扩到 10000 条（增量游标未实现）。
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
  - `towoo_component`（`.je4component.wo`，落盘后自动注册编译）
  - `towoo_system`（`.je4system.wo`，同上）
  - 统一处理后缀补全、覆盖确认（`overwrite` 参数）与已存在错误。
- [ ] **P2** `editor_resource_open` — 用编辑器对应方式打开资源：world / animation / tilemap / tileset / 纹理属性 / 音频属性 / workflow set；不打开外部程序。
- [ ] **P3** `editor_resource_create_workflow` — 创建 workflow set 目录、Eval/Flow node 声明、类型声明（`Template::Type` 模板与命名替换）。
- [ ] **P3** `editor_resource_reveal` / `editor_resource_open_external` — 系统资源管理器展示路径、VS Code 打开、系统默认程序打开（副作用在编辑器进程外，工具化价值低）。

### 2.3 项目编译/热更（ToWoo、模块、着色器、编辑器类型）

- [x] **P1** `editor_shader_update` — 已实现：`path` 更新单个或省略更新全部（递归项目目录），基于 `ShaderUpdater::tryUpdate`，不弹窗，`failed` 返回逐项原因。
- [x] **P1** `editor_types_reload` — 已实现：直接 freeze → `Project::updateEditorTypesDuringFreeze` → restore（无模态窗口），等待恢复完成。
- [x] **P1** `editor_towoo_list` — 已实现。
- [x] **P1** `editor_towoo_recompile` — 已实现：冻结世界 → 后台线程 `Project::recompileToWooDuringFreeze`（ToWooCollection::updateAll）→ 解冻恢复；失败返回错误并提示查看日志。
- [x] **P1** `editor_module_list` — 已实现：声明/装载模块合并列表、目录存在性、`.runtime` 下动态库路径。
- [ ] **P1/P2** `editor_module_build` — 未实现（`ModulePrepare::buildCppModuleDir` 内部依赖 FreezeWorldsTodo 窗口与构建日志窗口，需要先抽出无 UI 构建/日志入口）。
- [ ] **P2** `editor_module_create` — 新建 `xxx.je4module` 目录（模板、CMake 配置与首次 DEBUG 构建；等价 Browser「新建 C++ 模块」）。
- [ ] **P2** `editor_module_type_create` — 在模块中生成 C++ 组件/系统源文件（`ModuleTypeCreator` 的成员表、默认值、代码生成；可选是否立即构建）。
- [ ] **P3** `editor_towoo_vfs_generate` — 重新生成 `.temp/vfs`（内部机制，低层调试用）。

### 2.4 世界管理与编辑器状态

- [x] **P0** `editor_world_list` — 已实现：handle（@/ 路径或未保存世界会话句柄 session:<n>）、name、path、dirty、focused、runtime_editing、entity_count（不含 Editor::Invisible）、system_count、runtime_system_count、can_undo / can_redo、selected_euid。
- [x] **P0** `editor_world_get` — 已实现：世界基本信息与 undo 状态、systems / runtime_systems、selected_euid、editor.camera（position/rotation/rotation_euler_deg/is_2d/light_2d/orthographic_scale/perspective_fov）、editor.gizmo（mode/space/layer）、lock_mouse。
- [x] **P1** `editor_world_create` — 已实现（`tryCreateNewWorldToEdit` + 等待视口注册）。
- [x] **P1** `editor_world_open` — 已实现（`tryOpenWorldEditorViewportFromFile`）。
- [x] **P1** `editor_world_save` — 已实现（`saveWorldToResult` / 未保存世界走 `saveWorldAsToResult` 并返回新句柄）。
- [x] **P1** `editor_world_save_as` — 已实现（含可选 overwrite 保护）。
- [x] **P1** `editor_world_save_all` — 已实现，返回 saved/failed/unsaved。
- [x] **P1** `editor_world_close` — 已实现（dirty 需 discard=true；程序化关闭绕过 AskBox；等待视口移除）。
- [x] **P2** `editor_world_rename` — 已实现（`renameWorldToResult`，句柄保持不变）。
- [x] **P1** `editor_world_undo` / `editor_world_redo` — 已实现（undoTracked/redoTracked + waitActionOnViewport）。
- [ ] **P2** `editor_world_history_get` — 未单独实现（dirty/canUndo/canRedo 已随 world_get 返回；Practice 已补 `hasPendingOperations`，历史描述列表未做）。
- [x] **P1** `editor_world_system_add` — 已实现。
- [x] **P1** `editor_world_system_remove` — 已实现（group 缺省自动判断）。
- [x] **P2** `editor_world_system_move` — 已实现（SwitchSystemGroup）。
- [ ] （世界系统列表与类型由 `editor_world_get` + `editor_type_list` 提供，不单列工具）

### 2.5 视口、相机、选择与编辑模式

- [ ] **P2** `editor_viewport_camera_set` — 设置调试相机/视口状态：position、rotation（quat 或欧拉角）、`is_2d`、`light_2d`、`orthographic_scale`、`perspective_fov`、`lock_mouse`；按 2D 切换规则增删 `Camera::OrthoProjection / PerspectiveProjection`、归零旋转并同步编辑器状态。
- [ ] **P2** `editor_viewport_gizmo_set` — 设置 gizmo mode（translate/rotate/scale）、space（local/global）、layer（all/transform/collider/light2d/particle/audio）、lock mouse。
- [ ] **P2** `editor_viewport_select` — 按 EUID 选中/清空世界视口选中实体（`setSelectedEntityId`）；选中态通过 `editor_world_get` 读取。
- [ ] **P3** `editor_viewport_ui_view_set` — UI 编辑模式的视图缩放/平移/编辑锁定（`m_ui_view_zoom / offset`、`m_ui_edit_locked`）；纯交互状态。
- [ ] 说明：视口拾取、gizmo 手柄拖拽、2D 网格、hover 提示等属于鼠标交互，不直接工具化；其编辑结果由组件/属性工具覆盖。

### 2.6 实体与层级

- [x] **P0** `editor_entity_list` — 已实现：euid、name、parent_euid、is_root、child_euids、components（默认排除 Editor::*）、prefab、hidden；默认过滤 Editor::Invisible，支持 include_internal / name_filter / component_filter / offset / limit 分页。无 EUID 的内部实体不列出。
- [x] **P0** `editor_entity_get` — 已实现：EUID/名称/隐藏/父名称与 EUID/子 EUID/预设体路径、组件列表（每成员 name/type/serialized/value，按类型解码）、局部/世界变换（位置/四元数/欧拉角/缩放）、材质摘要（shape 路径或内置顶点、shaders 路径与 uniform（含 JE_ 内部标记、texture 的 sampler_pass）、textures pass 与路径）；无法序列化的成员返回 null。
- [x] **P1** `editor_entity_create` — 已实现（省略 position 时生成在该世界调试摄像机前方）。
- [x] **P1** `editor_entity_create_preset` — 已实现（按 menu_label 或唯一 entity_name；预设查询在 `MCPTools::Presets`）。
- [x] **P1** `editor_entity_instantiate_prefab` — 已实现。
- [x] **P1** `editor_entity_destroy` — 已实现（等待实体消失）。
- [x] **P1** `editor_entity_rename` — 已实现。
- [x] **P1** `editor_entity_copy` — 已实现（`EntityClipboard::copy`）。
- [x] **P1** `editor_entity_paste` — 已实现（缺省生成在调试摄像机前方）。
- [ ] **P2** `editor_entity_duplicate` — 未实现（可用 copy + paste 组合）。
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
- [ ] **P1/P2** `editor_collider_autofit` — 未实现（`Inspector::autoFitCollider` 仍为私有）。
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

- [ ] **P2** `editor_debug_run_start` — 开始调试运行：快照所有世界、暂停、挂载调试时系统、关闭视口、进入沉浸模式、延迟恢复运行；等待进入运行态并返回结果；无世界/冻结中/已运行时拒绝。
- [ ] **P2** `editor_debug_run_stop` — 停止调试运行：关闭运行世界与临时视口、从运行前快照重建世界和视口、恢复编辑 UI；等待过渡完成；说明运行期改动全部丢弃；冻结已生效时拒绝。
- [ ] **P2** `editor_debug_run_status` — 运行中/停止过渡中/UI 是否可见；也可包含在 `editor_status_get`。
- [ ] **P3** `editor_debug_run_set_ui_visible` — 切换调试运行期间编辑器 UI 的显隐（`toggleDebugRunUI`）。
- [ ] 冻结窗口（`FreezeWorldsTodo`）不直接暴露；所有写入工具在 `isWorldsFrozen() / isWorldsFrozenEngaged() /` 调试运行期间返回明确错误。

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

- [ ] **P2** `editor_animation_get` — 读取文件/窗口中的动画文档：actions 列表（名称、loop、duration）、tracks、keys、events；支持按 action 名过滤与截断。
- [ ] **P2** `editor_animation_status_get` — 编辑器动画窗口是否打开、当前文件、当前 action、dirty、是否可 undo/redo（或由窗口会话提供）。
- [ ] **P2** `editor_animation_action_create` — 新建 action（名称、可选 loop/duration）。
- [ ] **P2** `editor_animation_action_delete` — 删除 action（含确认/保护参数）。
- [ ] **P2** `editor_animation_action_rename` — 重命名 action。
- [ ] **P2** `editor_animation_action_update` — 修改 loop 模式与 duration（空表示自动）。
- [ ] **P2** `editor_animation_action_duplicate` — 复制 action（`名称_副本`）。
- [ ] **P2** `editor_animation_action_import` / `editor_animation_action_export` — 合并导入其他动画文件的 actions（冲突加 `_导入`）/导出单个 action 到新文件。
- [ ] **P2** `editor_animation_track_add_component` — 添加组件成员轨道（组件类型、成员名、t=0 初始值；按成员类型决定 track type、验证可动画类型）。
- [ ] **P2** `editor_animation_track_add_uniform` — 添加 uniform 轨道（uniform 名、类型 int/float/vec2/vec3/vec4、初始值）。
- [ ] **P2** `editor_animation_track_remove` — 删除轨道。
- [ ] **P2** `editor_animation_track_set_additive` — 设置/取消 additive 模式。
- [ ] **P2** `editor_animation_key_add` — 给某个轨道添加关键帧（时间、值；省略值则按当前轨道采样）；内部按时间排序插入，默认 `LINEAR`/`AUTO`。
- [ ] **P2** `editor_animation_key_add_all` — 在指定时间给所有轨道补关键帧（相当于工具栏"+关键帧"）。
- [ ] **P2** `editor_animation_key_set` — 修改关键帧：时间、值（按轨道类型）、插值模式、切线模式、free 模式的 in/out 切线数组；修改后重排；校验 HERMITE 等约束。
- [ ] **P2** `editor_animation_key_delete` — 删除一个或多个关键帧（时间/索引定位；清理多选状态）。
- [ ] **P2/P3** `editor_animation_keys_copy` / `editor_animation_keys_paste` — 关键帧剪贴板能力（对应 UI 内部复制粘贴），如需完整覆盖。
- [ ] **P2** `editor_animation_event_add` / `editor_animation_event_set` / `editor_animation_event_delete` — 动画事件增改删（时间、名称；校验非空名称）。
- [ ] **P2** `editor_animation_spritesheet_generate` — 按行列生成精灵表轨道：清空当前 action 的所有轨道，创建 `Renderer::Textures2D.offset/tiling` 常量关键帧轨道。
- [ ] **P2** `editor_animation_save` — 保存动画文档（先 flush 正在进行的连续值编辑；写 TOML；清 dirty）。
- [ ] **P3** `editor_animation_undo` / `editor_animation_redo` — 仅当复用已打开窗口的 `EditorState` 时有意义；注意 action 级操作不在撤销栈中。
- [ ] 说明：预览播放控制（play/pause/time/speed）、timeline 缩放/吸附、dope/curve 视图切换、精灵图预览等属于纯 UI 状态，不建议工具化。

### 2.13 瓦片地图与图集编辑器（`.je4tilemap` / `.je4tileset`）

数据模型：地图 `width/height/tile_px`、tileset 引用路径数组、layers（name/visible/locked/z/rend_queue/selfshadow/blockshadow/factors/shader/style_textures/style_uniforms/grid）、稀疏 `cell_properties`；图集（name/next_tile_id/sources/extras/schema properties/tiles 元数据）。图集和地图为 TOML 源文件，保存后引擎按 CRC 重建 `.je4cache`；撤销仅覆盖绘制笔划，结构/属性编辑不可撤销。

- [ ] **P2** `editor_tilemap_get` — 读取地图文档：尺寸、tile_px、tileset 引用、图层列表、可选读取图层网格矩形区域、cell 属性摘要；避免一次返回超大网格。
- [ ] **P2** `editor_tilemap_create` — 新建 `.je4tilemap`（宽/高/tile_px、可选初始图层与图层着色器、默认 `TilemapUnlitBlend.shader`）。
- [ ] **P2** `editor_tilemap_save` — 保存地图及所有在该地图会话中被修改的图集（要求图集有路径）；写 TOML、`bind_path`；不生成缓存。
- [ ] **P2** `editor_tilemap_save_as` — 另存为路径并重绑。
- [ ] **P2** `editor_tilemap_resize` — 调整地图尺寸（1..65536；按现有规则裁剪/补零、丢弃越界 cell 属性、清空撤销栈）。
- [ ] **P2** `editor_tilemap_layer_add` — 添加空图层（指定名称，按 API 默认 z/rend_queue，可指定默认着色器）。
- [ ] **P2** `editor_tilemap_layer_remove` — 删除图层（保持至少一层；关联 cell 属性与网格移除）。
- [ ] **P2** `editor_tilemap_layer_move` — 上下移动图层顺序。
- [ ] **P2** `editor_tilemap_layer_set` — 设置图层属性：name、visible、locked、z、rend_queue、selfshadow/blockshadow 模式与 factor。
- [ ] **P2** `editor_tilemap_layer_set_shader` — 设置图层样式着色器路径及用户 uniform（保留/设置 uniform 值）。
- [ ] **P2** `editor_tilemap_layer_set_texture` — 设置/清除图层样式纹理槽（slot ≥ 1）。
- [ ] **P2** `editor_tilemap_tileset_ref_add` / `remove` — 添加/移除图集引用；移除时按引擎规则清掉引用该图集的格子并重映射索引。
- [ ] **P2** `editor_tilemap_get_cell` — 读取格子：编码值、解码后的 (tileset_index, tile_id, is_auto)、可走性、属性解析链结果。
- [ ] **P2** `editor_tilemap_set_cell` — 设置单格（图层、x、y、编码值或 `tileset+id+auto` / 清空）；走可撤销笔划。
- [ ] **P2** `editor_tilemap_draw_rect` — 矩形区域批量填充/绘制（可撤销笔划）。
- [ ] **P2** `editor_tilemap_flood_fill` — 连通域填充（可撤销笔划）。
- [ ] **P2** `editor_tilemap_stamp` — 从图集源网格框选 N×M 块绘制到地图（支持 auto 模式；可撤销笔划；对应调色板块绘制）。
- [ ] **P2** `editor_tilemap_get_cell_properties` — 查询指定格子的解析属性（override → 瓦片默认 → schema 默认）。
- [ ] **P2** `editor_tilemap_set_cell_property` — 批量设置多个格子的属性 override（属性名、类型、值）；无撤销（提示）。
- [ ] **P2** `editor_tilemap_clear_cell_property` — 批量清除格子的属性 override。
- [ ] **P2** `editor_tilemap_undo` / `editor_tilemap_redo` — 仅绘制笔划可撤销；结构/属性修改不支持撤销。
- [ ] **P2** `editor_tileset_get` — 读取图集文档：名称、next_tile_id、sources（路径/tile_px/网格/tex 尺寸/逐格 id/extras）、schema properties、tiles 元数据（可按 tile_id 过滤或分页）。
- [ ] **P2** `editor_tileset_create` / `editor_tileset_save` / `editor_tileset_save_as` — 新建、保存、另存图集；设置名称。
- [ ] **P2** `editor_tileset_source_add` / `remove` — 添加/删除源纹理（加载纹理、计算网格、分配新 tile id；删除源留下悬空瓦片 id 需说明）。
- [ ] **P2** `editor_tileset_source_extra_add` / `remove` / `set_pass` — 源纹理附加层（法线/遮罩等，pass ≥ 1）。
- [ ] **P2** `editor_tileset_property_add` / `remove` / `set_default` — 图集属性 schema（bool/string/int/float/vec2/vec3/vec4 与默认值）。
- [ ] **P2** `editor_tileset_tiles_set` — 批量设置瓦片元数据（tile_ids + name/walkable/kind/normal/audio_occlusion/audio_muffle；按组件批量语义）。
- [ ] **P2** `editor_tileset_tile_variants_clear` / `add` — 清除/添加自动图块变体（API 已支持 `tile_add_variant`；UI 当前仅显示/清空）。
- [ ] **P2** `editor_tileset_tile_set_property` / `clear_property` — 批量设置/清除瓦片默认属性值。
- [ ] **P3** `editor_tilemap_editor_state_get/set` — 活动图层、工具、画笔、缩放/平移等纯编辑器 UI 状态（只在需要与用户界面联动时实现）。

### 2.14 导出项目

导出是无控制台向导 + 后台 `ModulePrepare` 线程，默认输出到 `<项目>/.export/`（fimg 索引/镜像、RELEASE 模块、可执行文件与运行库、licenses），并**先删除重建 `.export`**。导出内容涵盖全部非隐藏项目文件；所选启动世界决定生成启动脚本中的世界加载列表。需要先抽出可编程导出任务。

- [ ] **P2** `editor_export_worlds_list` — 扫描项目内可选启动世界（`.je4world`，排除隐藏路径），附带是否打开/是否有未保存改动提示。
- [ ] **P2** `editor_export_settings_get` — 读取 `ExportSettings`：压缩开关/等级/最小压缩大小/跳过扩展名/脚本调试等级（none/functions/locations/full）。
- [ ] **P2** `editor_export_settings_set` — 修改并保存 `.temp/export_settings.toml`（校验范围 1..9 等）。
- [ ] **P2/P3** `editor_export_run` — 执行导出：启动世界列表、分辨率、镜像分片大小 MB、脚本调试等级（可覆盖 settings）；后台执行并等待完成/返回任务状态；失败时返回错误（不弹窗）；破坏性：删除 `.export`。
- [ ] **P3** `editor_export_status` / `editor_export_cancel` — 若要支持长导出任务，需要新增可查询的后台任务状态与取消能力（目前 UI 导出关闭列为空/无取消）。

### 2.15 Workflow 编辑器

- [ ] **P3** `editor_workflow_set_open` — 按 `.je4workflows` 目录打开 Workflow 编辑器（需 dumpling 加载集内 `editor.wo` 注册节点类型）。
- [ ] **P3** `editor_workflow_list` / `editor_workflow_get` — 列出集内 `.je4workflow`，读取节点/连线/额外数据（`jeapi::statements::load_graph_and_extra_data`）。
- [ ] **P3** `editor_workflow_save` / `create` — 保存图数据、创建新 workflow 文件。
- [ ] **P3** `editor_workflow_graph_edit` — 节点添加/删除、连线/断线、参数编辑（基于 `GraphEditor`）；Workflow 编辑器与节点图交互性强，建议放到最后并单独评估。

### 2.16 现有工具与不建议工具化的部分

现有：

- `woolang_repl_open` / `woolang_repl_eval` / `woolang_repl_close` — 万能逃生口
- `editor_log_query`
- `editor_panic_query`

不建议 MCP 化（保持 REPL/GUI 即可）：

- 窗口显示/隐藏/停靠/布局/主题/字体、About/许可证、状态栏提示、主菜单本身、快捷键分发
- 拖放交互、鼠标拾取、gizmo 手柄逐像素拖拽、hover 提示、tooltip
- 动画播放预览、时间线缩放/吸附/曲线视图、瓦片画布缩放/平移/调色板 UI、纹理/音频预览图
- Panic 窗口手动关闭、日志浏览器面板（数据由 `editor_log_query` 覆盖）
- 退出编辑器（`requestExit` / Shutdown 流程）、进程内切换项目（受启动期单例约束）：若必须提供，作为 P3 单独设计并在鉴权后开放

---

## 三、建议实施顺序

> 进度（2026-12-19）：Phase 1（P0 只读工具）与 Phase 2（P1 核心编辑闭环）已实现：世界管理/撤销重做/系统、实体与组件、变换/挂接（新增 DetachEntity Action）、材质、预设体、资源写操作、着色器/编辑器类型/ToWoo、纹理音频属性与音频总线、诊断与日志过滤；清单中已勾选项为已完成内容。已在隔离副本中实际启动编辑器并通过 MCP HTTP 调用验证（含 `editor_types_reload` 冻结/恢复与 `editor_towoo_recompile` 流程），详见 `doc/editor/mcp.md` 与本文件第四节。

1. **Phase 1（基础设施 + P0）**：修 `bool` / 动态值 schema；实现句柄解析、异步等待、忙碌守卫、无弹窗错误返回；落地 `editor_status_get`、`editor_type_list/get`、`editor_project_get`、`editor_resource_list`、`editor_world_list/get`、`editor_entity_list/get`。
2. **Phase 2（P1 核心闭环）**：世界 create/open/save/close、undo/redo、系统增删；实体 CRUD/copy/paste/attach；组件 add/remove/set_member、transform；材质 set_shape/add/remove shader/set_uniform/set_texture；预设体保存/实例化/解除；资源 mkdir/rename/move/delete/create；shader update、types reload、ToWoo list/recompile、module list/build；纹理/音频属性与音频总线。
3. **Phase 3（P2 专有编辑器与运行）**：动画全套、瓦片地图/图集全套、调试运行 start/stop、视口相机/gizmo/选择、预设体更新/同步、collider 自动适配、导出。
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
