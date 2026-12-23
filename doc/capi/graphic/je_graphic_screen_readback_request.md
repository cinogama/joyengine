# je_graphic_screen_readback_request

## 函数签名

```c
JE_API je_gl_readback_t* je_graphic_screen_readback_request(je_gl_context_t* context);
```

## 描述

为图形上下文的屏幕后备缓冲区发起一次异步像素回读，立即返回回执对象。回执的查询与释放方式与帧缓冲区回读相同（`je_graphic_readback_*`）。

后备缓冲区在呈递（Present / swap）之后失效，因此回读不在请求时刻读取，而是由引擎在该图形线程**下一个被渲染的帧**绘制完成之后（`frame_render_end` 之后、`frame_present` 之前）截取。被跳过的帧（窗口最小化等）没有可截取的画面，请求顺延到下一个被渲染的帧。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `je_gl_context_t*` | 仍在运行的图形上下文；屏幕后备缓冲区属于该图形线程 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_readback_t*` | 回执句柄；图形上下文正在关闭、不再接收回读时返回 `nullptr` |

## 用法

发起回读后轮询回执状态，就绪后读取宽高与 RGBA8 像素，最后释放回执：

```cpp
// context 可由 je_graphic_uhost_get_context 取得；请求可在任意线程发起
je_gl_readback_t* readback = je_graphic_screen_readback_request(context);
if (readback == nullptr)
    return;

// 继续推进图形帧，直到回读完成（或失败）
while (je_graphic_readback_state(readback) == je_gl_readback_state_t::PENDING)
{
    // 正常引擎循环中每帧都会推进图形线程；此处仅表示等待
}

if (je_graphic_readback_is_ready(readback))
{
    const size_t width = je_graphic_readback_width(readback);
    const size_t height = je_graphic_readback_height(readback);

    size_t length = 0;
    je_graphic_readback_pixels_read(readback, nullptr, &length);
    std::vector<uint8_t> pixels(length);
    je_graphic_readback_pixels_read(readback, pixels.data(), &length);
    // pixels 为 width * height * 4 字节 RGBA8，第 0 行为画面底部
}

je_graphic_readback_close(readback);
```

## 注意事项

- 截取内容是该帧呈递到窗口的完整画面（世界画面与 GUI）
- 截取尺寸在截取时才确定：窗口尺寸可能在请求与截取之间变化；回执就绪前 `je_graphic_readback_width` / `je_graphic_readback_height` 返回 0
- 输出像素固定为 RGBA8 紧密排列，`width * height * 4` 字节，行序与帧缓冲区回读一致（第 0 行为画面底部）
- 截取的时机由引擎掌握：引擎在图形线程的 `frame_render_end` 之后、`frame_present` 之前发起待处理的屏幕回读，图形实现只需以空 `framebuffer` 实现 `je_gl_graphic_api_t::framebuffer_readback_begin`，不参与时机
- `none` 图形实现不支持屏幕回读；表面不支持交换链图像作为传输源的 Vulkan 平台上回读同样不可用，回执最终会进入 `FAILED` 状态
- 回执归调用方所有，必须调用 `je_graphic_readback_close` 释放；回读未完成时关闭也是安全的

## 相关接口

- [je_graphic_framebuf_readback_request](je_graphic_framebuf_readback_request.md) - 帧缓冲区颜色附件的异步像素回读
- [je_graphic_readback_state](je_graphic_readback_state.md) - 查询回执状态
- [je_graphic_readback_is_ready](je_graphic_readback_is_ready.md) - 检查回执是否就绪
- [je_graphic_readback_width](je_graphic_readback_width.md) - 读取帧宽度
- [je_graphic_readback_height](je_graphic_readback_height.md) - 读取帧高度
- [je_graphic_readback_pixels_read](je_graphic_readback_pixels_read.md) - 读取像素
- [je_graphic_readback_close](je_graphic_readback_close.md) - 释放回执
