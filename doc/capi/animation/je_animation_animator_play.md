# je_animation_animator_play

## 函数签名

```c
JE_API void je_animation_animator_play(je_animation_animator_t* animator, const char* action_name);
```

## 描述

立即播放指定动作，重置进度并清除淡入淡出。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `je_animation_animator_t*` | 动画播放器运行时状态 |
| `action_name` | `const char*` | 动作名 |

## 返回值

| 类型 | 描述 |
|------|------|
| ``void`` | — |

## 注意事项

- 由 Animation::AnimatorSystem 在下一帧开始推进
- 动画集未加载或未找到动作时系统记录警告并停止播放
- 不通过实体访问组件；持有 `Animation::Animator` 的组件可直接调用其 `play` 成员方法
