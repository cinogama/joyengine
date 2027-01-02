# je_srp_frame_pass_begin

## 函数签名

```c
JE_API je_gl_command_buffer_t* /* NOT NULL */ je_srp_frame_pass_begin(
    const je_srp_context_t* context,
    /* OPTIONAL: nullptr 表示屏幕 */ je_gl_frame_buffer_t* target,
    /* OPTIONAL: nullptr 表示整幅目标 */ const je_gl_viewport_t* viewport,
    je_srp_clear_t clear,
    /* OPTIONAL: clear 含 COLOR 时使用 */ const float clear_color[4]);
```

## 描述

在帧分支上申请一个命令缓冲并开启 pass，用于帧级绘制（屏幕空间叠加等）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `const je_srp_context_t*` | 回调上下文 |
| `target` | `je_gl_frame_buffer_t*` | 渲染目标；`nullptr` 表示屏幕 |
| `viewport` | `const je_gl_viewport_t*` | 视口；`nullptr` 表示整幅目标 |
| `clear` | `je_srp_clear_t` | 清屏项 |
| `clear_color` | `const float[4]` | 清屏颜色；`clear` 含 `COLOR` 时必须给出，否则可为 `nullptr` |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_command_buffer_t*` | 已开启 pass 的命令缓冲 |

## 注意事项

- 仅 `FRAME_POST` 事件可用；帧分支优先级由 `je_srp_frame_priority_set` 指定（随注册变更在帧边界落地）
- 帧缓冲尺寸为 0（窗口最小化）时不得对屏幕申请 pass，此时仍可用 `update_command` 录制资源更新
- 帧级 pass 之间用 [je_srp_target_get](je_srp_target_get.md) 的帧上下文传递中间目标（FRAME_PRE 准备的目标在此同样可取）

## 相关接口

- [je_srp_frame_priority_set](je_srp_frame_priority_set.md) - 帧分支优先级
- [je_srp_target_get](je_srp_target_get.md) - 帧级瞬态目标
- [je_srp_camera_pass_begin](je_srp_camera_pass_begin.md) - 相机 pass
