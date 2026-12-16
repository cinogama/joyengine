# je_io_window_state_fetch_update

## 函数签名

```cpp
JE_API bool je_io_window_state_fetch_update(je_io_window_state_t* out_state);
```

## 描述

获取当前是否有窗口状态切换请求及目标状态。此函数供图形后端调用，以检查是否有窗口状态切换请求。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| out_state | je_io_window_state_t* | 输出参数，接收目标窗口状态 |

## 返回值

| 类型 | 描述 |
|------|------|
| bool | true 表示有状态切换请求，false 表示无请求 |

## 用法示例

```cpp
je_io_window_state_t newState;
if (je_io_window_state_fetch_update(&newState)) {
    // 有窗口状态切换请求，执行切换
    // ... 将窗口切换到 newState
}
```

## 注意事项

- 此函数是一次性获取，调用后请求会被清除
- 通常由图形后端在创建窗口时及主循环中调用
- 切换完成后应通过 `je_io_window_state_update` 报告实际状态

## 相关接口

- [je_io_window_state_set](je_io_window_state_set.md) - 请求切换窗口状态
- [je_io_window_state_update](je_io_window_state_update.md) - 报告窗口实际状态
