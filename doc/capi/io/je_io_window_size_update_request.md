# je_io_window_size_update_request

## 函数签名

```cpp
JE_API void je_io_window_size_update_request(int x, int y);
```

## 描述

请求对窗口大小进行调整。可在窗口创建前调用以指定初始窗口大小，也可在运行时调用；运行时修改不会重建窗口或重启图形线程。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| x | int | 目标窗口宽度 |
| y | int | 目标窗口高度 |

## 返回值

无

## 用法示例

```cpp
// 请求将窗口大小调整为 1280x720
je_io_window_size_update_request(1280, 720);
```

## 注意事项

- 此函数发出调整请求并置位窗口共用更新标记，实际调整由图形后端在适当时机执行
- 图形后端应通过 `je_io_window_fetch_update_request` 获取请求并执行

## 相关接口

- [je_io_window_fetch_update_request](je_io_window_fetch_update_request.md) - 获取窗口属性更新请求
- [je_io_window_size_load](je_io_window_size_load.md) - 获取当前窗口大小
- [je_io_window_size_deploy](je_io_window_size_deploy.md) - 更新窗口大小状态
