# 工具清单与约定

> 返回：[编辑器的 MCP 服务总览](../mcp.md)；调用结果格式见 [传输层与 MCP 协议](transport.md#工具调用结果)，编写工具的方法见 [开发指南](development.md)，REPL 工具语义见 [REPL 会话与语义](repl.md)。

## 工具清单

| 工具 | 参数 | 作用 |
| --- | --- | --- |
| `woolang_repl_open` | — | 打开新会话，返回句柄 |
| `woolang_repl_eval` | `session`、`code` | 在会话中求值 |
| `woolang_repl_close` | `session` | 释放会话 |
| `editor_log_query` | `count?`、`level?`、`contains?`、`after_seq?`、`since_time?`、`tail?`、`latest_first?`、`max_message_length?` | 查询最近普通引擎日志（默认最新在前，不含编译失败） |
| `editor_compile_error_query` | `count?`、`after_seq?`、`since_time?`、`detail?`、`max_chars?`、`latest_first?` | 查询脚本/着色器编译失败事件（摘要 + 按需展开） |
| `editor_panic_query` | — | 查询正在展示的 Panic 窗口 |
| `editor_status_get` | — | 编辑器整体状态：项目是否就绪、世界冻结/恢复过渡、调试运行/过渡、窗口/世界计数、`busy`/`editable` |
| `editor_window_list` | — | 列出编辑器 ImGui 窗口：标题、可见标题、停靠/模态/渲染状态、位置/尺寸、可移动/可缩放与尺寸约束 |
| `editor_window_set_geometry` | `title`、`position?`、`size?` | 调整浮动 ImGui 窗口的位置和/或尺寸，等待应用后返回实际几何 |
| `editor_type_list` | `kind?`、`name_filter?` | 列出已注册的组件/系统类型 |
| `editor_type_get` | `name` | 某类型的成员列表与成员类型 |
| `editor_project_get` | — | 项目路径映射、editor 脚本是否存在、声明/已装载模块、ToWoo 清单 |
| `editor_resource_list` | `path?`、`include_hidden?` | 列出目录条目：资产种类、大小、隐藏标记、伴生文件 |
| `editor_world_list` | — | 所有已打开世界的句柄、路径、dirty/undo、实体数、常驻/启动系统计数（`always_system_count` / `play_system_count`）、聚焦 |
| `editor_world_get` | `world`、`include_key_entities?`、`include_ui?` | 单世界状态：常驻系统 `always_systems`、启动系统 `play_systems`、选中 EUID、相机、gizmo、锁定鼠标；`include_key_entities=true` 时附关键渲染/UI 实体概要 `key_entities`，`include_ui=true` 时附 `ui` 诊断（UI 管线/Translation/摄像机 Rendqueue 警告）。两个开关缺省 `false`：关闭时不遍历实体，结构化结果也不含对应字段 |
| `editor_entity_list` | `world`、`include_internal?`、`name_filter?`、`component_filter?`、`offset?`、`limit?` | 列出实体：EUID、名称、父子关系、组件名、预设体、隐藏标记 |
| `editor_entity_get` | `world`、`euid`、`include_internal?`、`include_members?`、`display_size?` | 实体详情：组件成员序列化值/JSON 值（UI 枚举附 `value_name`、color 附 sRGB 预览）、`ui_layout`（可读枚举名、解析矩形/单位像素/文本字号/警告）、局部/世界变换、材质摘要 |
| `editor_world_create` | — | 新建空白世界（默认系统/摄像机），返回句柄 |
| `editor_world_open` | `path` | 从 `.je4world` 打开世界 |
| `editor_world_save` / `editor_world_save_as` / `editor_world_save_all` | `world`、`path?`、`overwrite?` | 保存、另存为、保存全部（无弹窗） |
| `editor_world_close` | `world`、`discard?` | 关闭世界视口并销毁世界（dirty 须显式 discard） |
| `editor_world_rename` | `world`、`name` | 仅改世界显示名（重建视口，句柄不变）；重命名立即标记 dirty，下一次保存把新名字写入 `.je4world` 的 `name` 字段；名称未变化时幂等成功 |
| `editor_world_undo` / `editor_world_redo` | `world` | 撤销/重做并等待落实 |
| `editor_world_system_add` / `remove` / `move` | `world`、`system`、`group?`、`idempotent?` | 增删/移动世界系统；`group` 取 `always`（常驻系统：编辑器内即启用，调试/导出继续）或 `play`（启动系统：仅开始调试运行/导出游戏启动时装载）；两组互斥：`add` 对已在另一组的系统返回错误（改用 `move`），`remove` 省略 `group` 时按所属分组自动判断；返回 `changed` 与 `already_present`/`already_absent`/`already_in_group`，`idempotent=true` 时重复操作幂等成功 |
| `editor_entity_presets_list` | — | 实体快速创建预设与常用组件组合清单 |
| `editor_entity_create` | `world`、`name?`、`components?`、`component_values?`、`shaders?`、`textures?`、`texture_arrays?`、`shape?`、`position?` | 新建实体（CreateEntity 可撤销）：支持组件成员初值、着色器、纹理通道、纹理数组通道与模型，相关组件自动补齐 |
| `editor_entities_create_batch` | `world`、`entities`（每项同 `editor_entity_create`） | 批量声明式创建实体（单个可撤销 CreateEntitiesBatch，整批撤销/重做；先整体校验）；返回 `euids` 列表与逐项信息，文本按输入顺序逐个列出 EUID（超过 100 个时截断并注明总数） |
| `editor_entity_create_preset` | `world`、`preset`、`position?` | 按预设创建实体 |
| `editor_entity_instantiate_prefab` | `world`、`path`、`position?` | 从 `.je4entity` 实例化预设体 |
| `editor_entity_destroy` / `rename` | `world`、`euid`、`name?` | 销毁 / 重命名实体 |
| `editor_entity_clear` | `world` | 清空世界全部非编辑器内部实体（保留 `Editor::Invisible` 隐藏实体与系统配置；可撤销 ClearWorldEntities）；返回 `cleared` |
| `editor_entity_copy` / `paste` | `world`、`euid` / `position?` | 共享实体剪贴板复制 / 粘贴 |
| `editor_entity_attach` / `detach` | `world`、`child_euid`/`parent_euid` 或 `euid` | 建立/解除父子挂接（保持世界位置） |
| `editor_entity_set_transform` | `world`、`euid`、`position?`、`rotation?`、`scale?`、`space?` | 便捷设置局部/世界变换（逐成员独立撤销，非原子事务；返回 `applied`） |
| `editor_component_add` / `add_preset` / `remove` | `world`、`euid`、`component` / `preset`、`idempotent?` | 添加/组合添加/移除组件；`add`/`add_preset` 已满足时缺省报错，`idempotent=true` 幂等成功（`changed=false`、`already_present=true`） |
| `editor_component_set_member` / `set_members` | `world`、`euid`、`component`、`member`、`value: dynamic` | 设置单个/批量组件成员值（ModifyComponentMember）；`set_members` 先整体校验，失败不写入任何成员并返回 `applied=[]`/`failed`，写入阶段中途失败即中止并返回 `applied`/`results`/`failed` 部分成功结构；`failed` 项带 `attempted`（`false` = 未尝试写入：校验未通过或前序成员失败后中止），因此 `failed_count` 即未应用的成员数 |
| `editor_material_set_shape` | `world`、`euid`、`path?` | 设置/清除模型（ModifyEntityShape） |
| `editor_material_add_shader` / `remove_shader` / `move_shader` | `world`、`euid`、`path`/`index`/`from`/`to` | 编辑着色器列表 |
| `editor_material_set_uniform` | `world`、`euid`、`shader_index`、`name`、`value: dynamic` | 设置可写 uniform |
| `editor_material_set_texture` | `world`、`euid`、`pass`、`path?` | 绑定/解绑 2D 纹理通道 |
| `editor_material_set_texture_array` | `world`、`euid`、`pass`、`path?` | 绑定/解绑纹理数组通道（图片需配置有效 `[texture_array]` 切片） |
| `editor_prefab_save` / `update` / `update_data` / `unlink` / `get` | `world`、`euid`、`path`、`overwrite?` | 预设体保存/更新/同步/解除/读取 |
| `editor_resource_mkdir` / `rename` / `move` / `delete` / `create` | `path`、`name?`、`target_dir?`、`kind?`、`overwrite?`、`register_only?` 等 | 项目资源文件操作与按种类创建资产；`editor_resource_create` 对已有（未注册的）ToWoo 脚本传 `overwrite=true` 会用空白模板清空原内容，仅注册未注册的已有脚本用 `register_only=true`；目标已是已注册的 ToWoo 脚本时拒绝，改用 `editor_towoo_register` |
| `editor_diagnostics_get` | — | 引擎/平台/项目/世界/模块诊断信息 |
| `editor_shader_update` | `path?` | 更新单个/全部着色器并刷新世界与瓦片地图引用 |
| `editor_types_reload` | — | 冻结世界并重载 `resource/editor/*.wo` |
| `editor_towoo_list` | — | 列出已注册 ToWoo 组件/系统：`name`、`path`、`kind`（component/system）、`status`（`ok`/`failed`/`stale`/`pending`）、`last_compile_time_ms`（Unix 毫秒，未编译 null）；文本逐项列出 |
| `editor_towoo_register` | `path` | 注册已存在的 `.je4component.wo` / `.je4system.wo` 并立即编译（不改文件内容）；未注册则直接注册，同路径已注册则经世界冻结重编译该脚本 |
| `editor_towoo_rescan` | — | 扫描项目内未注册的 ToWoo 脚本并注册（先组件后系统；已注册跳过）；返回新注册清单与 `failed`（name/path/kind/error）及计数 |
| `editor_towoo_recompile` | — | 强制重编译全部已注册 ToWoo 组件与系统（冻结世界；不扫描新文件）；重编译后可查 `editor_towoo_list` 状态 |
| `editor_module_list` | — | 原生模块声明/装载/运行时动态库清单 |
| `editor_texture_properties_get` / `set` | `path`、`color_space?`、`array_columns?`、`array_rows?`、`remove_texture_array?` | 读取/写入 `.je4texture`（颜色空间与 `[texture_array]` 切片配置） |
| `editor_audio_properties_get` / `set` | `path`、`streaming?`、`format?`、`quality?` | 读取/写入 `.je4audio` |
| `editor_audio_buses_get` / `set` / `reset` | `buses`（key + gain）、`save?` | 读取/设置/重置音频总线增益 |
| `editor_world_history_get` | `world` | 世界编辑历史：dirty/undo/redo、history_length/index、pending_operations、entries（index/description/applied） |
| `editor_viewport_camera_set` | `world`、`position?`、`rotation?`、`is_2d?`、`light_2d?`、`orthographic_scale?`、`perspective_fov?`、`lock_mouse?` | 调试相机位姿/2D 投影/2D 光照/锁鼠标 |
| `editor_viewport_gizmo_set` | `world`、`mode?`、`space?`、`layer?`、`lock_mouse?` | gizmo 模式/参考系/编辑层/锁鼠标 |
| `editor_viewport_select` | `world`、`euid?` | 按 EUID 选中实体；省略 euid 清空选中 |
| `editor_viewport_ui_view_set` | `world`、`zoom?`、`offset?`、`edit_locked?` | UI 编辑视图缩放/平移/编辑锁定 |
| `editor_viewport_screenshot` | `world`、`output?`、`include_image?` | 捕获世界视口画面 PNG（MCP image 内容块 + `.temp/screenshots` 文件与元数据） |
| `editor_screen_screenshot` | `output?`、`include_image?` | 捕获编辑器窗口画面 PNG（调试运行的游戏画面与 UI，或编辑器界面；MCP image 内容块 + `.temp/screenshots` 文件与元数据） |
| `editor_entity_duplicate` | `world`、`euid`、`position?` / `offset?` | 复制实体（可撤销 CreateEntity，保留 prefab 差异） |
| `editor_collider_autofit` | `world`、`euid`、`circle_fit?` | Box/Circle/Capsule 碰撞体自动适配（ModifyComponentMember） |
| `editor_debug_run_start` / `stop` / `status` / `set_ui_visible` / `set_paused` / `step` | — / `visible` / `paused` / `frames?` | 调试运行开始/停止/状态/运行期编辑器 UI 显隐/游戏逻辑暂停恢复（只停七个逻辑阶段、保留渲染）/逐帧执行（默认 1 帧） |
| `editor_game_input_get` | `group?` | 查询引擎当前观察到的输入状态：窗口客户区尺寸/位置、鼠标组位置/视图坐标/滚轮/按下按钮、按下的按键名、虚拟手柄列表与 MCP 虚拟手柄是否存在 |
| `editor_game_input_key` | `key`、`action`、`hold_frames?`、`wait_frames?` | 部署键盘按键（`down` / `up` / `tap`；`tap` 保持 `hold_frames` 帧后抬起）；仅调试运行中 |
| `editor_game_input_mouse` | `x?`、`y?`、`button?`、`action?`、`wheel_x?`、`wheel_y?`、`group?`、`hold_frames?`、`wait_frames?` | 部署鼠标移动（窗口像素）/按键/滚轮增量；移动+按键时先移动并等一帧；仅调试运行中 |
| `editor_game_input_gamepad` | `button?`、`action?`、`stick?`、`x?`、`y?`、`hold_frames?`、`wait_frames?` | 通过 MCP 专用虚拟手柄部署手柄按键/摇杆/扳机状态；仅调试运行中 |
| `editor_game_input_reset` | — | 释放 MCP 部署且尚未抬起的键盘/鼠标/手柄输入，重置滚轮计数与摇杆并关闭虚拟手柄（任意时刻可调用） |
| `editor_resource_open` | `path` | 用编辑器方式打开资源：世界（调试运行中为运行期临时世界，返回 `session:<n>` 句柄）/动画/瓦片/图集/图片属性/wav 属性/workflow 集 |
| `editor_resource_create_workflow` | `path`、`eval_nodes?`、`flow_nodes?`、`types?` | 创建 Workflow 集骨架与节点/类型模板、生成 nodes.wo 清单 |
| `editor_workflow_list` / `get` / `create` / `save` / `graph_edit` | `path`、`graph?`、`extra?`、`overwrite?`、`op`、`node_uid?`、`from_uid?`、`to_uid?`、`input?`、`value?`、`saved_data?`、`node_data?`、`position?` | 列出/读取/创建/保存 `.je4workflow` 原始图数据，以及节点删除/复制/连线/断线/输入值与节点数据/位置编辑 |
| `editor_towoo_vfs_generate` | — | 重新生成 `.temp/vfs` |
| `editor_module_build` | `module`、`config?` | 后台 CMake 构建；debug 冻结世界并热重载，release 仅编译 |
| `editor_module_create` | `name`、`directory?`、`build?` | 新建 `.je4module` 目录与模板文件，可选立即构建装载 |
| `editor_module_type_create` | `module`、`kind`、`name`、`members?`、`build?` | 生成组件/系统源文件并可选构建热重载 |
| `editor_animation_get` / `status_get` | `path?`、`action?`、`max_keys_per_track?` | 读取动画文档（文件或打开的编辑器）与窗口状态 |
| `editor_animation_action_*` | `path?`、`action`、`loop?`、`duration?`、`new_name?`、`file`/`output` | 动作增删改/更新/复制/导入/导出 |
| `editor_animation_track_*` | `path?`、`action?`、`track_index?`、`component`/`member`/`uniform`、`type_name?`、`value?`、`additive?` | 组件成员/uniform 轨道增删与叠加设置 |
| `editor_animation_key_*` / `keys_*` | `path?`、`action?`、`track_index`、`key_index?`、`time?`、`value?`、`interp?`、`tangent?`、`tangent_in/out?`、`keys?`、`targets?` | 关键帧增改删、全轨道补帧、复制粘贴 |
| `editor_animation_event_*` / `spritesheet_generate` | 事件时间/名称/下标；`cols`/`rows`/`frame_time?` | 事件增改删；精灵表 offset/tiling 轨道生成 |
| `editor_animation_save` / `undo` / `redo` | `path?` | 保存动画文档（flush 值编辑）/快照撤销重做 |
| `editor_tilemap_get` / `create` / `save` / `save_as` / `resize` | `path?`、`layer?`、`region?`、`width?`、`height?`、`tile_px?`、`layer_name?`、`shader?`、`overwrite?`、`output?` | 地图读取/创建/保存另存/尺寸调整 |
| `editor_tilemap_layer_*` | `path?`、`layer`、`name?`、`visible?`、`locked?`、`z?`、`rend_queue?`、`selfshadow*?`、`blockshadow*?`、`shader?`、`uniforms?`、`slot?`、`texture?`、`new_position?` | 图层增删移与属性/样式着色器/纹理槽 |
| `editor_tilemap_tileset_ref_add` / `remove` | `path?`、`tileset` / `tileset_index` | 图集引用表维护 |
| `editor_tilemap_get_cell` / `set_cell` / `draw_rect` / `flood_fill` / `stamp` | `path?`、`layer`、坐标/区域、`clear?`、`value?`、`tileset_index?`、`tile_id?`、`auto?` 等 | 格子读取与可撤销绘制笔划（单格/矩形/填充/图章） |
| `editor_tilemap_get_cell_properties` / `set_cell_property` / `clear_cell_property` | `cells`、`name?`、`type_name?`、`value?` | 逐格属性覆盖读取/批量设置/清除（无撤销） |
| `editor_tilemap_undo` / `redo` | `path?` | 地图绘制笔划撤销/重做 |
| `editor_tileset_get` / `create` / `save` / `save_as` | `path?`、`tile_id?`、`offset?`、`limit?`、`name?`、`overwrite?`、`output?` | 图集读取（源/schema/瓦片元数据）与创建保存另存 |
| `editor_tileset_source_add` / `remove` / `source_extra_add` / `remove` / `set_pass` | `path?`、`source_index?`、`texture`、`tile_px?`、`pass?`、`extra_index?` | 图集源纹理与附加层级维护 |
| `editor_tileset_property_add` / `remove` / `set_default` | `path?`、`name`、`type_name?`、`default?`、`value?` | 图集属性 schema 与默认值 |
| `editor_tileset_tiles_set` / `tile_variants_*` / `tile_set_property` / `tile_clear_property` | `path?`、`tile_ids`、`tile_id?`、`variant_tile_id?`、`name?`、`walkable?`、`kind?`、`normal?`、`audio_*?`、`value?` | 瓦片元数据/自动图块变体/瓦片默认属性 |

工具在启动时注册到 `Tool.wo` 的注册表，运行期间不变。`capabilities` 里声明了 `tools.listChanged: false`，客户端可以缓存工具表。

### 结构化编辑器工具约定（Phase 1–3）

`editor_*` 结构化工具按 `MCP_TODO_LIST.md` 分阶段实现：Phase 1（P0）只读查询、Phase 2（P1）核心编辑闭环与 Phase 3（P2 专有编辑器与运行，及部分 P3）已落地；写操作一律走 Practice 可撤销动作并等待结果（不弹窗），文件/属性写入等不可撤销操作在工具描述中注明。公共约定：

- **世界句柄。** 统一由 `editor_world_list` 返回 `handle`：编辑态已保存世界为 `@/` 运行时路径；未保存世界为会话句柄 `session:<n>`（首次被工具访问时分配，世界关闭即失效，仅本次编辑器会话内有效）；**调试运行中所有世界（包括已保存路径的世界和同一路径的多个运行期实例）一律为唯一会话句柄 `session:<n>`，路径不再作为运行期句柄**。世界工具都按句柄解析 `WorldEditorViewport`，不依赖窗口标题；同一路径对应多个已打开实例时按路径解析返回歧义错误；未知句柄返回 `isError`。编辑态也可直接传 `@/` / `!/` 路径（唯一匹配时）。
- **世界系统两组。** 按“何时启用”分为 **常驻系统**（`always_systems`，`group="always"`，缺省）：编辑器中未开始调试运行也立即启用，调试运行/导出继续工作，渲染管线、`Translation`、粒子、`Tilemap` 等基础系统放这里；**启动系统**（`play_systems`，`group="play"`）：仅点击开始调试运行或导出游戏启动时才装载，编辑器编辑态不运行，动画、音频更新与自定义玩法逻辑放这里。`editor_world_list` 的计数为 `always_system_count` / `play_system_count`；世界文件键仍为 `systems`（常驻）与 `running_systems`（启动，兼容保留）。两组互斥：**常驻系统 = 世界中已启用的系统 − 启动系统列表**，调试运行期间启动系统虽然已经加入世界，仍只计入 `play_systems`；`editor_world_system_add` 对已在另一分组的系统返回错误，须用 `editor_world_system_move` 移动。
- **资源路径。** 输入接受 `@/`（项目根）、`!/`（宿主数据目录）与绝对/相对路径；`editor_resource_list` 返回的 `path` 同样归一为 `@/`、`!/`（项目内/宿主数据目录外为绝对路径）。隐藏规则与资源管理器一致：`.` 开头的名称与 `.je4cache` / `.je4texture` / `.je4audio` / `.je4project` 视为隐藏；伴生文件通过 `satellites` 列在源文件条目上。
- **实体 EUID。** 实体用调试 EUID（整数）定位。没有调试 EUID 的编辑器内部实体不列出；工具内不跨 `yield!` 持有 `entity` 句柄，每次都重新按 EUID 查询。
- **动态值。** 组件成员同时返回 `serialized`（`dynamic_parser` 序列化原文）与 `value`（按成员类型解码的 JSON 值）：`bool` 为布尔，整数/浮点为数字，`string`/`uuid`/`file_resource` 保持字符串，枚举为整数，向量与自定义扁平结构为数值数组；已知 UI 枚举另附可读名 `value_name`（`UserInterface::Element.anchor/pivot` 与 `UserInterface::Text.alignment`：`CENTER` 或 `LEFT_TOP`/`RIGHT_BOTTOM` 等；`unit_kind`：`HEIGHT_UNIT`/`WIDTH_UNIT`/`PER_AXIS`；`wrap`：`NONE`/`WORD`），写入时也接受这些可读名或整数掩码（`LEFT=1 RIGHT=2 TOP=4 BOTTOM=8`）；`color` 成员与 shader color uniform 另附 `srgb_value`（0..1 归一化 RGBA）与 `srgb_hex` 预览。需要写入动态值时使用 `Shared::json_to_serialized` / `Shared::json_to_serialized_for_type`（支持 bool / int / real / string / array<dynamic>；UI 枚举可读名；`color` 另支持 sRGB 标记对象 `{"srgb": [3,5,14]}`（RGB 任一分量 >1 按 0..255、否则 0..1，alpha 省略 1）与 `"#RRGGBB"` / `"#RRGGBBAA"` 十六进制，自动转换到线性空间；颜色保存值为线性，转换公式 `c <= 0.04045 ? c/12.92 : ((c+0.055)/1.055)^2.4`）。`editor_entity_create` / `editor_entities_create_batch` 的 `component_values` 与 `editor_material_set_uniform`、`editor_component_set_member(s)` 均支持这些输入；写入 color 成员的结果附新值 sRGB 预览。
- **UI 布局。** `UserInterface::Element` 实体在 `editor_entity_get` 中额外返回 `ui_layout`：可读锚点/枢轴/单位名、`offset` 符号提示（显示空间 x 向右、y 向上为正；`anchor=TOP` 向下用负 y、`anchor=BOTTOM` 向上用正 y）、`resolved` 显示像素矩形（需 `WorldLayout` 与显示区尺寸，缺省取视口 framebuffer，可用 `display_size` 参数覆盖）、`unit_px`/`offset_ratio_px`/`size_ratio_px`、`text.font_px`（字号=元素解析后的高度，`WIDTH_UNIT` 时取宽度，不是文本框高度）与配置 `warnings`。`editor_world_get` 传 `include_ui=true` 时附带的 `ui` 返回 UI 管线/Translation 系统/相机 `Renderer::Rendqueue` 诊断；通过创建/添加 UI 组件写入时，警告会进入结构化 `warning` 并 `logwarn`。
- **参数类型。** `mcp_object!` 支持 `int` / `real` / `bool` / `string` / `array<T>` / 嵌套 `mcp_object` / `dynamic`（任意 JSON 值，用于类型由运行时决定的成员值/uniform 值，schema 为空对象不限制类型）；可选字段在类型后加 `?`，缺省时字段为 `option::none`，`inputSchema` 里对应 `"type": "boolean"` 等标准 JSON Schema 类型且不列入 `required`。
- **ToWoo 新脚本注册与编译状态。** 编辑器只在打开项目时扫描项目内的 `.je4component.wo` / `.je4system.wo`，运行期中用文件工具直接新建的脚本不会被自动发现；`editor_towoo_recompile` 只重编译已注册脚本。用 `editor_towoo_register(path)` 注册单个已有脚本，或用 `editor_towoo_rescan()` 扫描项目内全部未注册脚本（先组件、再系统；已注册跳过；编译失败不中断其余文件并进入 `failed`）；`editor_resource_create(kind=towoo_component|towoo_system, register_only=true)` 也可在不改文件内容的前提下注册尚未注册的已有脚本。注意 `editor_resource_create(..., overwrite=true)` 对已存在的 ToWoo 脚本会用空白模板覆盖并清空原内容。**已注册脚本的重编译一律经世界冻结**（不冻结直接重注册会让存活世界持有的类型失效）：`editor_towoo_register(path)` 对同路径已注册的脚本会冻结世界 → 后台线程重编译该脚本（组件变更后连同全部系统）→ 解冻重建世界与视口，结果 `effect=freeze_rebuild`、未保存世界的会话句柄会变化；只有注册全新脚本时才直接生效（`effect=applied`）。`editor_resource_create` 对已注册的 ToWoo 路径一律拒绝（`overwrite` / `register_only` 均不可），改用 `editor_towoo_register`。`editor_towoo_list` 返回每项 `name`、`path`、`kind`、`status`（`ok` 最近编译成功且未变更 / `failed` 最近编译失败 / `stale` 源文件已变更待重编译 / `pending` 尚未编译）与 `last_compile_time_ms`（Unix 毫秒时间戳，未编译为 null）；文本同步列出。
- **忙碌守卫、热更新与生效时机。** 直接编辑世界/实体/组件/材质/预设体/世界系统的写工具用 `Shared::busyReason()` 在冻结/恢复过渡与调试运行停止过渡期间拒绝；**调试运行中允许直接编辑运行期临时世界（`session:<n>` 句柄，停止后改动丢弃），也允许 `editor_world_create/open` 新建/打开运行期临时世界**；运行期临时视口不支持保存/另存/重命名，`editor_world_save_all` 在调试运行中拒绝。资源/文档写入与热更新工具（`editor_resource_create` 含 `towoo_component`/`towoo_system` 注册、`editor_towoo_register` / `rescan`、`editor_resource_mkdir/rename/move/delete/create_workflow`、`editor_shader_update`、`editor_types_reload`、`editor_towoo_recompile`、属性/模块/动画/瓦片/图集/Workflow/视口写工具）用 `Shared::freezeReason()` 只在冻结/恢复过渡期间拒绝，**调试运行中允许执行热更新/资源写入**：重载时世界的实体与组件数据会保存保留，系统实例与 `Context` 会重建；涉及热更新/重建的工具在其中会写 `warning` 字段并在文本追加“注意：…”。写操作成功结果在 `structuredContent` 中带定位字段（实体/组件/材质/预设体/视口工具含 `euid` / `child_euid`、`world`；批量创建含 `euids`）与 `effect`（`applied` = 调用返回时已生效；`next_frame` = 已提交、结构性变更在下一帧由引擎应用；`freeze_rebuild` = 世界已经过冻结与重建，调用返回时已完成，未保存世界句柄可能变化）及 `effect_note`（写成“<时机>，<说明>”，说明只陈述返回时已成立的事实），文本末尾同步追加“生效时机：…”。
- **冻结类工具。** `editor_types_reload`、`editor_towoo_recompile`，以及处理同路径已注册脚本的 `editor_towoo_register`，经 `WorldEditorViewport::submitFreezeJob` 投递冻结任务（不经过模态 FreezeWorldsTodo），冻结期间重建世界与视口：已保存世界保持原 `@/` 句柄，未保存世界的会话句柄会变化。ToWoo 重编译在后台线程执行并在主线程逐帧等待。
- **资源写入边界。** `editor_resource_mkdir/rename/move/delete/create` 只允许操作项目根目录（`workpath()`）内的路径；删除 `.je4module` 目录需显式 `force=true`；资源重命名/移动会同步搬移 `.je4cache/.je4texture/.je4audio` 伴生文件，并对已打开的 `.je4world` 重定向视口路径。
- **不可撤销写入。** 实体/组件/材质/预设体关联/世界系统与撤销重做走 Practice 动作；资源文件读写、`.je4texture`/`.je4audio` 属性写盘、预设体文件本体写入、ToWoo 脚本编译、音频总线设置与导入/导出类操作不可撤销（相应工具描述已注明）。
- **空值。** 结果 JSON 字段统一 snake_case；缺省/空值字段以 JSON `null` 表示。
- **视口与调试运行。** `editor_viewport_camera_set` 按 CameraControl 规则切换 `Camera::OrthoProjection / PerspectiveProjection`（切到 2D 归零旋转并解除环视锁定；`orthographic_scale` / `perspective_fov` 直接写在新加组件句柄上），组件命令落地后重新查询调试相机返回状态。`editor_debug_run_*` 通过编辑器既有的 DebugRun 流程；调试运行中所有世界以唯一 `session:<n>` 句柄暴露且可直接编辑（同一路径可多个实例），停止后从运行前快照重建世界，运行期改动全部丢弃，未保存世界的 `session:<n>` 句柄会变化，编辑态 `@/` 句柄恢复。`editor_debug_run_set_paused(paused)` 暂停/恢复调试运行的游戏逻辑：暂停时记录各世界阶段掩码并只保留 `GraphicUpdate` 渲染阶段（七个逻辑阶段跳过，画面继续刷新，编辑器/截图/编辑可用），恢复时按快照还原各世界阶段掩码；`editor_debug_run_step(frames?)` 在暂停态下临时恢复暂停前掩码完整执行 `frames` 个逻辑帧（含 `GraphicUpdate` 重新录制，省略为 1）后恢复暂停，等待步进与渲染收尾后返回。暂停/步进期间新建或冻结重建的世界沿用暂停掩码；仅在调试运行中、未在步进且世界未冻结时可用，暂停态见 `editor_debug_run_status` 的 `paused` / `stepping`。
- **游戏输入交互。** `editor_game_input_key` / `editor_game_input_mouse` / `editor_game_input_gamepad` 在调试运行中通过引擎的输入部署接口（`je::input::unsafe::*_deploy`）直接写入引擎观察到的输入状态，供游戏逻辑经 `je::input::*` 读取：不产生 OS 键盘/鼠标事件、不移动真实光标、不触发编辑器 ImGui 快捷键，也不受输入焦点影响；仅在调试运行中且世界未处于冻结/恢复流程时可用（`editor_game_input_reset` 与 `editor_game_input_get` 任意时刻可调用）。参数 `action` 取 `down`（按下并保持）/ `up`（抬起）/ `tap`（按下 `hold_frames` 帧后自动抬起，缺省 1 帧；鼠标也接受 `click` 别名）；`wait_frames` 在动作完成后等待若干编辑器/游戏帧（0~6000，缺省 0）。鼠标坐标为窗口客户区像素（左上原点，x 向右、y 向下，范围以 `editor_game_input_get` 的 `window_size` 为准；若 `editor_screen_screenshot` 尺寸与 `window_size` 不同（如 HiDPI）需按比例换算；`editor_game_input_get` 同时返回 `-1~1`、y 向上的 `view_position`）；`wheel_x` / `wheel_y` 为在当前滚轮计数上的增量（与 GLFW 滚轮回调累加语义一致）；同一次调用同时给出移动与按键时先移动位置并等待一帧再执行按键动作。手柄工具首次调用时创建 MCP 专用虚拟手柄（名称 `MCP Virtual Gamepad`，游戏可在 `input::gamepad::get_all()` / `last()` 看到），`stick` 的 `L`/`R` 摇杆 x/y 范围 -1~1（模长大于 1 由引擎归一化），`LT`/`RT` 只用 x 表示 0~1 按压深度。`down` 状态跨调用保持，需配对 `up` 或调用 `editor_game_input_reset`；调试运行开始/停止时也会自动释放 MCP 部署的输入并关闭虚拟手柄，避免残留输入影响下一次运行。`editor_game_input_get` 只读返回窗口尺寸/位置、鼠标组快照、按下的按键名、虚拟手柄状态；`editor_game_input_reset` 返回释放条目计数。工具输出结构化结果使用 `key` / `button` / `action` / `down` / `position` / `view_position` / `wheel` / `stick` / `stick_value` 等字段（缺省字段为 `null`）。
- **视口截图。** `editor_viewport_screenshot` 通过视口调试相机的离屏 framebuffer 异步回读获取当前画面（含场景、世界网格与视口 gizmo，不含 ImGui 工具栏/面板），先等待两帧让最近的编辑/相机设置落地，再等待回读完成；像素为 RGBA8（自底向上行序），经 `pkg::image` 的 `from_pixels`/`encode_png` 编码为 PNG，保存到项目 `.temp/screenshots/viewport.png`（可用 `output` 指定项目内路径）。默认在标准 MCP `content` 数组中附带 `{"type":"image","data":"<base64 PNG>","mimeType":"image/png"}` 内容块，`structuredContent` 返回 `path`/`width`/`height`/`bytes` 等元数据；`include_image=false` 时只保存文件不返回图片块。图片内容依赖客户端与模型的多模态支持。
- **屏幕截图。** `editor_screen_screenshot` 通过编辑器宇宙图形上下文的屏幕后备缓冲区回读（`glcontext::screen_readback_request`）捕获下一个被渲染的帧呈递到窗口的完整画面：调试运行时是游戏画面与游戏 UI，编辑态是编辑器 ImGui 界面（面板、弹窗与世界视口）。窗口最小化等被跳过的帧不截取，请求顺延；输出路径、PNG 编码、图片块与元数据同视口截图（默认保存到项目 `.temp/screenshots/screen.png`）。调试运行中需要不含编辑器界面的纯游戏画面时，先用 `editor_debug_run_set_ui_visible` 隐藏界面。
- **窗口几何。** `editor_window_list` 返回所有已注册编辑器 ImGui 窗口的运行时几何快照：`title`（注册标题，可能包含 `$ID` 模板或 `##ID` 后缀）、`display_title`（去掉 ID 后缀的可见标题）、`unique`、`modal`、`docked`、`rendered`（最近一帧是否实际渲染）、`position [x,y]`、`size [w,h]`、`movable`、`resizable`、`size_constraints`（`unlimited` / `auto_size` / `limited`）与 `min_size`/`max_size`。`editor_window_set_geometry` 按 `title`（优先精确匹配注册标题，也接受唯一的 `display_title`；多个窗口匹配返回歧义错误）在目标窗口下一次渲染前消费一次 `SetNextWindowPos/Size` 请求并等待落地，返回应用后的实际几何（受 ImGui 约束裁剪后的值）。只支持浮动、已渲染、非模态且能力允许的窗口：docked、模态、`AutoSize`、`NO_RESIZE`、`NO_MOVE` 窗口以及沉浸模式/未完成首帧的未渲染窗口返回错误；坐标为 ImGui 主视口客户区像素；只改变当前会话的运行时布局（ImGui 会自行保存到用户数据目录的 `imgui.ini`），不写项目资源，也不移动操作系统主窗口。
- **动画/瓦片文档工具。** 编辑类工具都接受可选 `path`：省略时操作当前打开的对应编辑器窗口（未打开报错），给出路径时打开或切换到该文件（编辑器当前打开另一个文件且有未保存修改时返回错误）；窗口创建是异步的，解析函数会逐帧等待窗口注册。编辑作用于编辑器窗口的 `EditorState`（同步 UI、dirty 与快照撤销）。动画动作级操作（新建/删除/改名/复制/导入/导出）不入撤销栈；瓦片地图仅绘制笔划（单格/矩形/填充/图章）可撤销，图层/尺寸/逐格属性/图集编辑不可撤销。`editor_tilemap_save` 同时保存地图会话中被修改的关联图集（须已有路径）；`editor_tileset_property_set_default` 因引擎无直接 setter，通过移除并重新添加 schema 定义实现，会把属性顺序移到末尾。大网格读取需用 `region` 并限制在 65536 格内。
- **日志与编译错误。** 日志流统一带单调递增序号 `seq`。`editor_log_query` 只返回普通引擎/脚本日志（默认最新在前）：每条含 `seq`、`time`（`HH:MM:SS.mmm`）、`level`、`message`；支持 `level`、`contains`（不区分大小写子串）、`count`（缺省 100，1~10000）、`after_seq`（增量轮询，配合响应 `latest_seq`）、`since_time`（`HH:MM:SS[.mmm]` 本地时间，按日志自带时间戳过滤）、`tail`（缺省 true 取最新 count 条；false 取最早）、`latest_first`（缺省 true 最新在前）与 `max_message_length`（缺省 2000，超长单条截断并标 `truncated`/`full_length`）。响应另含 `total_matched`、`has_more`、`oldest_buffered_seq`、`truncated_messages`、`compile_events_in_range`（范围内另有的编译失败事件数，文本也会提示改用 `editor_compile_error_query`）。脚本/着色器编译失败从普通日志流中分离成独立事件（`kind`：`towoo_component`/`towoo_system`/`towoo_script`/`shader`/`editor_types`/`editor_editor`/`internal_script`/`physics_config`/`script`），由 `editor_compile_error_query` 查询：默认 `detail=false` 每个事件只给 `files`、`error_count` 与 `entries`（每条含 `file`/`line`/`column`/`severity`/`message`）的首 3 条 + 后 3 条（`entries_truncated`/`entries_omitted`）；`detail=true` 返回全部条目与完整原始输出 `raw`（按 `max_chars` 截断，标 `raw_truncated`/`raw_length`）。两工具均保留最近容量并支持 `after_seq`/`since_time` 增量或时间过滤。
- **模块。** 模块构建使用隐藏的 `ModulePrepare` 工作线程执行 CMake，工具逐帧等待并可返回日志末尾；debug 配置成功后经冻结→后台线程热重载→解冻恢复世界（期间句柄变化同冻结工具），release 仅编译不装载；`editor_module_create` / `editor_module_type_create` 默认创建后立即 DEBUG 构建（可传 `build=false` 仅写文件）。
- **Workflow 集。** `editor_resource_open` 对 `*.je4workflows` 目录调用 `Workflow::openWorkflowSet` 经 dumpling 加载集内 `editor.wo` 注册节点并打开编辑器；`editor_resource_create_workflow` 按模板生成 `.gitattributes`/`editor.wo`/`runtime.wo`/`nodes.wo` 与 `nodes/types/.gitkeepme`，可选 `eval_nodes`/`flow_nodes`/`types` 生成声明文件并在 `nodes.wo` 写入 `export import nodes::...` / `nodes::types::...`。`editor_workflow_list/get/create/save/graph_edit` 直接操作 `.je4workflow` 的 TOML 原始图数据（不依赖当前进程注册的节点类型，也不刷新已打开的 Workflow 编辑器窗口）：`list` 递归扫描集目录；`get` 返回 `graph`/`extra` 的 JSON；`create` 生成空图；`save` 可整体替换 `graph`（须含 `nodes`/`links` 数组）和/或 `extra`；`graph_edit` 支持 `remove_node`、`clone_node`（复制现有节点并生成全新 GUID/引脚 UID，位置取原位置偏移 (40,40) 或指定 `position`）、`connect`/`disconnect`（校验引脚归属；类型兼容性由引擎重新打开时校验，不兼容连线会被丢弃）、`set_input_data`（`saved_data` 原文优先，否则 `value` 经 `json_to_serialized` 写入，均省略则清除）、`set_node_data`、`set_position`。这些操作直接写盘、无撤销；不支持按节点类型新增节点（节点类型注册表在集内 `editor.wo` 的独立 dumpling 程序实例中，主进程不可见），可用 `save` 写入完整节点或 `clone_node` 复制现有节点。
