# je_io_window_state_set

## 函数签名

```cpp
JE_API void je_io_window_state_set(je_io_window_state_t state);
```

## 描述

请求将窗口切换到指定状态。窗口状态是窗口的持久属性，既可在创建窗口前调用以指定初始状态，也可在运行时调用；运行时切换由图形后端在当前窗口上完成，不会重建窗口或重启图形线程。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| state | je_io_window_state_t | 目标窗口状态 |

## 窗口状态枚举

```cpp
typedef enum je_io_window_state_t {
    JE_IO_WINDOW_STATE_WINDOWED,         // 普通带边框窗口
    JE_IO_WINDOW_STATE_MAXIMIZED,        // 最大化窗口（macOS 对应 zoom，占据工作区）
    JE_IO_WINDOW_STATE_MINIMIZED,        // 最小化窗口
    JE_IO_WINDOW_STATE_FULLSCREEN,       // 无边框全屏窗口（覆盖显示器，不进入原生全屏 Space）
    JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE,// 平台原生全屏（macOS 原生全屏 Space）
} je_io_window_state_t;
```

## 返回值

无

## 用法示例

```cpp
// 编辑器启动时默认最大化
je_io_window_state_set(JE_IO_WINDOW_STATE_MAXIMIZED);

// 运行时切换到无边框全屏
je_io_window_state_set(JE_IO_WINDOW_STATE_FULLSCREEN);

// 运行时进入 macOS 原生全屏（独立 Space）
je_io_window_state_set(JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE);
```

## 注意事项

- 此函数发出状态切换请求，实际切换由图形后端在适当时机执行
- 图形后端应通过 `je_io_window_state_fetch_update` 获取请求并执行
- 在窗口创建前调用时，请求会在创建窗口时作为初始状态生效
- 无边框全屏（`FULLSCREEN`）与原生全屏（`FULLSCREEN_NATIVE`）在 macOS 上是不同行为：
  前者是覆盖屏幕的无边框窗口，不进入独立的全屏 Space；后者调用系统原生全屏，进入独立 Space
- 在 Windows/Linux 上，`FULLSCREEN_NATIVE` 退化为平台全屏（取决于后端实现）

## 相关接口

- [je_io_window_state_fetch_update](je_io_window_state_fetch_update.md) - 获取窗口状态切换请求
- [je_io_window_state_update](je_io_window_state_update.md) - 报告窗口实际状态
- [je_io_window_state_get](je_io_window_state_get.md) - 获取窗口当前状态
