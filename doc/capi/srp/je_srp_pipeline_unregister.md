# je_srp_pipeline_unregister

## 函数签名

```c
JE_API bool je_srp_pipeline_unregister(
    je_srp_t* srp,
    je_srp_pipeline_t* pipeline);
```

## 描述

解除管线及其全部 pass，从下一帧起不再执行。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | 管线所属的 SRP 系统 |
| `pipeline` | `je_srp_pipeline_t*` | 管线句柄 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | `true` 解除已受理；`false` 管线已解除 |

## 注意事项

- `pipeline` 须属于 `srp`（契约，不匹配时断言失败）
- `on_release`（先各 pass、后管线）在帧边界由 SRP 所在线程调用；`userdata` 须在其中释放，而不是在本函数返回后；记录在回调之后销毁
- `on_release` 内可以调用解除接口（含解除自己）。但 **SRP 系统销毁期间**（`on_release` 在析构线程上被调用时）不得调用 `je_srp_pipeline_register` / `je_srp_pass_register`：此后不会再有帧边界落地变更，新记录会被直接丢弃而泄漏，Debug 构建断言失败
- 受理一经发生（本函数返回 `true`），管线及其 pass（含尚未落地的注册）就不再接受任何操作：`je_srp_pass_register` / `je_srp_pass_enabled_set` 断言失败，`je_srp_pipeline_find` / `je_srp_pass_find` 不再返回它们
- 可从任意线程调用，包括 pass 回调内

## 相关接口

- [je_srp_pipeline_register](je_srp_pipeline_register.md) - 注册管线
- [je_srp_pass_unregister](je_srp_pass_unregister.md) - 解除单个 pass
