# je_graphic_readback_state

## 函数签名

```c
JE_API je_gl_readback_state_t je_graphic_readback_state(
    const je_gl_readback_t* readback);
```

## 描述

查询异步回读回执的当前状态。该接口线程安全，可在任意线程调用。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `readback` | `const je_gl_readback_t*` | 回读回执句柄 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_readback_state_t` | `PENDING`：尚未完成；`READY`：像素数据已就绪；`FAILED`：回读失败 |

## 用法

```cpp
switch (je_graphic_readback_state(readback))
{
case je_gl_readback_state_t::PENDING:
    // 继续推进图形帧后重试
    break;
case je_gl_readback_state_t::READY:
    // 读取宽高与像素
    break;
case je_gl_readback_state_t::FAILED:
    // 回读失败（例如图形上下文关闭或后端不支持）
    break;
}
```

## 注意事项

- 状态由图形线程推进，调用方不要阻塞等待，应在正常帧循环中轮询
- 回执关闭后不得再调用本接口

## 相关接口

- [je_graphic_framebuf_readback_request](je_graphic_framebuf_readback_request.md) - 发起回读
- [je_graphic_readback_is_ready](je_graphic_readback_is_ready.md) - 检查是否就绪
- [je_graphic_readback_close](je_graphic_readback_close.md) - 释放回执
