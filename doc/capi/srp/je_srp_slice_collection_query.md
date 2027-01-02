# je_srp_slice_collection_query

## 函数签名

```c
JE_API bool je_srp_slice_collection_query(
    je_srp_t* srp,
    je_type_hash_t slice_type_hash,
    je_requirement_collection_t** out_collection);
```

## 描述

借出 SRP 系统的切片查询缓存，供 pass 迭代切片。pass 不是系统、没有自己的切片缓存；SRP 系统把自己的 `game_system` 身份借出去，缓存键为 (SRP 系统, 切片类型哈希)，同帧同切片只刷新一次。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统 |
| `slice_type_hash` | `je_type_hash_t` | 切片类型哈希（C++ 侧取 `typeid(collection).hash_code()`） |
| `out_collection` | `je_requirement_collection_t**` | 输出的查询缓存 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | 语义同 `je_ecs_world_slice_dependence_query`：`false` 表示缓存尚未初始化，由调用方填 `m_collected_requirement`（`je_ecs_requirements_collect`）并调用 `je_ecs_world_collection_update` |

## 注意事项

- 取得的缓存仅当前帧有效；仅可在 pass 回调内、SRP 所在线程调用
- C++ 侧用 `jeecs::graphic::srp::Context::query_entity<View, Requirements...>()`，它封装了本函数与初始化流程，返回 `collection::entity_slice`

## 相关接口

- [je_ecs_world_slice_dependence_query](../ecs/je_ecs_world_slice_dependence_query.md) - 底层接口
- [je_ecs_world_collection_update](../ecs/je_ecs_world_collection_update.md) - 刷新切片缓存
