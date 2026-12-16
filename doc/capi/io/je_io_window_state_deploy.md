# je_io_window_state_deploy

## 函数签名

```cpp
JE_API void je_io_window_state_deploy(je_io_window_state_t state);
```

## 描述

更新引擎内部记录的窗口当前实际状态。此操作**不会**改变窗口的实际状态，仅由图形后端在窗口状态变化时报告。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| state | je_io_window_state_t | 当前实际窗口状态 |

## 返回值

无

## 用法示例

```cpp
// 窗口进入最大化后报告实际状态
je_io_window_state_deploy(JE_IO_WINDOW_STATE_MAXIMIZED);
```

## 注意事项

- 此函数是基本接口，由图形后端或平台层向引擎报告窗口状态变化
- 此操作不会改变实际窗口状态

## 相关接口

- [je_io_window_state_load](je_io_window_state_load.md) - 获取窗口当前状态
- [je_io_window_state_update_request](je_io_window_state_update_request.md) - 请求切换窗口状态
- [je_io_window_fetch_update_request](je_io_window_fetch_update_request.md) - 获取窗口属性更新请求
