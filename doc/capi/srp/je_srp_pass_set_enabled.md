# je_srp_pass_set_enabled

## 函数签名

```c
JE_API void je_srp_pass_set_enabled(
    je_srp_pipeline_t* pipeline,
    je_srp_pass_t* pass,
    bool enabled);
```

## 描述

启用或停用 pass（停用的 pass 不执行但保留注册），从下一帧起生效。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `pipeline` | `je_srp_pipeline_t*` | pass 所属的管线 |
| `pass` | `je_srp_pass_t*` | pass 句柄，须仍注册 |
| `enabled` | `bool` | 是否执行 |

## 注意事项

- 可从任意线程调用，包括 pass 回调内
- 新注册的 pass 默认启用

## 相关接口

- [je_srp_pass_register](je_srp_pass_register.md) - 注册 pass
