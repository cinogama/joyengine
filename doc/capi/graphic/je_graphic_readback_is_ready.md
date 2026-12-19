# je_graphic_readback_is_ready

## 函数签名

```c
JE_API bool je_graphic_readback_is_ready(
    const je_gl_readback_t* readback);
```

## 描述

检查回执是否已就绪（等价于 `je_graphic_readback_state(readback) == READY`）。线程安全，可在任意线程调用。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `readback` | `const je_gl_readback_t*` | 回读回执句柄 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | 像素数据可读时返回 `true`，仍处于等待或失败时返回 `false` |

## 用法

```cpp
if (je_graphic_readback_is_ready(readback))
{
    const size_t width = je_graphic_readback_width(readback);
    const size_t height = je_graphic_readback_height(readback);
    // 读取像素...
}
```

## 注意事项

- 失败状态不会返回 `true`；如需区分等待与失败，请使用 [je_graphic_readback_state](je_graphic_readback_state.md)

## 相关接口

- [je_graphic_framebuf_readback_request](je_graphic_framebuf_readback_request.md) - 发起回读
- [je_graphic_readback_state](je_graphic_readback_state.md) - 查询回执状态
