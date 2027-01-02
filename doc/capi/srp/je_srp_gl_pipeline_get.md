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
- **驻留语义**：缓存项在 SRP 系统的生命周期内不淘汰，只在系统销毁时统一 `close`。GPU pipeline 持有着色器的引用（`je_graphic_pipeline_create` 对着色器 `jegl_share_resource`），因此一个 (着色器, 拓扑) 组合一旦经本函数——或经 [je_srp_mesh_draw](je_srp_mesh_draw.md) / [je_srp_fullscreen_draw](je_srp_fullscreen_draw.md)——用过，其 GPU pipeline 与着色器程序就会驻留到 SRP 系统销毁；调用方随后对着色器 `je_graphic_shader_close`，引用计数也降不到 0，着色器不会释放。当前引擎的着色器集合在运行期固定，这是可接受的；需要动态加载 / 卸载着色器时须在此引入淘汰策略
- 这与旧 `GraphicPipelineBase::m_pipeline_cache` 的行为一致，不是回归
- 需要自定义 uniform 时的绘制序列：本函数 + `je_graphic_cmd_bind_pipeline` / `je_graphic_cmd_bind_vertex`，[je_srp_draw_uniforms_set](je_srp_draw_uniforms_set.md)，`je_graphic_cmd_set_uniform_*`，最后 `je_graphic_cmd_draw_indexed`

## 相关接口

- [je_srp_mesh_draw](je_srp_mesh_draw.md) - 常规绘制
- [je_graphic_pipeline_create](../graphic/je_graphic_pipeline_create.md) - 底层接口
