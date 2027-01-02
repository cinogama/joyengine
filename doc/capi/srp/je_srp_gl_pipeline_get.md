# je_srp_gl_pipeline_get

## 函数签名

```c
JE_API je_gl_pipeline_t* /* NOT NULL */ je_srp_gl_pipeline_get(
    const je_srp_context_t* context,
    je_gl_shader_t* shader,
    je_gl_vertex_t* vertex);
```

## 描述

取得 (着色器, 顶点拓扑) 对应的 GPU pipeline。固定功能状态取自着色器，拓扑取自顶点类型；SRP 缓存并持有。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `const je_srp_context_t*` | 回调上下文 |
| `shader` | `je_gl_shader_t*` | 着色器 |
| `vertex` | `je_gl_vertex_t*` | 顶点（决定拓扑） |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_pipeline_t*` | GPU pipeline，归 SRP 所有，不得 `close` |

## 注意事项

- 仅可在 pass 回调内使用
- 需要自定义 uniform 时的绘制序列：本函数 + `je_graphic_cmd_bind_pipeline` / `je_graphic_cmd_bind_vertex`，[je_srp_draw_uniforms_set](je_srp_draw_uniforms_set.md)，`je_graphic_cmd_set_uniform_*`，最后 `je_graphic_cmd_draw_indexed`

## 相关接口

- [je_srp_mesh_draw](je_srp_mesh_draw.md) - 常规绘制
- [je_graphic_pipeline_create](../graphic/je_graphic_pipeline_create.md) - 底层接口
