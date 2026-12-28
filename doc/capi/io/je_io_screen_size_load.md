# je_io_screen_size_load

## 函数签名

```cpp
JE_API void je_io_screen_size_load(int* out_x, int* out_y);
```

## 描述

获取屏幕画面的逻辑/布局尺寸（窗口坐标单位）。

* 跟随窗口模式（默认）：等于窗口尺寸；
* 固定分辨率模式：等于固定分辨率像素尺寸。

UI 布局与 ImGui 逻辑坐标使用此尺寸；屏幕缓冲区的实际像素尺寸请使用 [je_io_framebuffer_size_load](je_io_framebuffer_size_load.md)。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| out_x | int* | 接收屏幕画面逻辑宽度 |
| out_y | int* | 接收屏幕画面逻辑高度 |

## 返回值

无

## 用法示例

```cpp
int width = 0, height = 0;
je_io_screen_size_load(&width, &height);
```

## 注意事项

- 窗口创建前返回默认/上一次已知值
- 窗口最小化等情况下可为 0

## 相关接口

- [je_io_screen_size_deploy](je_io_screen_size_deploy.md) - 更新画面逻辑尺寸状态
- [je_io_framebuffer_size_load](je_io_framebuffer_size_load.md) - 获取屏幕缓冲区像素尺寸
- [je_io_window_size_load](je_io_window_size_load.md) - 获取窗口尺寸
