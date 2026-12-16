# je_io_window_title_load

## 函数签名

```cpp
JE_API const char* je_io_window_title_load();
```

## 描述

获取当前窗口标题。尚未设置时返回空字符串。

## 返回值

| 类型 | 描述 |
|------|------|
| const char* | 当前窗口标题字符串 |

## 用法示例

```cpp
const char* title = je_io_window_title_load();
```

## 注意事项

- 返回的指针指向线程局部的标题副本，在下次调用此函数前有效，仅在当前线程内可用
- 通常用于图形后端创建窗口或向平台 API 提供应用名称

## 相关接口

- [je_io_window_title_update_request](je_io_window_title_update_request.md) - 请求调整窗口标题
- [je_io_window_fetch_update_request](je_io_window_fetch_update_request.md) - 获取窗口属性更新请求
