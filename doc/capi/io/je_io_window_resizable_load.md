# je_io_window_resizable_load

## 函数签名

```cpp
JE_API bool je_io_window_resizable_load();
```

## 描述

获取当前窗口是否允许用户调整大小。

## 返回值

| 类型 | 描述 |
|------|------|
| bool | true 表示允许调整窗口大小；默认为 true |

## 用法示例

```cpp
if (!je_io_window_resizable_load()) {
    // 当前窗口大小固定
}
```

## 注意事项

- 默认值为 `true`
- 窗口创建前调用时返回默认/上一次已知的设置

## 相关接口

- [je_io_window_resizable_update_request](je_io_window_resizable_update_request.md) - 请求设置是否允许调整大小
- [je_io_window_fetch_update_request](je_io_window_fetch_update_request.md) - 获取窗口属性更新请求
