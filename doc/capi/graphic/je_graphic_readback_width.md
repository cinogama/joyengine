# je_graphic_readback_width

## 函数签名

```c
JE_API size_t je_graphic_readback_width(
    const je_gl_readback_t* readback);
```

## 描述

读取回执对应帧的像素宽度。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `readback` | `const je_gl_readback_t*` | 回读回执句柄 |

## 返回值

| 类型 | 描述 |
|------|------|
| `size_t` | 回执就绪时返回帧宽度，未就绪或失败时返回 `0` |

## 用法

```cpp
if (je_graphic_readback_is_ready(readback))
{
    const size_t width = je_graphic_readback_width(readback);
    const size_t height = je_graphic_readback_height(readback);
    // 像素数据长度为 width * height * 4 字节
}
```

## 注意事项

- 仅在回执就绪后可读取到有效宽度
- 回执关闭后不得再调用本接口

## 相关接口

- [je_graphic_readback_height](je_graphic_readback_height.md) - 读取帧高度
- [je_graphic_readback_pixels_read](je_graphic_readback_pixels_read.md) - 读取像素
