# je_srp_pass_find

## 函数签名

```c
JE_API /* OPTIONAL */ je_srp_pass_t* je_srp_pass_find(
    je_srp_pipeline_t* pipeline,
    const char* name);
```

## 描述

在管线内按名字查找已注册（含已受理、下一帧生效）的 pass。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `pipeline` | `je_srp_pipeline_t*` | 管线句柄 |
| `name` | `const char*` | 注册时的名字 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_srp_pass_t*` | 管线内首个匹配的 pass（注册顺序）；未找到为 `nullptr` |

## 注意事项

- 范围是单个管线：pass 按管线注册、名字只需在管线内唯一；允许重名时返回首个匹配
- 已受理解除的 pass 不会被返回（含同帧注册、尚未落地的情况）

## 相关接口

- [je_srp_pass_register](je_srp_pass_register.md) - 注册 pass
- [je_srp_pipeline_find](je_srp_pipeline_find.md) - 按名字查找管线
