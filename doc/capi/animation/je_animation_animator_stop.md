# je_animation_animator_stop

## 函数签名

```c
JE_API void je_animation_animator_stop(je_animation_animator_t* animator);
```

## 描述

停止当前动画播放，清除动作与进度（组件保持最后一次写入的值，不会复原）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `animator` | `je_animation_animator_t*` | 动画播放器运行时状态 |

## 返回值

| 类型 | 描述 |
|------|------|
| ``void`` | — |
