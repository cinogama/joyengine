# je_srp_fullscreen_draw

## 函数签名

```c
JE_API void je_srp_fullscreen_draw(
    const je_srp_context_t* context,
    je_gl_command_buffer_t* command,
    je_gl_shader_t* shader);
```

## 描述

用给定着色器画一个覆盖当前 pass 视口的全屏四边形（后处理、合成等）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `const je_srp_context_t*` | 回调上下文 |
| `command` | `je_gl_command_buffer_t*` | 命令缓冲 |
| `shader` | `je_gl_shader_t*` | 着色器 |

## 注意事项

- 四边形顶点布局：`pos float3`（NDC ±1）+ `uv float2`；着色器的顶点输入须以其为前缀
- 固定功能状态（含剔除模式）取自着色器。四边形的正面与引擎精灵四边形同向（`COUNTER_CLOCKWISE`），因此按 `CULL (BACK)` 写的着色器可以直接用于全屏 pass，不必改成 `CULL (NONE)`
- `JE_M` / `JE_MV` / `JE_MVP` 置为单位矩阵，其余内建 uniform 取缺省值，着色器直接以 NDC 坐标出顶点
- 纹理由调用方此前绑定（例如用 `je_graphic_framebuf_attachment_texture_get` 取中间目标的附件）

## 相关接口

- [je_srp_mesh_draw](je_srp_mesh_draw.md) - 常规绘制
- [je_srp_target_get](je_srp_target_get.md) - 瞬态目标
