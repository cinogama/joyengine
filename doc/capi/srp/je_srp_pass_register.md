# je_srp_pass_register

## 函数签名

```c
JE_API je_srp_pass_t* /* NOT NULL */ je_srp_pass_register(
    je_srp_pipeline_t* pipeline,
    const je_srp_pass_desc_t* desc);
```

## 描述

向管线注册一个 pass，从下一帧起执行。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `pipeline` | `je_srp_pipeline_t*` | 管线句柄 |
| `desc` | `const je_srp_pass_desc_t*` | 注册描述 |

### `je_srp_pass_desc_t`

| 字段 | 类型 | 描述 |
|------|------|------|
| `name` | `const char*` | 名字，用于诊断与 `je_srp_pass_find`（管线范围内）；注册时拷贝，允许重名 |
| `event` | `je_srp_pass_event_t` | 注入事件，决定执行时机 |
| `queue_index` | `int` | 同管线、同事件内的排序序，越小越先；相同时按注册顺序 |
| `execute` | `je_srp_pass_func_t` | 回调：`void (*)(je_srp_context_t* context, void* userdata)` |
| `on_release` | `je_srp_free_func_t` | 解除时的清理回调，可为 `nullptr` |
| `userdata` | `void*` | 回传给回调与 `on_release`，可为 `nullptr` |

### `je_srp_pass_event_t`

| 事件 | 等级 | 时机 |
|------|------|------|
| `JE_SRP_PASS_EVENT_FRAME_PRE` | 0 | 每帧：相机矩阵更新之前。改组件、准备帧级资源 |
| `JE_SRP_PASS_EVENT_CAMERA_SETUP` | 10000 | 每相机：渲染设置（目标、清屏、跳过），无命令缓冲 |
| `JE_SRP_PASS_EVENT_CAMERA_CULL` | 20000 | 每相机：剔除 / 排序 / 合批 |
| `JE_SRP_PASS_EVENT_CAMERA_PRE_RENDER` | 30000 | 每相机：主几何之前（阴影、预清屏、背景） |
| `JE_SRP_PASS_EVENT_CAMERA_RENDER` | 40000 | 每相机：主几何 |
| `JE_SRP_PASS_EVENT_CAMERA_POST_RENDER` | 50000 | 每相机：后处理，最后一步写回 `final_target` |
| `JE_SRP_PASS_EVENT_CAMERA_AFTER_RENDER` | 60000 | 每相机：后处理之后的叠加 |
| `JE_SRP_PASS_EVENT_FRAME_POST` | 100000 | 每帧：全部相机之后 |

`event` 只能取上表的枚举值：分发按相等匹配，中间值不会被调度（注册时断言失败）。等级之间 10000 的间隔只是编号上的余地——新增事件时可以取相邻两个事件的中间值而不必改动既有值；它本身不提供任何扩展性，新增事件无论如何都要加枚举项。

帧结构：

- `FRAME_*` 每帧一次，对全部管线按注册顺序执行
- `CAMERA_*` 只对相机切片包含该相机的管线执行，顺序为 SETUP → CULL → PRE_RENDER → RENDER → POST_RENDER → AFTER_RENDER
- 帧以管线为主序：每条管线按注册顺序处理自己的全部相机，一个相机在一条管线下完整走完上述事件后，才轮到下一个相机或下一条管线
- 同一管线、同一事件内按 `(queue_index, 注册序)` 升序；`queue_index` 不跨管线、不跨事件排序

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_pass_t*` | pass 句柄 |

## 用法

```c
static void cull(const je_srp_context_t* context, void* userdata)
{
    // 迭代自己的切片（C++ 侧 jeecs::graphic::srp::Context::query_entity），
    // 用 context->camera 的视锥测试，把行（组件指针）写入管线自己的列表
}

const je_srp_pass_desc_t desc{ "Cull", JE_SRP_PASS_EVENT_CAMERA_CULL, 0, cull, nullptr, my_state };
je_srp_pass_t* pass = je_srp_pass_register(pipeline, &desc);
```

## 注意事项

- 回调由 SRP 在其 `GraphicUpdate` 所在线程执行；执行期间 SRP 不持锁，回调内可调用任何 `je_srp_*` 接口，变更从下一帧起生效
- `context->camera` 在 `FRAME_*` 事件为 `nullptr`；相机数据仅在回调期间有效，不可跨帧保存
- 可从任意线程调用

## 相关接口

- [je_srp_pass_unregister](je_srp_pass_unregister.md) - 解除 pass
- [je_srp_pipeline_register](je_srp_pipeline_register.md) - 多条管线重叠时的顺序
- [je_srp_camera_pass_begin](je_srp_camera_pass_begin.md) - 为相机 pass 申请命令缓冲
- [je_srp_slice_collection_query](je_srp_slice_collection_query.md) - 借出切片查询缓存
