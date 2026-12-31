# je_srp_system_get

## 函数签名

```c
JE_API /* OPTIONAL */ je_srp_t* je_srp_system_get(je_game_world_t* world);
```

## 描述

从指定世界获取内置 SRP 系统（`Graphic::ScriptableRenderPipelineSystem`）的不透明实例指针。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `world` | `je_game_world_t*` | 世界句柄 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_t*` | SRP 系统实例；世界未安装 SRP 系统时为 `nullptr` |

## 注意事项

- SRP 系统是引擎内置系统类型，需要先把 `Graphic::ScriptableRenderPipelineSystem` 加入世界
- 每个世界至多一个 SRP 系统实例；返回的指针在 SRP 系统被移出世界前有效，不得跨世界使用
- 系统经世界命令缓冲落地：通过 `je_ecs_world_system_instance_add` 添加后，要到下一次世界更新才能在此获取到，此前返回 `nullptr`
- 注册与管理渲染任务请按类型使用下面三组接口（各自任务表内优先级唯一）

## 相关接口

- [je_srp_camera_pre_register](je_srp_camera_pre_register.md) / [je_srp_camera_pre_unregister](je_srp_camera_pre_unregister.md) - 摄像机渲染前任务
- [je_srp_camera_frame_register](je_srp_camera_frame_register.md) / [je_srp_camera_frame_unregister](je_srp_camera_frame_unregister.md) - 摄像机帧内任务
- [je_srp_camera_post_register](je_srp_camera_post_register.md) / [je_srp_camera_post_unregister](je_srp_camera_post_unregister.md) - 摄像机渲染后任务
