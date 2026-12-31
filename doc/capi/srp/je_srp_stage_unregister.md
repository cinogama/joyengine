# je_srp_stage_unregister

## 函数签名

```c
JE_API bool je_srp_stage_unregister(
    je_srp_t* srp,
    int32_t priority);
```

## 描述

解除 SRP 上指定优先级的渲染阶段，解除后该阶段从下一帧起不再执行；若注册时提供了 `free_func`，移除后以注册时的 `userdata` 调用一次。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统不透明指针（由 `je_srp_system_get` 获取） |
| `priority` | `int32_t` | 要解除的渲染阶段优先级 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | `true` 解除成功；`false` 该优先级没有已注册的渲染阶段 |

## 注意事项

- 解除由读写锁保护，可从任意线程调用
- 每帧执行前对任务表取快照，解除操作从下一帧起生效（正在执行的当前帧可能仍会调用该阶段）
- `free_func` 在读写锁外调用，清理回调内可安全访问 SRP 的注册/解除接口
- 解除后该优先级可被重新注册

## 相关接口

- [je_srp_system_get](je_srp_system_get.md) - 从世界获取 SRP 系统
- [je_srp_stage_register](je_srp_stage_register.md) - 注册渲染阶段
