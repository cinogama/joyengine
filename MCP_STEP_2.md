# 编辑器 MCP / Skill 使用摩擦点记录（Step 2，2026-12-20）

本次目标：用编辑器 MCP 从零搭一个 2D 小游戏 demo（`build/DemoMiniGame`：游戏世界 `@/world/Game.je4world`、UI 世界 `@/world/UI.je4world`、`Player`/`Gem`/`GameSystem` 脚本），验证编辑器 MCP + skill 的端到端流程。

## 1. `editor_world_save` 在目标父目录不存在时静默“成功”（编辑器 bug，建议优先修）

- 现象：`editor_world_save(world="session:1", path="@/world/Game.je4world")` 返回成功（“世界 New world 已保存到 @/world/Game.je4world”），但 `@/world` 目录不存在、文件未写盘、世界仍为 dirty（返回的 `dirty: true` 是唯一线索）。
- 原因：`builtin/editor/Editor/WorldEditorViewport/WorldSaving.wo` 的 `saveWorldAsToResult` 里 `do self->saveWorldToResult(new_path);` 用 `do` 丢弃了 `result`（`toml::save` 因父目录不存在而失败），随后 `reopenWith` 成功就返回 ok；`editor_world_save` 工具（`Editor/MCPTools/WorldEdit.wo`）于是报告成功。
- 规避：先 `editor_resource_mkdir {"path":"@/world"}` 再 `editor_world_save`（已有路径时 `editor_world_save` 走 `saveWorldToResult(current)`，错误会被正确传播）。
- **已修**：`saveWorldToResult` 写入前自动创建父目录（`fsys::mkdir` 递归创建）；`saveWorldAsToResult` 检查 `saveWorldToResult` 的 `result` 并传播错误；`editor_world_save` 工具描述已注明“父目录不存在时自动创建；写盘失败返回错误”。

## 2. 新建世界的视口默认很小，且 UI 文本按窗口分辨率布局

- 新建世界视口大约 440×134；`editor_viewport_screenshot` 得到的就是这个视口 framebuffer 的分辨率。原因是视口 framebuffer 只在面板尺寸连续稳定 30 帧后才重建（`FRAMEBUFFER_RESIZE_SETTLE_FRAMES = 30`），刚创建/刚布局的视口仍是初始小 framebuffer。
- UI 布局/文本字号按 OS 窗口分辨率排版（`PrepareTextLayouts` 使用 `m_window_width/height`），再按目标（视口 framebuffer）缩放；用小视口截图验 UI 文本时文字被缩得几乎不可读，基于像素的 `offset`/`size`（如 `[0, 200]`）会直接出画。
- 验证 UI 渲染应使用调试运行（窗口最大化）或直接抓窗口/屏幕截图；`editor_viewport_screenshot` 不含调试运行画面。
- **已写入 skill**（`engine-render.md` UI 节、`workflow.md` 验证与截图节、`tools.md` `editor_viewport_screenshot`）。

## 3. 2D 光照（DeferLight2D）调参缺经验值

- 预设 + 默认 `gain=1` 几乎全黑：合成公式 `albedo × (selfLuminescence + light + 0.03)` 再做 `x/(x+1)` HDR 压缩；点光源强度还乘 `fade = (1-|uv-0.5|*2)^decay`、`normal · normalize(light_pos - surface_pos)` 与 `1/(fgdistance+1)`。
- 让画面可见的一组参数：光源 `Light2D::Gain.gain = 12`，放在物体前方 `z = -2`（z 越小越靠相机；z 只影响衰减/法线项，不影响遮挡与深度），quad 覆盖约 12×12 世界单位（预设 `LocalScale` 放大）；远离光源的物体用 `Forward2DMonoSelfGlowing.shader`。
- `Light2D::BlockShadow/ShapeShadow/SelfShadow` 的 `auto_disable` 依据实体与光源的世界 Z 比较（光在物体前方即 `light.z < entity.z` 时 ShapeShadow 生效、BlockShadow 关闭、SelfShadow 写 0 清阴影），且 BlockShadow 需要 `Light2D::BlockShadow::shape` 的 block_mesh 非空；用“带2D阴影的基本渲染实体”预设 + 普通 quad 时实际起作用的是 ShapeShadow/WallShadow。
- **已写入 skill**（`engine-render.md` 2D 光照节 + `workflow.md` 配方 D 的调参提示）。

## 4. ~~`editor_entity_attach` 后子实体继承父 scale~~（误判，作废）

