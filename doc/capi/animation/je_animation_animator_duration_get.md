# je_animation_animator_duration_get

## 函数签名

```c
JE_API float je_animation_animator_duration_get(const je_animation_animator_t* animator);
```

## 描述

获取当前动作的总时长（秒），未播放时为 0。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `const je_animation_animator_t*` | 动画播放器运行时状态 |

## 返回值

| 类型 | 描述 |
|------|------|
| `float` | 当前动作总时长（秒）；未播放或动作未找到时为 0 |

## 注意事项

- 动画集由 Animation::AnimatorSystem 惰性加载，首次更新前查询返回 0
