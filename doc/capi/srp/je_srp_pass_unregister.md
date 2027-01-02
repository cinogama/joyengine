# je_srp_pass_unregister

## 函数签名

```c
JE_API bool je_srp_pass_unregister(
    je_srp_t* srp,
    je_srp_pass_t* pass);
```

## 描述

解除 pass，从下一帧起不再执行。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | pass 所属的 SRP 系统 |
| `pass` | `je_srp_pass_t*` | pass 句柄 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | `true` 解除已受理；`false` pass 已解除或不属于该 SRP |

## 注意事项

- `on_release` 在帧边界由 SRP 所在线程调用；`userdata` 须在其中释放，而不是在本函数返回后
- 可从任意线程调用，包括 pass 回调内

## 相关接口

- [je_srp_pass_register](je_srp_pass_register.md) - 注册 pass
- [je_srp_pipeline_unregister](je_srp_pipeline_unregister.md) - 解除整个管线
