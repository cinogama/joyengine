# je_io_window_state_load

## 函数签名

```cpp
JE_API je_io_window_state_t je_io_window_state_load();
```

## 描述

获取窗口当前的实际状态。

## 返回值

| 类型 | 描述 |
|------|------|
| je_io_window_state_t | 当前窗口状态，默认为 `JE_IO_WINDOW_STATE_WINDOWED` |

## 用法示例

```cpp
if (je_io_window_state_load() == JE_IO_WINDOW_STATE_MAXIMIZED) {
    // 当前窗口处于最大化状态
}
```

## 注意事项

- 返回值反映图形后端最近一次通过 `je_io_window_state_deploy` 报告的实际状态
- 与窗口尺寸接口类似，窗口创建前返回默认/上一次已知状态

## 相关接口

- [je_io_window_state_update_request](je_io_window_state_update_request.md) - 请求切换窗口状态
- [je_io_window_state_deploy](je_io_window_state_deploy.md) - 报告窗口实际状态
