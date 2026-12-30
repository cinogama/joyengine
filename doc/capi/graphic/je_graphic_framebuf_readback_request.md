# je_graphic_framebuf_readback_request

## 函数签名

```c
JE_API je_gl_readback_t* je_graphic_framebuf_readback_request(
    je_gl_frame_buffer_t* framebuffer,
    size_t attachment_index);
```

## 描述

为帧缓冲区的一个颜色附件发起异步像素回读，立即返回回执对象。回读在发起后的图形线程帧中完成，调用方通过 `je_graphic_readback_try_fetch` 获取结果。

回读像素是颜色附件的原始存储值：引擎约定帧缓冲区的渲染结果始终是线性颜色空间（帧缓冲区只用于引擎内部渲染，不做呈递时的线性→sRGB 编码），因此回读到的 RGB 为线性值，alpha 始终线性。需要按 sRGB 显示或保存为图片时，由调用方自行将线性值转换为 sRGB；屏幕后备缓冲区回读（`je_graphic_screen_readback_request`）得到的则是 sRGB 编码值。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `framebuffer` | `je_gl_frame_buffer_t*` | 已在图形线程初始化的帧缓冲区（至少被渲染/提交过一次） |
| `attachment_index` | `size_t` | 帧缓冲区附件列表下标（颜色附件在前，深度附件在后），必须指向 8 位 RGBA 颜色附件 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_readback_t*` | 回执句柄；帧缓冲区未初始化、附件不可回读或上下文正在关闭时返回 `nullptr` |

## 用法

发起回读后反复调用 `je_graphic_readback_try_fetch`，直到取到结果，最后释放回执：

```cpp
je_gl_readback_t* readback = je_graphic_framebuf_readback_request(fbo, 0);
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
    // pixels 指向回执内部的 width * height * 4 字节 RGBA8，第 0 行为 V=0 侧（自底向上）；
    // 只在 je_graphic_readback_close 之前有效
}

je_graphic_readback_close(readback);
// 此后不得再访问 pixels
```

## 注意事项

- 当前只支持 8 位 RGBA 颜色附件；深度、`FLOAT16`、`MONO` 附件返回 `nullptr`
- 回读到的 RGB 像素为线性值（引擎约定帧缓冲区渲染结果为线性颜色空间，回读本身不做线性→sRGB 转换），alpha 始终线性；需要 sRGB 时由调用方自行转换
- 输出像素固定为 RGBA8 紧密排列，`width * height * 4` 字节，行序与引擎纹理像素约定一致（第 0 行为 V=0 侧）
- `je_graphic_readback_try_fetch` 给出的是指向回执内部像素的指针，只在 `je_graphic_readback_close` 之前有效；需要留过 close 使用时由调用方拷贝
- 回读期间会额外持有 `framebuffer` 的引用，提前关闭 `framebuffer` 不影响已发起的回读
- `none` 图形后端不支持回读，回执最终会进入 `FAILED` 状态
- 回执归调用方所有，必须调用 `je_graphic_readback_close` 释放；回读未完成时关闭也是安全的

## 相关接口

- [je_graphic_screen_readback_request](je_graphic_screen_readback_request.md) - 屏幕后备缓冲区的异步像素回读
- [je_graphic_readback_try_fetch](je_graphic_readback_try_fetch.md) - 取出回读结果
- [je_graphic_readback_close](je_graphic_readback_close.md) - 释放回执
