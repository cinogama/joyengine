# je_animation_animator_create

## 函数签名

```c
JE_API je_animation_animator_t* je_animation_animator_create(void);
```

## 描述

创建一个动画播放器的运行时状态（未加载动画集、未播放）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| — | — | 无参数 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_animation_animator_t*` | 新建的不透明播放器运行时状态句柄 |

## 注意事项

- 使用完毕后需要调用 je_animation_animator_close 释放
- `Animation::Animator` 组件在其构造时创建并持有该句柄