- 复核 `TranslationUpdatingSystem`：`world_position = parent.world_rotation × l2p.pos + parent.world_position`，`local_scale = l2p.scale` —— **缩放不沿层级继承**（子实体用自己的 `LocalScale`，父 scale 也不缩放子局部位置），`engine-core.md` 已正确说明。之前以为“需按父 scale 补偿光源 LocalScale”的结论不成立（`editor_entity_attach` 只换算/继承位置与旋转）。

## 5. `editor_viewport_camera_set` 的 `orthographic_scale` 语义未文档化

- 实际视野半高 = `ORTHO_PROJECTION_RATIO (5.0) / scale`（`include/jeecs/graphic.hpp` `ortho_projection`）；`scale = 1.35` ≈ 视野高 7.4 世界单位。
- **已写入**：`ViewportEdit.wo` 的工具/参数描述与 skill `tools.md`、`workflow.md`。

## 6. 运行期世界状态可直接读（skill 可补充的小技巧）

- 调试运行期间 `editor_world_list` 返回 `session:N`“运行编辑”世界，`editor_entity_get` 可直接读运行时实体状态（本次用 `editor_entity_get(world="session:2", euid=13)` 确认 HUD 文本已被 `GameSystem` 写成 `SCORE  10`）。
- **已写入 skill**（`workflow.md` 调试运行节）。

## 7. 连接 / 命令行侧

- 本会话仍没有原生 `mcp__joyengine__*` 工具（`.zcode/config.json` 已配置，需下个会话生效），全程用 `out/mcp_call.mjs` / `out/mcp_client.mjs` 走 HTTP JSON-RPC（`http://127.0.0.1:23365/mcp`）。
- Git Bash 会把命令行参数里的 `@/...` 当成路径转换（`@/world/Game.je4world` → `@C:/Program Files/Git/world/...`），传给 node 脚本的世界句柄要经 JSON 参数传递或设 `MSYS_NO_PATHCONV=1`。

## 8. 工作正常、值得保留的点

- `editor_component_set_members` 批量设置成员（枚举成员用整数位掩码，如 `anchor = 5` 表示 LEFT|TOP）。
- `editor_material_add_shader` + `editor_material_remove_shader(index=0)` 可以替换唯一着色器（先加后删）。
- `editor_debug_run_start` / `editor_debug_run_stop` 状态机与日志（`GameSystem: game world ready` / `hud world ready` / `Gem collected` / 周期状态）验证流程顺畅；停止后 `@/world/*.je4world` 句柄恢复正确。
- `editor_towoo_list` / `editor_project_get` 可确认项目已注册的 ToWoo 组件与系统（本次脚本已预注册，未需重编译）。
- `editor_status_get` 在 `editor_world_save` 后返回 `dirty: true` 这类细节对排查很有价值，建议更多工具在结构化结果里保留真实状态快照。

---

# 第二轮（游戏丰富化）测试记录（2026-12-21）

用编辑器 MCP 把 demo 游戏做丰富：瓦片地图/图集（Tiled 地形 + 2D 光照着色器）、精灵纹理、2D 物理与自动墙体、动画（`.je4animation` + `Animator`）、预制体、粒子、音频（属性/总线/缓存）、UI 文本、ToWoo 脚本升级与调试运行验证。

## 9. 物理配置脚本崩溃（已修，提交 `800528ad`）

- 现象：给世界添加 `Physics2D::Scene` 实体（`physics_config = "@/physics/main.je4physics.wo"`）后首次 `editor_debug_run_start`，编辑器在 `libwoort!woort_struct_get` 读 `0x10` 崩溃（`jedriver.dmp` 确认 `result_struct` 槽值为 `0`，`m_struct == nullptr`）。
- 原因：woolang v1.16（IRv2）模块 `@entry` 固定返回 `int`，顶层 `return <value>` 在 `wo_lang_passir.cpp` 的 `AstReturn` 被编译成 `c.ret(c.const_int(0))`，丢弃返回值（旧 LIR 编译器 `5cfe89c9^` 是 `c.ret(value)`）。`load_scene_physics_config_from_path` 用 `woort_bootup(result_struct, cenv, false)` 取配置脚本顶层 `return SceneConfig::build()`，拿到整数 `0` 后当 struct 解引用。
- 修复：`je/physics2d/config.wo` 的 `PHYSICS2D_COLLISIONS!` 改为导出 `extern func __je_physics2d_build_scene_config()=> SceneConfig`；`src/jeecs_core_physics_system.cpp` 先 `woort_bootup(WOORT_IGNORE, ...)` 完成模块初始化（顶层宏语句填充层/组表），再 `woort_load_extern_const` + `woort_invoke` 取 `SceneConfig`，缺导出函数/运行失败 `logerr` 返回 `nullopt`。用户配置脚本写法不变。

## 10. `editor_component_set_member` 写含字符串的结构体成员静默失败（已修）

