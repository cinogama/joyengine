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
- 注册与管理渲染阶段请使用 [je_srp_stage_register](je_srp_stage_register.md) / [je_srp_stage_unregister](je_srp_stage_unregister.md)

## 相关接口

- [je_srp_stage_register](je_srp_stage_register.md) - 向 SRP 注册渲染阶段
- [je_srp_stage_unregister](je_srp_stage_unregister.md) - 解除 SRP 渲染阶段
