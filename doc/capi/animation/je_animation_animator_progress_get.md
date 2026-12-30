# je_animation_animator_progress_get

## 函数签名

```c
JE_API float je_animation_animator_progress_get(const je_animation_animator_t* animator);
```

## 描述

获取当前动作的播放进度 (0..1)，未播放时为 0。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `const je_animation_animator_t*` | 动画播放器运行时状态 |

## 返回值

| 类型 | 描述 |
|------|------|
| `float` | 播放进度 (0..1)；未播放、动作未找到或时长为 0 时为 0 |

## 注意事项

- 动画集由 Animation::AnimatorSystem 惰性加载，首次更新前查询返回 0