- `Animation::Animator.animation`（`animation_binding`）的序列化格式是字符串二元组 `["path", "action"]`（`resource/editor/types.wo` 用 `[val.m_path, action]->serialize`）。
- 用 `["@/animation/gem_spin.je4animation", "spin"]` 设置时，工具返回成功且 `new_value` 显示正确，但 `new_serialized` 是 `[@/animation/gem_spin.je4animation,spin]`（`Shared::json_to_serialized` 对数组内字符串不加引号/不转义），`ModifyComponentMember::redo` 里 `array::deserialize` 失败得到空绑定；读回实体仍是旧值 `["",""]`。
- 规避：数组元素字符串手工带引号可成功写入：`value: ["\"@/animation/gem_spin.je4animation\"", "\"spin\""]`。
- **已修**：`Shared::json_to_serialized` 增加数组/嵌套元素序列化（`json_element_to_serialized`）：数组内字符串用 `enstring` 引用转义（与 `array::serialize` / woort 反序列化格式一致），顶层字符串保持原文。补充：此前并非动作失败被吞——`ModifyComponentMember::redo` 调用 `restore()` 成功返回 true，但 `animation_binding` 的 parser `restoring` 对无法 `array::deserialize` 的文本静默回退为空绑定（`or([])`），所以工具如实报告成功。

## 11. `editor_viewport_screenshot` 无法截非聚焦世界视口，且没有聚焦世界的工具（已修）

- 两个世界停靠在同一个 dock 时只有当前聚焦 tab 有 framebuffer；对非聚焦世界调用 `editor_viewport_screenshot` 报 `世界 X 的视口尚未创建渲染帧缓冲`；`editor_viewport_select` 不会切换聚焦。
- 规避：先 `editor_world_close` 另一个已保存世界，截图后再 `editor_world_open` 打开。
- **已修**：新增 `je::gui::SetWindowFocus(name)`（C++ `je_gui_set_window_focus`：对停靠窗口先把其 tab 排队为选中项再 `FocusWindow`）；编辑器窗口系统新增 `Windows::requestWindowFocus(title)`（请求在目标窗口下一帧 Begin 前消费一次，避免在窗口帧外直接操作 ImGui）；`editor_viewport_screenshot` 截图前请求聚焦目标世界视口并等待 framebuffer 就绪（最多 120 帧），不再需要关闭另一个世界。

## 12. 粒子 `rend_queue` 与瓦片地图默认队列冲突（文档/注释已修）

- 现象：DeferLight2D 世界的粒子发射器用 `rend_queue = 1000` + z=-1.5 时，粒子只在角色身上出现/看起来错位；实际是瓦片地图图层默认 `rend_queue = 10000 + 层下标`，粒子先写入 G-buffer 后被后画的瓦片/墙体覆盖。
- 正确做法：粒子 `rend_queue` 必须大于场景所有不透明物体（带瓦片地图时用 10100 之类）；用世界 z 控制与不透明物体的深度遮挡（地板 z=0.5、角色 z=0 时粒子放 z=0.3：在地板前、角色后，被角色正确遮挡）。`Forward2DParticleSelfGlowing.shader` 旧注释写“rend_queue 1000”是误导。
- **已更新**：`builtin/shader/Forward2DParticle.shader`、`Forward2DParticleSelfGlowing.shader` 注释与 skill `engine-render.md` §8（粒子渲染队列与深度规则）。

## 13. 瓦片地图根实体缺少 Anchor 时子实体失去父链（引擎 bug，已修源码未编译验证）

- 现象：用 `editor_entity_create` 新建挂 `Tilemap::Map` 的实体（`components` 列表里没有 `Transform::Anchor`）后，TilemapSystem 生成的 `RenderPart` 留在世界原点不跟随根实体；`entity_list(include_internal=true)` 显示分片 `parent_euid=null`、`LocalToParent.parent_uid` 与根实体 `Anchor.uid` 不一致；重开世界（根已有 Anchor）后恢复正常。
- 原因：`TilemapSystem::create_part_entity` / `create_wall_entity` 各自在 `get_component<Anchor>() == nullptr` 时调用 `add_component<Transform::Anchor>()`。`add_component` 走命令缓冲，**当帧 `get_component` 仍为空**，同一帧创建多个分片/墙体时每次都会再 add 一个 Anchor（每次生成不同 uid）；命令落实时同类型只保留最后一个实例，于是只有最后一个子实体的 `parent_uid` 能匹配落地的 Anchor，其余全部悬空。
- 修复：`src/jeecs_core_tilemap_system.{hpp,cpp}` 增加 `TilemapSystem::ensure_root_anchor(root)`，`StateUpdate` 每帧每根解析一次 Anchor uid 并传给本帧所有 `create_part_entity` / `sync_root_walls → rebuild_walls → create_wall_entity` 调用。**需要重新编译后验证**。
- 规避（当前二进制）：创建 `Tilemap::Map` 实体时在 `components` 里显式带上 `Transform::Anchor`，或保存后重开世界。

