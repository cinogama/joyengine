# je_srp_stage_register

## 函数签名

```c
JE_API bool je_srp_stage_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_stage_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata);
```

## 描述

向 SRP 注册一个渲染阶段。渲染阶段由回调 `func` 表示，在 SRP 系统的 `GraphicUpdate` 阶段按优先级升序依次执行。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统不透明指针（由 `je_srp_system_get` 获取） |
| `priority` | `int32_t` | 阶段优先级，数值越小越先执行；在同一个 SRP 实例内唯一 |
| `func` | `je_srp_stage_func_t` | 渲染阶段回调：`void (*)(je_srp_frame_context_t* context, void* userdata)` |
| `free_func` | `je_srp_free_func_t` | 解除注册时的清理回调：`void (*)(void* userdata)`；可为 `nullptr` 表示不需要清理 |
| `userdata` | `void*` | 注册时传入的用户数据，回调时原样回传（可为 `nullptr`） |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | `true` 注册成功；`false` 该优先级已被注册 |

## 用法

```cpp
static void render_unlit(je_srp_frame_context_t* ctx, void* userdata)
{
    // 使用 context 与 userdata 录制本阶段绘制
}

static void free_unlit(void* userdata)
{
    // 解除注册时释放 userdata 持有的资源
}

je_srp_t* srp = je_srp_system_get(world);
if (srp != nullptr)
    je_srp_stage_register(srp, 100, render_unlit, free_unlit, my_state);
```

## 注意事项

- 相同优先级的渲染阶段只能存在一个；重复注册失败并返回 `false`，不会覆盖已注册阶段
- `free_func` 仅在注册成功后生效：解除注册时（或 SRP 系统销毁时阶段仍处于注册状态）以 `userdata` 调用一次；注册失败不会调用
- 注册/解除由读写锁保护，可从任意线程调用；回调本身由 SRP 在其 `GraphicUpdate` 所在线程顺序执行
- 每帧执行前对任务表取快照；在回调执行期间注册/解除的变更从下一帧生效
- 任务表由 SRP 系统持有；SRP 系统被移除或销毁后注册失效，注册方应在停用时调用解除接口
- `je_srp_frame_context_t*` 仅在回调执行期间有效，不可跨帧保存或跨线程使用

## 相关接口

- [je_srp_system_get](je_srp_system_get.md) - 从世界获取 SRP 系统
- [je_srp_stage_unregister](je_srp_stage_unregister.md) - 解除指定优先级的渲染阶段
