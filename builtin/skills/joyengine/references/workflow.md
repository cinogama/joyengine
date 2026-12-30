# MCP 工作流与任务配方

本文是 JoyEngine（JoyECS）编辑器 MCP 服务的使用手册：连接方式、调用约定、状态与句柄规则、错误处理、验证循环，以及常见任务的标准步骤。工具的参数签名见 [tools.md](tools.md)。

## 1. 服务与连接

- **端点**：`http://127.0.0.1:23365/mcp`（`POST`，JSON-RPC），只绑定本机回环地址。USE `127.0.0.1` 而不是 `localhost`（后者可能先解析到 `::1`）。
- 服务随编辑器一起启动，**没有开关、没有鉴权**，只要编辑器进程在运行就存在；没有打开项目时部分工具返回“项目未打开”。
- 客户端只需把上面的 URL 配置成 HTTP MCP server。支持两代协议：旧版（`initialize` 握手，协议 2025-03-26 / 2025-06-18 / 2025-11-25）与“现代版”（`2026-07-28`，无握手，请求 `_meta` 声明协议版本与客户端能力，请求头 `MCP-Protocol-Version` / `Mcp-Method` / `Mcp-Name` 与正文一致）。客户端库通常自动处理，不要手工构造协议帧。
- 能力只有 **tools**（`tools.listChanged=false`，客户端可以缓存工具表）。**没有** resources、prompts、SSE 流、进度通知、取消机制、协议级会话；`GET` / `DELETE /mcp` 返回 405；带 `Origin` 头的请求一律 403（只面向本机进程）。
- 服务不支持 `Mcp-Name` 的 Base64 哨兵编码，工具名按原名比较（现有工具名均为 ASCII）。

### 手工验证与 REST 调试端点

三个 REST 端点与 `woolang_repl_*` 工具共用同一份会话实现，适合 curl 排障：

```sh
# 打开会话
S=$(curl -s -X POST http://127.0.0.1:23365/repl/sessions \
  | sed 's/.*"session": *"\([^"]*\)".*/\1/')
# 执行语句（不回显）
curl -s -H "Content-Type: application/json" -d '{"code":"import je;"}' \
  http://127.0.0.1:23365/repl/sessions/$S/eval
# 求值表达式（回显在 value）
curl -s -H "Content-Type: application/json" -d '{"code":"1 + 1"}' \
  http://127.0.0.1:23365/repl/sessions/$S/eval
# 关闭会话
curl -i -X DELETE http://127.0.0.1:23365/repl/sessions/$S
```

| 情形 | 状态码 |
| --- | --- |
| 打开成功 | 201 `{"session":"<句柄>"}` |
| 求值完成（不论代码是否出错） | 200，正文见 [repl.md](repl.md) |
| 正文不是 JSON 对象或缺少字符串 `code` | 400 |
| 句柄不存在或已关闭 | 404 |
| 服务正在停止 | 503 |
| 关闭成功 / 句柄不存在 | 204 / 404 |

请求正文的 `Content-Type` 必须是 `application/json`（可带 `; charset=utf-8`）；带 `Origin` 的请求返回 403。写操作前应确认正在运行的是**目标编辑器**：MCP 直接改当前打开的项目。

### 编辑器就绪条件

- 编辑器启动后先显示项目打开窗口；用户选定项目目录后编辑器切换工作目录、扫描注册 ToWoo 脚本、编译装载原生模块、加载类型扩展脚本，然后恢复上次打开的世界。全部模块编译装载成功前世界不会恢复。
- 如果 `editor_status_get` 返回 `project_ready=false`，说明项目还没打开：引导用户在编辑器界面新建或打开项目（项目根需含 `project.je4project`），完成后再重新查询状态；不要试图用 REPL 模拟切换工作目录。
- 新建项目时只生成 `resource/`（默认字体、公开着色器、`resource/editor/{editor.wo,types.wo}`）、`.gitignore` 与空的 `project.je4project`；没有默认世界，也没有示例游戏项目。
- **MCP 不提供新建/切换项目、导出项目、退出编辑器的工具**。这些必须在编辑器界面由用户操作；不要尝试用 REPL 模拟切换工作目录来“打开另一个项目”。
- 编辑器完整功能目前只在 Windows 上提供；编译 C++ 模块需要 CMake（优先环境变量 `CMAKE`，否则 `PATH`）。

## 2. 调用约定

- 每个工具返回 MCP 结果：`content` 至少一个文本块；`structuredContent` 为结构化数据（失败时没有）；`editor_viewport_screenshot` / `editor_screen_screenshot` 默认额外带 `{"type":"image","data":"<base64 PNG>","mimeType":"image/png"}` 图片块。`isError: true` 是**工具执行失败**，文本/结构化内容里通常有中文原因。
- 参数类型不符、缺少必填参数、工具名不存在属于**协议错误**（JSON-RPC 错误，例如 `-32602`），与工具执行失败不同。
- 工具在主线程上执行。需要等待编辑器落实动作的工具会逐帧让出（`yield!`），等待期间编辑器照常运行；但两次让出之间的同步代码会占住这一帧。**工具调用没有超时、没有取消、没有进度通知**；客户端断开也不会中止已入队的调用。
- **串行调用相互依赖的写操作**。不要并行修改同一世界/同一文档；工具 table 中的等待保证前一个调用返回时动作已落实，基于它的下一次读取/写入才是可靠的。
- 工具描述（`tools/list` 返回的 `description` 与 `inputSchema`）是判断参数约束和“是否可撤销”的最终依据；本 Skill 的 [tools.md](tools.md) 是精简速查。
- 写操作成功结果在 `structuredContent` 里带定位字段（实体/组件/材质/预设体/视口工具含 `euid` 或 `child_euid`、`world`；批量创建含 `euids`）与 `effect`（`applied` 已生效 / `next_frame` 下一帧生效 / `freeze_rebuild` 世界已冻结并重建完成）及 `effect_note`，文本末尾也会追加“生效时机：…”，应读取 `structuredContent` 而不是从中文文本解析；`freeze_rebuild` 操作后未保存世界的 `session:<n>` 句柄可能变化，重新 `editor_world_list`。调试运行中执行热更新/重建类操作时结果另带 `warning`（文本追加“注意：…”）：组件数据会保存保留，但系统实例与 `Context` 重建，系统需保持无状态/弱状态。需要等待实体/组件结构生效的工具（实体创建/销毁、组件增删、挂接等）已在返回前等待落实，仍可用 `editor_entity_get` 立即读回。

## 3. 状态、忙碌与句柄生命周期

### `editor_status_get` 字段

| 字段 | 含义 |
| --- | --- |
| `project_ready` | 是否已打开项目并完成初始化 |
| `worlds_frozen` / `worlds_frozen_engaged` / `worlds_freeze_transitioning` | 世界是否处于冻结流程（含过渡） |
| `debug_run_active` / `debug_run_running` / `debug_run_ui_visible` / `debug_run_paused` / `debug_run_stepping` | 调试运行活动（含停止过渡）/ 正在运行 / 运行期编辑器 UI 是否可见 / 游戏逻辑已暂停 / 正在逐帧执行 |
| `immersive` | 编辑器是否处于沉浸模式 |
| `window_count` / `world_count` / `runtime_editing_world_count` | 已注册 ImGui 窗口数 / 打开世界视口数 / 运行期临时视口数 |
| `focused_world` | 当前聚焦世界句柄（没有则为 null） |
| `busy` | `worlds_frozen || (debug_run_active && !debug_run_running)`（冻结/恢复过渡或调试运行停止过渡） |
| `editable` | `project_ready && !busy`（调试运行中为 true：可编辑 `session:<n>` 运行期临时世界） |

- 直接编辑世界/实体/组件/材质/预设体/世界系统的写工具在入口检查忙碌守卫：世界冻结/恢复过渡或调试运行停止过渡中会直接返回 `isError`（如“当前世界处于冻结/恢复流程中…”“当前正处于调试运行停止过渡中…”）。**调试运行中（running）允许直接编辑运行期临时世界**（使用 `session:<n>` 句柄；同一路径的多个世界实例各自唯一），也允许 `editor_world_create/open` 新建/打开运行期临时世界；保存/另存/重命名运行期临时视口仍不支持，停止调试运行后运行期改动丢弃。资源写入与热更新工具（`editor_resource_*`、`editor_shader_update`、`editor_types_reload`、`editor_towoo_recompile`、属性/动画/瓦片/图集/Workflow/模块/视口写工具）在冻结/恢复过渡期间拒绝，**调试运行中允许**（涉及热更新/重建会返回 `warning` 提示）。不要盲目重试：先重新 `editor_status_get` 确认；冻结过渡会在几帧内结束。
- 只读工具在忙碌时一般仍可用，但只读数据可能处于过渡态（如世界即将重建）。