## 14. 预设与脚本的小坑

- “基本UI文本”和“粒子发射器”预设不带 `Renderer::Color`（要着色/加 `JE_COLOR` 需手动 `editor_component_add`）；`editor_entity_presets_list` 里“粒子发射器”的 components 有重复项（Shape/Shaders/Textures2D 各两次）。**已修**：`EntityClipboard` 预设为“基本UI文本”补 `Renderer::Color`；“粒子发射器”去掉重复的 `BASE_RENDERER_COMPONENTS` 并补 `Renderer::Color`。
- `system!` 切片是严格组件匹配：脚本切片里要求的组件（本次 `Physics2D::LinearVelocity`）漏加时整个 system 静默不执行。写脚本切片后对照 `editor_entity_get` 的组件列表补齐。**已写入 skill**（`scripting.md`、`SKILL.md`）。
- `UserInterface::Element.size` 过窄时文本会折行（`SCORE  10    GEMS  1/5` 在宽 420 时折成两行）；按最长文本留够宽度（本次改 700）。**已写入 skill**（`engine-render.md` UI 节、`SKILL.md`）。
- `input::keydown` 是按住状态（文档已说明）；R 键单次重开需边沿检测（本次用 Context 里 `m_r_down` 处理）。
- `editor_towoo_recompile` 编译失败只返回“详情请查看引擎日志”，工具结果不带错误摘要；错误详情在 `editor_log_query(level=ERROR)`（含文件/行/代码片段）。**已修**：工具在编译前挂临时日志钩子（`impl::hooklog`），失败时把本次编译期间最近 6 条 ERROR/FATAL 日志摘要附在错误信息中（超出提示用 editor_log_query）；skill 的 `tools.md` / `workflow.md` 已更新。

## 15. 本轮工作良好的工具链

- **图集/地图**：`editor_tileset_create` / `source_add` / `tiles_set`（名称、walkable、audio_occlusion/muffle）/ `save` / `get`，`editor_tilemap_create` / `tileset_ref_add` / `layer_add` / `draw_rect` / `set_cell` / `stamp` / `layer_set` / `save` / `get`，以及 `editor_resource_create(kind=physics_config)` 都一次成功；`Tilemap::Map` + `Tilemap::Wall` + `TilemapSystem` 渲染与物理墙体（玩家被木箱/边界墙精确挡在半径 0.4 处）正常。
- **动画**：`editor_resource_create(kind=animation)` → `editor_animation_action_create`（loop）→ `track_add_component`（`Transform::LocalScale`、`Renderer::Color`）→ `key_add` → `event_add` → `save/get`；运行时 `Animation::Animator` 生效（运行时世界读到 Gem 的 scale/颜色周期变化，speed 1.25）。
- **预制体**：`editor_prefab_save`、`editor_entity_instantiate_prefab`、`editor_prefab_get`、`editor_prefab_update_data`（源实体改 `Animator.speed` 后实例同步、可读回）正常。
- **音频**：`editor_audio_properties_get/set`（bgm: streaming + vorbis q0.6；pickup: adpcm）、`editor_audio_buses_get/set`（bgm 0.8、se 0.9，save=true 写 `.temp/audio_bus_settings.toml`）、`Audio::Source`/`Audio::Listener`、`je::audio::buffer::load` + `play_once_at` 正常；`editor_resource_list` 的 `satellites` 正确列出 `.je4cache`/`.je4audio`，`audio_properties_get` 返回缓存解码信息（vorbis/ADPCM MONO16）。
- **材质/纹理**：`editor_material_add_shader` + `remove_shader(index=0)` 替换唯一着色器、`set_texture`、`set_uniform` 正常；`editor_texture_properties_get` 与图片/瓦片/动画的 `.je4cache` satellites 正常。
- **调试运行与运行时世界**：`session:N`“运行编辑”世界只读验证非常有效——读玩家 Transform/LinearVelocity、HUD 文本、Gem 动画值、Audio::Source 状态，配合日志验证收集、时间耗尽、R 重置、`TIME UP!` 提示切换；停止调试运行后世界恢复为已保存状态。
- **外部窗口截图注意**：VM 是 2560×1372 物理屏 + 150% DPI 缩放；PowerShell 截图脚本需 `SetProcessDPIAware()`，否则只截到左上 1721×889 裁剪区域（TIME/Hint 会“消失”）。属于验证脚本问题，不是引擎问题。
