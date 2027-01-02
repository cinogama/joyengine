# je_srp_camera_pass_begin

## 函数签名

```c
JE_API je_gl_command_buffer_t* /* NOT NULL */ je_srp_camera_pass_begin(
    const je_srp_context_t* context,
    /* OPTIONAL: nullptr 表示 final_target */ je_gl_frame_buffer_t* target,
    je_srp_clear_t clear,
    /* OPTIONAL: nullptr 表示相机的 clear_color_value；clear 含 COLOR 时使用 */ const float clear_color[4]);
```

## 描述

为当前相机 pass 申请一个命令缓冲并开启 pass。命令缓冲取自该相机在本帧的渲染分支：各管线、各 pass 共用，按申请顺序提交。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `const je_srp_context_t*` | 回调上下文 |
| `target` | `je_gl_frame_buffer_t*` | 渲染目标；`nullptr` 表示 `final_target`（屏幕时亦为 `nullptr`） |
| `clear` | `je_srp_clear_t` | 清屏项：`NONE` / `COLOR`（只清颜色附件 0）/ `DEPTH` / `COLOR_DEPTH` |
| `clear_color` | `const float[4]` | 清屏颜色；`nullptr` 时取相机的 `clear_color_value`（缺省为 `Camera::Clear` 的颜色，线性空间） |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_command_buffer_t*` | 已开启 pass 的命令缓冲 |

## 用法

```c
// 几何 pass：按相机的清屏意图清屏，颜色取缺省值
je_srp_camera_pass_begin(context, context->camera->scene_target, context->camera->clear, nullptr);

// G-buffer 的法线附件：清成 (0.5, 0.5, 1) 而不是缺省清屏色
static const float kNormalClear[4] = { 0.5f, 0.5f, 1.f, 0.f };
je_srp_camera_pass_begin(context, gbuffer, JE_SRP_CLEAR_COLOR_DEPTH, kNormalClear);
```

## 注意事项

- `CAMERA_CULL` 及之后的事件可用；`CAMERA_SETUP` 阶段该相机的渲染分支尚未分配，没有命令缓冲
- 画中间目标（含 `scene_target`）须显式传入；视口：画到 `final_target` 时取相机视口矩形（与投影尺寸同一取整规则），其它目标取整幅
- 按 `clear` 清屏（颜色取 `clear_color`，深度 1.0），随后绑定 `camera_uniform`（绑定位置 0）；pass 可再绑定其它 UBO 覆盖
- `clear` 通常就是 `camera->clear`（相机的清屏意图：SRP 缺省取自 `Camera::Clear`，管线可在 `CAMERA_SETUP` 改写）；后处理等 pass 可按自己的需要另行指定
- pass 在提交时自动结束；命令缓冲仅在当前回调内使用

## 相关接口

- [je_srp_frame_pass_begin](je_srp_frame_pass_begin.md) - 帧级 pass（同样的 `clear` / `clear_color` 形参）
- [je_srp_target_get](je_srp_target_get.md) - 取得瞬态目标作为中间目标
- [je_graphic_branch_new_command_buffer](../graphic/je_graphic_branch_new_command_buffer.md) - 底层接口