### 对象标识

| 对象 | 标识 | 说明 |
| --- | --- | --- |
| 世界 | `world` 句柄 | 编辑态已保存世界为 `@/` 运行时路径；未保存世界与**调试运行中的所有世界（包括同路径多个实例）**为唯一会话句柄 `session:<n>`（视口首次被工具访问时分配，本次编辑器会话内稳定，世界关闭即失效）。调试运行中路径不再作为句柄（实体 ID/句柄解析不会把同路径世界混为一谈）；世界工具也接受 `@/` / `!/` 路径（仅编辑态唯一匹配）或直接传项目内/绝对路径。未知或歧义句柄返回 `isError` |
| 实体 | `euid`（整数） | 调试 EUID，由 `Editor::EntityId` 组件提供；`editor_entity_*`、`editor_component_*`、`editor_material_*`、`editor_prefab_*`、`editor_viewport_select` 等都用它定位。没有 EUID 的实体不列出。工具内不跨 `yield!` 持有实体句柄，每次都重新按 EUID 查询 |
| 资源 | 路径 | 输入接受 `@/`（项目根，缺省）、`!/`（宿主数据目录，`builtin/` 等）及绝对/相对路径；`editor_resource_list` 返回的 `path` 归一为 `@/` 或 `!/`（项目外/宿主外为绝对路径） |
| 世界句柄的例外 | 运行期临时视口 | 调试运行期间可能有 `runtime_editing=true` 的临时视口，保存在运行结束时会连同改动一起丢弃 |

### 句柄/EUID 变化规则

| 操作 | 影响 |
| --- | --- |
| `editor_world_create`、`editor_world_open` | 返回新句柄 |
| `editor_world_save(world, path=...)`（未保存世界） | 保存成功后视口绑定该路径，句柄从 `session:<n>` 变为 `@/` 路径 |
| `editor_world_save_as(world, path)` | 以新路径重建视口，返回新句柄（通常为新 `@/` 路径） |
| `editor_world_save(world)`（已保存世界） | 句柄不变（脏标记清除） |
| `editor_world_rename(world, name)` | **只改显示名，句柄不变**（重建视口但保留路径、世界实例、未保存修改与历史）；重命名立即标记 `dirty=true`（无撤销记录），下一次 `editor_world_save` 会把新名字写入 `.je4world` 的 `name` 字段并清除 dirty；名称未变化时幂等成功（`renamed=false`）；运行期临时视口拒绝 |
| `editor_world_close(world)` | 句柄失效；有未保存修改时须 `discard=true` |
| `editor_resource_rename` / `editor_resource_move` 作用于已打开的 `.je4world` | 视口路径被重定向，句柄随新路径变化 |
| `editor_types_reload`、`editor_towoo_recompile`、`editor_module_build(config=debug)` 成功（以及 `editor_module_create` / `editor_module_type_create` 默认 `build=true` 的构建） | 冻结世界、重建视口与世界：已保存世界恢复原 `@/` 句柄，**未保存世界的 `session:<n>` 句柄会变化** |
| `editor_debug_run_start` / `editor_debug_run_stop` | 开始：世界快照、暂停、关闭常规视口并进入调试，运行期世界改由 `session:<n>` 临时编辑视口承载（已保存世界的 `@/` 句柄变为 session 句柄）；停止：关闭全部运行期世界并用快照重建视口——运行期改动全部丢弃，编辑态 `@/` 句柄恢复、未保存世界 `session:<n>` 可能变化。运行期同一路径可同时存在多个世界实例，各自独立 session 句柄；暂停/逐帧用 `editor_debug_run_set_paused` / `editor_debug_run_step`，不改变句柄 |
| 实体销毁 / 重建 | EUID 失效或重新分配；冻结/调试运行恢复后要重新 `editor_entity_list` 取 EUID |

**规则：任何可能改变句柄/EUID 的工具返回后，重新用 `editor_world_list` / `editor_entity_list` 获取最新标识，不要复用旧值。**

### 未保存修改（dirty）与保存

- `editor_world_list` 返回每个世界的 `dirty`、`can_undo` / `can_redo`、`selected_euid`；`editor_world_get` 另外给出 `always_systems`（常驻系统：编辑器编辑态即启用，调试运行/导出继续工作）、`play_systems`（启动系统：仅点击开始调试运行或导出游戏启动时装载）、`editor.camera`/`gizmo`；缺省不遍历实体，需要关键渲染/UI/相机实体概要时传 `include_key_entities=true`（返回 `key_entities`）。
- **系统分组不会自动判断，`editor_world_system_add/move` 必须按语义选 `group`**：`always`（常驻系统，缺省）用于编辑器中就要工作的基础系统（渲染管线、`Translation`、`Particle`、`Tilemap` 等）；`play`（启动系统）用于只在开始调试运行/导出游戏时装载的系统（`AnimatorSystem`、`AudioUpdatingSystem`、自定义玩法逻辑等）。不确定时先看 `editor_world_get` 现有 `always_systems` 与 `play_systems`；把渲染/变换系统放进 `play` 会导致编辑器与调试时看不到渲染结果。重复 add/remove/move 可传 `idempotent=true` 幂等成功：目标状态已满足时不报错，返回 `changed=false` 与 `already_present` / `already_absent` / `already_in_group`；缺省 `false` 时重复操作报错（错误信息会提示可传 `idempotent=true`）。
- 保存：
  - 已保存世界：`editor_world_save(world)`；传不同 `path` 会报错（另存请用 `editor_world_save_as`）。
  - 未保存世界：`editor_world_save(world, path="@/xxx.je4world")`；目标已存在会拒绝（用 `save_as` + `overwrite=true` 或换路径）。
  - 全部保存：`editor_world_save_all()`，结果列出 `saved` 数、`failed`（含原因）与 `unsaved`（没有路径的世界，需逐个指定 `path`）。
- 保存被拒绝的情形：冻结/恢复过渡、调试运行停止过渡、运行期临时视口（调试运行中全部世界都是运行期临时视口，不能保存/另存/重命名；需保留改动请停止调试运行后在编辑态修改并保存）。
- 关闭未保存世界：必须 `discard=true` 才会关闭，否则返回错误（不弹窗确认）。

## 4. 数据约定

### 资源路径

