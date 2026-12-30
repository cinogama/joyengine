# MCP 工具速查

编辑器 MCP 服务共 173 个工具：3 个 `woolang_repl_*` + 170 个 `editor_*`。工具表在启动时固定（`tools.listChanged=false`），**参数类型、约束与完整描述以 `tools/list` 返回的 `inputSchema` 与工具描述为准**；本文按领域汇总签名与关键语义（`?` 表示可选参数）。

通用约定：

- `world`：世界句柄（`editor_world_list` 的 `handle`，`@/路径` 或 `session:<n>`；**调试运行中所有世界一律为唯一 `session:<n>` 句柄**，同一路径可同时有多个实例）。`euid`：调试 EUID 整数。
- 资源路径：`@/` 项目根、`!/` 宿主数据目录、或绝对/相对路径。项目内摆放推荐见 [assets-project.md](assets-project.md#项目文件摆放约定推荐)（世界类型目录 + 世界专属子目录 + 共享 `@/resource/`）。MCP 不提供图片/模型/音频/字体素材的上传/导入工具，这类文件需用户自行放进项目目录。
- **世界系统两组**：`always` = 常驻系统（编辑器中未开始调试运行也立即启用，调试运行/导出继续工作；渲染管线、`Translation`、粒子、`Tilemap` 等基础系统放这里）；`play` = 启动系统（仅点击开始调试运行/导出游戏启动时才装载，编辑器编辑态不运行；`AnimatorSystem`、`AudioUpdatingSystem`、自定义玩法逻辑放这里）。系统管理工具有 `group` 参数时必须按语义选择（缺省 `always`）。
- 直接编辑世界/实体/组件/材质/预设体/世界系统的写工具入口检查 `Shared::busyReason()`（冻结/恢复过渡与调试运行停止过渡期间拒绝；**调试运行中允许直接编辑运行期临时世界**，使用唯一 `session:<n>` 句柄，停止调试运行后运行期改动丢弃）；资源/文档写入与热更新工具（`editor_resource_*`、`editor_shader_update`、`editor_types_reload`、`editor_towoo_register`、`editor_towoo_rescan`、`editor_towoo_recompile`、属性/动画/瓦片/图集/Workflow/模块/视口写工具）在冻结/恢复过渡期间拒绝，**调试运行中允许**；涉及热更新/重建的结果带 `warning` 字段并在文本追加“注意：…”（组件数据保留，系统实例与 Context 重建）。结构化实体/组件/材质/预制体关联/世界系统动作走 Practice 撤销，**不可撤销**的工具在条目中标注 `【不可撤销】`。
- 写操作成功结果的 `structuredContent` 带定位字段（实体/组件/材质/预设体/视口工具含 `euid`/`child_euid`、`world` 等，批量创建含 `euids`）与 `effect`（`applied` 已生效 / `next_frame` 下一帧生效 / `freeze_rebuild` 世界已冻结并重建完成）及 `effect_note`，文本末尾同样追加“生效时机：…”，应从 `structuredContent` 读取结果而不是从中文文本解析；未保存世界句柄在 `freeze_rebuild` 后需用 `editor_world_list` 重新获取。
- “路径/文档编辑器”类工具（动画、瓦片地图、图集）的 `path?` 省略时操作当前打开的窗口文档；给出 `path` 会打开/切换到该文件（另一文件有未保存修改时返回错误）。
- 所有工具均运行在编辑器主线程上；读取类不弹窗，写入类不弹模态框，失败原因通过 `isError` 返回。

## REPL

| 签名 | 说明 |
| --- | --- |
| `woolang_repl_open()` | 打开新的 Woolang REPL 上下文，返回会话句柄 `session`。会话内 `import`/变量跨求值持续；最多 64 个，超出回收最早打开的；编辑器退出全部释放 |
| `woolang_repl_eval(session, code)` | 在会话中求值。以分号结尾是语句（不回显）；单独一个不带分号的表达式回显在 `value`；语句后直接跟表达式判 `incomplete` 且整段不执行；失败 `status`: `compile_error` / `incomplete` / `runtime_error` / `out_of_memory`。代码同步运行在编辑器主线程 |
| `woolang_repl_close(session)` | 释放会话（请求即生效；异步清理上下文） |

语义详见 [repl.md](repl.md)。

## 状态、日志、类型与项目

| 签名 | 说明 |
| --- | --- |
| `editor_status_get()` | 编辑器整体状态：`project_ready`、`worlds_frozen`、`worlds_frozen_engaged`、`worlds_freeze_transitioning`、`debug_run_active`、`debug_run_running`、`debug_run_ui_visible`、`debug_run_paused`、`debug_run_stepping`、`immersive`、`window_count`、`world_count`、`runtime_editing_world_count`、`focused_world`、`busy`、`editable`。写操作前先查 |
| `editor_log_query(count?=100, level?, contains?, after_seq?, since_time?, tail?=true, latest_first?=true, max_message_length?=2000)` | 查询最近普通引擎日志（默认最新在前，不含编译失败），每条含 `seq`、`time`（`HH:MM:SS.mmm`）、`level`（NORMAL/INFO/WARNING/ERROR/FATAL）、`message`、`truncated`、`full_length`。`count` 1~10000；`level` 不区分大小写；`contains` 子串过滤不区分大小写；`after_seq`（配合响应 `latest_seq` 增量拉取）；`since_time`（`HH:MM:SS` 或 `HH:MM:SS.mmm`）；`tail=false` 取最早 count 条；`latest_first=false` 改最早在前；单条消息超过 `max_message_length` 截断（100~100000）。响应含 `total_matched`/`has_more`/`latest_seq`/`oldest_buffered_seq`/`truncated_messages`/`compile_events_in_range`（范围内另有编译失败事件时文本也提示改用 `editor_compile_error_query`）。保留最近 10000 条 |
| `editor_compile_error_query(count?=10, after_seq?, since_time?, detail?=false, max_chars?=8000, latest_first?=true)` | 查询脚本/着色器编译失败事件（单独事件流）：`kind`（towoo_component/towoo_system/towoo_script/shader/editor_types/editor_editor/internal_script/physics_config/script）、`target`、`files`、`error_count`、`entries[]`（`file`/`line`/`column`/`severity`/`message`）；默认只列前 3 条 + 后 3 条（`entries_truncated`/`entries_omitted`）；`detail=true` 返回全部条目与完整原始输出 `raw`（`max_chars` 200~100000 截断，标 `raw_truncated`/`raw_length`）。`count` 1~200，保留最近 200 个事件；支持 `after_seq`/`since_time`/`latest_first` |
| `editor_panic_query()` | 查询当前展示中的 Panic 窗口：`panics[]`（`reason`、`function`、`file`、`line`、`code`、`trace`）与 `count` |
| `editor_diagnostics_get()` | 结构化诊断：引擎版本/commit/构建信息、Woolang/WooRT 版本、平台/架构/位宽/构建类型、项目根、已打开世界列表（名称/路径/句柄）、项目声明模块表；附文本摘要（不含剪贴板） |
| `editor_type_list(kind?="all", name_filter?)` | 列出已注册类型（`kind`: `component`/`system`/`all`；`name_filter` 不区分大小写子串）。每条：`name`、`id`、`kind`、`script_name`、`editor_internal` |
| `editor_type_get(name)` | 某类型详情：`kind`、`id`、`script_name`、`members[]`（`name`、`type`、`type_id`、`script_name`）。组件的可写字段与成员名从这里的 `members` 取 |
| `editor_project_get()` | 当前项目信息：`project_root`、`project.je4project` 路径与存在性、`runtime_path` / `host_path` / `engine_binary_root` / `user_path`、`resource/editor/types.wo` 与 `editor.wo` 是否存在、`declared_modules`、`loaded_modules`、`towoo_components`、`towoo_systems`。项目未打开返回失败 |
| `editor_entity_presets_list()` | 内置实体快速创建预设与常用组件组合：`entity_presets` 分组（`menu_label`、`entity_name`、`components`、`default_shader`、`default_members`（组件/成员/序列化初值，如「基本UI摄像机」设 `Renderer::Rendqueue.rend_queue=100`、「基本UI文本」设默认字体））与 `component_presets` 分组（`name`、`components`，含「UI摄像机」）。供 `editor_entity_create_preset` / `editor_component_add_preset` 使用 |

## 世界与视口状态

| 签名 | 说明 |
| --- | --- |
| `editor_world_list()` | 所有打开世界：`handle`（`@/路径` 或 `session:<n>`）、`name`、`path`、`dirty`、`focused`、`runtime_editing`、`entity_count`（不含 `Editor::Invisible`）、`always_system_count`（常驻系统数）、`play_system_count`（启动系统数）、`can_undo` / `can_redo`、`selected_euid` |
| `editor_world_get(world, include_key_entities?, include_ui?)` | 单世界状态：名称/路径/dirty/撤销状态、`always_systems`（常驻系统：编辑器编辑态即启用，调试运行/导出继续工作）、`play_systems`（启动系统：仅点击开始调试运行或导出游戏启动时装载）、`selected_euid`、`editor`：`camera`（`position`、`rotation`、`rotation_euler_deg`、`is_2d`、`light_2d`、`orthographic_scale`、`perspective_fov`）、`gizmo`（`mode`: translate/rotate/scale、`space`: local/global、`layer`: all/transform/collider/light2d/particle/audio）、`lock_mouse`。文本列出常驻/启动系统清单、调试相机状态与选中实体。两个开关缺省 `false`（不遍历实体、不返回对应字段），按需开启：`include_key_entities=true` 附 `key_entities[]`（`euid`、`name`、`hidden`、`roles`: camera/ui/render/light2d/tilemap/particle、`components`，按 EUID 升序最多 80 个，超限时 `key_entities_truncated`/`key_entity_count`）；`include_ui=true` 附 `ui`：UI 诊断（`ui_pipeline_active`、`ui_pipeline_in_play_systems`、`translation_system_active`、`ui_element_count`、`cameras[]` 含 `euid`/`name`/`hidden`/`has_rendqueue`/`rend_queue`、`warnings[]`：缺 UI 管线/Translation 系统/非内部 UI 摄像机/相机缺 `Renderer::Rendqueue` 等）；开启后文本同样列出关键实体概要与 UI 配置提示 |
| `editor_world_create()` | 新建空白世界视口：默认常驻系统 `Graphic::UnlitGraphicPipelineSystem`、`Translation::TranslationUpdatingSystem`、`Particle::ParticleSystem`（编辑器内即启用，调试运行/导出继续工作）；启动系统含 `Animation::AnimatorSystem`、`Audio::AudioUpdatingSystem`（仅开始调试运行/导出游戏启动时装载）；重建编辑器调试摄像机。返回 `handle` 与基本信息。冻结/恢复过渡或调试运行停止过渡期间拒绝；调试运行中创建的是运行期临时世界（唯一 `session:<n>` 句柄，停止调试运行后丢弃） |
| `editor_world_open(path)` | 打开 `.je4world` 文件并创建编辑视口（`@/` 可省略后缀，或绝对路径）。已在编辑态打开（编辑态重复）、读取失败、冻结/恢复过渡、调试运行停止过渡期间返回错误，不弹窗。返回 `handle`；调试运行中打开运行期临时世界（`session:<n>` 句柄，同一路径可打开多个实例） |
| `editor_world_save(world, path?)` | 保存到原路径（清 dirty）；未保存世界必须给 `path`（终会重建视口并返回新句柄，目标已存在则拒绝；目标父目录不存在时自动创建）。写盘失败返回错误。已保存世界传不同 `path` 报错。冻结/恢复过渡、调试运行停止过渡与运行期临时视口（调试运行期间全部世界都是运行期临时视口）均拒绝 |
| `editor_world_save_as(world, path, overwrite?=false)` | 另存为新的 `.je4world`，成功后以新路径重建视口（保留世界实例与编辑历史）并返回新句柄；目标存在需 `overwrite=true`；与原路径相同报错；父目录不存在自动创建，写盘失败返回错误；运行期临时视口拒绝 |
| `editor_world_save_all()` | 保存全部已绑定路径的世界（跳过运行期临时视口），返回 `saved`、`failed`（含原因）、`unsaved`（未指定路径的世界列表）；调试运行中无编辑态可保存世界，直接返回错误 |
| `editor_world_close(world, discard?=false)` | 关闭视口并销毁世界；有未保存修改时必须 `discard=true` 否则报错 |
| `editor_world_rename(world, name)` | 仅改世界显示名（重建视口，保留实例/未保存修改/历史；**句柄不变**）；重命名立即标记 `dirty=true`（无撤销记录），随后 `editor_world_save` 会把新名字写入 `.je4world` 的 `name` 字段并清除 dirty；名称未变化时幂等成功（`renamed=false`）；冻结/调试运行/运行期临时视口拒绝 |
| `editor_world_undo(world)` / `editor_world_redo(world)` | 撤销/重做该世界视口上一个可撤销动作并等待落实；没有历史时返回错误 |
| `editor_world_system_add(world, system, group?="always", idempotent?=false)` | 添加系统（可撤销）：`group=always` 常驻系统（编辑器中立即启用，调试运行/导出继续工作）；`group=play` 启动系统（仅点击开始调试运行/导出游戏启动时装载）。类型不存在/非系统报错；已在组内缺省报错，`idempotent=true` 幂等成功（`changed=false`、`already_present=true`）。返回 `changed` 与更新后的系统列表 |
| `editor_world_system_remove(world, system, group?, idempotent?=false)` | 移除系统（可撤销）：`group` 取 `always` 或 `play`，缺省自动判断，同时存在于两组时须显式指定；系统不在目标分组时缺省报错，`idempotent=true` 幂等成功（`changed=false`、`already_absent=true`）。返回 `changed` 与更新后的系统列表 |
| `editor_world_system_move(world, system, group, idempotent?=false)` | 在 `always`（常驻系统）与 `play`（启动系统）两组之间移动系统（可撤销）；已在目标组时缺省报错，`idempotent=true` 幂等成功（`changed=false`、`already_in_group=true`）。返回 `changed` 与更新后的系统列表 |
| `editor_world_history_get(world)` | 编辑历史（Practice）：`dirty`、`can_undo`/`can_redo`、`history_length`、`history_index`、`pending_operations`、`entries[]`（`index`、`description`、`applied`） |

### 视口与屏幕

| 签名 | 说明 |
| --- | --- |
| `editor_viewport_select(world, euid?)` | 设置/清空当前世界视口的选中实体（与 UI 点击同一状态），返回 `selected_euid` |
| `editor_viewport_gizmo_set(world, mode?, space?, layer?, lock_mouse?)` | 修改 gizmo 状态：`mode`: translate/rotate/scale；`space`: local/global（缩放模式只支持 local）；`layer`: all/transform/collider/light2d/particle/audio；`lock_mouse` |
| `editor_viewport_camera_set(world, position?, rotation?, is_2d?, light_2d?, orthographic_scale?, perspective_fov?, lock_mouse?)` | 设置调试游走摄像机（只改给出字段）：`rotation` 接受四元数 `[x,y,z,w]` 或欧拉 `[yaw,pitch,roll]` 度；`is_2d` 切换 `OrthoProjection`/`PerspectiveProjection`（切 2D 归零旋转）；`light_2d` 切换 2D 光照后处理（`Light2D::CameraPostPass` + 默认合成着色器）；`orthographic_scale > 0`（视野半高 = 5 / scale 个世界单位，视野高 = 10 / scale）；`perspective_fov` (0,180)。返回更新后的相机状态 |
| `editor_viewport_ui_view_set(world, zoom?, offset?, edit_locked?)` | UI 编辑视图：`zoom` 1..16（1 重置并清零 offset）、`offset=[x,y] >=0`（zoom=1 时强制 0）、`edit_locked` 锁定元素手柄 |
| `editor_viewport_screenshot(world, output?, include_image?=true)` | 异步回读视口调试图相机 framebuffer，保存 PNG（缺省 `<项目>/.temp/screenshots/viewport.png`；`output` 项目内路径）、返回宽高/字节等元数据；`include_image=true` 时附标准 MCP 图片块。含场景、世界网格与视口 gizmo，不含 ImGui 面板/调试运行画面；截图前会自动激活目标世界的视口标签页（停靠在后台的非聚焦世界没有帧缓冲，切换后等待帧缓冲就绪）并等待两帧让编辑/相机生效。注意视口 framebuffer 在面板尺寸稳定 30 帧后才重建：刚建/刚打开世界后立即截图可能得到旧的初始小分辨率画面（如 440×134），稍等再截 |
| `editor_screen_screenshot(output?, include_image?=true)` | 回读屏幕后备缓冲区，捕获下一个被渲染的帧呈递到窗口的完整画面：调试运行时是游戏画面与游戏 UI，编辑态是编辑器 ImGui 界面（面板、弹窗、世界视口）。保存 PNG（缺省 `<项目>/.temp/screenshots/screen.png`）、返回宽高/字节等元数据；`include_image=true` 时附标准 MCP 图片块。尺寸即窗口客户区、不能裁剪缩放；窗口最小化等被跳过的帧不截取，请求顺延。调试运行默认沉浸（纯游戏画面），要带上编辑器界面先 `editor_debug_run_set_ui_visible(true)` |
| `editor_window_list()` | 列出已注册编辑器 ImGui 窗口：`title`（注册标题，可能含 `$ID`/`##ID`）、`display_title`、`unique`、`modal`、`docked`、`rendered`、`position`、`size`、`movable`、`resizable`、`size_constraints`（unlimited/auto_size/limited）、`min_size`、`max_size` |
| `editor_window_set_geometry(title, position?, size?)` | 调整浮动窗口位置/尺寸（至少给一项）；`title` 优先精确匹配注册标题，也接受唯一 `display_title`（多个匹配报歧义）；仅支持已渲染、未停靠、非模态、可移动/可缩放的窗口；返回应用后的实际几何。只影响用户数据目录 `imgui.ini`，不动项目资源与 OS 主窗口 |

## 实体、组件与物理辅助

| 签名 | 说明 |
| --- | --- |
| `editor_entity_list(world, include_internal?=false, name_filter?, component_filter?, offset?=0, limit?=200)` | 按 EUID 升序列出实体：`euid`、`name`、`parent_euid`、`is_root`、`child_euids`、`components`、`prefab`、`hidden`；默认过滤 `Editor::Invisible`（`include_internal=true` 一并列出并包含 `Editor::*` 组件）；`component_filter` 为组件全名；`limit` 1~1000 |
| `editor_entity_get(world, euid, include_internal?=false, include_members?=true, display_size?)` | 实体详情：父子 EUID/名称、`prefab`、`components[]`（`type` 与 `members[]`：`name`/`type`/`serialized`/`value`；已知 UI 枚举附可读名 `value_name`（如 `LEFT_TOP`/`HEIGHT_UNIT`/`WORD`）；color 成员额外附 `srgb_value`（0..1 归一化 RGBA）与 `srgb_hex` 预览；文本同样逐成员列出“成员名 (类型) = 序列化值”并附可读名/颜色 sRGB 预览，`include_members=false` 只列组件类型且结构化 `members` 为 null）；带 `UserInterface::Element` 时额外返回 `ui_layout`（`anchor`/`pivot`/`unit_kind` 可读名与位掩码、`offset`/`offset_ratio`/`size`/`size_ratio`、`offset_sign_hint`/`unit_kind_hint`、`display_size`（缺省视口 framebuffer 尺寸，可用参数覆盖）、`resolved`（显示像素、原点左下、y 向上：`center`/`size`/`pivot_offset`/`rotation_deg`/`anchor_display`/`unit_px`/`rect_unrotated`；缺 WorldLayout 时为 null）、`offset_ratio_px`/`size_ratio_px`、`text`（`wrap`/`alignment` 可读名、`font`/`has_font`、`font_axis`、`font_px`、`font_px_note`）、`warnings`）；`transform`（`position`、`rotation` 四元数、`rotation_euler_deg` yaw/pitch/roll、`scale`）、`material`（`shape` 路径/内置顶点、`shaders[]` 含 `name`/`type`/`value`/`internal`/`sampler_pass`（color uniform 附 `srgb_value`/`srgb_hex`）、`textures[]` pass 与 path、`texture_arrays[]`（pass/path/layers/tile_width/tile_height）） |
| `editor_entity_create(world, name?, components?, component_values?, shaders?, textures?, texture_arrays?, shape?, position?)` | 创建实体（可撤销 CreateEntity，自动补 `Editor::EntityId` 并选中）：`components` 为组件全名列表（不能重复、未知/非组件/`Editor::*` 报错）；`component_values` 为组件成员初值对象 `{组件全名: {成员名: JSON 值}}`（列出的组件自动添加，值转换规则同 `editor_component_set_member`，如 `Renderer::Rendqueue.rend_queue`）；`shaders` 为 `.shader` 路径列表（自动补 `Renderer::Shaders`）；`textures` 为 `{通道号: 图片路径}` 或路径数组（自动补 `Renderer::Textures2D`）；`texture_arrays` 同上但按 `[texture_array]` 切片配置加载（自动补 `Renderer::Textures2DArray`）；`shape` 为模型路径（自动补 `Renderer::Shape`）；至少需要一个组件；`position` 世界坐标 `[x,y,z]`（缺省在调试摄像机前方）。返回新 EUID（结构化含 `euid`/`name`/`world`） |
| `editor_entities_create_batch(world, entities: array<{name?, components?, component_values?, shaders?, textures?, shape?, position?}>)` | 批量声明式创建实体（单个可撤销 CreateEntitiesBatch，一次撤销/重做整批）：每项规则同 `editor_entity_create`；先整体校验全部规格（任一失败不创建任何实体）；返回按输入顺序排列的 `euids` 与逐项 `entities`（`index`/`euid`/`name`）及 `count` |
| `editor_entity_create_preset(world, preset, position?)` | 按内置实体预设创建（可撤销）：`preset` 传 `menu_label`（或唯一 `entity_name`）；套用预设组件、默认着色器与 `default_members`（如「基本UI摄像机」设 `Renderer::Rendqueue.rend_queue=100`、「基本UI文本」设默认字体）；创建 UI 元素时若配置不完整会返回 `warning` 并写日志；返回新 EUID |
| `editor_entity_instantiate_prefab(world, path, position?)` | 从 `.je4entity` 创建实体实例（可撤销）：展开变体链并建立 prefab 关联；返回新 EUID 与路径 |
| `editor_entity_destroy(world, euid)` | 销毁实体（可撤销 DestroyEntity，等待生效） |
| `editor_entity_clear(world)` | 清空世界全部非编辑器内部实体（保留 `Editor::Invisible` 隐藏实体如调试摄像机与世界系统配置；可撤销 ClearWorldEntities，可经 `editor_world_undo` 恢复）；返回 `cleared` 数量 |
| `editor_entity_rename(world, euid, name)` | 重命名实体（可撤销，等待落实） |
| `editor_entity_copy(world, euid)` | 把实体完整序列化快照复制到编辑器共享剪贴板（不产生撤销记录、不改世界；保留预设体差异与关联） |
| `editor_entity_paste(world, position?)` | 粘贴共享剪贴板快照（可撤销 CreateEntity；保持预设体派生关系）；空剪贴板报错；返回新 EUID |
| `editor_entity_attach(world, child_euid, parent_euid)` | 建立父子挂接（可撤销 AttachEntity，保持子实体世界位置，自动补 `LocalToParent`/`Anchor`、移除 `LocalToWorld`）；拒绝自挂/直接子实体/成环。子实体不继承父缩放（仍用自身 `LocalScale`，父缩放不缩放子局部位置） |
| `editor_entity_detach(world, euid)` | 解除与父实体挂接回到根（可撤销 DetachEntity，保持世界位置，移除 `LocalToParent` 补回 `LocalToWorld`）；无父级报错 |
| `editor_entity_set_transform(world, euid, position?, rotation?, scale?, space?="local")` | 设置变换（逐成员 ModifyComponentMember 撤销，非原子事务；中途失败时此前已应用项保持生效，返回 `applied` 列出成功项）：`position` 局部（`space="world"` 时世界坐标换算到父局部）；`rotation` 四元数 `[x,y,z,w]` 或欧拉 `[yaw,pitch,roll]` 度（挂接实体不支持 world 旋转）；`scale` 局部；至少一项；缺少对应 Transform 组件报错 |
| `editor_entity_duplicate(world, euid, position?, offset?)` | 同世界复制实体（可撤销 CreateEntity，新 EUID、保留预设派生并选中）：`position` 或 `offset` 互斥（相对源实体世界位置，需源有 Translation）；都省略保持原位置；返回新 EUID |
| `editor_component_add(world, euid, component, idempotent?=false)` | 添加组件（可撤销 AddComponent，等待生效）：返回 `changed`/`already_present`；已拥有时缺省报错，`idempotent=true` 幂等成功（`changed=false`、`already_present=true`，不产生撤销记录）；未知/非组件/`Editor::*` 报错 |
| `editor_component_add_preset(world, euid, preset, group?, idempotent?=false)` | 按常用组件组合整组添加尚缺组件（AddComponentBatch 一步可撤销，已有跳过；返回 `changed`/`added`/`already_present`）；全部已存在或类型全部失效时缺省报错，`idempotent=true` 幂等成功（`changed=false`、`already_present=true`、`added=[]`）；组合名/分组见 `editor_entity_presets_list` |
| `editor_component_remove(world, euid, component)` | 移除组件（可撤销；不允许 `Editor::*`；若组件是最后一个可见组件则报错，应销毁实体） |
| `editor_component_set_member(world, euid, component, member, value: dynamic)` | 设置单个成员值（可撤销 ModifyComponentMember，等待落实）：先按成员类型转换 JSON 值（见 [workflow.md](workflow.md#动态成员值-value-dynamic)）；UI 枚举支持可读名（`UserInterface::Element.anchor/pivot`：`CENTER` 或 `LEFT_TOP`/`RIGHT_BOTTOM` 等；`unit_kind`：`HEIGHT_UNIT`/`WIDTH_UNIT`/`PER_AXIS`；`UserInterface::Text.wrap`：`NONE`/`WORD`）或整数；`color` 成员支持线性 3/4 数值数组、sRGB 标记 `{"srgb": [3,5,14]}`（RGB >1 按 0..255、否则 0..1；alpha 省略 1）或十六进制 `"#03050E"`，自动转线性，返回结果附新值 sRGB 预览 `srgb_value`/`srgb_hex`；返回 `old_value`/`new_value` 与序列化原文；无变化仍成功但不产生撤销记录 |
| `editor_component_set_members(world, euid, component, members: array<{name, value}>)` | 批量设置同一组件成员：**先整体校验全部成员**（组件/成员存在、JSON 值转换、成员可序列化），任一校验失败则不写入任何成员，返回 `isError` 与结构化 `applied=[]`、`failed=[{index,member,error}]`、`applied_count`/`failed_count`；校验通过后逐项提交 ModifyComponentMember（每个成员一条独立撤销记录，非原子事务），写入阶段中途失败返回部分成功结果（`applied` 已应用成员名、`results` 已完成项、`failed`、计数）；成功返回 `applied`、`applied_count`、`results`、`failed=[]`、`failed_count=0`；UI 枚举支持可读名，`color` 成员同样支持 sRGB 标记/十六进制并附 `srgb_value`/`srgb_hex` 预览 |
| `editor_collider_autofit(world, euid, circle_fit?="circumscribed")` | 按 `LocalScale` × 模型包围盒自动适配 2D 碰撞体尺寸（可撤销）：Box 设 `size=(w,h)`；Circle 设 `radius`（`circumscribed`/`max_half`/`min_half`）；Capsule 设 `radius=min(w,h)/2`、`height=max(w,h)`；要求实体有 `Transform::LocalScale`，Mesh 不支持。返回 `extent` 与修改列表 |

## 材质

| 签名 | 说明 |
| --- | --- |
| `editor_material_set_shape(world, euid, path?)` | 设置/清除模型（`Renderer::Shape` 顶点资源，可撤销 ModifyEntityShape）；模型扩展名校验并加载；缺少 `Renderer::Shape` 时自动添加（附加撤销记录）；`path` 省略/空串清除回默认四边形。返回当前模型路径或内置标记 |
| `editor_material_add_shader(world, euid, path, index?)` | 添加着色器 pass（可撤销 ModifyEntityShaders）：校验 `.shader` 且可加载，插入 `index`（缺省末尾）；要求实体已有 `Renderer::Shaders`；返回路径列表 |
| `editor_material_remove_shader(world, euid, index?, clear?=false)` | 移除单个 pass（`index`）或 `clear=true` 清空全部；缺少 `Renderer::Shaders`/越界报错；返回剩余数量与路径列表 |
| `editor_material_move_shader(world, euid, from, to)` | 调整着色器顺序（可撤销）；`from`/`to` 越界报错 |
| `editor_material_set_uniform(world, euid, shader_index, name, value: dynamic)` | 设置用户可写 uniform（可撤销 ModifyShaderUniform）：禁止 `JE_` 前缀与 texture 采样器；按 uniform 类型校验（int/int2..4、float/float2..4、color 支持线性 3/4 分量、sRGB 标记 `{"srgb": [...]}` 或十六进制字符串，自动转线性；color 返回 `srgb_value`/`srgb_hex` 预览） |
| `editor_material_set_texture(world, euid, pass, path?)` | 绑定/解绑 `Renderer::Textures2D` 纹理通道（可撤销 ModifyEntityTexture）：`path` 为图片时加载后绑定；省略/空串解绑；缺少 `Renderer::Textures2D` 报错 |
| `editor_material_set_texture_array(world, euid, pass, path?)` | 绑定/解绑 `Renderer::Textures2DArray` 纹理数组通道（可撤销 ModifyEntityTextureArray）：`path` 为图片时按 `<图片>.je4texture` 的 `[texture_array]` 切片配置加载 `texture_array` 后绑定（缺配置/非法时报错）；省略/空串解绑；缺少 `Renderer::Textures2DArray` 报错；返回通道、路径与图层数/层尺寸 |

## 预制体

| 签名 | 说明 |
| --- | --- |
| `editor_prefab_save(world, euid, path, overwrite?=false)` | 保存实体为 `.je4entity`：未挂预设体或覆盖当前源文件写完整数据；挂其他预设体且目标不同写变体差异；写盘成功后以可撤销 ModifyPrefab 建立关联。**【不可撤销】**（文件写入）；目标存在须 `overwrite=true`；缺后缀自动补 |
| `editor_prefab_update(world, euid)` | 把实体完整组件数据写回直属预设体文件（保持变体关系）并经 PrefabSync 同步同源实例（同步为可撤销）；文件写入**【不可撤销】**；未挂预设体报错 |
| `editor_prefab_update_data(world, euid)` | 仅把实体与直属预设体共有组件的成员值合并回预设体（不增删组件、不改名称/贴图/着色器/模型），再同步同源实例；文件写入**【不可撤销】** |
| `editor_prefab_unlink(world, euid)` | 解除实体与预设体关联（可撤销，清空 `Editor::Prefab` 路径）；不改预设体文件；未关联报错 |
| `editor_prefab_get(path)` | 只读读取 `.je4entity`：`prefab_parent`（非变体为 null）、`raw`（原始文件内容 JSON）、`expanded`（沿变体链展开后的完整数据 JSON，含 name、components 及成员序列化字符串、shaders、textures 等） |

## 资源文件与项目编译

| 签名 | 说明 |
| --- | --- |
| `editor_resource_list(path?="@/", include_hidden?=false)` | 列出目录（不递归）：`name`、`path`（`@/`/`!/`）、`kind`（directory/file）、`asset_type`（world/animation/tilemap/tileset/entity/workflow/module/workflow_set/shader/image/audio/font/model/woolang/cpp/cache/texture_config/audio_config/project/file 等）、`hidden`、`size`、`extension`、`satellites`（实际存在的 `.je4cache`/`.je4texture`/`.je4audio`） |
| `editor_resource_mkdir(path)` | 项目内新建单层目录（父目录须存在）；已存在/失败报错。**【不可撤销】** |
| `editor_resource_rename(path, name)` | 重命名项目内文件/目录（仅名称，不含分隔符）；伴生文件同步搬移；已打开 `.je4world` 同步重定向视口路径（句柄随之变化）；目标存在报错。**【不可撤销】** |
| `editor_resource_move(path, target_dir)` | 移动到已存在的项目内目录；伴生文件同步、已打开世界重定向路径；目标重名/同目录/移入自身或子目录报错。**【不可撤销】** |
| `editor_resource_delete(path, force?=false)` | 递归删除文件/目录及伴生文件；拒绝删除项目根目录；默认拒绝删除 `.je4module` 目录（需 `force=true`）。**【不可撤销】破坏性操作** |
| `editor_resource_create(kind, path, overwrite?=false, register_only?=false, template?, width?, height?, tile_px?, shader?, tileset_name?)` | 按种类新建资产文件。**【不可撤销】** `kind`: `shader`（`template` 内置模板名，缺省 `Unlit.shader`）、`animation`（v2 空文档）、`tilemap`（默认 32×32×32px 单图层，`width`/`height` 1~65536、`tile_px`、`shader` 缺省 `@/resource/shader/TilemapUnlitBlend.shader`）、`tileset`（`tileset_name`）、`physics_config`（`.je4physics.wo` 模板）、`towoo_component`（`.je4component.wo` 模板并自动注册编译）、`towoo_system`（`.je4system.wo` 模板并自动注册编译）。缺后缀自动补，目标存在需 `overwrite=true`。**注意：对已存在的 `towoo_component` / `towoo_system`，`overwrite=true` 会用空白模板覆盖并清空原内容**；仅注册已有脚本请用 `register_only=true`（不改文件内容，文件须已存在）或 `editor_towoo_register` |
| `editor_resource_open(path)` | 用编辑器对应窗口打开资源（不调外部程序）：`.je4world` → 世界视口（返回 `handle`；调试运行中打开的是运行期临时世界，返回唯一 `session:<n>` 句柄，同一路径可打开多个实例）；`.je4animation` → 动画编辑器；`.je4tilemap` → 瓦片地图编辑器；`.je4tileset` → 瓦片图集编辑器；图片（png/jpg/jpeg/bmp/tga）→ 图片属性窗口；`.wav` → 音频属性窗口；`*.je4workflows` 目录 → Workflow 编辑器。解析失败或当前编辑器有未保存修改时报错 |
| `editor_resource_create_workflow(path, eval_nodes?, flow_nodes?, types?)` | 创建 Workflow 集目录 `*.je4workflows`（`.gitattributes`、`editor.wo`、`runtime.wo`、`nodes.wo`、`nodes/types/.gitkeepme`）；可选在 `nodes/` 生成 Eval/Flow 节点声明、在 `nodes/types/` 生成类型声明并写入 `nodes.wo` 导入清单；名称为合法标识符且不得重复 |
| `editor_shader_update(path?)` | 使共享着色器缓存失效并重新加载；刷新所有世界实体与瓦片地图图层的同路径实例（保留用户 uniform）。`path` 单个 `.shader`（`@/`/绝对），省略递归更新项目全部 `.shader`。失败收集在 `failed`，成功在 `updated`；不弹窗 |
| `editor_types_reload()` | 冻结世界 → 重新编译装载 `resource/editor/types.wo` 与 `editor.wo` → 解冻重建世界/视口。未保存世界会话句柄会变化。失败报错（编译错误摘要用 `editor_compile_error_query` 查看） |
| `editor_towoo_list()` | 列出项目已注册 ToWoo 组件/系统：`components[]` / `systems[]`，每项含 `name`、`path`、`kind`（`component` / `system`）、`status`（`ok` 正常 / `failed` 编译失败 / `stale` 源文件已变更待重编译 / `pending` 尚未编译）与 `last_compile_time_ms`（Unix 毫秒时间戳，未编译为 null）；文本同步逐项列出 |
| `editor_towoo_register(path)` | 注册一个已存在的 ToWoo 脚本（`.je4component.wo` / `.je4system.wo`）并立即编译；**不修改/不覆盖文件内容**；未注册则注册，同路径已注册则重新编译。失败返回原因（可用 `editor_towoo_list` 看状态、`editor_compile_error_query` 看编译错误） |
| `editor_towoo_rescan()` | 扫描整个项目，把尚未注册的 `.je4component.wo` / `.je4system.wo` 全部注册并编译（先组件后系统；已注册项跳过；不改文件内容）；返回新注册的 `components` / `systems`、失败项 `failed`（含 name/path/kind/error）及 `registered_count` / `failed_count` / `skipped_count`。单个失败不中断其余扫描；失败脚本留在列表显示 failed，可用 `editor_towoo_register(path)` 重试 |
| `editor_towoo_recompile()` | 冻结世界 → 后台线程强制重编译全部**已注册** ToWoo 组件与系统 → 解冻重建世界/视口；不会发现新文件（新文件用 `editor_towoo_register` / `_rescan`）。编译失败报错，错误信息附带本次编译期间最近的编译错误摘要（完整摘要用 `editor_compile_error_query`）；未保存世界句柄会变化；重编译后可用 `editor_towoo_list` 查看每项状态 |
| `editor_towoo_vfs_generate()` | 重新生成 `.temp/vfs` 临时文件树（把已注册虚拟文件落盘的内部低层调试工具） |
| `editor_module_list()` | 项目原生模块：合并声明与已装载列表，每项 `name`、`path`、`exists`、`declared`、`loaded`、`dylib`（`.runtime` 下最新构建产物，未构建为 null） |
| `editor_module_build(module, config?="debug")` | 后台线程 CMake 构建（不阻塞 UI、不弹窗）：`config=debug` 成功后冻结→安装到 `.runtime`→热重载模块→解冻重建世界（未保存世界句柄可能变化）；`release` 仅编译不装载。返回 `module`/`path`/`config`/`reloaded`/`dylib` 与日志末尾（`log`、`log_count`）；失败返回含最近日志的错误。冻结/恢复过渡期间拒绝；调试运行中允许热重载并返回 warning 提示 |
| `editor_module_create(name, directory?, build?=true)` | 新建 `<name>.je4module` 目录并生成模板（`main.cpp`、`.gitignore`、`systems/`、`components/`、`sources/`）；`name` 须合法 C++ 标识符；`directory` 缺省项目根；默认立即 DEBUG 构建并热重载（`build=false` 只写文件） |
| `editor_module_type_create(module, kind, name, members?, build?=true)` | 向模块添加类型源文件：`kind=component` 生成 `components/<name>.hpp`（`members`: `{name, type_name, default?}`）；`kind=system` 生成 `systems/<name>.hpp` 与 `.cpp`；默认立即 DEBUG 构建热重载（`build=false` 只写文件） |

### 资源属性与音频总线

| 签名 | 说明 |
| --- | --- |
| `editor_texture_properties_get(path)` | 读图片纹理属性：`color_space`（`<path>.je4texture` 缺省 `"srgb"`，可 `"linear"`）、`settings_path`/`settings_exists`，可选图片尺寸 `width`/`height`（失败 null），以及 `texture_array`（未配置时 null；否则含 `columns`/`rows`/`valid`/`tile_width`/`tile_height`/`layers`/`error`） |
| `editor_texture_properties_set(path, color_space?, array_columns?, array_rows?, remove_texture_array?)` | 写 `<path>.je4texture`（保留其它键）。**【不可撤销】** `color_space`: `srgb` 或 `linear`（省略保留原值）；`array_columns` 与 `array_rows` 同时给出时写入 `[texture_array]` 并校验正整数且整除图片尺寸；`remove_texture_array=true` 移除该配置（与上面的 columns/rows 互斥）；写入后失效共享纹理资源缓存，下次加载按校验码重建 `.je4cache` |
| `editor_audio_properties_get(path)` | 读 `.je4audio` 播放方式与缓存格式：`streaming`、`format`（`i8`/`i16`/`f32`/`adpcm`/`vorbis` 及 `format_index`）、`quality`、`settings_path`/`settings_exists`；若 `.je4cache` 存在返回解码信息 `cache` 与 `cache_ready` |
| `editor_audio_properties_set(path, streaming?, format?, quality?)` | 写 `.je4audio`（保留其它键，未给字段保持）。**【不可撤销】** `format`: `i8`/`i16`/`f32`/`adpcm`/`vorbis`；`quality` 0~1 仅 vorbis；现有 `.je4cache` 下次加载/导出时按校验码重建 |
| `editor_audio_buses_get()` | 列出 9 条音频总线（BGM、BGS、ME、SE、VOICE、CUSTOM_0..3；不含 NONE）：`key`、`name`、`desc`、`gain`、`bus_id` |
| `editor_audio_buses_set(buses: array<{key, gain}>, save?=false)` | 设置一条或多条总线增益（0~1）并立即应用（先校验全部键名与范围，任一失败整体失败）；`save=true` 立即写 `.temp/audio_bus_settings.toml`（缺省随编辑器退出保存）。**【不可撤销】** |
| `editor_audio_buses_reset(save?=false)` | 全部总线增益恢复 1.0 并立即应用；`save` 同前。**【不可撤销】** |

## 调试运行

| 签名 | 说明 |
| --- | --- |
| `editor_debug_run_start()` | 开始调试运行（Play in Editor）：快照所有打开世界、暂停、把各世界 `play_systems`（启动系统）加入世界、关闭世界视口并进入沉浸模式、延迟恢复运行；等待进入运行态返回状态。无世界/冻结中/已运行（含停止过渡）报错 |
| `editor_debug_run_stop()` | 停止调试运行：关闭运行期全部世界与临时编辑视口，用运行前快照重建世界/视口并恢复编辑 UI。**运行期改动全部丢弃**；等待停止过渡后返回状态。未运行或世界冻结已生效报错 |
| `editor_debug_run_status()` | 调试运行状态：`running`、`transitioning`、`active`、`ui_visible`、`paused`、`stepping`、`worlds_frozen`、`worlds_frozen_engaged`、`world_count`、`viewport_count`、`runtime_editing_world_count` |
| `editor_debug_run_set_ui_visible(visible)` | 调试运行期间切换编辑器常规 UI 显隐（`visible=false` 只留调试运行停止条；等价 `Shift+F6`）；仅运行中（非停止过渡）有效；返回更新状态 |
| `editor_debug_run_set_paused(paused)` | 暂停/恢复调试运行的游戏逻辑：暂停只停七个逻辑阶段（pre/state/update/transform/physics/late/commit）、保留 `GraphicUpdate` 渲染阶段，画面继续刷新、编辑器与截图可用；恢复时按暂停前快照还原各世界阶段掩码；仅在运行中、未步进、世界未冻结时有效；返回更新状态 |
| `editor_debug_run_step(frames?)` | 在游戏逻辑暂停态下逐帧运行若干逻辑帧（`frames` 正整数，缺省 1）：临时恢复暂停前掩码完整执行八阶段后重新暂停，渲染持续运行，等待步进与渲染收尾后返回；仅在运行中且已暂停、未步进、世界未冻结时有效 |

调试运行期间 `editor_world_list()` 会返回各运行中世界的 `session:N`“运行编辑”世界（`runtime_editing=true`）；**可直接用编辑工具读写运行期临时世界**（实体/组件/材质/预设体/世界系统/撤销重做等，`session:<n>` 句柄；同一路径的多个世界实例各有唯一句柄），也可 `editor_world_create/open` 新建/打开更多运行期临时世界。停止调试运行后运行期改动全部丢弃；运行期临时视口不支持保存/另存/重命名。

## 游戏输入交互（调试运行）

在调试运行中用这些工具直接向引擎部署输入状态（写入 `je::input::*` 读取的值），不需要 OS 级鼠标/键盘模拟；不触发编辑器快捷键、不移动真实光标。只能在调试运行中（世界未冻结）调用写工具；开始时/停止调试运行时自动清理 MCP 部署的输入并关闭虚拟手柄。

| 签名 | 说明 |
| --- | --- |
| `editor_game_input_get(group?=0)` | 只读查询当前输入：`debug_run_running`、`window_size`/`window_position`、`mouse`（`group`、`position` 窗口像素、`view_position` -1~1 y 向上、`wheel`、`buttons_down`）、`keys_down`（按键名，表顺序 A~Z、0~9、修饰键、方向键、F1~F16 等）、`gamepads[]`（`index`、`active`、`buttons_down`、`sticks` L/R/LT/RT）、`mcp_virtual_gamepad` |
| `editor_game_input_key(key, action, hold_frames?=1, wait_frames?=0)` | 部署键盘：`action`: `down` 按下保持 / `up` 抬起 / `tap` 按下 `hold_frames` 帧后自动抬起。`key` 支持 A~Z、0~9、单字符（如 `a`、`1`、`,`）、`SPACE`（或 `_`/空格）、`UP/DOWN/LEFT/RIGHT`、`L_SHIFT/R_SHIFT/L_CTRL/R_CTRL/L_ALT/R_ALT`、`TAB/ENTER/ESC/BACKSPACE`、`NP_*`、`APOSTROPHE/COMMA/MINUS/PERIOD/SLASH/SEMICOLON/EQUAL/LEFT_BRACKET/BACKSLASH/RIGHT_BRACKET/GRAVE_ACCENT`、`F1~F16`、`CUSTOM_0~8`，别名 `ESCAPE/RETURN/SHIFT/CTRL/ALT`；不区分大小写。`wait_frames` 在动作后等待游戏帧 |
| `editor_game_input_mouse(x?, y?, button?, action?, wheel_x?, wheel_y?, group?=0, hold_frames?=1, wait_frames?=0)` | 部署鼠标：可只移动（`x`+`y`，窗口客户区像素，左上原点，范围以 `editor_game_input_get` 的 `window_size` 为准；与屏幕截图尺寸不同时按比例换算）、只按键（`button`: `LEFT/MID/RIGHT/CUSTOM_0~8`，`action`: `down/up/tap/click`）、只滚轮（`wheel_x/wheel_y` 为在当前计数上的增量），可组合；同时移动+按键时先移动并等一帧再执行按键动作；`group` 0~15（桌面通常 0） |
| `editor_game_input_gamepad(button?, action?, stick?, x?, y?, hold_frames?=1, wait_frames?=0)` | 通过 MCP 专用虚拟手柄（`MCP Virtual Gamepad`，首次使用创建，游戏可在 `input::gamepad::get_all()/last()` 看到）部署：`button`: `UP/DOWN/LEFT/RIGHT/A/B/X/Y/LB/RB/LS/RS/SELECT/START/GUIDE` + `action`（`down/up/tap`）；`stick`: `L/R/LT/RT` + `x/y`（`L/R` x/y -1~1，模长 >1 由引擎归一化；`LT/RT` 只用 x 表示 0~1，y 省略或为 0）。可同时给按键与摇杆，至少给一项 |
| `editor_game_input_reset()` | 释放 MCP 部署且尚未抬起的键鼠/手柄按键、滚轮组归零、摇杆归零并关闭 MCP 虚拟手柄；不触碰非 MCP 部署的真实设备状态。任意时刻可调用（含调试运行停止后） |

## 动画编辑器

所有编辑类动画工具都接受可选 `path`（省略操作当前打开的动画编辑器；给出则打开/切换文件，当前窗口有未保存修改时切换报错）与可选 `action`（省略使用当前选中动作）。动作级操作不在撤销栈，其余（动作更新、轨道、关键帧、事件、精灵表）记录快照撤销。`editor_animation_save` 只写 `.je4animation` 源文件、不生成缓存。

| 签名 | 说明 |
| --- | --- |
| `editor_animation_get(path?, action?, max_keys_per_track?)` | 读动画文档：`source=file`（给 `path`）/`source=editor`（当前窗口，含未保存修改）；返回 `actions[]`（按名称排序）：`name`、`loop`（none/loop/pingpong）、`duration`、`effective_duration`、`tracks[]`（`index`、`target_type`: component/uniform、`component`/`member` 或 `uniform`、`label`、`additive`、`value_type`、`key_count`、`keys[]`（`index`/`time`/`value`/`interp`/`tangent`/`tangent_in`/`tangent_out`，可按 `max_keys_per_track` 截断）、`events[]`（`index`/`time`/`name`） |
| `editor_animation_status_get()` | 动画编辑器窗口状态：`open`、`path`、`selected_action`、`dirty`、`can_undo`/`can_redo`、`action_count` |
| `editor_animation_action_create(path?, name, loop?="none", duration?=0)` | 新建动作（名称非空且不重名；`loop`: none/loop/pingpong；`duration` 秒，0=自动）并选中（清空撤销栈） |
| `editor_animation_action_delete(path?, action)` | 删除动作（不可撤销）；删除当前选中会清空选区与撤销栈 |
| `editor_animation_action_rename(path?, action, new_name)` | 重命名动作（不可撤销；清空撤销栈） |
| `editor_animation_action_update(path?, action?, loop?, duration?)` | 修改动作循环方式与/或时长（至少一项；`duration>=0`，0=自动）；记录快照撤销 |
| `editor_animation_action_duplicate(path?, action, new_name?)` | 复制动作（缺省名 `<源>_副本`）；不可撤销 |
| `editor_animation_action_import(path?, file)` | 从另一 `.je4animation` 导入全部动作（重名自动改 `<源>_导入`）；不可撤销；返回 `imported` 列表 |
| `editor_animation_action_export(path?, action?, output)` | 导出单个动作到新 `.je4animation`（已存在覆盖；不改源 dirty）；返回目标路径 |
| `editor_animation_track_add_component(path?, action?, component, member, value?)` | 添加组件成员轨道（组件存在、成员可动画：int/float/float2/float3/float4/color/quat），时刻 0 插入初始关键帧（`value` 省略用类型零值） |
| `editor_animation_track_add_uniform(path?, action?, uniform, type_name, value?)` | 添加 uniform 轨道（`type_name`: int/float/vec2/vec3/vec4，不支持 quat4），时刻 0 初始关键帧 |
| `editor_animation_track_remove(path?, action?, track_index)` | 删除轨道（清空选区） |
| `editor_animation_track_set_additive(path?, action?, track_index, additive)` | 设置/取消轨道叠加模式（值变化才记录撤销） |
| `editor_animation_key_add(path?, action?, track_index, time, value?)` | 添加关键帧：`time>=0`；`value` 按轨道类型（vec2/3/4 数值数组、quat4 三个欧拉角；省略则采样当前值）；按时间排序插入（默认 linear/auto），返回新 `key_index` |
| `editor_animation_key_add_all(path?, action?, time)` | 为该时刻全部轨道各补一个关键帧（采样值） |
| `editor_animation_key_set(path?, action?, track_index, key_index, time?, value?, interp?, tangent?, tangent_in?, tangent_out?)` | 修改关键帧（至少一项）：`interp`: constant/linear/hermite；`tangent`: auto/linear/free；`tangent_in/out` 为 FREE 手动切线（每通道一个导数，成对提供）；改 `time` 后按时间重排并返回新 `key_index` |
| `editor_animation_key_delete(path?, action?, track_index?, key_index?, time?, targets: array<{track_index, key_index?|time?}>?)` | 删除一个或多个关键帧：`targets` 或单条 `track_index`+`key_index`/`time`（`time` 匹配 `|Δt|<=0.0001` 的首个关键帧） |
| `editor_animation_keys_copy(path?, action?, keys?)` | 复制关键帧到编辑器剪贴板（省略 `keys` 复制当前选区；条目含 `track_index` 与 `key_index`/`time`） |
| `editor_animation_keys_paste(path?, action?, time)` | 按轨道标签匹配粘贴（找不到匹配轨道跳过）；时间 `= max(0, time + 相对偏移)` 并重排 |
| `editor_animation_spritesheet_generate(path?, action?, cols, rows, frame_time?)` | 清空当前动作轨道，生成 `Renderer::UVTransform.offset` 与 `tiling` 两条 constant 轨道（从上到下、左到右，每帧递增）；重置播放头 |
| `editor_animation_event_add(path?, action?, time, name)` | 添加事件（`time>=0`，`name` 非空） |
| `editor_animation_event_set(path?, action?, event_index, time?, name?)` | 修改事件时间/名称（至少一项） |
| `editor_animation_event_delete(path?, action?, event_index)` | 删除事件 |
| `editor_animation_save(path?)` | 保存动画文档（先 flush 连续值编辑，再写回 `.je4animation` 并清 dirty；不生成缓存）。省略 `path` 保存当前窗口；给出 `path` 切换/打开后保存 |
| `editor_animation_undo(path?)` / `editor_animation_redo(path?)` | 撤销/重做当前动画编辑器文档的上一次快照操作；无历史报错；返回 `dirty`/`can_undo`/`can_redo` |

## 瓦片地图编辑器

工具作用于 `.je4tilemap` 文档（省略 `path` 用当前打开的瓦片地图编辑器；给出则打开/切换）。**仅绘制笔划（单格/矩形/填充/图章）可撤销**；图层、尺寸、逐格属性、图集引用编辑不可撤销。属性/uniform 值按类型校验（bool/string/int/float/vec2/3/4）；图层样式着色器槽：`slot 0` 保留给图集数组，附加纹理 `slot>=1`。

| 签名 | 说明 |
| --- | --- |
| `editor_tilemap_get(path?, layer?, region?)` | 读取地图文档：`width`/`height`/`tile_px`/`layer_count`、`tilesets` 引用路径列表、`layers[]`（名称、显隐、锁定、z、rend_queue、selfshadow/blockshadow 模式与 factor、样式 shader 路径、用户 uniforms、纹理槽 textures）、逐格属性摘要 `cell_property_count`/`cell_property_cells`（最多 200 项）；给 `layer` 时返回该层 `grid`（行优先）与 `grid_region`；`region=[x,y,w,h]` 限区域读取（整图超 65536 格且未给 region 报错） |
| `editor_tilemap_create(path, width?=32, height?=32, tile_px?=32, layer_name?, shader?, overwrite?=false)` | 新建 `.je4tilemap` 源文件（不可撤销；默认图层指配 `TilemapUnlitBlend.shader` 或 `shader`）；`overwrite` 已存在需 true |
| `editor_tilemap_save(path?)` | 保存当前地图（写回源文件并重绑路径，**同时保存地图编辑器中修改过的关联图集**；不生成缓存）。省略 `path` 用当前编辑器；给出 `path` 打开/切换 |
| `editor_tilemap_save_as(path?, output, overwrite?=false)` | 另存为新的 `.je4tilemap`（重绑文档路径，保留文档与撤销栈；同时保存关联图集）；目标已存在需 `overwrite=true` |
| `editor_tilemap_resize(path?, width, height)` | 调整尺寸（1..65536；左上角对齐保留，缩小丢弃越界格与属性）。**不可撤销**：清空撤销栈并置脏 |
| `editor_tilemap_layer_add(path?, name?, shader?)` | 添加空图层（默认 z/rend_queue，追加末尾并设为活动层；`shader` 缺省 `TilemapUnlitBlend`，空串不指定）。不可撤销 |
| `editor_tilemap_layer_remove(path?, layer)` | 删除图层及其网格/属性（不可撤销；至少保留一层） |
| `editor_tilemap_layer_move(path?, layer, new_position)` | 调整图层顺序（不可撤销） |
| `editor_tilemap_layer_set(path?, layer, name?, visible?, locked?, z?, rend_queue?, selfshadow?, selfshadow_factor?, blockshadow?, blockshadow_factor?)` | 修改图层属性（至少一项；shadow 模式 `off`/`on`/`auto`；factor 0..1；不可撤销） |
| `editor_tilemap_layer_set_shader(path?, layer, shader?, uniforms?)` | 设置/清除图层样式着色器并可选设置 `uniforms` 对象（`{名: JSON值}`；纹理采样器用 `editor_tilemap_layer_set_texture`）；`shader` 省略保持、空串清除。不可撤销 |
| `editor_tilemap_layer_set_texture(path?, layer, slot, texture?)` | 绑定/清除图层样式着色器附加纹理槽（`slot>=1`；槽 0 保留）；`texture` 省略/空清除。不可撤销 |
| `editor_tilemap_tileset_ref_add(path?, tileset)` | 向引用表追加图集引用（文件须可打开）；引用下标用于格子编码与绘制；变化清空画笔块 |
| `editor_tilemap_tileset_ref_remove(path?, tileset_index)` | 移除图集引用（清理引用该图集的格子并重映射其余引用下标）。不可撤销 |
| `editor_tilemap_get_cell(path?, layer, x, y)` | 读格子：`raw_value`、`decoded`（`tileset_index`/`tile_id`/`is_auto`，空格 null）、`walkable`、`tile`（名称/kind/法线/音频系数/可通行性/默认属性）、`resolved_properties`（逐格覆盖→瓦片默认→schema 默认）与 `overrides` |
| `editor_tilemap_set_cell(path?, layer, x, y, clear?, value?, tileset_index?, tile_id?, auto?=false)` | 设置单格（**可撤销笔划**）：`clear=true` 清空 / `value` 直接编码值 / `tileset_index`+`tile_id`(+`auto`) 构造；值未变化不产生撤销记录；返回新值 |
| `editor_tilemap_draw_rect(path?, layer, x, y, width, height, clear?, value?, tileset_index?, tile_id?, auto?=false)` | 矩形填充（一条可撤销笔划，须完全在地图内；值规格同上）；返回填充格数 |
| `editor_tilemap_flood_fill(path?, layer, x, y, clear?, value?, tileset_index?, tile_id?, auto?=false)` | 4 邻接连通域填充（一条可撤销笔划；值规格同上）；返回替换格数 |
| `editor_tilemap_stamp(path?, layer, x, y, tileset_index, source, left, top, width, height, auto?=false)` | 从图集源纹理网格框选 `width×height` 块（源下标 `source`，起点列 `left`/行 `top`）绘制到 `(x,y)`（伸出边界跳过）；一条可撤销笔划 |
| `editor_tilemap_get_cell_properties(path?, layer, x, y)` | 读格子属性解析结果 `resolved` 与逐格覆盖 `overrides` |
| `editor_tilemap_set_cell_property(path?, cells: array<{layer,x,y}>, name, type_name, value)` | 批量设置逐格属性覆盖（属性须在对应图集 schema）；**无撤销**、置脏 |
| `editor_tilemap_clear_cell_property(path?, cells, name?)` | 批量清除逐格属性覆盖（给 `name` 只清该项，否则全部）；**无撤销**、置脏 |
| `editor_tilemap_undo(path?)` / `editor_tilemap_redo(path?)` | 撤销/重做上一次绘制笔划（结构性/属性修改不入撤销栈）；无历史报错 |

## 瓦片图集编辑器

省略 `path` 操作当前打开的图集编辑器；给出则打开/切换。除 `create`/`save` 外，图集编辑均**不可撤销**、置脏。瓦片 id 从 1 起且跨保存稳定（删除不复用）。

| 签名 | 说明 |
| --- | --- |
| `editor_tileset_get(path?, tile_id?, offset?, limit?)` | 读图集：`name`、`next_tile_id`、`doc_path`/`dirty`、`tile_count`、`sources[]`（路径、tile_px、网格列行、纹理尺寸、`cell_ids` 表、`extras` 附加层级）、`properties[]`（schema：名称/类型/默认值）、`tiles[]` 稀疏元数据（`id`/`name`/`source`/`ix`/`iy`/`walkable`/`kind`/`normal`/`audio_occlusion`/`audio_muffle`/`variants`/`properties`；可 `tile_id` 过滤或 `offset`/`limit` 分页） |
| `editor_tileset_create(path, name?, overwrite?=false)` | 新建空白 `.je4tileset`（不可撤销）；目标存在需 `overwrite=true`、父目录须存在 |
| `editor_tileset_save(path?)` | 保存当前图集文档（写回 `.je4tileset` 重绑路径；不生成缓存）；未保存到文件时报错（用 `save_as`） |
| `editor_tileset_save_as(path?, output, overwrite?=false)` | 另存为新的 `.je4tileset` 并重绑路径 |
| `editor_tileset_source_add(path?, texture, tile_px?=32)` | 添加源纹理：按纹理尺寸与 `tile_px` 计算网格并为每格分配新瓦片 id；返回新源下标与源信息（含 `cell_ids`） |
| `editor_tileset_source_remove(path?, source_index)` | 移除源纹理（瓦片 id 悬空不复用，避免地图引用漂移） |
| `editor_tileset_source_extra_add(path?, source_index, texture, pass)` | 为源纹理添加附加层级（`pass>=1`；纹理尺寸须匹配网格且通道不冲突；同路径+通道幂等） |
| `editor_tileset_source_extra_remove(path?, source_index, extra_index)` | 移除附加层级 |
| `editor_tileset_source_extra_set_pass(path?, source_index, extra_index, pass)` | 修改附加层级通道号（`pass>=1`；冲突报错） |
| `editor_tileset_property_add(path?, name, type_name, default?)` | 添加属性 schema（类型 `bool`/`string`/`int`/`float`/`vec2`/`vec3`/`vec4`；`default` 省略用类型零值）；名非空且不重名 |
| `editor_tileset_property_remove(path?, name)` | 移除属性 schema 定义 |
| `editor_tileset_property_set_default(path?, name, value)` | 修改属性 schema 默认值（按类型校验）；**已知行为**：通过移除并重新添加定义实现，属性顺序会移到末尾（瓦片/逐格同名属性值不受影响） |
| `editor_tileset_tiles_set(path?, tile_ids, name?, walkable?, kind?, normal?, audio_occlusion?, audio_muffle?)` | 批量设置瓦片元数据（至少一项）：`kind`: `plain`/`rpgmaker_xp`/`blob47`/`rpgmaker_vx`；`normal`: 三元非零向量（按传入归一化）；音频系数 0..1（只给一项时另一项保持）；先全量校验再写入 |
| `editor_tileset_tile_variants_clear(path?, tile_id)` | 清除瓦片的自动图块显式变体表（恢复默认布局） |
| `editor_tileset_tile_variants_add(path?, tile_id, variant_tile_id)` | 向 blob47 显式变体表追加变体瓦片 id（两者须有效） |
| `editor_tileset_tile_set_property(path?, tile_ids, name, value)` | 批量设置瓦片默认属性值（属性须在 schema；先全量校验） |
| `editor_tileset_tile_clear_property(path?, tile_ids, name)` | 批量清除瓦片默认属性值（恢复取 schema 默认） |

## Workflow 编辑器

直接操作 `.je4workflow` 原始图数据与集骨架，**不依赖当前进程注册的节点类型**，也不刷新已打开的 Workflow 编辑器窗口；写盘操作均**无撤销**。不支持按节点类型新增节点（可用 `editor_workflow_save` 写完整节点或 `editor_workflow_graph_edit` 的 `clone_node`）。

| 签名 | 说明 |
| --- | --- |
| `editor_workflow_list(path)` | 列出 Workflow 集目录（`*.je4workflows`）内的 `.je4workflow` 文件：`path`、`name`、`node_count`/`link_count`、`.dispatch.wo` 是否存在、解析错误 |
| `editor_workflow_get(path)` | 读取 `.je4workflow` 原始图数据：`graph`（`nodes`: `typename`/`uid`/`inputs`/`outputs`/`node_data`；`links`: 输出引脚 uid→输入引脚 uid）与 `extra`（节点位置等）的 JSON，及 `node_count`/`link_count` |
| `editor_workflow_create(path, overwrite?=false)` | 创建空 `.je4workflow`（`graph.nodes=[]`、`graph.links=[]`、`extra={}`）；目标存在需 `overwrite=true`、父目录须存在 |
| `editor_workflow_save(path, graph?, extra?)` | 写回原始图数据：`graph` 须含 `nodes`/`links` 数组，`extra` 为对象；省略一项保持原值，至少给一项；文件须已存在 |
| `editor_workflow_graph_edit(path, op, node_uid?, from_uid?, to_uid?, input?, value?, saved_data?, node_data?, position?)` | 结构化编辑（直接写盘）：`op`: `remove_node` / `clone_node`（新 GUID 与引脚 UID，位置默认偏移 `(40,40)` 或 `position`，返回 `new_node_uid`）/ `connect` / `disconnect`（按 `from_uid`/`to_uid`）/ `set_input_data`（`value` 经 JSON 序列化，或 `saved_data` 原文优先，都省略则清除）/ `set_node_data` / `set_position`；返回更新后的节点/连线计数 |
