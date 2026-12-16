# je_graphic_thread_reboot

## 函数签名

```c
JE_API void je_graphic_thread_reboot(
    je_gl_context_t* thread_handle,
    const je_gl_interface_config_t* config_may_null);
```

## 描述

以指定的图形上下文配置请求重启一个图形线程。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `thread_handle` | `je_gl_context_t*` | 图形上下文指针 |
| `config_may_null` | `const je_gl_interface_config_t*` | 新的配置（可为 `nullptr`） |

## 返回值

无返回值。

## 用法

此函数用于在运行时重新配置图形线程的图形上下文参数（如 MSAA、帧率限制等）。

窗口尺寸、标题、状态（最大化/全屏等）和是否可调整大小属于窗口属性，通过 `je_io_window_*` 接口修改即可，无需重启图形线程。

### 示例

```cpp
// 不改变配置，只是重启
je_graphic_thread_reboot(ctx, nullptr);

// 修改 MSAA 等图形上下文配置
je_gl_interface_config_t new_config = current_config;
new_config.m_msaa = 8;

je_graphic_thread_reboot(ctx, &new_config);

// 窗口状态切换不需要重启：
// je_io_window_state_update_request(JE_IO_WINDOW_STATE_FULLSCREEN);
```

## 注意事项

- 若不需要改变图形配置，请传入 `nullptr`
- 重启过程是异步的，图形线程会在适当时机完成重启
- 窗口属性不需要也不应通过重启图形线程来修改

## 相关接口

- [je_graphic_thread_start](je_graphic_thread_start.md) - 创建图形线程
- [je_io_window_state_update_request](../io/je_io_window_state_update_request.md) - 请求切换窗口状态
