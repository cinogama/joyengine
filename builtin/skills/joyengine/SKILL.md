---
name: joyengine
description: 在 JoyEngine（JoyECS）项目中用编辑器开发游戏时使用：通过编辑器内置 MCP 服务（editor_* 与 woolang_repl_* 工具）读取项目/世界/实体/组件/资源，编辑场景、材质、预制体、动画、瓦片地图与图集、Workflow 与原生模块，编写 ToWoo 组件/系统脚本、je 引擎脚本与 Woolang 着色器脚本，并用状态查询、日志、Panic 查询与视口截图验证结果。只要用户提到 JoyEngine、JoyECS、编辑器 MCP、editor_* 工具、je4world、je4component、je4system、ToWoo、JoyECS Editor、着色器、.shader，或要求操作/检查 JoyEngine 编辑器中的项目，就应加载本 Skill。
---

# JoyEngine（JoyECS）与编辑器

本 Skill 面向**用 JoyEngine 编辑器开发游戏项目**的 AI 助手：编辑器进程内嵌一个本机 MCP 服务和一个 Woolang REPL，所有 `editor_*` 工具都在编辑器主线程上直接操作当前打开的项目。

核心原则：

- **先读后写**：不要猜组件名、成员名、实体 EUID、世界句柄或资源路径，先查工具再编辑。
- **优先结构化工具**：`editor_*` 工具走编辑器的可撤销动作并等待落实；只有结构化工具没覆盖、需要批量操作或读取引擎内部状态时才用 `woolang_repl_*`。
- **世界/动画/瓦片/图集等资产用工具维护**：不要手工编辑 `.je4world`、`.je4animation`、`.je4tilemap`、`.je4tileset` 的源文件或 `.je4cache`；`.wo` 与 `.shader` 脚本源文件可以用文件工具编辑，之后触发重编译/重载（`.shader` 也是用 Woolang 编写的脚本）。
- **写后验证**：读回状态，查日志与 Panic，必要时调整调试相机并截取视口截图。

## 开始任何操作前

1. **确认连接与状态**：调用 `editor_status_get`。
   - 如果客户端没有 `editor_*` 工具，说明它没连上编辑器 MCP 服务（地址 `http://127.0.0.1:23365/mcp`，仅本机、HTTP、无鉴权）或编辑器未启动；如实告知用户，不要编造工具调用结果。
   - `project_ready=false`：编辑器还没有打开项目。MCP 不提供新建/切换项目的工具——请让用户在编辑器界面新建或打开项目（项目根需含 `project.je4project`），然后重新 `editor_status_get` 确认。
   - `busy=true` 或 `editable=false`（世界冻结/恢复过渡、调试运行停止过渡中）：先不要发起写操作；稍后重新查询。调试运行中 `editable=true`，可直接编辑运行期临时世界（用 `session:<n>` 句柄；停止调试运行后运行期改动丢弃）。
2. **先查询再编辑**：
   - 世界：`editor_world_list`（取 `handle`）、`editor_world_get`、`editor_world_history_get`
   - 类型与成员：`editor_type_list`、`editor_type_get`（写成员前确认成员真名与类型）
   - 实体：`editor_entity_list`、`editor_entity_get`
   - 项目与资源：`editor_project_get`、`editor_resource_list`
   - 预设与组件组合：`editor_entity_presets_list`
   - 具体参数以客户端拿到的 `tools/list` inputSchema 为准；[references/tools.md](references/tools.md) 是签名速查。
3. **使用正确的标识符**：
   - **世界句柄**：编辑态已保存世界为 `@/相对路径`（也接受 `!/` 路径或项目内相对/绝对路径），未保存世界为会话句柄 `session:<n>`。**调试运行中的世界一律使用唯一 `session:<n>` 句柄**：同一路径在运行期可能同时打开多个世界实例，路径不再作为句柄；玩法逻辑/`editor_world_open` 打开的多个同路径世界各自拥有独立 session 句柄。保存/另存、世界文件被移动/重命名、冻结类工具、停止调试运行都可能让句柄变化；操作后重新 `editor_world_list`（规则见 [references/workflow.md](references/workflow.md)）。
   - **实体**：用 `editor_entity_list` 返回的调试 EUID（整数）定位；实体销毁或组件构成变化后 EUID 可能失效，重新查询。
   - **资源路径**：`@/` 指向项目根，`!/` 指向宿主数据目录（引擎内置资源），工具也接受绝对/相对路径；`.je4cache` 等隐藏条目默认不在 `editor_resource_list` 中出现。项目内文件按“一类世界一个目录”摆放：世界实例平铺在该目录内，世界专属资源放该目录的 `script/` / `prefab/` / `font/` / `texture/` / `shader/` / `audio/` 子目录；跨世界共享的资源放 `@/resource/...`（`@/resource/editor/editor.wo` 与 `types.wo` 固定由编辑器使用）。引擎/编辑器对其它路径无硬性要求，但不要把资源放进 `.` 开头的目录（导出会跳过），也不要放到项目目录外。
