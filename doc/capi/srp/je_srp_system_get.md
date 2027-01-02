# je_srp_system_get

## 函数签名

```c
JE_API /* OPTIONAL */ je_srp_t* je_srp_system_get(je_game_world_t* world);
```

## 描述

从指定世界获取 SRP 系统（`Graphic::ScriptableRenderPipelineSystem`）。SRP 负责帧的结构（什么时候、什么顺序）、相机（哪些、什么矩阵、画到哪）、渲染目标与命令缓冲；"画什么"由各渲染管线以切片决定，经 [je_srp_pipeline_register](je_srp_pipeline_register.md) 接入。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `world` | `je_game_world_t*` | 世界句柄 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_t*` | SRP 系统；世界未安装 SRP 系统时为 `nullptr` |

## 注意事项

- SRP 系统是引擎内置系统类型，需要先把 `Graphic::ScriptableRenderPipelineSystem` 加入世界；每个世界至多一个实例，返回的指针不得跨世界使用
- 系统经世界命令缓冲落地：通过 `je_ecs_world_system_instance_add` 添加后，要到下一次世界更新才能在此获取到，此前返回 `nullptr`
- SRP 在其 `GraphicUpdate` 中执行整个帧流程，全部 pass 回调都在该线程执行；执行期间不持锁

## 相关接口

- [je_srp_pipeline_register](je_srp_pipeline_register.md) - 注册渲染管线
- [je_srp_pass_register](je_srp_pass_register.md) - 注册 pass
- [je_srp_camera_pass_begin](je_srp_camera_pass_begin.md) - 为相机 pass 申请命令缓冲
