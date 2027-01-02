# je_srp_frame_priority_set

## 函数签名

```c
JE_API void je_srp_frame_priority_set(
    je_srp_t* srp,
    int priority);
```

## 描述

设置帧分支的提交优先级（`FRAME_POST` 的绘制落在该分支），从下一帧起生效。缺省 `INT32_MAX`，即排在全部相机之后。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `srp` | `je_srp_t*` | SRP 系统 |
| `priority` | `int` | 分支优先级，语义同 `je_graphic_branch_new_frame` |

## 注意事项

- 与 pass 的注册 / 解除 / 开关一样走待落地队列，在帧边界生效：帧内（含 `CAMERA_*` 回调内）的修改不影响正在进行的帧
- 分支优先级在全宇宙共享：与其他世界或自行申请的分支取值相同时，先后不作保证
- 可从任意线程调用

## 相关接口

- [je_srp_frame_pass_begin](je_srp_frame_pass_begin.md) - 在帧分支上申请命令缓冲
- [je_graphic_branch_new_frame](../graphic/je_graphic_branch_new_frame.md) - 分支优先级的语义