4. **选对工具层**：
   - 结构化 `editor_*`：世界/系统、实体/组件/变换/父子、材质、预制体、资源文件、属性、动画、瓦片/图集、Workflow、模块、调试运行、窗口几何、截图。
   - `woolang_repl_*`：任意 `je` API 调用、批量或未工具化的操作、测试脚本片段（见 [references/repl.md](references/repl.md)）。REPL 代码在编辑器主线程同步执行、权限等同编辑器，能读写文件；用完调用 `woolang_repl_close`。编辑器世界/实体/资源状态仍用 `editor_*` 工具读写——不要试图在 REPL 里 `import builtin::editor::...`（会得到独立的模块实例）。
5. **写后验证**：
   - 读回：`editor_world_get` / `editor_entity_get` / `editor_world_history_get` / 对应文档的 `editor_*_get`。
   - 日志与异常：`editor_log_query`（普通日志，可调 `level`、`contains`、`after_seq`、`since_time`、`tail`、`latest_first`、`max_message_length`；响应含 `seq`/`latest_seq`）、`editor_compile_error_query`（脚本/着色器编译失败摘要，`detail=true` 展开完整输出）、`editor_panic_query`。
   - 视觉：`editor_viewport_camera_set` 调机位，再 `editor_viewport_screenshot`（默认返回 PNG 图片块与保存路径；`include_image=false` 只保存文件）。2D 场景可设 `is_2d=true`，2D 光照场景设 `light_2d=true`。要看调试运行的实际游戏画面（含游戏 UI）或编辑器界面本身，用 `editor_screen_screenshot`（截取窗口呈递的完整画面，同样默认返回图片块）。
   - 运行：`editor_debug_run_start` → 用 `editor_game_input_key` / `editor_game_input_mouse` / `editor_game_input_gamepad` 直接向游戏部署键鼠/手柄输入（无需 OS 级输入模拟；`editor_game_input_get` 查窗口尺寸与当前输入状态），用日志/状态与 `editor_screen_screenshot` 观察（也可用编辑工具直接修改运行期临时世界，句柄 `session:<n>`）→ `editor_debug_run_stop`。**停止时会丢弃运行期间所有改动并恢复开始前的快照**；要保留改动必须在开始调试运行前于编辑态修改并保存。
6. **收尾**：需要保留的世界用 `editor_world_save` / `editor_world_save_all`；关闭有未保存修改的世界必须显式 `discard=true`；REPL 会话用完关闭。

## 典型任务 → 入口工具

