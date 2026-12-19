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
- [ ] **异步等待与忙碌守卫**（部分完成）：`Shared::busyReason()` 已提供冻结/恢复过渡与调试运行守卫；`Practice::doActionTracked` + `Practice::waitAction` 已就绪并验证通过 ticket 回传结果。模块构建 / ToWoo 重载 / 导出等待随对应 Phase 2+ 写工具补齐。
- [ ] **工具不使用模态窗口**：现有不少流程通过 `AskBox / MsgBox / InputBox` 交互（关闭未保存世界、覆盖确认、错误弹窗）。MCP 工具必须调用底层函数并返回 `result::err`（`isError`），不能弹窗卡住主线程。现有 P0 只读工具均不弹窗；后续写工具逐个无弹窗化。
- [ ] **撤销/保存语义**：实体/世界修改尽量走 `Practice::doAction` 的动作；对不走撤销的写操作（写 `.je4texture`、`.je4audio`、预设体文件、模块文件等）在描述里明确。
- [ ] **权限与安全**：按 `doc/editor/mcp.md` 的已知限制，开放写入类工具前应加访问令牌/鉴权；删除、覆盖、导出、停止调试运行等高风险操作要有明确描述与保护。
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
- [ ] **P1** `editor_diagnostics_get` — 结构化诊断信息：引擎版本 / commit / 构建信息、Woolang / WooRT 版本、平台、项目根目录、已打开世界及路径、已声明模块（对应 `Diagnostics::copyDiagnosticInfo`，不需要写剪贴板）。
- [ ] **P1** `editor_entity_presets_list` — 快速创建预设与常用组件组合表：预设标签、实体名、组件集合、默认着色器；组件组合名称与组件名（`EntityClipboard::ENTITY_PRESET_GROUPS`、`ComponentPresets::s_component_presets`）。
- [ ] **P1** 增强 `editor_log_query`：等级过滤、文本过滤、较大的缓冲 / 增量游标（当前 1000 条；LogBrowser 是 10000 条），长任务期间便于轮询。
- [ ] 已有 `editor_panic_query` 保留；REPL 工具的 `println` 输出回传是框架缺口，暂不列工具。

### 2.2 项目与资源（文件浏览器能力）

- [x] **P0** `editor_project_get` — 已实现：项目路径映射、`project.je4project` 及存在性、`resource/editor/{types,editor}.wo` 是否存在、声明的模块表、已装载模块、ToWoo 组件/系统清单（名称与路径）。`Project::isLoaded()` 提供未创建项目时的只读判断。
- [x] **P0** `editor_resource_list` — 已实现：`path`（缺省 `@/`，支持 `@/` / `!/` / 绝对/相对）、`include_hidden`；返回目录/文件、`asset_type`（world/animation/tilemap/tileset/entity/workflow/module/workflow_set/shader/image/audio/font/model/woolang/cpp/cache/texture_config/audio_config/project/file 等）、size、extension、hidden、`satellites`（实际存在的 .je4cache/.je4texture/.je4audio）。
- [ ] **P1** `editor_resource_mkdir` — 新建目录。
- [ ] **P1** `editor_resource_rename` — 重命名文件/目录，连同附属文件（`.je4cache/.je4texture/.je4audio`）一起移动；`.je4world` 已打开时同步 `dropAndRetargetPath`；警告动画/瓦片编辑器打开着的文档路径变化。
- [ ] **P1** `editor_resource_move` — 移动到目标目录，连同附属文件；对已打开的 `.je4world` 做路径重定向。
- [ ] **P1** `editor_resource_delete` — 删除文件/目录及附属文件；破坏性操作；按 UI 规则拒绝 `.je4module`（或需显式 force）。
- [ ] **P1** `editor_resource_create` — 按种类创建项目资产：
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

