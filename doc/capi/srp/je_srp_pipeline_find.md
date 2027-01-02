# je_srp_pipeline_find

## 函数签名

```c
JE_API /* OPTIONAL */ je_srp_pipeline_t* je_srp_pipeline_find(
    je_srp_t* srp,
    const char* name);
```

## 描述

按名字查找已注册（含已受理、下一帧生效）的管线。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统 |
| `name` | `const char*` | 注册时的名字 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_pipeline_t*` | 首个匹配的管线（注册顺序）；未找到为 `nullptr` |

## 注意事项

- 允许重名，返回首个匹配；已受理解除的管线不会被返回

## 相关接口

- [je_srp_pipeline_register](je_srp_pipeline_register.md) - 注册管线
- [je_srp_pass_find](je_srp_pass_find.md) - 按名字查找 pass
