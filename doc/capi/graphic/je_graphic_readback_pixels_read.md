# je_graphic_readback_pixels_read

## 函数签名

```c
JE_API bool je_graphic_readback_pixels_read(
    const je_gl_readback_t* readback,
    /* OPTIONAL: If *inout_length == 0 */ void* dst,
    size_t* inout_length);
```

## 描述

从已就绪的回执读取 RGBA8 像素数据。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `readback` | `const je_gl_readback_t*` | 回读回执句柄 |
| `dst` | `void*` | 目标缓冲区；为 `nullptr` 时须令 `*inout_length == 0`，此时仅查询像素数据长度 |
| `inout_length` | `size_t*` | 传入 `dst` 容量（字节），成功返回时改写为像素数据实际长度 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | 读取成功返回 `true`；回执未就绪或已失败时返回 `false`，不写入 `dst` 且不修改 `inout_length` |

## 用法

```cpp
size_t length = 0;
if (!je_graphic_readback_pixels_read(readback, nullptr, &length))
    return;

std::vector<uint8_t> pixels(length);
if (!je_graphic_readback_pixels_read(readback, pixels.data(), &length))
    return;
```

## 注意事项

- 像素数据为 RGBA8、紧密排列、无对齐填充，共 `width * height * 4` 字节
- 第 0 行为引擎纹理约定的 `V=0` 侧（自底向上行序）
- 容量不足时只复制前 `*inout_length` 个字节，实际长度仍通过 `*inout_length` 返回，可据此重新分配后再次读取

## 相关接口

- [je_graphic_readback_width](je_graphic_readback_width.md) - 读取帧宽度
- [je_graphic_readback_height](je_graphic_readback_height.md) - 读取帧高度
- [je_graphic_readback_is_ready](je_graphic_readback_is_ready.md) - 检查是否就绪