| 任务 | 工具与参考 |
| --- | --- |
| 查看世界/相机/选中/gizmo | `editor_world_list`、`editor_world_get`、`editor_viewport_select`、`editor_viewport_camera_set`、`editor_viewport_gizmo_set` |
| 新建/打开/保存/关闭世界 | `editor_world_create`、`editor_world_open`、`editor_world_save` / `_save_as` / `_save_all`、`editor_world_close`、`editor_world_rename` |
| 世界系统管理 | `editor_world_system_add` / `_remove` / `_move`（`group`: `always` 常驻系统——编辑器中立即启用，调试运行/导出继续工作；`play` 启动系统——仅点击开始调试运行/导出游戏启动时才装载；重复操作可传 `idempotent=true` 幂等成功） |
| 实体与层级 | `editor_entity_create`（可带组件成员初值/着色器/纹理/模型）、`editor_entities_create_batch`（批量声明式创建，单次调用返回 EUID 列表）、`_create_preset`、`_instantiate_prefab`、`_destroy`、`editor_entity_clear`（清空世界实体，保留系统配置与内部隐藏实体）、`_rename`、`_copy`、`_paste`、`_attach`、`_detach`、`_set_transform`、`_duplicate` |
| 组件与成员值 | `editor_component_add`、`_add_preset`、`_remove`、`_set_member`、`_set_members`；先用 `editor_type_get` 确认成员名与类型 |
| 材质（模型/着色器/uniform/纹理） | `editor_material_set_shape`、`_add_shader`、`_remove_shader`、`_move_shader`、`_set_uniform`、`_set_texture` |
| 预制体 `.je4entity` | `editor_prefab_save`、`_update`、`_update_data`、`_unlink`、`_get`、`editor_entity_instantiate_prefab` |
| 资源文件操作 | `editor_resource_list`、`editor_resource_create`、`editor_resource_mkdir` / `_rename` / `_move` / `_delete`、`editor_resource_open` |
| 编写 ToWoo 组件/系统 | 用文件工具直接写 `.je4component.wo` / `.je4system.wo` → `editor_towoo_register(path)` 或 `editor_towoo_rescan()` 注册 → `editor_towoo_recompile`（或等自动检测）；也可 `editor_resource_create(kind=towoo_component|towoo_system)` 生成模板（`overwrite=true` 会清空已有文件为空白模板）。见 [references/scripting.md](references/scripting.md) |
| 编写着色器 `.shader` | `.shader` 也是 Woolang 脚本（`import je::shader;` + `pkg::woshader` 的 woshader DSL，不是 GLSL/HLSL）：用文件工具直接写 → `editor_shader_update(path)`；也可 `editor_resource_create(kind="shader", template=...)` 生成模板。见 [references/engine-render.md](references/engine-render.md) |
| 编译/热更 | `editor_shader_update`、`editor_towoo_list`（含每项状态/编译时间）、`editor_towoo_register`、`editor_towoo_rescan`、`editor_towoo_recompile`、`editor_types_reload`、`editor_module_list`、`editor_module_build` |
| C++ 模块与类型 | `editor_module_create`、`editor_module_type_create`、`editor_module_build`（debug 构建成功会冻结世界并热重载，未保存世界句柄可能变化） |
| 动画编辑器 | `editor_animation_get`、`_status_get`、`_action_*`、`_track_*`、`_key_*`、`_event_*`、`_spritesheet_generate`、`_save`、`_undo`、`_redo` |
| 瓦片地图 / 图集 | `editor_tilemap_*`、`editor_tileset_*`（图层、绘制笔划、逐格属性、瓦片元数据/变体/自动图块） |
| Workflow 集 | `editor_resource_create_workflow`、`editor_workflow_list` / `_get` / `_create` / `_save` / `_graph_edit` |
| 调试运行 | `editor_debug_run_start` / `_stop` / `_status` / `_set_ui_visible` / `_set_paused` / `_step`（暂停游戏逻辑/逐帧运行） |
| 游戏输入交互（调试运行） | `editor_game_input_key`（`down`/`up`/`tap` + `hold_frames`/`wait_frames`）、`editor_game_input_mouse`（移动 `x,y` / 按键 `button`+`action` / 滚轮 `wheel_x,wheel_y`）、`editor_game_input_gamepad`（虚拟手柄按键/摇杆/扳机）、`editor_game_input_get`、`editor_game_input_reset` |
| 日志 / 编译错误 / Panic / 诊断 | `editor_log_query`、`editor_compile_error_query`、`editor_panic_query`、`editor_diagnostics_get` |
| 截图 / 窗口几何 | `editor_viewport_screenshot`（世界视口）、`editor_screen_screenshot`（窗口画面：调试运行的游戏画面或编辑器界面）、`editor_window_list`、`editor_window_set_geometry` |
| 任意引擎 API / 批量操作 | `woolang_repl_open` → `woolang_repl_eval` → `woolang_repl_close`；见 [references/repl.md](references/repl.md) |

**按设计不提供 MCP 工具**：新建/切换项目（编辑器界面操作）、导出项目（编辑器导出向导手动执行）、用系统资源管理器或外部程序打开资源、退出编辑器，以及图片/模型/音频/字体素材的上传或导入（这类文件需用户自行放进项目目录；`editor_resource_create` 只生成模板文本资产）。不要编造这些工具。

## 引擎核心速记

