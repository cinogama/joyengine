# je_srp_mesh_draw

## 函数签名

```c
JE_API void je_srp_mesh_draw(
    const je_srp_context_t* context,
    const je_srp_mesh_draw_desc_t* desc);
```

## 描述

一次绘制：绑定 pipeline（`override_pipeline` 或按着色器与顶点拓扑缓存）与顶点，写入内建 uniform，然后 `draw_indexed`。绘制数量为顶点的 `m_index_count`。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `const je_srp_context_t*` | 回调上下文 |
| `desc` | `const je_srp_mesh_draw_desc_t*` | 绘制描述 |

### `je_srp_mesh_draw_desc_t`

| 字段 | 类型 | 描述 |
|------|------|------|
| `command` | `je_gl_command_buffer_t*` | 命令缓冲 |
| `vertex` | `je_gl_vertex_t*` | 顶点 |
| `shader` | `je_gl_shader_t*` | 着色器；一个着色器一次 draw，多 pass 由调用方循环 |
| `uniforms` | `const je_srp_draw_uniforms_t*` | 内建 uniform |
| `override_pipeline` | `je_gl_pipeline_t*` | 覆盖按 (shader, vertex) 推导的 GPU pipeline，可为 `nullptr` |
| `instance_count` | `uint32_t` | 实例数，须大于 0 |

## 注意事项

- 纹理由调用方此前用 `je_graphic_cmd_bind_texture_*` 绑定，pass 内持续有效
- 绘制封装只接受顶点、着色器、uniform、纹理，不认识任何组件：遍历切片、提取行、排序都是管线自己的 pass 的事
- 需要自定义 uniform 时改用 [je_srp_gl_pipeline_get](je_srp_gl_pipeline_get.md) 的手动序列

## 相关接口

- [je_srp_draw_uniforms_set](je_srp_draw_uniforms_set.md) - 写入内建 uniform
- [je_srp_fullscreen_draw](je_srp_fullscreen_draw.md) - 全屏四边形
