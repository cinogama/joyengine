# je_srp_draw_uniforms_set

## 函数签名

```c
JE_API void je_srp_draw_uniforms_set(
    je_gl_command_buffer_t* command,
    je_gl_pipeline_t* pipeline,
    const je_srp_draw_uniforms_t* uniforms);
```

## 描述

向已绑定的 GPU pipeline 写入一次绘制的内建 uniform：`JE_M` / `JE_MV` / `JE_MVP` / `JE_LOCAL_SCALE` / `JE_UV_TILING` / `JE_UV_OFFSET` / `JE_COLOR` / `JE_ARRAY_LAYER`。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `command` | `je_gl_command_buffer_t*` | 命令缓冲，须已 `je_graphic_cmd_bind_pipeline` |
| `pipeline` | `je_gl_pipeline_t*` | 已绑定的 pipeline |
| `uniforms` | `const je_srp_draw_uniforms_t*` | 内建 uniform 值 |

### `je_srp_draw_uniforms_t`

| 字段 | 类型 | 描述 |
|------|------|------|
| `model` / `model_view` / `model_view_projection` | `const float (*)[4]` | 矩阵，`nullptr` 表示不设置；行主序、行向量约定 |
| `local_scale` | `float[3]` | `JE_LOCAL_SCALE` |
| `uv_tiling` / `uv_offset` | `float[2]` | `JE_UV_TILING` / `JE_UV_OFFSET` |
| `color` | `float[4]` | `JE_COLOR`（线性） |
| `array_layer` | `float` | `JE_ARRAY_LAYER` |

## 注意事项

- 着色器未声明的项（槽位为 `JE_GL_UNIFORM_SLOT_NONE`）由实现跳过
- 矩阵项可选，其余项总是写入；C++ 侧 `jeecs::graphic::srp::default_draw_uniforms()` 给出缺省值（不设矩阵、缩放 1、不平铺不偏移、白色、层号 0）

## 相关接口

- [je_srp_mesh_draw](je_srp_mesh_draw.md) - 完整的一次绘制
- [je_srp_gl_pipeline_get](je_srp_gl_pipeline_get.md) - 取得 GPU pipeline