- [ ] **P1** `editor_shader_update` — 更新单个或全部 `.shader`：失效缓存、校验加载、替换所有世界实体 `Renderer::Shaders` 中同路径实例并保留 uniform、刷新所有已加载瓦片地图图层样式（`ShaderUpdater::update / updateAll`）；不弹错误框，失败返回原因。
- [ ] **P1** `editor_types_reload` — 更新 `resource/editor/types.wo` 与 `editor.wo`（冻结世界后装载，等待解冻；`Project::updateEditorTypes`）。
- [ ] **P1** `editor_towoo_list` — 已注册的 ToWoo 组件/系统清单与源文件路径（`Project::getAllToWoo*NameAndPath`）。
- [ ] **P1** `editor_towoo_recompile` — 强制重编译全部 ToWoo 组件与系统（冻结世界、`ToWooCollection::updateAll`，等待结束，返回失败信息/日志）。
- [ ] **P1** `editor_module_list` — 项目声明的模块表与已加载模块、目录/运行时动态库路径。
- [ ] **P1/P2** `editor_module_build` — 以 DEBUG（或指定 config）构建并重载指定模块：后台线程调用 `configureAndBuildCppModuleDir`，冻结世界后替换动态库、刷新类型与编辑器脚本；等待完成并返回构建日志/结果。
- [ ] **P2** `editor_module_create` — 新建 `xxx.je4module` 目录（模板、CMake 配置与首次 DEBUG 构建；等价 Browser「新建 C++ 模块」）。
- [ ] **P2** `editor_module_type_create` — 在模块中生成 C++ 组件/系统源文件（`ModuleTypeCreator` 的成员表、默认值、代码生成；可选是否立即构建）。
- [ ] **P3** `editor_towoo_vfs_generate` — 重新生成 `.temp/vfs`（内部机制，低层调试用）。

### 2.4 世界管理与编辑器状态

- [x] **P0** `editor_world_list` — 已实现：handle（@/ 路径或未保存世界会话句柄 session:<n>）、name、path、dirty、focused、runtime_editing、entity_count（不含 Editor::Invisible）、system_count、runtime_system_count、can_undo / can_redo、selected_euid。
- [x] **P0** `editor_world_get` — 已实现：世界基本信息与 undo 状态、systems / runtime_systems、selected_euid、editor.camera（position/rotation/rotation_euler_deg/is_2d/light_2d/orthographic_scale/perspective_fov）、editor.gizmo（mode/space/layer）、lock_mouse。
- [ ] **P1** `editor_world_create` — 新建世界（默认立即系统：UnlitGraphicPipelineSystem、TranslationUpdatingSystem、ParticleSystem；调试时系统：Animation::AnimatorSystem、Audio::AudioUpdatingSystem；重建调试相机）；等待视口可用并返回句柄。
- [ ] **P1** `editor_world_open` — 从 `.je4world` 打开世界（拒绝重复打开；解析 `running_systems`；等待恢复完成）。
- [ ] **P1** `editor_world_save` — 保存指定/当前世界到原路径（未保存世界可传目标路径）；拒绝冻结/调试运行/运行期临时视口；成功清除 dirty 并 `markSaved`。
- [ ] **P1** `editor_world_save_as` — 世界另存为：写盘、以新路径重建视口、保留编辑历史；返回新句柄。
- [ ] **P1** `editor_world_save_all` — 保存所有有路径的世界，返回未能保存的未命名世界列表。
- [ ] **P1** `editor_world_close` — 关闭世界视口；`discard` 显式丢弃未保存改动，否则 dirty 时返回失败而非弹 AskBox；等待视口移除/世界销毁；运行期临时视口按现有语义处理。
- [ ] **P2** `editor_world_rename` — 仅改世界显示名（重建视口并保留历史/状态，`dropAndRename`）；返回新句柄。
- [ ] **P1** `editor_world_undo` / `editor_world_redo` — 发布 Practice undo/redo 并等待动作落实；返回是否成功/新状态（若补了历史描述则返回描述）。
- [ ] **P2** `editor_world_history_get` — dirty/canUndo/canRedo/操作队列长度；可选扩展为历史动作描述列表。
- [ ] **P1** `editor_world_system_add` — 向世界添加系统；`group=world`（立即启用，`add_system`，快照恢复语义）或 `group=runtime`（仅调试/导出启用）；走 Action，等待落实。
- [ ] **P1** `editor_world_system_remove` — 从任一组移除系统，走 Action。
- [ ] **P2** `editor_world_system_move` — 在"立即启用"与"调试时"两组间转换（`SwitchSystemGroup`）。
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
- [ ] **P1** `editor_entity_create` — 新建实体：`name?`、`components: array<string>`、`position?`（世界坐标，或省略则生成在聚焦视口相机前方）；走 `CreateEntity`，等待落实并返回新 EUID。
- [ ] **P1** `editor_entity_create_preset` — 按实体快速创建预设创建（基本渲染实体、UI、粒子、2D 光源、摄像机、物理场景、音源/监听器/遮挡/混响房间/门洞）；可指定位置；自动写入默认着色器。
- [ ] **P1** `editor_entity_instantiate_prefab` — 从 `.je4entity` 生成预设体实例（展开变体、写 `prefab` 键、建立 `Editor::Prefab` 关联、可指定世界位置）。
- [ ] **P1** `editor_entity_destroy` — 销毁实体（`DestroyEntity` 可撤销动作；等待落实）。
- [ ] **P1** `editor_entity_rename` — 重命名实体（`RenameEntity` 动作；可直接对应 `impl::set_name` + 撤销记录）。
- [ ] **P1** `editor_entity_copy` — 复制实体完整快照到编辑器共享剪贴板（保留预设体差异数据，不含 EUID）。
- [ ] **P1** `editor_entity_paste` — 把剪贴板快照粘贴到指定世界（可指定位置；等价列表粘贴/视口粘贴到相机前；可撤销创建）。
- [ ] **P2** `editor_entity_duplicate` — 一步复制 + 在原位置/偏移处创建副本（可选便利工具）。
- [ ] **P1** `editor_entity_attach` — 建立父子挂接：child/parent EUID，保持世界位置；拒绝自己、直接子、成环；走 `AttachEntity` 并等待。
- [ ] **P1/P2** `editor_entity_detach` — 解除挂接回到根，保持世界位置；**需要新增 Action 与实现（编辑器目前没有入口）**。
- [ ] **P1** `editor_entity_set_transform` — 便捷设置局部/世界位置、旋转、缩放（内部拆成对应成员修改并验证父空间换算；也可用通用 member set 覆盖，纯便利）。
- [ ] **P2** 实体列表右键的"添加常用组件"由组件预设工具覆盖。