- **ECS**：实体只是组件集合，没有固有身份；组件是纯数据；系统每帧通过*切片*（必须包含 / 可有可无 / 多选一 / 排除）筛选实体。**结构变更**（增删实体/组件/系统、启用停用）在下一帧开始生效；组件成员读写即时生效。普通实体句柄只在当帧有效（预制体句柄持久）。
- **世界**：属于且仅属于一个宇宙；系统实例按世界绑定；世界创建后默认停用，先装系统、建实体，再 `set_enable(true)`。渲染系统也是世界里的普通系统——内置 `Graphic::UnlitGraphicPipelineSystem`、`Graphic::DeferLight2DGraphicPipelineSystem`、`Graphic::UserInterfaceGraphicPipelineSystem`；世界空间渲染通常只装 Unlit 与 DeferLight2D 之一，否则同一批实体被画两次。
- **新建世界默认系统**（`editor_world_create`）：**常驻系统**（`always`）为 `Graphic::UnlitGraphicPipelineSystem`、`Translation::TranslationUpdatingSystem`、`Particle::ParticleSystem`——编辑器中就立即启用，开始调试运行/导出时继续工作；**启动系统**（`play`）为 `Animation::AnimatorSystem`、`Audio::AudioUpdatingSystem`——仅点击开始调试运行或导出游戏启动时才装载。并重建一个调试摄像机实体（带 `Editor::Invisible`，不显示、不保存）。
- **变换**：`Transform` 拆成小件——输入 `LocalPosition` / `LocalRotation` / `LocalScale`；根/子标记 `LocalToWorld` / `LocalToParent`；父锚点 `Anchor`；输出 `Translation`（每帧结算）。实体要带 `Transform::Translation` 和 `LocalToWorld` 或 `LocalToParent` 之一，`Translation` 才会更新，也才能参与渲染。
- **更新阶段**：1 `PRE_UPDATE!` → 2 内置状态（动画、虚拟手柄、瓦片）→ 3 `UPDATE!` → 4 变换结算 + UI 布局 → 5 2D 物理 → 6 `LATE_UPDATE!` → 7 提交（`object2world` 矩阵、粒子、音频）→ 8 图形（渲染管线）。脚本系统只能用 1/3/6；同阶段系统并行执行（Release），不要依赖同阶段顺序。
- **渲染组合**：世界空间渲染体至少 `Transform::Translation + Renderer::Shape + Renderer::Shaders`，常用 `Renderer::Textures2D`（纹理通道）、`Renderer::UVTransform`（UV 平铺/偏移）、`Renderer::Color`、`Renderer::Rendqueue`。摄像机需要 `Transform::Translation + Camera::Projection + (Camera::OrthoProjection | Camera::PerspectiveProjection)`（投影组件恰好一个）；`Camera::Clear`、`Camera::Viewport`、`Camera::FrustumCulling` 可选。引擎没有独立材质资源：材质即着色器列表、纹理通道与颜色的组合。
- **2D 光照**：世界系统换成 `Graphic::DeferLight2DGraphicPipelineSystem`（位于 Unlit 的位置），摄像机加 `Light2D::CameraPostPass` 并用合成着色器（`CameraDefer2DPass.shader`），场景物体用 `Forward2D*.shader`，光源实体由预设创建。
- **UI**：`UserInterface::Element` 布局输入，`UserInterface::WorldLayout` 由系统生成（未挂则不参与布局与渲染），元素需 `Renderer::Shaders`；文本再加 `UserInterface::Text`；UI 用独立 UI 管线并按摄像机绘制，建议单独世界。没有内置 Button/点击事件：ToWoo 脚本用 `UserInterface::MouseOn.is_mouse_on`（上一帧命中结果）加自己保存的上一帧 `input::mousedown` 状态做边沿检测；C++ 模块可用 `jeecs::input::first_down` 等辅助宏。`UserInterface` 不支持文本输入/焦点/IME；当前只能在万不得已时临时用 `je::gui`（允许 import，需自己 `je::gui::launch_coroutine`）弹 ImGui 窗口兜底，**不推荐在游戏项目中常规使用 `je::gui`**（后续会有正式输入支持）。
- **多世界与场景切换**：可同时运行/渲染多个世界。加载世界用 `builtin::gaming::Loading::World::load(u, path)`（返回 `result<world,string>`；**新世界默认停用**，需 `w->set_enable(true)`）或 `async!` 的 `loadAsync(u, path)`（关卡/地图切换推荐：放在常驻的加载/过渡场景里，在 `UPDATE!` 每帧 `dispatch()` 轮询，完成后启用新世界并关闭旧世界/自身）。常驻的 UI/加载场景加载一次后用 `w->set_enable(false/true)` 控制显隐，配合半透明过渡。跨世界共享数据（分数/血量/异步加载句柄等）用 `pkg::singleton`（label 全局唯一、同 label 同类型，勿滥用；编辑器进程内跨调试运行保留，用后消费/清除）。导出向导可勾选多个启动世界，导出后同时加载启用、并行运行；同屏叠放按摄像机 `Renderer::Rendqueue` 排序，上层覆盖相机不要挂 `Camera::Clear`（会清掉下层画面）。详见 [references/scripting.md](references/scripting.md)。
- **运行时显示/隐藏与停用**：引擎只提供世界级 `w->set_enable(bool)`。隐藏 UI 元素：移除 `UserInterface::WorldLayout`（无状态的必要组件，下一帧生效；重新添加即恢复），或把元素移出屏幕。停用敌人等玩法逻辑：从系统切片所需组件里移除一个必要组件，或用组件成员开关字段（项目内统一风格）。
- **运行时窗口**：`je::input::set_window_size(w, h)`（窗口坐标）、`set_framebuffer_size(w, h)`（帧缓冲像素分辨率，后端按平台像素比换算窗口尺寸）、`set_window_state(windowstate::WINDOWED/MAXIMIZED/MINIMIZED/FULLSCREEN/FULLSCREEN_NATIVE)`、`set_window_title(text)`；`screensize()` / `framebuffer_size()` 分别查询画面逻辑尺寸与屏幕缓冲区像素尺寸。切换后引擎自动适配 UI 布局、输入坐标与相机像素尺寸；高 DPI（如 macOS Retina）下窗口坐标与帧缓冲像素不同，勿混用。
- **摄像机与渲染**：世界必须有自己的真实摄像机实体（`Transform::Translation` + `Camera::Projection` + 恰好一种 `OrthoProjection`/`PerspectiveProjection`）才会渲染；没有摄像机的世界不绘制。编辑器的调试摄像机带 `Editor::Invisible` 与 `Camera::RendToFramebuffer`（未设帧缓冲，渲染跳过），只用于编辑态视口漫游，不存档、不导出、不参与调试运行/游戏画面。引擎没有内置相机跟随/过场逻辑，自行写系统；`OrthoProjection::scale` 默认 1（可视高度 = 10/scale），无固定推荐值，按画面调整。
- **动画能力边界**：`Animation` 系统只驱动组件成员与着色器 uniform；模型导入会保留骨骼索引/权重与骨骼表，但引擎**当前没有打通骨骼蒙皮/骨骼动画**。动画事件只携带事件名与触发时刻，不带参数负载。
- **PNG 精灵与着色器**：二值透明（只有全透明/不透明像素）用非 Blend 的 `Unlit.shader`（`alphatest` 丢弃透明像素、写深度）；含半透明像素用 `UnlitBlend.shader` 并给实体设 `Renderer::Rendqueue`（推荐 3000+，排在不透明物体之后）。非 UI 前后遮挡用 z 深度，UI 叠放排序用 `Renderer::Rendqueue`。图片默认 sRGB 贴图；法线/遮罩等非颜色纹理用 `editor_texture_properties_set(path, color_space="linear")`。
- **脚本**：`.je4component.wo`（文件名即组件名）用 `component! { 字段: 类型, }`；成员类型没有裸 `int`，整数用 `int32` 等。`.je4system.wo`（文件名即系统名）必须提供 `extern func create/close`，在 `PRE_UPDATE!` / `UPDATE!` / `LATE_UPDATE!` 阶段块内用 `system!`（组件切片筛选实体）与 `work!`（每帧一次）。**隐式变量**：`system!` 函数体内可直接使用 `e`（当前切片命中的实体）与 `context`（`create` 返回的系统上下文）；`work!` 函数体内可直接使用 `context`——不需要也不需要在参数表里声明它们。状态一律放 `Context` 里经 `context` 读写，**不要用脚本全局变量保存系统状态**：全局变量被同一系统类型的所有实例共享，脚本热重载/再次调试时还可能残留上一次运行的值。**系统应保持无状态/弱状态**：调试运行中允许热更新脚本，重载时世界的实体与组件数据（含运行期生成的实体）会保存保留，但系统实例与 `Context` 会按新脚本重新创建；重要游戏状态放组件里。**实体来源**：场景实体在编辑态用 `editor_entity_create*` 创建（不要在系统脚本里用大段 `w->add_entity([...])` 硬编码组件搭场景，也不要用 `create_selector`/手动遍历取实体——`create_selector` 是编辑器内部高级用法），系统用 `system!` 的组件切片筛选。**运行时动态生成**（子弹/敌人/掉落物）：用预设体 `.je4entity`——`JEGaming::Loading::Entity::loadPrefab(w, path)` 载入为持久预制体模板（句柄可跨帧存 `Context`）再 `w->instance(prefab)` 实例化，或 `load(w, path)` 直接创建实体（见 [references/scripting.md](references/scripting.md)）。尤其不要在 `create` 里创建或查询实体——热重载/恢复时系统 `create` 与实体重建同帧执行，而实体创建要到下一帧才进入可见集合。组件成员通过 `->get` / `->set(v)` 读写。
- **脚本库**：`import je;` 提供日志（`log/logerr/...`）、时间（`deltatime` 仅系统更新函数内可用）、文件读取（`file::readall`）；`je::ecs` 宇宙/世界/实体；`je::input` 输入；`je::graphic` 资源；`je::animation`、`je::audio`、`je::tilemap`、`je::unsafe`、`je::typeinfo`；`je::towoo` 成员访问、数学类型与 `component!`/`system!` 宏。第三方 Woolang 包用 `import pkg::std;` 等。
- **着色器**：`.shader` 也是 Woolang 脚本（不是 GLSL/HLSL）：必须 `import je::shader;` 与 `import pkg::woshader;`，用 `SHARED`/`ZTEST`/`ZWRITE`/`BLEND`/`CULL` 状态声明和 `WOSHADER_VERTEX_IN!`/`WOSHADER_VERTEX_TO_FRAGMENT!`/`WOSHADER_FRAGMENT_OUT!`/`WOSHADER_UNIFORM!` 等宏写顶点/片元函数；加载时由引擎翻译成 DX11/OpenGL/GLES/WebGL/Vulkan/Metal 各后端代码。内置着色器在 `!/builtin/shader/`，项目通常在 `@/resource/shader/`；修改或新增后用 `editor_shader_update(path?)` 失效缓存并重载（保留用户 uniform），编译失败用 `editor_compile_error_query` 查看。详见 [references/engine-render.md](references/engine-render.md)。
- **资产与缓存**：图片纹理、`.shader`、`.je4animation`、`.je4tileset`、`.je4tilemap` 运行时读取同目录 `<源文件>.je4cache`；缺失或源变化时自动重建，对使用者透明。导出项目只打包缓存；编辑器导出向导同时预生成全部缓存。`.je4cache` 文件、`.je4texture`/`.je4audio` 是由引擎与工具管理的伴生文件，不要手改。

