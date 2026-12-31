# je_srp_camera_pre_register

## 函数签名

```c
JE_API bool je_srp_camera_pre_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_frame_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata);
```

## 描述

注册摄像机渲染前任务。该类任务在 SRP 每帧更新所有摄像机之前执行一次，按优先级升序调用。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统不透明指针（由 `je_srp_system_get` 获取） |
| `priority` | `int32_t` | 任务优先级，数值越小越先执行；在摄像机渲染前任务表内唯一 |
| `func` | `je_srp_frame_func_t` | 任务回调：`void (*)(void* userdata)` |
| `free_func` | `je_srp_free_func_t` | 解除注册时的清理回调：`void (*)(void* userdata)`；可为 `nullptr` |
| `userdata` | `void*` | 注册时传入的用户数据，回调时原样回传（可为 `nullptr`） |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | `true` 注册成功；`false` 该优先级已被注册 |

## 注意事项

- 相同优先级的任务在各自任务表内只能存在一个；重复注册失败并返回 `false`
- `free_func` 仅在注册成功后生效：解除注册时（或 SRP 系统销毁时任务仍注册）以 `userdata` 调用一次
- 注册/解除由读写锁保护，可从任意线程调用；SRP 绘制期间任务表持读锁，此时的注册/解除阻塞到绘制结束，变更从下一帧生效。回调由 SRP 在其 `GraphicUpdate` 所在线程按优先级升序执行
- 绘制任务回调在任务表读锁保护下执行，其中不得调用任何 `je_srp_*` 注册/解除接口：同线程再申请注册/解除所需的写锁会死锁
- 该阶段位于帧准备（尺寸、公共更新分支）之后、所有摄像机更新之前：SRP 在该类任务之后才更新相机矩阵与视锥并遍历摄像机，因此任务对相机的修改在本帧生效

## 相关接口

- [je_srp_camera_pre_unregister](je_srp_camera_pre_unregister.md) - 解除摄像机渲染前任务
- [je_srp_system_get](je_srp_system_get.md) - 从世界获取 SRP 系统