### 2.7 组件与成员

- [ ] **P1** `editor_component_add` — 给实体添加组件（类型名；可附带初始化成员值数组）；走 `AddComponent`；类型不存在/重复/内部 `Editor::*` 类型明确报错。
- [ ] **P1** `editor_component_add_preset` — 按名称添加常用组件组合（只补缺失组件，`AddComponentBatch` 可撤销）。
- [ ] **P1** `editor_component_remove` — 移除组件（`RemoveComponent`；对 `Renderer::Shape/Shaders/Textures2D` 走专用移除 Action）；明确与 UI 的"移除最后一个可见组件会销毁实体"语义（建议工具拒绝或文档化）。
- [ ] **P1** `editor_component_set_member` — 设置一个组件成员值：euid、组件类型名、成员名、新值；读取旧序列化值后走 `ModifyComponentMember` 可撤销动作并等待。需要上文的值类型桥接。
- [ ] **P2** `editor_component_set_members` — 批量设置多个成员（减少逐条多帧等待；内部多条 Action 或新增批量 Action）。
- [ ] **P1/P2** `editor_collider_autofit` — 按实体 `LocalScale × 模型包围盒` 自动适配 `Physics2D::Collider::{Box,Circle,Capsule}` / Mesh 的尺寸（从 `Inspector::autoFitCollider` 抽出；Circle 支持外接圆/最大边/最小边模式）。
- [ ] 说明：碰撞体/2D 光源/粒子/音频/UI 的 gizmo 手柄编辑，本质上都是设置对应组件成员（如 `Box.size`、`Range.shape`、`Emitter.direction/shape_*`、`ReverbZone.size/fade`、`Portal.normal`、`Source.max_distance`、UI Element 的 offset/size/angle 等）；通用成员工具 + 类型信息即可覆盖，专门的数值 setter 只在需要世界/局部坐标换算或批量操作时补充。

### 2.8 预设体（Prefab）

- [ ] **P1/P2** `editor_prefab_save` — 把实体保存为 `.je4entity` 文件：补后缀、可选覆盖、未挂预设体输出完整数据、已挂且目标不同输出相对旧预设体的变体、目标同源则更新本体；写盘后用 `ModifyPrefab` 把实体关联到该文件。
- [ ] **P2** `editor_prefab_update` — 把实体当前全部组件写回直属预设体文件（保持变体关系），并用 `PrefabSync` 同步所有世界的同源实例（实例同步作为可撤销动作）；文件写入不可撤销。
- [ ] **P2** `editor_prefab_update_data` — 仅把共有组件的成员值合并回直属预设体（不新增/移除组件、不改名称/贴图/着色器/模型），同步实例。
- [ ] **P2** `editor_prefab_unlink` — 解除实体与预设体的关联（`ModifyPrefab` 到 none）。
- [ ] **P2** `editor_prefab_get` — 读取 `.je4entity` 文件展开后的内容/变体信息（只读查看，便于模型理解预设体）。

### 2.9 材质（Renderer 专用资源）

`Renderer::Shape / Shaders / Textures2D` 大部分数据不是反射成员，需要专门工具：

