# je_srp_target_get

## 函数签名

```c
JE_API je_gl_frame_buffer_t* /* NOT NULL */ je_srp_target_get(
    const je_srp_context_t* context,
    uint32_t slot,
    const je_srp_target_desc_t* desc);
```

## 描述

取得瞬态渲染目标（借用引用，本帧内有效）。`slot` 是当前上下文内的目标名：同一上下文内任何 pass 以同 `slot` 请求都得到同一目标，pass 之间以此传递中间目标。池按描述复用目标，闲置 60 帧后回收。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `const je_srp_context_t*` | 回调上下文 |
| `slot` | `uint32_t` | 上下文内的目标名，由管线自行编号 |
| `desc` | `const je_srp_target_desc_t*` | 目标描述；同一上下文内同 `slot` 的描述必须一致 |

### `je_srp_target_desc_t`

| 字段 | 类型 | 描述 |
|------|------|------|
| `width` / `height` | `size_t` | 为 0 的轴取相对尺寸：上下文像素尺寸 × scale，最小 1 像素；非 0 时为绝对像素尺寸 |
| `scale_x` / `scale_y` | `float` | 相对尺寸的缩放 |
| `color_attachment_count` | `size_t` | 颜色附件数（至少 1） |
| `color_formats` | `const je_gl_texture_format_t*` | 颜色附件格式 |
| `depth_attachment` | `bool` | 是否带深度附件 |

相对尺寸的基准：相机上下文取视口像素尺寸（`target × viewport`），帧上下文取 `framebuffer_width / height`。

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_frame_buffer_t*` | 帧缓冲区，归 SRP 所有 |

## 用法

```c
// SETUP：租下本相机的几何目标，几何不直接画到 final_target
const je_gl_texture_format_t format = JE_GL_TEXTURE_FORMAT_RGBA;
const je_srp_target_desc_t desc{ 0, 0, 1.f, 1.f, 1, &format, true };
context->camera->scene_target = je_srp_target_get(context, 0, &desc);

// PRE_RENDER：同一相机的另一个 pass 以同 slot 取回同一个目标，按相机的清屏意图开启 pass
je_gl_command_buffer_t* cmd = je_srp_camera_pass_begin(
    context, context->camera->scene_target, context->camera->clear, nullptr);

// POST：附件作为纹理采样，写回 final_target
je_graphic_cmd_bind_texture_2d(cmd, 0,
    je_graphic_framebuf_attachment_texture_get(je_srp_target_get(context, 0, &desc), 0));
```

## 注意事项

- 上下文是帧本身，或某条管线下的一台相机——按 (管线, 相机) 隔离。FRAME_PRE 与 FRAME_POST 共享同一个帧上下文，帧级目标在 FRAME_PRE 准备、FRAME_POST 取用
- 不同相机的同名 `slot` 是不同目标；**同一相机被多条管线声明时，各管线的同名 `slot` 也是不同目标**——管线之间不会意外别名彼此的中间目标。跨管线共享目标请走 `scene_target`（先处理的管线设置、后处理的管线读取）或管线自己的数据，不要靠 `slot`
- 不同 `slot` 的描述可以不同
- 返回值不得 `close`；需要跨帧持有的目标请自行创建
- 在飞帧由帧缓冲的引用计数保护

## 相关接口

- [je_srp_camera_pass_begin](je_srp_camera_pass_begin.md) - 把目标作为 pass 的渲染目标
- [je_graphic_framebuf_attachment_texture_get](../graphic/je_graphic_framebuf_attachment_texture_get.md) - 附件纹理
