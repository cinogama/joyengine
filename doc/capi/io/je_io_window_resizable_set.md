# je_io_window_resizable_set

## 函数签名

```cpp
JE_API void je_io_window_resizable_set(bool resizable);
```

## 描述

请求设置窗口是否允许用户调整大小。可在窗口创建前调用以指定初始值，也可在运行时调用；运行时由图形后端在当前窗口上应用，不会重建窗口或重启图形线程。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| resizable | bool | 是否允许用户调整窗口大小 |

## 返回值

无

## 用法示例

```cpp
// 禁止用户调整窗口大小
je_io_window_resizable_set(false);
```

## 注意事项

- 此函数发出设置请求，实际应用由图形后端在适当时机执行
- 图形后端应通过 `je_io_window_resizable_fetch_update` 获取请求并执行

## 相关接口

- [je_io_window_resizable_get](je_io_window_resizable_get.md) - 获取当前是否允许调整大小
- [je_io_window_resizable_fetch_update](je_io_window_resizable_fetch_update.md) - 获取窗口可调整大小设置请求
