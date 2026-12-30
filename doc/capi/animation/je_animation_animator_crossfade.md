# je_animation_animator_crossfade

## 函数签名

```c
JE_API void je_animation_animator_crossfade(
    je_animation_animator_t* animator,
    const char* action_name,
    float fade_duration);
```

## 描述

在 fade_duration 秒内从当前动作平滑过渡到指定动作。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `je_animation_animator_t*` | 动画播放器运行时状态 |
| `action_name` | `const char*` | 目标动作名 |
| `fade_duration` | `float` | 过渡时长（秒），按 speed 缩放后的时间计算 |

## 返回值

| 类型 | 描述 |
|------|------|
| ``void`` | — |

## 注意事项

- 当前无动作、已结束或时长为 0 时等价于 je_animation_animator_play
- 目标就是当前动作时等价于直接播放当前动作（重置进度）
- 对正在过渡的同一目标重复调用会被忽略
- 过渡期间新旧两个动作同时推进，到 1 后目标动作接替为当前动作
