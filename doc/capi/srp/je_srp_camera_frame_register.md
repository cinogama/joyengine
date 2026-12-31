# je_srp_camera_frame_register

## 函数签名

```c
JE_API bool je_srp_camera_frame_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_camera_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata);
```

## 描述

注册摄像机帧内任务。SRP 每帧遍历摄像机（按 `Renderer::Rendqueue` 升序）时执行：解析摄像机渲染目标，更新该摄像机的共用 UBO（`Camera::Projection::default_uniform_buffer`），开启摄像机 pass（视口、清屏、清除深度、绑定共用 UBO），然后把当前摄像机实体与 `rend_chain` 传给按优先级升序执行的全部摄像机帧内任务回调。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统不透明指针（由 `je_srp_system_get` 获取） |
| `priority` | `int32_t` | 任务优先级，数值越小越先执行；在摄像机帧内任务表内唯一 |
| `func` | `je_srp_camera_func_t` | 任务回调：`void (*)(const je_game_entity_t* camera, je_gl_command_buffer_t* rend_chain, void* userdata)` |
| `free_func` | `je_srp_free_func_t` | 解除注册时的清理回调：`void (*)(void* userdata)`；可为 `nullptr` |
| `userdata` | `void*` | 注册时传入的用户数据，回调时原样回传（可为 `nullptr`） |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | `true` 注册成功；`false` 该优先级已被注册 |

## 用法

```cpp
static void draw_world(
    const je_game_entity_t* camera,
    je_gl_command_buffer_t* rend_chain,
    void* userdata)
{
    // 根据 camera 读取摄像机组件，向 rend_chain 录制本阶段绘制命令
}

je_srp_t* srp = je_srp_system_get(world);
if (srp != nullptr)
    je_srp_camera_frame_register(srp, 100, draw_world, nullptr, my_state);
```

## 注意事项

- 相同优先级的任务在摄像机帧内任务表内只能存在一个；重复注册失败并返回 `false`
- `rend_chain` 已绑定当前摄像机目标、视口与共用 UBO；命令缓冲的 pass 由图形宿主在提交时自动结束
- 当前摄像机渲染目标无有效尺寸（如窗口最小化）或 `Camera::RendToFramebuffer` 未指定帧缓冲时，跳过该摄像机
- `camera` 为当前摄像机实体指针，仅在回调执行期间有效，不可跨帧保存或跨线程使用
- `free_func` 仅在注册成功后生效：解除注册时（或 SRP 系统销毁时任务仍注册）以 `userdata` 调用一次
- 注册/解除由读写锁保护，可从任意线程调用；SRP 绘制期间任务表持读锁，此时的注册/解除阻塞到绘制结束，变更从下一帧生效。回调由 SRP 在其 `GraphicUpdate` 所在线程按优先级升序执行
- 绘制任务回调中不得调用任何 `je_srp_*` 注册/解除接口：读锁不可重入，否则会死锁

## 相关接口

- [je_srp_camera_frame_unregister](je_srp_camera_frame_unregister.md) - 解除摄像机帧内任务
- [je_srp_system_get](je_srp_system_get.md) - 从世界获取 SRP 系统
