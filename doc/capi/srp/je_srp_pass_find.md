# je_srp_pass_find

## 函数签名

```c
JE_API /* OPTIONAL */ je_srp_pass_t* je_srp_pass_find(
    je_srp_t* srp,
    const char* name);
```

## 描述

按名字查找 SRP 中已注册（含已受理、下一帧生效）的 pass。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统 |
| `name` | `const char*` | 注册时的名字 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_pass_t*` | 首个匹配的 pass（管线注册顺序内按 pass 顺序）；未找到为 `nullptr` |

## 注意事项

- 允许重名，返回首个匹配；已受理解除的 pass 不会被返回

## 相关接口

- [je_srp_pass_register](je_srp_pass_register.md) - 注册 pass
- [je_srp_pipeline_find](je_srp_pipeline_find.md) - 按名字查找管线
