# je_animation_animator_close

## 函数签名

```c
JE_API void je_animation_animator_close(je_animation_animator_t* animator);
```

## 描述

释放 je_animation_animator_create 创建的动画播放器运行时状态（含已加载动画集的引用、播放状态与事件缓冲）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `je_animation_animator_t*` | je_animation_animator_create 的返回值 |

## 返回值

| 类型 | 描述 |
|------|------|
| ``void`` | — |
