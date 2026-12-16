# je_io_window_title_set

## 函数签名

```cpp
JE_API void je_io_window_title_set(const char* title);
```

## 描述

请求对窗口标题进行调整。可在窗口创建前调用以指定初始标题，也可在运行时调用；运行时修改不会重建窗口或重启图形线程。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| title | const char* | 目标窗口标题字符串 |

## 返回值

无

## 用法示例

```cpp
// 请求将窗口标题设置为 "My Game"
je_io_window_title_set("My Game");

// 设置带版本号的标题
je_io_window_title_set("My Game v1.0.0");
```

## 注意事项

- 此函数发出调整请求，实际调整由图形后端在适当时机执行
- 图形后端应通过 `je_io_window_title_fetch_update` 获取请求并执行

## 相关接口

- [je_io_window_title_get](je_io_window_title_get.md) - 获取当前窗口标题
- [je_io_window_title_fetch_update](je_io_window_title_fetch_update.md) - 获取窗口标题调整请求
