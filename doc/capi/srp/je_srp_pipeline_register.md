# je_srp_pipeline_register

## 函数签名

```c
JE_API je_srp_pipeline_t* /* NOT NULL */ je_srp_pipeline_register(
    je_srp_t* srp,
    const je_srp_pipeline_desc_t* desc);
```

## 描述

注册一条渲染管线：一个相机切片 + 一组 pass。句柄立即可用于注册 pass；管线从下一帧起参与渲染。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统（`je_srp_system_get`） |
| `desc` | `const je_srp_pipeline_desc_t*` | 注册描述 |

### `je_srp_pipeline_desc_t`

| 字段 | 类型 | 描述 |
|------|------|------|
| `name` | `const char*` | 名字，用于诊断与 `je_srp_pipeline_find`；注册时拷贝，允许重名 |
| `camera_requirements` | `const je_component_requirement_t*` | 管线相机切片的需求：前 `camera_view_count` 项是视图（回调中 `components` 的内容与顺序，kind 只能是 `CONTAINS` 或 `MAYNOT`），其余是归属规则（`CONTAINS` / `EXCEPT` / `ANYOF_n`） |
| `camera_requirement_count` | `size_t` | 需求总数 |
| `camera_view_count` | `size_t` | 视图项数 |
| `on_release` | `je_srp_free_func_t` | 解除时的清理回调，可为 `nullptr` |
| `userdata` | `void*` | 回传给 `on_release`，可为 `nullptr` |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_pipeline_t*` | 管线句柄 |

## 用法

```c
// 相机视图：Camera::Projection& + MyCameraSettings*；归属规则：排除 UserInterface::Canvas
const je_type_info_t* projection = je_typing_info_get_by_name("Camera::Projection");
const je_type_info_t* settings = je_typing_info_get_by_name("MyCameraSettings");
const je_type_info_t* canvas = je_typing_info_get_by_name("UserInterface::Canvas");

const je_component_requirement_t requirements[] = {
    { JE_COMPONENT_REQUIRE_CONTAINS, projection->m_id },
    { JE_COMPONENT_REQUIRE_MAYNOT,   settings->m_id   },
    { JE_COMPONENT_REQUIRE_EXCEPT,   canvas->m_id     },
};
const je_srp_pipeline_desc_t desc{
    "MyPipeline", requirements, 3, 2, nullptr, my_state };
je_srp_pipeline_t* pipeline = je_srp_pipeline_register(srp, &desc);
```

C++ 侧用类型化的切片声明：`jeecs::graphic::srp::pipeline_register<srp::camera_view<MyCameraSettings*>, except typesof(UserInterface::Canvas)>(srp, "MyPipeline")`。

## 注意事项

- 相机切片必须包含 `CONTAINS Camera::Projection`；SRP 交给管线处理的相机 = 管线相机切片 ∩ SRP 可处理的相机，按 `rend_queue` 升序
- 归属由 ECS 对切片求值决定，不是"拿到相机实体再查组件"；回调拿到的相机是它在切片中的行（`components`），不要用实体句柄索引组件
- 多条管线的相机切片可以重叠（同一相机被多条管线声明）：各管线按注册顺序依次处理该相机，共用它在 SRP 中本帧的渲染分支与相机 UBO，命令缓冲按申请顺序提交——先注册的管线对该相机的输出先于后注册的管线。`queue_index` 只在同管线内排序，不用于跨管线交错；需要交错的 pass 应放进同一条管线
- 相机切片需求相同的管线共用同一份切片查询缓存；C++ 侧 `pipeline_register` 与 `Context::query_entity` 以同一份逻辑（`collection::collect_requirements`）描述切片
- 可从任意线程调用；SRP 系统销毁时仍注册的管线在此清理（调用 `on_release`）

## 相关接口

- [je_srp_pipeline_unregister](je_srp_pipeline_unregister.md) - 解除管线
- [je_srp_pass_register](je_srp_pass_register.md) - 向管线注册 pass
- [je_ecs_requirements_collect](../ecs/je_ecs_requirements_collect.md) - 切片需求的收集方式
