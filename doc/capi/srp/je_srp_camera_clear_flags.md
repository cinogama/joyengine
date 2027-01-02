# je_srp_camera_clear_flags

## 函数签名

```c
JE_API je_srp_clear_t je_srp_camera_clear_flags(const je_srp_camera_data_t* camera);
```

## 描述

把相机的清屏意图（`clear_color` / `clear_depth`）换算成清屏项，作为 [je_srp_camera_pass_begin](je_srp_camera_pass_begin.md) 的 `clear` 实参：`clear_color` → `COLOR`，`clear_depth` → `DEPTH`。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `camera` | `const je_srp_camera_data_t*` | 相机数据（`context->camera`） |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_clear_t` | 清屏项 |

## 用法

```c
// CAMERA_SETUP：相机叠加到同一目标时，非首台相机不清屏
context->camera->clear_color = false;

// PRE_RENDER：按意图开启几何 pass
je_srp_camera_pass_begin(context, context->camera->scene_target,
    je_srp_camera_clear_flags(context->camera));
```

## 注意事项

- 意图由 SRP 缺省取自 `Camera::Clear`：有该组件则清颜色，深度总是清；管线可在 `CAMERA_SETUP` 期间改写
- `je_srp_camera_pass_begin` 本身不读取这两个字段——清屏以传入的 `clear` 为准；不读取意图的 pass（如后处理）自行决定
- 清屏色总是取 `clear_color_value`（缺省为 `Camera::Clear` 的颜色，线性空间）

## 相关接口

- [je_srp_camera_pass_begin](je_srp_camera_pass_begin.md) - 开启相机 pass
- [je_srp_pipeline_register](je_srp_pipeline_register.md) - 相机数据的来源
