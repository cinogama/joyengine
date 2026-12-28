# je_io_framebuffer_size_deploy

## 函数签名

```cpp
JE_API void je_io_framebuffer_size_deploy(int x, int y);
```

## 描述

更新屏幕缓冲区的像素尺寸。此操作**不会**影响窗口或屏幕缓冲区的实际大小，仅用于更新引擎内部记录的帧缓冲尺寸状态。

* 跟随窗口模式下为窗口尺寸按平台像素比缩放后的 backing 像素尺寸；
* 固定分辨率模式下为固定分辨率像素尺寸。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| x | int | 屏幕缓冲区像素宽度 |
| y | int | 屏幕缓冲区像素高度 |

## 返回值

无

## 用法示例

```cpp
// Retina 屏幕上 1000x600 窗口坐标对应的后备缓冲区像素尺寸
je_io_framebuffer_size_deploy(2000, 1200);
```

## 注意事项

- 此函数是基本接口，用于由图形后端或平台层向引擎报告帧缓冲尺寸变化
- 像素单位；窗口坐标尺寸请使用 [je_io_window_size_deploy](je_io_window_size_deploy.md)
- 通常在窗口尺寸变化、跨屏 DPI 变化或固定分辨率变更时调用此函数

## 相关接口

- [je_io_framebuffer_size_load](je_io_framebuffer_size_load.md) - 获取屏幕缓冲区像素尺寸
- [je_io_screen_size_deploy](je_io_screen_size_deploy.md) - 更新画面逻辑尺寸
- [je_io_window_size_deploy](je_io_window_size_deploy.md) - 更新窗口大小