- `@/` = 运行时路径：编辑器中即项目根目录（`editor_project_get` 返回 `project_root` 与 `runtime_path`）；导出后为可执行文件目录。
- `!/` = 宿主数据目录：编辑器可执行文件所在目录（其中 `builtin/` 是引擎内置内容，例如 `!/builtin/shader/Unlit.shader`）。
- 读取优先级：真实文件优先，找不到才查默认资源镜像（fimg）；镜像键不做路径规范化，使用 `/` 分隔并保持干净的 `@/` / `!/` 前缀。
- `editor_resource_list` 默认隐藏以 `.` 开头的名称与 `.je4cache` / `.je4texture` / `.je4audio` / `.je4project`，并在源文件条目上给出 `satellites`。`include_hidden=true` 才显示隐藏项。
- 资源写工具（`editor_resource_mkdir/rename/move/delete/create`）只允许操作项目目录（`workpath()`）内的路径；删除 `.je4module` 目录需要 `force=true`。
- **资源摆放约定（推荐）**：一类世界一个目录（如 `@/MainWorld/`），世界实例平铺其内；世界专属脚本/预制体/贴图/音频/着色器/字体放世界目录的 `script/`、`prefab/`、`texture/`、`audio/`、`shader/`、`font/` 子目录；跨世界共享的放 `@/resource/...`（详见 [assets-project.md](assets-project.md#项目文件摆放约定推荐)）。引擎/编辑器对其它路径无硬性要求，但不要用 `.` 开头的目录或项目外路径。
- **没有素材导入工具**：图片/模型/音频/字体需用户自行放进项目目录（`editor_resource_create` 只生成文本/模板资产；不要用 REPL 写二进制素材）。

### 动态成员值（`value: dynamic`）

`editor_component_set_member(s)`、`editor_material_set_uniform`、动画关键帧等接受 JSON 值，按成员/轨道/uniform 的类型校验并转换：

| 组件/成员类型 | JSON 值 |
| --- | --- |
| `bool` | JSON 布尔 |
| 整数（`int8`…`int64` / 枚举） | JSON 整数 |
| 浮点（`float` / `real`） | JSON 数值 |
| `string` / `uuid` / `file_resource` | JSON 字符串 |
| `vec2` / `vec3` / `vec4` / `quat` / 扁平数组结构（如 `ivec2`、Range `shape` 等） | JSON 数值数组 |
| `color` | 推荐 sRGB 标记对象 `{"srgb": [r,g,b]}` / `{"srgb": [r,g,b,a]}` 或十六进制字符串 `"#RRGGBB"` / `"#RRGGBBAA"`（自动转线性）；也可传 3/4 个**线性**数值数组（旧行为） |
| UI 枚举 | `UserInterface::Element.anchor/pivot` 与 `UserInterface::Text.alignment` 可传可读对齐名（`CENTER`，或 `LEFT`/`RIGHT`/`TOP`/`BOTTOM` 以 `_` 组合，如 `LEFT_TOP`、`RIGHT_BOTTOM`）或整数位掩码（`LEFT=1 RIGHT=2 TOP=4 BOTTOM=8`）；`UserInterface::Element.unit_kind` 可传 `HEIGHT_UNIT`/`WIDTH_UNIT`/`PER_AXIS` 或 0..2；`UserInterface::Text.wrap` 可传 `NONE`/`WORD` 或 0/1。`editor_entity_get` 对已知 UI 枚举同时返回 `value_name` |
| 枚举 | 通常用整数；部分新工具用受控字符串（如动画 `loop`/`interp`、瓦片 `kind`/阴影模式），以工具描述为准 |

- `editor_entity_get` 的成员同时返回 `serialized`（`dynamic_parser` 序列化原文）与 `value`（按类型解码的 JSON），文本内容也会逐成员列出“成员名 (类型) = 序列化值”；`include_members=false` 可只看组件类型清单。个别自定义脚本类型（如 `Animation::Animator::animation_binding`）的 `value` 就是其序列化文本解析出的 JSON（例如 `[path, action]`）；**写之前先读一次看结构**。
- 类型不符会返回明确错误；枚举成员若不确定合法值，读一次默认值/现有值对照，或查 `builtin/script/types.wo` / `editor_type_get`。
- **颜色空间**：组件与 color uniform 中的颜色按**线性**空间保存；编辑器取色器显示 sRGB。MCP 写颜色时**优先用 sRGB 标记**：`{"srgb": [3,5,14]}`（RGB 任一分量 >1 时按 0..255 解释，否则按 0..1 归一化；alpha 省略为 1、>1 时按 0..255）或 `"#03050E"` / `"#03050E80"`，工具自动转线性；也兼容直接传线性 `[r,g,b,(a)]`。手动转换公式（每通道）：`c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055)^2.4`；示例：rgb(3,5,14) → 线性 `[0.00091, 0.00152, 0.00439, 1]`，sRGB 0.5 ≈ 线性 0.214。`editor_entity_get` 的 color 成员与 shader color uniform 返回 `srgb_value`（0..1 RGBA）与 `srgb_hex` 预览；`editor_component_set_member(s)` 的 color 结果也附新值的 sRGB 预览。

### 变换与旋转

- `editor_entity_set_transform`：`position` 默认按**局部**空间填写；`space="world"` 时按世界坐标换算到父局部空间（`rotation` 对挂接了父实体的实体不支持 world 空间，`scale` 始终局部）。
- `rotation` 接受两种形式：四元数 `[x, y, z, w]`（4 个元素）或欧拉角 `[yaw, pitch, roll]`（3 个元素，单位度）。`editor_entity_get` / `editor_world_get` 同时返回四元数 `rotation` 与 `rotation_euler_deg`。
- 实体的世界变换需要组件完整：`Transform::Translation` + `Transform::LocalToWorld`（根）或 `Transform::LocalToParent`（子）。挂接/解除挂接用 `editor_entity_attach` / `editor_entity_detach`（保持世界位置，自动补 `LocalToParent` / `Anchor`、移除/补回 `LocalToWorld`）。
- 挂接后子实体**不继承父实体的缩放**（`local_scale = 子自己的 LocalScale`，父缩放也不放大子局部位置；世界位置/旋转按父世界旋转与位置继承）。需要子实体与父同比例缩放时手动设置 `Transform::LocalScale`。
- 父子层级通过 `Transform::Anchor`（父的 uuid）与 `Transform::LocalToParent::parent_uid`（子的引用）表达，而不是实体句柄。

### 路径与命名

- 类型名、组件成员名区分大小写并用 `::` 命名空间：`Transform::LocalPosition`、`Renderer::Shaders`、`Camera::Projection`、`Physics2D::Collider::Box`。写之前用 `editor_type_list(kind="component")` / `editor_type_get(name)` 验证。
- 预设名（`editor_entity_create_preset` 的 `preset`）：传入 `editor_entity_presets_list` 返回的 `menu_label`（最稳妥），或唯一的 `entity_name`。例如“基本渲染实体”“带2D阴影的基本渲染实体”“摄像机（透视）”“摄像机（平行）”“基本UI摄像机”“基本UI”“基本UI文本”“粒子发射器”“2D光源（点）”“物理场景配置”“音源”“音频监听器”“混响房间”“音频门洞”等。预设会按表写入默认着色器与默认成员初值（`default_members`：如「基本UI摄像机」设 `Renderer::Rendqueue.rend_queue=100`，「基本UI文本」设默认字体）。
- 常用组件组合名（`editor_component_add_preset` 的 `preset`，可选 `group` 消歧）：如“一般变换”“UI变换”“基本渲染”“UI文本”“动画播放器”“粒子发射器”“点光源”“范围光源”“平行光源”“常用阴影”“透视相机”“正交相机”“UI摄像机”“仅UI投影”“光照后处理”“静态刚体”“静态网格刚体”“动力学刚体”“高速动力学”“运动学刚体”“触发器”“物理场景”“音源”“音频监听器”“声音遮挡”“混响房间”“音频门洞”。**以 `editor_entity_presets_list` 的实时结果为准**。

## 5. 写入、撤销与并发

- 结构化编辑实体/组件/材质/预制体关联/世界系统的动作走 Practice：可 `editor_world_undo(world)` / `editor_world_redo(world)`，每次动作等待落实。`editor_world_history_get(world)` 返回 `history_length`、`history_index`、`pending_operations` 与每条 `entries`（`index`、`description`、`applied`）。
- **不可撤销**（工具描述会注明）：资源文件读写（mkdir/rename/move/delete/create）、`.je4texture` / `.je4audio` 属性写盘、预制体文件本体写入（`editor_prefab_save/update/update_data` 的文件部分；关联动作可撤销）、ToWoo 编译与 `editor_towoo_recompile`、`editor_types_reload`、模块构建、音频总线设置、Workflow 的原始图写盘、动画的动作级操作与瓦片地图的结构性/逐格属性/图集编辑（瓦片地图只有绘制笔划可撤销，动画关键帧/轨道/事件可快照撤销）。删除前确认目标，必要时先读 `editor_resource_list`。
- `editor_component_set_members` 先整体校验全部成员（组件/成员存在、JSON 值转换、成员可序列化），任一校验失败则不写入任何成员，返回 `isError` 与结构化 `applied=[]`、`failed=[{index,member,error}]`、`applied_count`/`failed_count`；校验通过后逐项提交 `ModifyComponentMember`，每个成员仍是一条独立撤销记录（不是原子事务）。写入阶段中途失败返回部分成功结果：`applied`（已应用成员名）、`results`（已完成项）、`failed` 与计数。成功返回 `applied`、`applied_count`、`results`、`failed=[]`、`failed_count=0`。
- `editor_entity_set_transform` 的 position/rotation/scale 各是一条独立撤销记录（不是原子事务）；任一失败时此前成功的部分保持生效，响应 `applied` 列出成功项。
- 一次工具调用的失败不保证没有副作用（例如写入阶段中途失败），先按响应里的 `applied`/`failed` 与读回状态决定下一步。
- 幂等操作：`editor_world_system_add/remove/move`、`editor_component_add`、`editor_component_add_preset` 传 `idempotent=true` 时，目标状态已满足不报错，返回成功、`changed=false` 及对应标记（`already_present` / `already_absent` / `already_in_group`）；缺省 `false` 时重复操作报错。批量/重试脚本建议按需开启。
- 世界重命名（`editor_world_rename`）只改显示名：以新名称重建视口后立即标记 `dirty=true`（无撤销记录），下一次 `editor_world_save` 会把新名称写入 `.je4world` 的 `name` 字段并清除 dirty；句柄不变。

## 6. 验证循环

1. **读回**：`editor_entity_get` / `editor_world_get` / `editor_world_history_get` / 对应 `editor_animation_get`、`editor_tilemap_get`、`editor_tileset_get`。
2. **日志**：`editor_log_query` 返回最近的普通引擎日志（默认最新在前），每条含 `seq`、`time`、`level`（`NORMAL`/`INFO`/`WARNING`/`ERROR`/`FATAL`）与 `message`。可用 `level`（如 `"ERROR"`）、`contains`（不区分大小写子串）、`after_seq`（增量轮询，配合响应 `latest_seq`）、`since_time`（`HH:MM:SS[.mmm]`）、`tail`（false 从最早取）、`latest_first`（false 改最早在前）、`count`（缺省 100，范围 1~10000）与 `max_message_length`（单条截断，缺省 2000）。**脚本/着色器编译失败不在普通日志流里**，用 `editor_compile_error_query` 按事件查看摘要（`files`、`error_count`、`entries` 的 `file`/`line`/`column`/`message` 首末各 3 条）；`detail=true` 返回全部错误条目与完整原始输出 `raw`（`max_chars` 截断）。资源加载失败、CMake 构建失败等仍看 `editor_log_query`。
3. **Panic**：`editor_panic_query` 返回正在展示的 Panic 窗口（`panics` 中每条有 `reason`、`function`、`file`、`line`、`code`、`trace`）。脚本 panic 后记得检查；用户关闭窗口后不再返回。
4. **视觉**：
   - `editor_viewport_camera_set(world, position=..., rotation=..., is_2d=..., light_2d=..., orthographic_scale=..., perspective_fov=...)` 调整世界视口的调试摄像机；`is_2d=true` 时切正交并归零旋转/解除鼠标锁定。
   - `editor_viewport_screenshot(world, output="@/...", include_image=true)`：先激活目标世界的视口标签页（停靠在后台的非聚焦世界没有帧缓冲，必要时等帧缓冲重建）并等待两帧后异步回读视口调试相机的离屏 framebuffer，保存 PNG（默认 `<项目>/.temp/screenshots/viewport.png`）并在 MCP 结果附带图片块。截图包含场景、世界网格与视口 gizmo，**不包含** ImGui 工具栏/面板与调试运行画面（这些用 `editor_screen_screenshot`）。
   - `editor_screen_screenshot(output="@/...", include_image=true)`：回读屏幕后备缓冲区，截取下一个被渲染的帧呈递到窗口的完整画面，保存 PNG（默认 `<项目>/.temp/screenshots/screen.png`）并在 MCP 结果附带图片块。调试运行时得到游戏画面与游戏 UI（默认沉浸模式即纯游戏画面；`editor_debug_run_set_ui_visible(true)` 后再截可带上编辑器界面），编辑态得到编辑器界面本身（面板、弹窗、世界视口）。尺寸即窗口客户区、不能裁剪缩放，窗口最小化时不截取。
   - 视口 framebuffer 只在面板尺寸连续稳定 30 帧后重建（`FRAMEBUFFER_RESIZE_SETTLE_FRAMES = 30`）。新建/打开世界或刚调整布局后立刻截图，拿到的是旧的初始小分辨率 framebuffer（如 440×134），画面被压扁/文字极小；等一小会儿（约 30+ 帧，0.5~1s）再截，或截图前先做一两次读回等待。
   - 2D 光照场景记得把 `light_2d=true` 再截图，否则看不到合成后的光照结果。
   - UI 文本按窗口分辨率排版、按截图目标缩放；小视口里看不清文字属正常，验证 UI 外观以调试运行后的 `editor_screen_screenshot` 为准（`editor_viewport_screenshot` 只截视口 framebuffer，不含调试运行画面）。
5. **调试运行**：`editor_debug_run_start()` 快照所有打开世界、暂停、把各世界 `play_systems`（启动系统）加入世界、关闭视口并进入沉浸模式，随后恢复运行；`editor_debug_run_status()` 查运行/过渡状态；`editor_debug_run_set_ui_visible(visible)` 切换常规编辑器 UI（`Shift+F6` 的等价物）。`editor_debug_run_stop()` 用开始前的快照重建世界并丢弃运行期全部改动。**调试运行中可直接用编辑工具修改运行期临时世界**（`session:<n>` 句柄；实体/组件/材质/预设体/世界系统/撤销重做均可，资源与热更新允许并带 warning）；也可 `editor_world_create/open` 新建/打开运行期临时世界，同一路径可开多个实例（各自 session 句柄）。运行期临时视口不支持保存/另存/重命名；运行期改动在停止调试运行后全部丢弃，要保留的修改必须在开始前于编辑态修改并保存。需要与游戏交互时用 `editor_game_input_key` / `_mouse` / `_gamepad` 直接部署输入（见下文 N 节）。
   - 运行时状态可读可写：调试运行期间 `editor_world_list()` 会返回各运行中世界的 `session:N`“运行编辑”世界（`runtime_editing=true`、`path=null`）；实体/组件等工具都可用这些句柄读写运行时数据（如 `UserInterface::Text.content`、组件成员值），用来验证脚本逻辑或临场调整；同一路径存在多个世界时按会话句柄区分。
6. **窗口布局**：`editor_window_list()` 列出已注册的编辑器窗口（`title`、`display_title`、`unique`、`modal`、`docked`、`rendered`、`position`、`size`、`movable`、`resizable`、`size_constraints`、`min_size`、`max_size`）。`editor_window_set_geometry(title, position?, size?)` 只支持已渲染、浮动、非模态且允许移动/缩放的窗口；docked、模态、`AutoSize`/`NO_RESIZE`/`NO_MOVE`、沉浸模式未渲染窗口返回错误；只改用户数据目录里 `imgui.ini` 的运行时布局，不写项目资源。

## 7. 错误处理速查

| 现象 / `isError` 原因 | 处理 |
| --- | --- |
| 找不到世界句柄 / 世界可能已关闭 | `editor_world_list` 重新取 handle；确认没有保存/另存/重载/停止调试运行导致变化 |
| 实体不存在 / EUID 无效 | `editor_entity_list(world)` 重新查 EUID（可加 `name_filter`/`component_filter`）；确认 `include_internal` 是否需要 |
| 当前世界处于冻结/恢复流程中或调试运行停止过渡中（直接编辑世界/实体等被拒） | `editor_status_get`；冻结过渡/停止过渡稍后重查。调试运行中直接编辑工具允许，使用 `session:<n>` 句柄；若要操作编辑态 `@/` 保存世界或保存改动，先 `editor_debug_run_stop` |
| 世界有未保存修改，关闭被拒 | 先 `editor_world_save` 或 `editor_world_save_as`，或确认可丢弃后 `editor_world_close(..., discard=true)` |
| 目标文件已存在 | 换路径，或明确需要覆盖时传 `overwrite=true`（不可撤销操作谨慎） |
| 路径不在项目目录内 | 用 `@/` 相对路径或确保路径位于 `project_root` 下 |
| “当前动画/瓦片/图集编辑器有未保存修改” | 先 `editor_animation_save` / `editor_tilemap_save` / `editor_tileset_save`，再打开/切换另一文件 |
| “world 未保存，请用 save_as / 指定 path” | 给未保存世界传 `path`（缺后缀自动补）或 `save_as` |
| `woolang_repl_*`: `会话不存在或已结束` | 重新 `woolang_repl_open()`；会话最多 64 个，超出会回收最早的 |
| `woolang_repl_eval`: `status=compile_error` | 读 `message`（编译器报错），修正后重提交；注意导入与语句拼写 |
| `status=incomplete` | 代码既不是以分号结尾的语句，也不是完整表达式；把要取值的表达式**单独**提交一次，不要接在语句后面 |
| `status=runtime_error` | 代码 panic；查 `editor_panic_query` 与 `editor_log_query`，换新会话/修正代码；注意 REPL 死循环会冻结编辑器 |
| 编译错误、ToWoo 重编译失败、资源加载失败 | `editor_towoo_recompile` 失败时错误信息会附带本次编译错误摘要；完整摘要与原始输出用 `editor_compile_error_query`（`detail=true`）；普通运行日志用 `editor_log_query`；修脚本后重试 `editor_towoo_recompile` / `editor_shader_update`；代码文件本身需用文件工具或 REPL 写盘 |
| 写好新 ToWoo 脚本但不在列表 / `editor_towoo_recompile` 不编译它 | 文件工具直接写盘不会被自动发现：调 `editor_towoo_register(path)` 或 `editor_towoo_rescan()`，再用 `editor_towoo_list()` 查看 `status`/`last_compile_time_ms`；**不要**用 `editor_resource_create(..., overwrite=true)` 注册已有脚本（会清空为空白模板），应改用 `register_only=true` 或 `editor_towoo_register` |
| `Editor::*` 内部组件被拒绝（添加/移除/设置） | 内部组件不允许通过结构化工具写；这是预期行为 |
| 工具执行失败但原因不明 | 先 `editor_status_get` + `editor_log_query` 读回状态，再对照 `tools/list` 参数说明，不要盲目重放写操作 |
| 客户端看不到 `editor_*` 工具 | MCP 未连接：确认客户端 MCP 配置指向 `http://127.0.0.1:23365/mcp` 且编辑器已启动打开项目 |

## 8. 任务配方

> 工具调用中的字符串类型名/成员名都先用 `editor_type_list` / `editor_type_get` 确认；下面给出的是常用最小流程。步骤之间如有句柄变化，重新查询。

### A. 搭建并检查一个可渲染场景

1. `editor_world_list()` 找现有世界句柄；没有就 `editor_world_create()`（默认已带 Unlit 渲染、变换、粒子系统与调试摄像机）。
2. `editor_world_get(handle)` 确认 `always_systems` 含 `Graphic::UnlitGraphicPipelineSystem`、`Translation::TranslationUpdatingSystem`；缺少用 `editor_world_system_add(handle, system, group="always")`。
3. 创建摄像机实体：`editor_entity_create_preset(handle, "摄像机（透视）", position=[0,1,-5])` → 得到摄像机 EUID。用 `editor_entity_set_transform(handle, cam_euid, position=..., rotation=[yaw,pitch,roll])` 调整朝向（rotation 的 3 元素形式是欧拉角度数）。若需要自定义，可查 `Camera::PerspectiveProjection` 的 `angle` 等成员再用 `editor_component_set_member` 设置。
4. 创建渲染实体：`editor_entity_create_preset(handle, "基本渲染实体", position=[0,0,0])` → EUID（该预设含变换、`Renderer::Shape/Shaders/Textures2D/UVTransform`，不带着色器）。用 `editor_material_add_shader(handle, euid, "@/resource/shader/Unlit.shader")` 挂着色器；用 `editor_material_set_texture(handle, euid, pass=0, path="@/...")` 绑定纹理；用 `editor_material_set_uniform(handle, euid, shader_index=0, name=..., value=...)` 设置用户 uniform；用 `editor_component_add` + `editor_component_set_member` 加 `Renderer::Color` 等组件并设值。
   - **批量搭场景优先用声明式创建**：`editor_entity_create` / `editor_entities_create_batch` 可直接带 `component_values`（`{组件全名: {成员名: JSON 值}}`，列出的组件自动添加）、`shaders`、`textures`、`shape` 与 `position`，一次调用建好实体再读 `structuredContent.euids`；例如 `editor_entities_create_batch(handle, entities=[{name="HUD文本", components=["Transform::LocalToWorld","UserInterface::Element","UserInterface::WorldLayout","UserInterface::Text","Renderer::Shaders","Renderer::Color"], component_values={"UserInterface::Text": {...}, "Renderer::Color": {"color": [1,1,1,1]}}, shaders=["@/resource/shader/UIText.shader"], position=[0,0,0]}])`，无需逐个 `editor_material_add_shader` / `editor_component_set_member`。批量工具是单个可撤销动作（整批撤销/重做）；重建场景前可用 `editor_entity_clear(handle)` 一次清空非内部实体（保留系统配置与调试摄像机），不必逐个 `editor_entity_destroy`。
5. 给小物体集加层级：`editor_entity_attach(handle, child_euid, parent_euid)`。
6. 视觉验证：`editor_viewport_camera_set(handle, position=[...], rotation=[...])`，`editor_viewport_screenshot(handle)`；截图不包含 ImGui，调相机后应看到场景。
7. 保存：已保存世界 `editor_world_save(handle)`；未保存世界 `editor_world_save(handle, path="@/scenes/main.je4world")`（句柄会变为 `@/scenes/main.je4world`，重新 `editor_world_list`）。目标父目录不存在会自动创建；写盘失败返回 `isError`（不会报成功）。

### B. 编写并启用一个 ToWoo 组件 + 系统脚本

1. 新建/写入脚本（二选一）：
   - `editor_resource_create(kind="towoo_component", path="@/scripts/Player.je4component.wo")` / `editor_resource_create(kind="towoo_system", path="@/scripts/PlayerSystem.je4system.wo")` 生成空白模板（**注意：对已存在的 ToWoo 脚本传 `overwrite=true` 会用空白模板覆盖并清空原内容**），再用文件工具或 REPL 写内容；
   - 或直接用文件工具写好 `.je4component.wo` / `.je4system.wo`，然后调用 `editor_towoo_register(path)` 注册单个文件（不修改内容；未注册则注册，同路径已注册则重新编译），多个新文件用 `editor_towoo_rescan()`（扫描整个项目，先组件后系统；也可用 `editor_resource_create(..., register_only=true)` 仅注册已有文件）。
2. 脚本内容（例见 [scripting.md](scripting.md)）：组件文件名为组件名、系统文件名为系统名；组件成员用 `component! { speed: float, }`（无裸 `int`）。
3. `editor_towoo_recompile()` 强制全部重编译（会冻结世界并重建视口；未保存世界会话句柄可能变化）。也可等编辑器数秒自动检测，但组件结构改变后请强制重编译。失败时错误信息附带本次编译错误摘要；完整摘要与原始输出用 `editor_compile_error_query(detail=true)`，普通运行日志用 `editor_log_query`，运行期 panic 用 `editor_panic_query`。
4. `editor_towoo_list()` 确认 `components` / `systems` 出现新名称，并检查 `kind`、`status`（`ok` / `failed` / `stale` / `pending`）与 `last_compile_time_ms`；`editor_type_list(kind="component", name_filter="Player")` 确认类型注册。若新增脚本未被发现，检查是否调用了 `editor_towoo_register` / `editor_towoo_rescan`（`editor_towoo_recompile` 不会扫描新文件）。
5. 给实体加组件：`editor_component_add(handle, euid, "Player")`；或按组件组合加：`editor_component_add_preset(...)`。
6. 加系统到世界：`editor_world_system_add(handle, "PlayerSystem", group="play")`（启动系统：仅点击开始调试运行/导出游戏启动时装载，编辑态不执行；若确实要编辑时立即执行则用 `group="always"` 常驻系统）。
7. 调 `editor_debug_run_start()` 验证行为（先保存要保留的世界！），需要交互时用 `editor_game_input_key` / `editor_game_input_mouse` / `editor_game_input_gamepad` 驱动游戏（可先用 `editor_game_input_get` 查窗口尺寸与当前输入）；查 `editor_debug_run_status()` / `editor_log_query` / `editor_screen_screenshot`；用 `editor_debug_run_stop()` 停止并恢复编辑态快照。

### C. 2D 物理场景

1. `editor_resource_create(kind="physics_config", path="@/physics/main.je4physics.wo")` 生成配置模板（`PHYSICS2D_LAYER!` / `PHYSICS2D_GROUP!` / `PHYSICS2D_COLLISIONS!`）。
2. 创建场景配置实体：`editor_entity_create_preset(handle, "物理场景配置")` → EUID；`editor_component_set_member(handle, euid, "Physics2D::Scene", "physics_config", "@/physics/main.je4physics.wo")`。
3. 加物理系统：`editor_world_system_add(handle, "Physics::Physics2DUpdatingSystem", group="play")`（仅调试运行/导出模拟）或 `group="always"`（编辑器内立即模拟，实时预览碰撞）。
4. 地面/墙体：`editor_entity_create_preset(handle, "基本渲染实体")`（或贴图实体）后 `editor_component_add_preset(handle, euid, "静态刚体")`；动态物体同理加 `"动力学刚体"`（带 `Density`/`Friction`）。碰撞体尺寸是世界单位、**不读实体缩放**；需要按模型包围盒自动适配时用 `editor_collider_autofit(handle, euid, circle_fit?)`（要求实体有 `Transform::LocalScale`）。
5. 需要在脚本中读碰撞时按需添加结果组件：实心接触 `Physics2D::CollisionResult`、触发器重叠 `Physics2D::TriggerResult`、射线命中 `Physics2D::RayResult`；射线检测给实体加 `Physics2D::Collider::Ray` + `Physics2D::RayResult`（可用组件组合 `"射线"`）；进入调试运行验证。
6. 默认模板的碰撞组与碰撞关系即可让场景物体互相碰撞；自定义碰撞组时注意：不属于任何组的刚体不会与任何东西碰撞。（详见 [engine-features.md](engine-features.md#2d-物理)）

### D. 2D 光照（DeferLight2D）场景

1. 世界系统：移除 Unlit 管线并加入 2D 光照管线：`editor_world_system_remove(handle, "Graphic::UnlitGraphicPipelineSystem", group="always")`、`editor_world_system_add(handle, "Graphic::DeferLight2DGraphicPipelineSystem", group="always")`；保留 `Translation::TranslationUpdatingSystem`（基础渲染/变换必须放在常驻系统 `always`，否则编辑器与调试时没有渲染结果）。
2. 摄像机：创建 `"摄像机（平行）"` 预设；用 `editor_component_add_preset(handle, cam_euid, "光照后处理")` 加 `Light2D::CameraPostPass` 与 `Renderer::Shaders`（或分别 `editor_component_add` 后加合成着色器）；`editor_material_add_shader(handle, cam_euid, "@/resource/shader/CameraDefer2DPass.shader")`（另有 Bloom/Fog 合成变体）。只挂 `CameraPostPass` 没有合成着色器时画面会黑。
3. 场景物体挂 2D 前向着色器：`editor_material_add_shader(handle, euid, "@/resource/shader/Forward2D.shader")`（需要法线/自发光等效果换 `Forward2DNormal` / `Forward2DSelfGlowing` 等）；需要阴影的物体用 `"带2D阴影的基本渲染实体"` 预设或 `editor_component_add_preset(handle, euid, "常用阴影")`。
4. 光源：`editor_entity_create_preset(handle, "2D光源（点）")`（预设自动带着色器 `Light2DPoint.shader`、`Light2D::Point/Gain/ShadowBuffer` 与 `Renderer::Color`）；调整位置/颜色/`decay` 等成员。**默认 `gain=1`、1×1 光源 quad、暗色 albedo 时画面几乎全黑**：把 `Light2D::Gain.gain` 提到 10~12、放大光源 `LocalScale` 到覆盖范围（如 `[17, 17, 1]`，quad 即光照覆盖区）、把光源放在物体前方（z 比物体小 1~3；z 只影响衰减/法线项，不影响遮挡与深度）；远离光源的物体用 `Forward2DMonoSelfGlowing.shader` 保持可见。详见 [engine-render.md](engine-render.md#6-2d-光照light2d)。
5. 视觉验证：`editor_viewport_camera_set(handle, is_2d=true, light_2d=true, orthographic_scale=...)`（视野半高 = 5 / scale 个世界单位）后等视口 framebuffer 稳定再 `editor_viewport_screenshot(handle)`。

### E. 动画资源与播放

1. `editor_resource_create(kind="animation", path="@/anim/hero.je4animation")` 创建空文档（运行时只读缓存，源是 v2 TOML；编辑器工具负责写）。
2. `editor_animation_action_create(path="@/anim/hero.je4animation", name="walk", loop="loop", duration=0)` → 新动作会被选中。
3. `editor_animation_track_add_component(path=..., action="walk", component="Renderer::UVTransform", member="offset", value=[0.0,0.0])`；或 `editor_animation_track_add_uniform(path=..., action="walk", uniform="...", type_name="float", value=0.0)`。成员轨道只在目标实体挂有对应组件时生效。
4. `editor_animation_key_add(path=..., action="walk", track_index=0, time=0.2, value=[1.0,0.0])`；`editor_animation_key_set(...)` 改 `time`/`value`/`interp`（`constant`/`linear`/`hermite`）/`tangent`；`editor_animation_event_add(path=..., action="walk", time=0.2, name="footstep")` 加事件；`editor_animation_spritesheet_generate(path=..., action=..., cols=..., rows=..., frame_time=...)` 生成精灵表 offset/tiling 轨道。
5. `editor_animation_get(path=...)` 读回检查；`editor_animation_save(path=...)` 写回源文件（不生成缓存；下次加载自动生成 `.je4cache`）。
6. 挂到实体：给实体加 `Animation::Animator`（`editor_component_add(handle, euid, "Animation::Animator")`），通过 `editor_entity_get` 查看 `animation` 成员的 `value` 形态（序列化为 `[path, action]`）后用 `editor_component_set_member` 设置动画集路径与 autoplay 动作；`speed` 成员控制播放速度。确保世界系统有 `Animation::AnimatorSystem`（新建世界默认在启动系统 `play` 组，仅调试运行/导出时装载）。
7. 调试运行播放动画；脚本中用 `Animation::Animator` 组件方法 `animator->play/crossfade/stop/pause/resume/is_playing/current_action/duration/progress/events` 控制。动作级操作不在撤销栈，关键帧/轨道/事件等快照操作可 `editor_animation_undo`/`editor_animation_redo`（仅当前窗口文档）。

### F. 瓦片图集与瓦片地图

1. `editor_tileset_create(path="@/maps/terrain.je4tileset", name="地形")`。
2. `editor_tileset_source_add(path="@/maps/terrain.je4tileset", texture="@/tex/tiles.png", tile_px=32)` 按纹理尺寸切网格并分配从 1 起的稳定瓦片 id（返回源信息与 `cell_ids` 网格）。
3. 可选：`editor_tileset_property_add(path=..., name="damage", type_name="int", default=0)` 加属性 schema；`editor_tileset_tiles_set(path=..., tile_ids=[...], walkable=false, kind="blob47", normal=[0,0,1], audio_occlusion=0.5, audio_muffle=0.3)` 批量设置元数据（`kind`: `plain`/`rpgmaker_xp`/`blob47`/`rpgmaker_vx`）；`editor_tileset_tile_variants_add(...)` 配自动图块变体；`editor_tileset_tile_set_property(...)` 设瓦片默认属性。
4. `editor_tilemap_create(path="@/maps/level1.je4tilemap", width=32, height=32, tile_px=32)`（默认单图层、指配 `TilemapUnlitBlend.shader`）。
5. `editor_tilemap_tileset_ref_add(path=..., tileset="@/maps/terrain.je4tileset")` 添加图集引用（引用下标从 0 起，用于格子编码）。
6. 绘制（笔划可撤销）：`editor_tilemap_set_cell(path, layer=0, x=..., y=..., tileset_index=0, tile_id=..., auto=false)`、`editor_tilemap_draw_rect(...)`、`editor_tilemap_flood_fill(...)`、`editor_tilemap_stamp(path, layer=0, x, y, tileset_index=0, source=0, left, top, width, height, auto?)`；`editor_tilemap_get_cell(path, layer, x, y)` 读回解码值/可走性/属性；`editor_tilemap_undo/redo(path)` 撤销重做笔划。
7. 图层：`editor_tilemap_layer_add(path, name?, shader?)`、`_remove`、`_move`、`_set`（visible/locked/z/rend_queue/selfshadow/blockshadow 及 factor）、`_set_shader`（shader + `uniforms` 对象）、`_set_texture`（slot ≥ 1）。注意图层/尺寸/逐格属性/图集编辑不可撤销。
8. `editor_tilemap_save(path=...)` 保存地图并同时保存关联图集（图集须已有路径）。
9. 放入世界：`editor_entity_create(handle, name="地牢", components=["Transform::LocalPosition","Transform::LocalRotation","Transform::LocalScale","Transform::LocalToWorld","Transform::Translation","Tilemap::Map"])` 后 `editor_component_set_member(handle, euid, "Tilemap::Map", "map_path", "@/maps/level1.je4tilemap")`；世界需 `Tilemap::TilemapSystem`（`editor_world_system_add`；要在编辑器中立即看到瓦片就放 `group="always"` 常驻系统，仅调试运行/导出时出现则放 `group="play"` 启动系统）。需要墙体碰撞时给同一根实体加 `Tilemap::Wall`，并确保世界有物理系统、`Physics2D::Scene` 配置与参与碰撞的组。

### G. 材质、着色器与模型

- 引擎**没有独立材质资源**：实体的材质就是 `Renderer::Shape`（模型）、`Renderer::Shaders`（按列表顺序多 pass 绘制）、`Renderer::Textures2D`（纹理通道）、`Renderer::UVTransform`（UV tiling/offset）、`Renderer::Color`、`Renderer::Rendqueue` 的组合。
- 操作：
  - 模型：`editor_material_set_shape(handle, euid, path="@/model/hero.fbx")`；省略/空串清除并回到默认四边形。实体缺少 `Renderer::Shape` 时会先自动添加（额外一条撤销记录）。
  - 着色器：`editor_material_add_shader(handle, euid, "@/resource/shader/Unlit.shader", index?)`（要求实体已有 `Renderer::Shaders`，否则先 `editor_component_add`）、`editor_material_remove_shader(handle, euid, index? / clear=true)`、`editor_material_move_shader(handle, euid, from, to)`。
  - uniform：`editor_material_set_uniform(handle, euid, shader_index, name, value)`——不能写 `JE_` 开头的引擎内部 uniform 或 texture 采样器（纹理用 `editor_material_set_texture(handle, euid, pass, path?)`，`path` 省略/空串解绑）。颜色用线性 RGB(A) 数值，或 sRGB 标记 `{"srgb": [...]}` / 十六进制（自动转线性）。
  - 自定义/修改 `.shader` 源文件后：`editor_shader_update(path="@/resource/shader/Foo.shader")` 重新加载并刷新世界/瓦片地图引用（省略 path 更新项目下全部 `.shader`）；失败原因在 `failed` 列表与日志中。
  - 新建着色器模板：`editor_resource_create(kind="shader", path="@/resource/shader/Foo.shader", template="Unlit.shader")`。
- 注意 `SHARED(true)` 着色器按路径共享，修改 uniform 会影响所有使用者；`SHARED(false)` 每次加载独立实例。多 pass 共享同一网格与纹理通道，纹理通道号（pass）与着色器列表的绘制 pass 不是一回事。

### H. 预制体资源（`.je4entity`）

- 保存：`editor_prefab_save(handle, euid, path="@/prefabs/hero.je4entity", overwrite?)`——未挂预设体或覆盖当前源文件时写完整数据；已挂其他预设体且目标不同时写相对旧预设体的变体差异。文件写入不可撤销，实体关联为可撤销动作。
- 实例化：`editor_entity_instantiate_prefab(handle, path, position?)`（展开变体链，挂 `Editor::Prefab` 关联）。
- 同步：`editor_prefab_update(handle, euid)` 把实体完整组件数据写回直属预设体并同步所有同源实例；`editor_prefab_update_data(handle, euid)` 只合并共有组件的成员值；`editor_prefab_unlink(handle, euid)` 解除关联；`editor_prefab_get(path)` 只读查看原始/展开数据。
- 编辑器里的“预设体”是资源侧概念（`.je4entity` + 差异）；运行时的“预制体”是 `world::add_prefab` 创建的持久模板实体，两者通过 `builtin::gaming::Loading::Entity::loadPrefab` 衔接（见 [engine-core.md](engine-core.md#预制体-prefab)）。

### I. 控制台 / 日志 / 截图与窗口的典型组合

- 出问题时：`editor_status_get` → 普通日志 `editor_log_query(count=50, latest_first=true)` → 编译失败 `editor_compile_error_query()` → `editor_panic_query` → 必要时 `editor_diagnostics_get`（引擎/平台/项目版本与诊断文本）。
- 界面/窗口布局调试：`editor_window_list()` 找浮动可调整窗口 → `editor_window_set_geometry(title, position?, size?)` → 再 `editor_window_list()` 确认实际几何（ImGui 约束会裁剪；docked/模态/AutoSize 只能读取不能设置）。
- 截图对比：调 `editor_viewport_camera_set` 的 `position` / `rotation`（或 `is_2d` / `orthographic_scale`）→ `editor_viewport_screenshot(handle, output="@/.temp/screenshots/check.png")`；若只需保存文件不返回图片块，传 `include_image=false`。

### J. Workflow 集

- 创建：`editor_resource_create_workflow(path="@/flows/main.je4workflows", eval_nodes?, flow_nodes?, types?)` 生成集骨架、`nodes.wo` 清单与模板节点/类型声明文件。
- 查看：`editor_workflow_list(path)` 列出集内 `.je4workflow` 文件；`editor_workflow_get(path)` 返回 `graph`（nodes/links）与 `extra` 的 JSON，不依赖当前进程注册的节点类型。
- 编辑：`editor_workflow_create(path)` 创建空图；`editor_workflow_save(path, graph?, extra?)` 整体写回；`editor_workflow_graph_edit(path, op, ...)` 做结构化编辑：`remove_node`、`clone_node`（生成全新 GUID/引脚 UID，位置默认偏移 (40,40) 或 `position`）、`connect` / `disconnect`、`set_input_data`（`value` 经 JSON 序列化，或用 `saved_data` 原文；都省略则清除）、`set_node_data`、`set_position`。这些直接写盘、无撤销，也不刷新已打开的 Workflow 编辑器窗口；不支持按类型新增节点（可 `clone_node` 或 `save` 完整节点）。
- 用 `editor_resource_open(path)` 打开 Workflow 集编辑器窗口。

### K. C++ 原生模块

1. `editor_module_create(name="MyModule", directory?, build=true?)`：创建 `<name>.je4module/` 骨架（`main.cpp`、`loader.hpp` 生成规则、`systems/`、`components/`、`sources/`）；模块名必须是合法 C++ 标识符。默认紧接着 DEBUG 构建并热重载；`build=false` 只写文件。
2. 加类型：`editor_module_type_create(module="MyModule", kind="component"|"system", name="...", members?, build=true?)` 生成组件头文件或系统 `.hpp/.cpp` 模板；`members` 每项 `{name, type_name, default?}`。
3. 构建/热重载：`editor_module_build(module="MyModule", config="debug"|"release")`——后台线程 CMake 构建（不弹窗、不阻塞 UI），debug 成功会冻结世界→装载新动态库→解冻重建世界（未保存世界句柄可能变化）；release 仅编译供导出。构建失败返回含最近日志的错误；可查 `editor_module_list()` 看 `declared`/`loaded`/`dylib`/`exists`。
4. C++ 类型命名规则：组件 `<模块名>::<类型名>`，系统同理；系统必须继承 `jeecs::game_system` 并实现需要的阶段成员函数（名字/签名写错会被静默当作未实现）。组件可拷贝/可移动，成员登记在静态 `JERefRegsiter`（源码拼写如此）中。模块入口/离开函数还能用 woort C-API 注册虚拟 `.wo`（`woort_vfs_create`）与 extern 函数表（`woort_dylib_fake`）向 Woolang 暴露自定义函数。完整模板与注意点见 [assets-project.md](assets-project.md#原生模块) 与 [scripting.md](scripting.md)。

### L. 编辑器类型扩展脚本

- 项目自带 `resource/editor/types.wo`（类型序列化）与 `resource/editor/editor.wo`（检视面板编辑控件），新建项目时从 `!/builtin/script/` 拷贝。
- 修改这两个文件后调用 `editor_types_reload()`（冻结世界 → 重编译装载脚本 → 解冻重建视口；未保存世界会话句柄变化）。失败看 `editor_compile_error_query()`。
- 只有需要在编辑器里正确序列化/展示的自定义 C++ 类型才需要改它们；普通 ToWoo 组件成员会由 `dynamic_parser` 自动处理。

### M. UI / HUD 场景

1. 创建/确认 UI 世界：`editor_world_create()`；UI 单独世界时移除 Unlit 管线（`editor_world_system_remove(handle, "Graphic::UnlitGraphicPipelineSystem", group="always")`），加入 UI 管线 `editor_world_system_add(handle, "Graphic::UserInterfaceGraphicPipelineSystem", group="always")`；确认 `Translation::TranslationUpdatingSystem` 在常驻系统（`editor_world_get(handle, include_ui=true).ui.ui_pipeline_active/translation_system_active` 为 true）。相机：`editor_entity_create_preset(handle, "基本UI摄像机")`（正交投影 + `Renderer::Rendqueue`，预设把 `rend_queue` 默认设为 100；与游戏画面同窗叠加可调大）。
2. 创建 UI 元素/文本（可用 `editor_entities_create_batch` 一次建多个）：

```json
{
  "world": "@/world/UI.je4world",
  "entities": [
    {
      "name": "ScoreText",
      "components": ["Transform::LocalToWorld", "UserInterface::Element", "UserInterface::WorldLayout", "UserInterface::Text", "Renderer::Shaders", "Renderer::Color"],
      "component_values": {
        "UserInterface::Element": {
          "anchor": "LEFT_TOP", "pivot": "LEFT_TOP", "unit_kind": "HEIGHT_UNIT",
          "offset": [48, -40], "size": [320, 56]
        },
        "UserInterface::Text": { "content": "SCORE  0", "font": "@/resource/font/HarmonyOS_Sans_SC_Regular.ttf", "wrap": "WORD" },
        "Renderer::Color": { "color": {"srgb": [255, 230, 180]} }
      },
      "shaders": ["@/resource/shader/UIText.shader"]
    }
  ]
}
```

   - `anchor/pivot` 可写可读名（`CENTER`、`LEFT_TOP`、`RIGHT_BOTTOM` 等；位掩码 LEFT=1 RIGHT=2 TOP=4 BOTTOM=8）；显示空间原点左下、x 向右、y 向上：`anchor=TOP` 时向下用**负** y，`anchor=BOTTOM` 时向上用**正** y。
   - `unit_kind` 同时决定 `offset_ratio` 与 `size_ratio` 的单位一（`HEIGHT_UNIT`/`WIDTH_UNIT`/`PER_AXIS`）。
   - **文本字号 = 元素解析后的 `size.y`**（`WIDTH_UNIT` 时取 `size.x`），不是多行文本框高度；多行文本保持单行高度的 `size.y` 并用 `wrap="WORD"` 在 `size.x` 内折行（`wrap="NONE"` 不折行）。`UserInterface::Text` 还必须设置 `font`（「基本UI文本」预设默认提供字体），否则不渲染。
3. 读回/调布局：`editor_entity_get(handle, euid)` 的 `ui_layout` 给出可读枚举名、`resolved`（显示像素矩形 `center/size/pivot_offset/rotation_deg/rect_unrotated`）、`unit_px`、`offset_ratio_px`/`size_ratio_px`、`text.font_px` 与 `warnings`；默认按视口 framebuffer 尺寸解析，也可传 `display_size=[1280,720]` 按目标分辨率换算。
4. 验证：`editor_debug_run_start()` → `editor_screen_screenshot()` 看实际游戏画面（UI 文本按窗口分辨率排版，屏幕截图里最可靠）；需要验证 UI 点击/输入时用 `editor_game_input_mouse` 按 `editor_game_input_get` 的 `window_size` 坐标点击、用 `editor_game_input_key` 输入按键（见下文“调试运行中的游戏输入交互”）→ `editor_debug_run_stop()`；编辑态下可用 `editor_viewport_screenshot(handle)` 快速看布局（视口 framebuffer 稳定需等 30 帧左右，小视口里文字很小），`editor_world_get(handle, include_ui=true).ui.warnings` 与创建时结构化 `warning`/日志可查缺 UI 管线/相机/Rendqueue/字体等问题。UI 没有内置按钮/点击事件：点击交互由脚本用 `UserInterface::MouseOn` 加自己保存的上一帧鼠标按下状态做边沿检测（推荐先 `work!` 计算本帧点击，再 `system!` 分发；C++ 侧可用 `jeecs::input::first_down` 等宏）。

### N. 调试运行中的游戏输入交互

不需要 OS 级鼠标/键盘模拟：编辑器 MCP 工具直接把输入部署进引擎观察到的输入状态，游戏逻辑经 `je::input::*` 读取；只影响读引擎输入的逻辑，不移动真实光标、不触发编辑器 ImGui 快捷键。

1. `editor_debug_run_start()`；`editor_game_input_get()` 可查 `window_size`（窗口客户区尺寸，鼠标坐标以它为准；与屏幕截图尺寸不同时按比例换算）、鼠标当前坐标/滚轮/已按下按键与手柄列表。
2. 鼠标：`editor_game_input_mouse(x=..., y=..., button="LEFT", action="tap")`（窗口客户区像素，左上原点；`tap`/`click` 按下 1 帧后抬起，可用 `hold_frames` 调长；`down` 需配对 `up` 或 `reset`；`wheel_y=-1` 为滚轮向下一格增量）。
3. 键盘：`editor_game_input_key(key="D", action="down", wait_frames=60)` 按住前进约 60 帧再返回（仍保持按下，随后 `editor_game_input_key(key="D", action="up")`）；`action="tap"` 按一下即抬。
4. 手柄：`editor_game_input_gamepad(button="A", action="tap")` 或 `editor_game_input_gamepad(stick="L", x=1.0, y=0.0)`；首次使用会创建 `MCP Virtual Gamepad` 虚拟手柄，游戏用 `input::gamepad::get_all()/last()` 读取。
5. 每步之后可用 `editor_game_input_get()` 核对引擎输入状态，用 `editor_log_query`、`editor_entity_get`（运行期世界 `session:<n>`）或 `editor_screen_screenshot()` 验证游戏反应；`wait_frames` 让动作间推进若干游戏帧。
6. 收尾：`editor_game_input_reset()` 释放仍按住的按键/鼠标键、重置滚轮与摇杆并关闭虚拟手柄；`editor_debug_run_stop()` 也会自动清理。调试运行中停止或重新开始会自动释放全部 MCP 部署的输入。

### O. 运行时动态生成实体（预设体）

1. 在场景里用实体工具做好一个原型实体（组件齐全），用 `editor_prefab_save(handle, euid, path="@/GameWorld/prefab/bullet.je4entity")` 保存为预设体；需要变体也可直接另存到新路径（运行时加载会自动展开变体链）。
2. 在系统脚本里（`import builtin::gaming::Loading::Entity;`）：
   - 长期复用：`JEGaming::Loading::Entity::loadPrefab(w, "@/.../bullet.je4entity")` 得到 `result<entity,string>`，模板句柄存入 `Context`，需要时 `w->instance(prefab)`（模板句柄跨帧有效；不要每帧 `loadPrefab`）。
   - 一次性：`JEGaming::Loading::Entity::load(w, "@/.../boss.je4entity")` 直接创建普通实体。
   - 加载失败：`je::logerr(msg)` 后停止使用（可从当前世界 `remove_system` 卸载当前系统），不要继续用无效模板。
3. 系统不要用大段 `w->add_entity([...])` 硬编码组件集，也不要在 `create` 里创建/查询实体；生成操作放到 `UPDATE!`/`work!`（新实体下一帧进入切片）。完整示例见 [scripting.md](scripting.md#运行时动态生成实体预设体)。
4. 调试运行验证：热重载保留已生成实体，停止调试运行后运行期生成实体全部丢弃。

### P. 多世界 / 关卡切换 / 共享状态

1. 世界里放真实摄像机（`editor_entity_create_preset` 的「摄像机（透视）」或「摄像机（平行）」「基本UI摄像机」）；没有摄像机的世界不渲染，编辑器调试摄像机不参与调试运行/导出画面。
2. 脚本加载世界：`JEGaming::Loading::World::load(u, path)` 或 `async!` 的 `loadAsync(u, path)`；加载出的世界**默认停用**，`w->set_enable(true)` 后才运行/渲染。关卡/地图切换建议用 `loadAsync` + 常驻 Loading/过渡场景逐帧 `dispatch()` 轮询；完成后启用新世界、关闭旧世界/Loading 自身。
3. 常驻 UI/加载场景加载一次后用 `w->set_enable(false/true)` 控制显隐；不要把 UI 和玩法揉进同一世界。
4. 跨世界共享状态用 `pkg::singleton`（label 全进程唯一、同 label 同类型、`apply` 串行加锁；编辑器进程内跨调试运行保留，用完消费/清空）；不要跨世界访问实体。详见 [scripting.md](scripting.md#多世界场景切换与共享状态)。
5. 导出向导勾选一个或多个启动世界；导出后的游戏逐个加载启用、并行运行。多世界同屏叠放按摄像机 `Renderer::Rendqueue`，上层覆盖相机不要挂 `Camera::Clear`。

### Q. 隐藏 UI / 停用实体逻辑

- 只隐藏某个 UI 元素：`editor_component_remove(handle, euid, "UserInterface::WorldLayout")`（无状态的必要组件；移除后不参与布局与渲染，重新添加即恢复，下一帧生效）；也可改 `offset` 移出屏幕。
- 停用某类实体的玩法逻辑：让系统切片要求的必要组件不在实体上（`editor_component_remove` / 脚本 `e->towoo::remove_component:<T>()`），或用组件成员作开关字段。
- 整体停用世界：`w->set_enable(false)`（世界完全暂停但实体/系统保留，可随时重新启用）。

### R. 启动初始化（Entry 世界）

1. **不要创建/手写 `@/builtin/main.wo`**：导出入口由向导生成，手写属于边界行为。
2. 新建一个专用 entry 世界（如 `@/Entry/Entry.je4world`），放初始化脚本系统（`system!`/`work!`，建议加入该世界的启动系统 `play` 组），在系统里完成初始化（初始化 singleton、读取设置/存档、加载常驻 UI/Loading 世界等）。
3. 初始化完成后卸载当前系统（`w->remove_system(je::typeinfo::load("EntryInitSystem")->unwrap)`）或关闭世界（`w->close()`）；导出向导把 entry 世界勾选为启动世界之一。