## 常见陷阱

- **句柄/ EUID 过期**：保存未保存世界后句柄从 `session:<n>` 变为 `@/` 路径；`world_save_as` 也会换句柄；`editor_types_reload`、`editor_towoo_recompile`、debug 模块构建会冻结并重建世界，未保存世界的 `session:<n>` 句柄变化；`editor_debug_run_stop` 重建世界；资源重命名/移动已打开的 `.je4world` 会重定向句柄。完成后一律重新 `editor_world_list`。`editor_world_rename` 不改句柄，但会立即标记 `dirty=true`（无撤销记录），下一次保存才把新名称写入 `.je4world` 的 `name` 字段。
- **忙碌守卫与热更新**：直接编辑世界/实体/组件/材质/预设体/世界系统的工具在冻结/恢复过渡与调试运行停止过渡期间返回 `isError: true`；**调试运行中允许直接编辑运行期临时世界**（运行期世界一律使用 `session:<n>` 句柄，同一路径可打开多个实例；`editor_world_create/open` 在调试运行中创建的也是运行期临时世界；保存/另存/重命名运行期临时视口仍拒绝，停止调试运行后运行期改动丢弃）。资源写入与热更新工具（`editor_resource_create`、`editor_shader_update`、`editor_types_reload`、`editor_towoo_register`、`editor_towoo_rescan`、`editor_towoo_recompile`、模块构建/创建、动画/瓦片/图集/Workflow/属性/视口写工具）在冻结/恢复过渡期间拒绝，调试运行中允许；涉及热更新/重建时结果带 `warning` 字段并在文本追加“注意：…”，提示组件数据会保留但系统实例与 `Context` 会重建。写操作成功结果的 `structuredContent` 带定位字段（实体/组件/材质/预设体/视口工具含 `euid`/`child_euid`、`world`，批量创建含 `euids`）与 `effect`（`applied` / `next_frame` / `freeze_rebuild`）及 `effect_note`，文本末尾也会追加“生效时机：…”，据此判断是否需要重新查询或注意未保存世界句柄变化；不要从中文文本正则抠 EUID。
- **工具失败层次与部分成功**：协议错误（JSON-RPC 错误，如缺少参数/类型不符）与工具执行失败（结果 `isError: true`，带中文原因）不同。`editor_component_set_members` 先整体校验全部成员，任一校验失败则不写入任何成员，失败响应带结构化 `applied=[]`、`failed=[{index,member,error}]`；校验通过后逐项提交独立撤销动作，写入阶段中途失败返回部分成功（`applied`、`results`、`failed`）。失败先按响应字段与读回状态判断，不盲目重放。
- **幂等操作**：`editor_world_system_add/remove/move`、`editor_component_add`、`editor_component_add_preset` 传 `idempotent=true` 时目标状态已满足不报错，返回成功、`changed=false` 与 `already_present` / `already_absent` / `already_in_group`；缺省 `false` 时重复操作报错（错误信息提示可传 `idempotent=true`）。
- **撤销边界**：世界/实体/组件/材质/预设体关联/世界系统/撤销重做走 Practice 可撤销动作，可用 `editor_world_undo` / `editor_world_redo`。资源文件读写、`.je4texture`/`.je4audio` 属性写盘、预制体文件本体写入、ToWoo 脚本编译、音频总线设置、动画/瓦片的结构性修改（图层、尺寸、逐格属性、图集编辑；动画仅动作级操作不可撤销）**不可撤销**；工具描述为准。
- **`editor_resource_create` 只生成模板，`overwrite=true` 会清空已有 ToWoo 脚本**：`towoo_component` / `towoo_system` / `shader` / `physics_config` 等只复制模板；编辑其内容需用文件工具或 REPL 写盘。**文件工具直接写好 `.je4component.wo` / `.je4system.wo` 后不会被自动发现**：用 `editor_towoo_register(path)` 注册单个文件（不修改文件内容；未注册则注册，同路径已注册则重新编译），或用 `editor_towoo_rescan()` 扫描项目内全部未注册脚本（先组件后系统）；也可 `editor_resource_create(..., register_only=true)` 仅注册已有脚本。**不要**用 `editor_resource_create(..., overwrite=true)` 来注册已有脚本——它会把脚本清空成空白模板。`editor_towoo_recompile()` 只重编译已注册脚本，不会发现新文件；脚本改完后可用它强制全重编译（或等自动检测，但结构调整后必须强制）。`editor_towoo_list()` 返回每个已注册项的 `kind`、`status`（`ok`/`failed`/`stale`/`pending`）、`last_compile_time_ms`（Unix 毫秒）；编译错误用 `editor_compile_error_query` 查看摘要。
- **REPL 求值**：分号结尾的语句只执行不回显；要取值，单独提交一个结尾不带分号的表达式；语句后直接跟表达式会判为 `incomplete` 且整段不执行；表达式后接语句是编译错误。`println` 输出不回到模型。死循环/重计算会冻结编辑器。
- **颜色空间**：组件与 color uniform 中的颜色按**线性**空间保存（`Renderer::Color`、着色器 color uniform 等），编辑器取色器显示 sRGB。通过 MCP 写颜色优先传 sRGB，不要手算线性值：sRGB 标记对象 `{"srgb": [3,5,14]}`（RGB 任一分量 >1 时按 0..255，否则按 0..1；alpha 省略为 1、>1 时按 0..255）或十六进制字符串 `"#03050E"` / `"#03050E80"`，工具会自动转换到线性；也可传 3/4 个线性数值数组（公式 `c <= 0.04045 ? c/12.92 : ((c + 0.055) / 1.055)^2.4`；如 rgb(3,5,14) → 线性 `[0.00091, 0.00152, 0.00439, 1]`，sRGB 0.5 ≈ 线性 0.214）。`editor_entity_get` 的 color 成员与材质摘要里的 color uniform 附带 `srgb_value` / `srgb_hex` 预览。
- **不要手改缓存**：`.je4cache`、`resource/editor/types.wo`/`editor.wo` 的加载由编辑器管理；改完这两份类型扩展脚本后调 `editor_types_reload`（会冻结世界、重建视口，未保存世界句柄变化）。
- **Two projections / two pipelines**：摄像机同时挂正交与透视投射会按正交处理；一个世界同时装 Unlit 与 DeferLight2D 会重复绘制。2D 光照摄像机只挂 `CameraPostPass` 而没有合成着色器时屏幕上看不到内容。**2D 光照默认偏暗**：默认 `Light2D::Gain.gain = 1`、1×1 光源 quad 时几乎全黑——把 `gain` 提到 10~12、放大光源 `LocalScale`（覆盖 quad 即光照范围）、光源放在物体前方（z 比物体小 1~3），远离光源的物体用 `Forward2DMonoSelfGlowing.shader`（详见 [references/engine-render.md](references/engine-render.md) 2D 光照节）。
- **截图与分辨率**：`editor_viewport_screenshot` 截的是世界视口的调试相机 framebuffer（场景、网格、gizmo），不含调试运行画面与 ImGui；它会自动激活目标世界的视口标签页（停靠在后台的非聚焦世界没有帧缓冲）。视口 framebuffer 只在面板尺寸连续稳定 30 帧后重建；新建/打开世界或布局刚变化后立刻截图可能得到旧的初始小分辨率画面（如 440×134），稍等再截。**调试运行的游戏画面（含游戏 UI）与编辑器界面本身用 `editor_screen_screenshot`**：截取下一个被渲染的帧呈递到窗口的完整画面，尺寸即窗口客户区，窗口最小化时不截取；调试运行默认沉浸、截到的是纯游戏画面，`editor_debug_run_set_ui_visible(true)` 后再截可带上编辑器界面。UI 文本按窗口分辨率排版、绘制时按目标缩放，小视口里文字极小属正常；验证 UI 外观以调试运行后的屏幕截图为准。
- **脚本切片严格匹配**：`system!` 所需的组件实体缺一个就不会进入该 system（静默不执行）；写完切片对照 `editor_entity_get` 补齐组件（如运动系统需要 `Physics2D::LinearVelocity`）。
- **系统上下文与实体来源**：`system!` 体内隐式 `e`/`context`、`work!` 体内隐式 `context` 可直接使用；系统状态放 `create` 返回的 `Context` 并通过 `context` 读写，不要用脚本全局变量（同类型实例共享且热重载后可能残留旧值）。系统应保持无状态/弱状态：调试运行中允许热更新，实体与组件数据（含运行期生成的实体）会保存保留，但系统实例与 `Context` 会重建，重要游戏状态存组件。场景实体用 `editor_entity_create*` 或预设体实例创建，系统用 `system!` 切片筛选；运行时动态生成用 `.je4entity` + `Loading::Entity::loadPrefab`/`load` + `w->instance(prefab)`，不要用大段 `add_entity([...])` 或 `create_selector`；`create` 在恢复/热重载同帧执行，早于新实体下一帧进入 ECS，`create` 里查询新实体拿不到。
- **UI 布局与文本**：`UserInterface::Element` 的 `anchor`/`pivot` 是位掩码（`LEFT=1 RIGHT=2 TOP=4 BOTTOM=8`，0=`CENTER`），MCP 可直接传/读可读名（`LEFT_TOP`、`RIGHT_BOTTOM` 等）；`offset` 在显示空间 x 向右、y 向上为正，`anchor=TOP` 时向下用负 y、`anchor=BOTTOM` 时向上用正 y；`unit_kind`（`HEIGHT_UNIT`/`WIDTH_UNIT`/`PER_AXIS`）同时决定 `offset_ratio` 与 `size_ratio` 的单位一。**文本字号 = 元素解析后的高度**（`WIDTH_UNIT` 时取宽度），不是文本框高度——大 `size.y` 会放大整段文字；多行文本用 `wrap="WORD"`（或 `"NONE"`）在小字号高度下折行。`editor_entity_get` 的 `ui_layout` 提供解析后的像素矩形、单位一像素、`text.font_px` 与配置 `warnings`；`editor_world_get` 传 `include_ui=true` 时返回的 `ui` 含 UI 管线/摄像机诊断。UI 世界需要 `Graphic::UserInterfaceGraphicPipelineSystem` + `Translation::TranslationUpdatingSystem`，相机用预设「基本UI摄像机」（含 `Renderer::Rendqueue`，默认 `rend_queue=100`）；创建 UI 实体时的缺管线/缺相机/缺 Rendqueue/缺字体等警告见结构化 `warning` 与日志。
- **挂接不继承缩放**：`editor_entity_attach` 只换算/继承位置与旋转，子实体仍使用自己的 `LocalScale`（父缩放不放大子实体，也不缩放子局部位置）。
- **调试运行期间可编辑运行期世界**：`editor_world_list` 会返回各运行中世界的 `session:N`“运行编辑”世界（`runtime_editing=true`）；可用实体/组件/材质/预设体/世界系统等编辑工具直接修改（同一路径的多个运行期世界用各自 `session:N` 句柄区分），也可新建/打开运行期临时世界。停止调试运行后运行期改动全部丢弃，需要保留请在编辑态修改保存；运行期临时视口不支持保存/另存/重命名。`editor_status_get` 在调试运行中 `editable=true`、`busy=false`。运行期世界状态（HUD 文本、组件值）仍可用 `editor_entity_get` 等读取验证。
- **调试运行游戏交互**：用 `editor_game_input_key` / `editor_game_input_mouse` / `editor_game_input_gamepad` 直接向引擎部署输入（写入 `je::input::*` 读取的状态；不走 OS 事件，不影响真实光标/焦点/编辑器快捷键），不需要用 OS 级输入模拟。鼠标 `x,y` 是窗口客户区像素（左上原点，范围以 `editor_game_input_get` 的 `window_size` 为准，与屏幕截图尺寸不同时按比例换算）；`down` 会保持，需配对 `up` 或 `editor_game_input_reset`（开始/停止调试运行会自动清理）；`tap` 按下 1 帧后自动抬起，`wait_frames` 让游戏推进若干帧；鼠标移动+按键同一次给出时先移动并等一帧再按键。手柄使用 MCP 专用虚拟手柄（`MCP Virtual Gamepad`），游戏可在 `input::gamepad::get_all()`/`last()` 读取；`editor_game_input_get` 可查窗口尺寸、当前按键/鼠标/手柄状态。只影响通过 `je::input` 读输入的玩法逻辑，不会驱动不读引擎输入的第三方 UI。
- **世界系统的两组分类（按“何时启用”选组）**：`always` = **常驻系统**（编辑器中未开始调试运行也立即启用；调试运行/导出时继续工作）——渲染管线、`Translation`、`Particle`、`Tilemap` 等编辑时就要看到效果的基础系统必须放这里；`play` = **启动系统**（仅点击开始调试运行时装载，导出游戏启动时也会装载；编辑器编辑态不运行）——动画、音频更新与自定义玩法逻辑放这里。`editor_world_get` 返回 `always_systems` / `play_systems`，`editor_world_list` 给 `always_system_count` / `play_system_count`；`editor_world_system_add/remove/move` 的 `group` 取 `always`（缺省）或 `play`。**不要搞反**：把编辑器里也要工作的基础系统放进 `play` 会导致编辑器与调试时没有渲染/变换结果；也不要把会改动场景的玩法系统随意放进 `always`（编辑态就会执行）。

## 参考文档

- [references/workflow.md](references/workflow.md)：完整的 MCP 工作流、协议与连接、状态/句柄规则、错误处理与常见任务配方。**先读这一份。**
- [references/tools.md](references/tools.md)：173 个 MCP 工具的参数签名与语义速查（按领域分组，含不可撤销标注）。
- [references/repl.md](references/repl.md)：REPL 会话语义、常用 `je` API 与代码片段、通过 REPL 读写状态/文件的方法。
- [references/scripting.md](references/scripting.md)：ToWoo 组件/系统脚本、`component!`/`system!`/`work!`、类型扩展脚本、编译/热更流程。
- [references/assets-project.md](references/assets-project.md)：项目目录、资源格式/缓存、模块、导出与编辑器行为/限制。
- [references/engine-core.md](references/engine-core.md)：ECS、世界、实体、组件、系统、切片、预制体、变换、帧、宇宙、入口、数学。
- [references/engine-render.md](references/engine-render.md)：渲染、相机、着色器、纹理、网格、光照、UI、GUI、粒子、帧缓冲、射线。
- [references/engine-features.md](references/engine-features.md)：2D 物理、音频、动画、瓦片地图、输入，以及内置系统/组件速查表。
