# je_io_framebuffer_size_load

## 函数签名

```cpp
JE_API void je_io_framebuffer_size_load(int* out_x, int* out_y);
```

## 描述

获取屏幕缓冲区的像素尺寸。屏幕渲染目标、屏幕 pass 的 viewport、屏幕清屏与屏幕回读输出尺寸均以此为准。

* 跟随窗口模式（默认）：窗口尺寸按平台像素比缩放后的 backing 像素尺寸（macOS Retina 为 2 倍，Windows 为 1:1）；
* 固定分辨率模式：配置的固定分辨率像素尺寸。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| out_x | int* | 接收屏幕缓冲区像素宽度 |
| out_y | int* | 接收屏幕缓冲区像素高度 |

## 返回值

无

## 用法示例

```cpp
int width = 0, height = 0;
je_io_framebuffer_size_load(&width, &height);
```

## 注意事项

- 窗口创建前返回默认/上一次已知值
- 窗口最小化等情况下可为 0
- 与 [je_io_window_size_load](je_io_window_size_load.md) 的单位不同：前者是像素，后者是窗口坐标

## 相关接口

- [je_io_framebuffer_size_deploy](je_io_framebuffer_size_deploy.md) - 更新屏幕缓冲区像素尺寸状态
- [je_io_framebuffer_size_update_request](je_io_framebuffer_size_update_request.md) - 请求调整屏幕缓冲区像素尺寸
- [je_io_screen_size_load](je_io_screen_size_load.md) - 获取画面逻辑尺寸
- [je_io_window_size_load](je_io_window_size_load.md) - 获取窗口尺寸
