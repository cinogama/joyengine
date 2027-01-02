# je_graphic_framebuf_attachment_texture_get

## 函数签名

```c
JE_API je_gl_texture_2d_t* /* NOT NULL */ je_graphic_framebuf_attachment_texture_get(
    je_gl_frame_buffer_t* framebuffer,
    size_t attachment_index);
```

## 描述

取得帧缓冲区附件的纹理，用于把渲染结果作为纹理采样（后处理、合成等）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `framebuffer` | `je_gl_frame_buffer_t*` | 帧缓冲区 |
| `attachment_index` | `size_t` | 附件下标：颜色附件在前，深度附件在后 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_texture_2d_t*` | 附件纹理，归帧缓冲区所有 |

## 注意事项

- 返回的纹理不得 `je_graphic_texture_2d_close`；帧缓冲区关闭后不得再使用
- 帧缓冲区须已创建（`je_graphic_framebuf_create`）；附件首次被渲染时才在图形线程初始化，与采样它的绘制在同一帧提交即可

## 相关接口

- [je_graphic_framebuf_create](je_graphic_framebuf_create.md) - 创建帧缓冲区
- [je_graphic_cmd_bind_texture_2d](je_graphic_cmd_bind_texture_2d.md) - 绑定为纹理
