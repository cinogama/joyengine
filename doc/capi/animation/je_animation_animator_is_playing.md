# je_animation_animator_is_playing

## 函数签名

```c
JE_API bool je_animation_animator_is_playing(const je_animation_animator_t* animator);
```

## 描述

动画是否正在播放（已指定动作、未暂停且未结束）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `const je_animation_animator_t*` | 动画播放器运行时状态 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | 已指定动作、未暂停且未结束为 true；非循环动作播放到结尾即视为结束 |

## 注意事项

- 仅反映状态，不检查动作在动画集中是否存在
