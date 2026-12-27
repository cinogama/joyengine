# je_graphic_cmd_begin_pass

## 函数签名

```c
JE_API void je_graphic_cmd_begin_pass(
    je_gl_command_buffer_t* cmd,
    /* OPTIONAL: nullptr 表示屏幕后备缓冲区 */ je_gl_frame_buffer_t* target,
    const je_gl_viewport_t* viewport);
```

## 描述

开始一个渲染 pass。target 为空表示屏幕后备缓冲区。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `cmd` | `je_gl_command_buffer_t*` | — |
| `target` | `je_gl_frame_buffer_t*` | 可选（nullptr 表示屏幕后备缓冲区） |
| `viewport` | `const je_gl_viewport_t*` | 单位：离屏目标为像素，屏幕目标为窗口坐标（由后端按后备缩放换算）；width/height 必须大于 0 |

## 返回值

无返回值。

## 注意事项

- 不允许嵌套 pass
- viewport 的 width/height 必须大于 0
- 目标为屏幕时 viewport 的单位是窗口坐标（与 je_io_window_size_load 同单位）；macOS Retina 上后备帧缓冲像素是它的 2 倍，由后端换算
