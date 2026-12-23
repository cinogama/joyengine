# je_ecs_world_update_stage_mask_set

## 函数签名

```c
JE_API void je_ecs_world_update_stage_mask_set(void* world, uint32_t stage_mask);
```

## 描述

设置世界的系统更新阶段掩码：位为 1 的阶段执行，位为 0 的阶段整体跳过。

掩码位序与默认系统更新工作的实际执行顺序一致：

| 位 | 阶段 |
|----|------|
| 0 | `pre_update` |
| 1 | `state_update` |
| 2 | `update` |
| 3 | `transform_update` |
| 4 | `physics_update` |
| 5 | `late_update` |
| 6 | `commit_update` |
| 7 | `graphic_update` |

新世界的默认掩码为全开（`JE_ECS_UPDATE_STAGE_ALL`，`0xFF`）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `world` | `void*` | 指向世界的指针 |
| `stage_mask` | `uint32_t` | 阶段掩码，位为 1 开启、0 关闭 |

## 返回值

无返回值。

## 用法

只保留 `graphic_update` 即可暂停游戏逻辑而让渲染管线继续从冻结的组件状态录制画面：

```cpp
// 暂停游戏逻辑，只保留渲染阶段（图形管线继续运行）
je_ecs_world_update_stage_mask_set(
    world, JE_ECS_UPDATE_STAGE_GRAPHIC_UPDATE);

// 恢复完整八阶段
je_ecs_world_update_stage_mask_set(world, JE_ECS_UPDATE_STAGE_ALL);
```

## 注意事项

- 修改经世界命令缓冲在下一个逻辑帧的 `World::update` 生效，与世界是否激活无关
- 只影响系统更新的八个阶段，不影响世界的激活/停用与系统的 `OnEnable`/`OnDisable` 回调
- 阶段之间有依赖顺序（如变换结算在提交之前、粒子在 `commit_update` 准备顶点后由 `graphic_update` 绘制）；跳过被依赖的阶段时，相关派生数据保持冻结，使用方需自行保证阶段组合合理
- 该位序是实际执行顺序，不同于 `je_typing_system_updater_register` 的参数顺序（其中 physics 在 transform 之前）

## 相关接口

- [je_ecs_world_update_stage_mask_get](je_ecs_world_update_stage_mask_get.md) - 获取当前阶段掩码
- [je_ecs_world_enable_set](je_ecs_world_enable_set.md) - 设置世界激活状态
