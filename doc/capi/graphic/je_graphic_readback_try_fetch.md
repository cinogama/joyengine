# je_graphic_readback_try_fetch

## 函数签名

```c
JE_API je_gl_readback_state_t je_graphic_readback_try_fetch(
    const je_gl_readback_t* readback,
    size_t* out_width,
    size_t* out_height,
    const uint8_t** out_pixels);
```

## 描述

尝试取出异步回读回执的结果，并用返回值报告回读处于哪种状态。该接口线程安全，可在任意线程调用。

一次调用同时取得宽、高与像素，三者必然来自同一份结果。像素不做拷贝：`out_pixels` 得到的是指向回执内部像素的指针。这是回读回执唯一的查询接口，回读是否完成、是否失败都由返回值报告。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `readback` | `const je_gl_readback_t*` | 回读回执句柄 |
| `out_width` | `size_t*` | 写入截取帧的宽度（像素） |
| `out_height` | `size_t*` | 写入截取帧的高度（像素） |
| `out_pixels` | `const uint8_t**` | 写入指向回执内部像素的指针 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_readback_state_t` | `PENDING`：尚未完成，未写入任何输出参数；`READY`：取到结果，已写入三个输出参数；`FAILED`：回读失败（例如图形上下文关闭或后端不支持），未写入任何输出参数 |

## 用法

发起回读后反复调用本接口，直到返回值不再是 `PENDING`；返回 `READY` 时使用结果，最后释放回执：

```cpp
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
    // 只在 je_graphic_readback_close 之前有效，需要留存时在这里拷贝
}

je_graphic_readback_close(readback);
// 此后不得再访问 pixels
```

## 注意事项

- 仅当返回 `READY` 时输出参数有效；返回 `PENDING` 或 `FAILED` 时不写入任何输出参数
- 像素固定为 RGBA8 紧密排列，`width * height * 4` 字节，行序与引擎纹理像素约定一致（第 0 行为 V=0 侧，自底向上），不包含对齐填充
- 像素颜色空间取决于回读来源：帧缓冲区回读为线性值（RGB 线性、alpha 线性），屏幕回读为 sRGB 编码值（RGB sRGB、alpha 线性）；回读本身不做颜色空间转换，需要 sRGB 输出的调用方自行做线性→sRGB 转换
- **像素指针只在 `je_graphic_readback_close` 之前有效**：close 之后回执连同其像素一并释放，不得再访问或解引用该指针；需要留过 close 使用时，调用方必须在 close 之前自行拷贝
- 结果可以重复取出：回执关闭前，每次返回 `READY` 时写入的内容相同
- 回执关闭后不得再调用本接口

## 相关接口

- [je_graphic_framebuf_readback_request](je_graphic_framebuf_readback_request.md) - 发起帧缓冲区颜色附件回读
- [je_graphic_screen_readback_request](je_graphic_screen_readback_request.md) - 发起屏幕后备缓冲区回读
- [je_graphic_readback_close](je_graphic_readback_close.md) - 释放回执
