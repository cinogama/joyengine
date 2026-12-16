# je_io_window_resizable_fetch_update

## 函数签名

```cpp
JE_API bool je_io_window_resizable_fetch_update(bool* out_resizable);
```

## 描述

获取当前是否有窗口可调整大小设置请求及目标值。此函数供图形后端调用。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| out_resizable | bool* | 输出参数，接收目标可调整大小设置 |

## 返回值

| 类型 | 描述 |
|------|------|
| bool | true 表示有设置请求，false 表示无请求 |

## 用法示例

```cpp
bool resizable;
if (je_io_window_resizable_fetch_update(&resizable)) {
    // 有窗口可调整大小设置请求，应用设置
}
```

## 注意事项

- 此函数是一次性获取，调用后请求会被清除
- 通常由图形后端在创建窗口时及主循环中调用

## 相关接口

- [je_io_window_resizable_set](je_io_window_resizable_set.md) - 请求设置是否允许调整大小
- [je_io_window_resizable_get](je_io_window_resizable_get.md) - 获取当前是否允许调整大小
