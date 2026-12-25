# je_ecs_world_update_stage_mask_get

## 函数签名

```c
JE_API uint32_t je_ecs_world_update_stage_mask_get(void* world);
```

## 描述

获取世界当前的系统更新阶段掩码。返回值不包含已通过 `je_ecs_world_update_stage_mask_set` 提交、但尚未在下一个逻辑帧生效的修改。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `world` | `void*` | 指向世界的指针 |

## 返回值

| 类型 | 描述 |
|------|------|
| `uint32_t` | 当前生效的阶段掩码 |

## 注意事项

- 新世界的默认掩码为 `JE_ECS_UPDATE_STAGE_ALL`（`0xFF`）
- 要查询下一逻辑帧将生效的掩码，应在世界更新一帧后再调用本接口

## 相关接口

- [je_ecs_world_update_stage_mask_set](je_ecs_world_update_stage_mask_set.md) - 设置阶段掩码
