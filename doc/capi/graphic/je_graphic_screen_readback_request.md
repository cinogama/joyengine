# je_graphic_screen_readback_request

## 函数签名

```c
JE_API je_gl_readback_t* je_graphic_screen_readback_request(je_gl_context_t* context);
```

## 描述

为图形上下文的屏幕后备缓冲区发起一次异步像素回读，立即返回回执对象。回执的取出与释放方式与帧缓冲区回读相同（`je_graphic_readback_try_fetch`、`je_graphic_readback_close`）。

后备缓冲区在呈递（Present / swap）之后失效，因此回读不在请求时刻读取，而是由引擎在该图形线程**下一个被渲染的帧**绘制完成之后（`frame_render_end` 之后、`frame_present` 之前）截取。被跳过的帧（窗口最小化等）没有可截取的画面，请求顺延到下一个被渲染的帧。

回读像素是屏幕后备缓冲区呈递给窗口的内容，已按呈现约定完成线性→sRGB 编码：RGB 为 sRGB 编码值，alpha 始终线性，可直接按 sRGB 解释或保存为 PNG。帧缓冲区回读（`je_graphic_framebuf_readback_request`）得到的则是线性值。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `context` | `je_gl_context_t*` | 仍在运行的图形上下文；屏幕后备缓冲区属于该图形线程 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_readback_t*` | 回执句柄；图形上下文正在关闭、不再接收回读时返回 `nullptr` |

## 用法

发起回读后反复调用 `je_graphic_readback_try_fetch`，直到取到结果，最后释放回执：

```cpp
// context 可由 je_graphic_uhost_get_context 取得；请求可在任意线程发起
je_gl_readback_t* readback = je_graphic_screen_readback_request(context);
if (readback == nullptr)
    return;

// 继续推进图形帧，直到取到结果（或失败）
size_t width = 0;
size_t height = 0;
const uint8_t* pixels = nullptr;
je_gl_readback_state_t state =
    je_graphic_readback_try_fetch(readback, &width, &height, &pixels);
while (state == je_gl_readback_state_t::PENDING)
{
    // 正常引擎循环中每帧都会推进图形线程；此处仅表示等待
    state = je_graphic_readback_try_fetch(readback, &width, &height, &pixels);
}

if (state == je_gl_readback_state_t::READY)
{
    // pixels 指向回执内部的 width * height * 4 字节 RGBA8，第 0 行为画面底部；
    // 只在 je_graphic_readback_close 之前有效
}

je_graphic_readback_close(readback);
// 此后不得再访问 pixels
```

## 注意事项

- 截取内容是该帧呈递到窗口的完整画面（世界画面与 GUI）
- 截取尺寸在截取时才确定：尺寸为当时的屏幕缓冲区像素尺寸（见 `je_io_framebuffer_size_load`；跟随窗口模式为窗口 backing 像素，固定分辨率模式为固定分辨率），可能与窗口尺寸不同；窗口尺寸可能在请求与截取之间变化，回执就绪前 `je_graphic_readback_try_fetch` 返回 `PENDING`，取不到宽高
- 输出像素固定为 RGBA8 紧密排列，`width * height * 4` 字节，行序与帧缓冲区回读一致（第 0 行为画面底部）
- 像素颜色空间为 sRGB（已由呈递前的线性→sRGB 编码处理，回读本身不再转换），alpha 始终线性
- `je_graphic_readback_try_fetch` 给出的是指向回执内部像素的指针，只在 `je_graphic_readback_close` 之前有效；需要留过 close 使用时由调用方拷贝
- 截取的时机由引擎掌握：引擎在图形线程的 `frame_render_end` 之后、`frame_present` 之前发起待处理的屏幕回读，图形实现只需以空 `framebuffer` 实现 `je_gl_graphic_api_t::framebuffer_readback_begin`，不参与时机
- `none` 图形实现不支持屏幕回读；表面不支持交换链图像作为传输源的 Vulkan 平台上回读同样不可用，回执最终会进入 `FAILED` 状态
- 回执归调用方所有，必须调用 `je_graphic_readback_close` 释放；回读未完成时关闭也是安全的

## 相关接口

- [je_graphic_framebuf_readback_request](je_graphic_framebuf_readback_request.md) - 帧缓冲区颜色附件的异步像素回读
- [je_graphic_readback_try_fetch](je_graphic_readback_try_fetch.md) - 取出回读结果
- [je_graphic_readback_close](je_graphic_readback_close.md) - 释放回执
