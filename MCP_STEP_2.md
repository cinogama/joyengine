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