- [ ] **P0/P1** `editor_material_get` — 材质摘要已由 `editor_entity_get` 的 `material` 字段部分承担（模型路径/内置顶点、shader 路径与 uniform 含 JE_ 标记与 texture sampler_pass、纹理通道 pass/路径）；Textures2D 的 tiling/offset 通过组件成员给出。是否需要独立工具或写入工具见 2.9 其余项。
- [ ] **P1** `editor_material_set_shape` — 设置/清除模型（校验模型扩展名、加载 `vertex`；走 `ModifyEntityShape`；必要时先挂 `Renderer::Shape`）。
- [ ] **P1** `editor_material_add_shader` — 添加 shader（路径、可选插入位置；走 `ModifyEntityShaders`）。
- [ ] **P1** `editor_material_remove_shader` — 按索引移除/清空 shader（`ModifyEntityShaders`）。
- [ ] **P2** `editor_material_move_shader` — 调整 shader 顺序。
- [ ] **P1** `editor_material_set_uniform` — 设置用户可写 uniform（int/int2/3/4、float/2/3/4、color；禁止 `JE_*` 与 texture 类型；`ModifyShaderUniform` 动作）。
- [ ] **P1** `editor_material_set_texture` — 绑定/解绑纹理通道（pass + 路径/空；`ModifyEntityTexture` 动作；校验图片扩展名）。
- [ ] 说明：`Renderer::Textures2D` 的 tiling/offset 等反射成员通过通用成员工具设置，无需单独工具。

### 2.10 调试运行与冻结

- [ ] **P2** `editor_debug_run_start` — 开始调试运行：快照所有世界、暂停、挂载调试时系统、关闭视口、进入沉浸模式、延迟恢复运行；等待进入运行态并返回结果；无世界/冻结中/已运行时拒绝。
- [ ] **P2** `editor_debug_run_stop` — 停止调试运行：关闭运行世界与临时视口、从运行前快照重建世界和视口、恢复编辑 UI；等待过渡完成；说明运行期改动全部丢弃；冻结已生效时拒绝。
- [ ] **P2** `editor_debug_run_status` — 运行中/停止过渡中/UI 是否可见；也可包含在 `editor_status_get`。
- [ ] **P3** `editor_debug_run_set_ui_visible` — 切换调试运行期间编辑器 UI 的显隐（`toggleDebugRunUI`）。
- [ ] 冻结窗口（`FreezeWorldsTodo`）不直接暴露；所有写入工具在 `isWorldsFrozen() / isWorldsFrozenEngaged() /` 调试运行期间返回明确错误。

### 2.11 纹理属性、音频属性与音频总线

- [ ] **P1** `editor_texture_properties_get` — 读取图片属性：`<path>.je4texture` 的 `color_space`（srgb/linear，缺省 srgb）；可附图片尺寸。
- [ ] **P1** `editor_texture_properties_set` — 设置颜色空间并写入 `.je4texture`；失效共享资源缓存、重载预览；返回失败原因（不弹 MsgBox）。
- [ ] **P1** `editor_audio_properties_get` — 读取 `<path>.je4audio`：`streaming`、缓存格式（i8/i16/f32/adpcm/vorbis、quality），可选返回已缓存音频的解码信息（声道/采样率等）；缓存未就绪时说明。
- [ ] **P1** `editor_audio_properties_set` — 设置 streaming/format/codec/quality 并写入 `.je4audio`；需后台生成缓存时可等待或返回进行中状态。
- [ ] **P1** `editor_audio_buses_get` — 9 条音频总线（BGM/BGS/ME/SE/VOICE/CUSTOM_0..3）的增益、名称、说明（NONE 不列出）。
- [ ] **P1** `editor_audio_buses_set` — 设置一条或多条总线增益（0..1），立即调用 `je::audio::bus::set_gain`；更新 `AudioBusSettings` 单例（退出时落盘 `.temp/audio_bus_settings.toml`，或工具可选立即保存）。
- [ ] **P1** `editor_audio_buses_reset` — 全部恢复 1.0 并立即应用。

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

> 进度（2026-12-19）：Phase 1 基础设施（`Type.wo` bool、`Shared.wo` 句柄/路径/动态值/忙碌守卫）与全部 P0 只读工具（status/types/project/resource_list/world_list/world_get/entity_list/entity_get）已实现；清单中已勾选项为已完成内容。已在隔离副本中实际启动编辑器并通过 MCP HTTP 调用验证上述工具，详见 `doc/editor/mcp.md`。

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
