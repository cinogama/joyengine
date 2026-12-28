# je_io_screen_size_deploy

## 函数签名

```cpp
JE_API void je_io_screen_size_deploy(int x, int y);
```

## 描述

更新屏幕画面的逻辑/布局尺寸。此操作**不会**影响窗口或屏幕缓冲区的实际大小，仅用于更新引擎内部记录的画面尺寸状态。

* 跟随窗口模式（`je_gl_interface_config_t` 的帧缓冲宽高均为 0）下，画面逻辑尺寸等于窗口尺寸；
* 固定分辨率模式下，画面逻辑尺寸等于固定分辨率（像素尺寸）。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| x | int | 屏幕画面逻辑宽度（窗口坐标/布局单位） |
| y | int | 屏幕画面逻辑高度（窗口坐标/布局单位） |

## 返回值

无

## 用法示例

```cpp
// 屏幕画面逻辑尺寸与窗口尺寸一致（跟随窗口模式）
je_io_screen_size_deploy(1280, 720);
```

## 注意事项

- 此函数是基本接口，用于由图形后端或平台层向引擎报告画面尺寸变化
- 窗口坐标单位；帧缓冲的像素尺寸请使用 [je_io_framebuffer_size_deploy](je_io_framebuffer_size_deploy.md)
- 通常在窗口尺寸变化、切换固定分辨率模式时调用此函数

## 相关接口

- [je_io_screen_size_load](je_io_screen_size_load.md) - 获取屏幕画面的逻辑尺寸
- [je_io_framebuffer_size_deploy](je_io_framebuffer_size_deploy.md) - 更新屏幕缓冲区像素尺寸
- [je_io_window_size_deploy](je_io_window_size_deploy.md) - 更新窗口大小
