# je_animation_animator_action_get

## 函数签名

```c
JE_API /* OPTIONAL */ const char* je_animation_animator_action_get(const je_animation_animator_t* animator);
```

## 描述

获取当前动作名，未播放时返回 nullptr。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `const je_animation_animator_t*` | 动画播放器运行时状态 |

## 返回值

| 类型 | 描述 |
|------|------|
| `const char*` | 当前动作名；未指定动作时为 nullptr |

## 注意事项

- 返回的指针指向内部状态，在下一次改变播放状态的调用后可能失效
