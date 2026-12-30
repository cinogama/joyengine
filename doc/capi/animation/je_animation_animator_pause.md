# je_animation_animator_pause

## 函数签名

```c
JE_API void je_animation_animator_pause(je_animation_animator_t* animator);
```

## 描述

暂停当前动画播放；暂停期间每帧仍把当前姿态写回实体。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `je_animation_animator_t*` | 动画播放器运行时状态 |

## 返回值

| 类型 | 描述 |
|------|------|
| ``void`` | — |
