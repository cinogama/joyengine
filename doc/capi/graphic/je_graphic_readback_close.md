# je_graphic_readback_close

## 函数签名

```c
JE_API void je_graphic_readback_close(je_gl_readback_t* readback);
```

## 描述

释放由 `je_graphic_framebuf_readback_request` 或 `je_graphic_screen_readback_request` 返回的回读回执句柄。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `readback` | `je_gl_readback_t*` | 回读回执句柄 |

## 返回值

无返回值。

## 用法

```cpp
je_gl_readback_t* readback = je_graphic_framebuf_readback_request(fbo, 0);
// ...轮询状态并读取像素...
je_graphic_readback_close(readback);
```

## 注意事项

- 每个请求返回的回执必须且只能调用一次本函数
- 回读尚未完成时调用也是安全的：图形线程会继续完成或取消回读并回收内部资源
- 调用之后不得再访问该回执

## 相关接口

- [je_graphic_framebuf_readback_request](je_graphic_framebuf_readback_request.md) - 发起回读
- [je_graphic_screen_readback_request](je_graphic_screen_readback_request.md) - 发起屏幕后备缓冲区回读
- [je_graphic_readback_state](je_graphic_readback_state.md) - 查询回执状态
