# je_io_framebuffer_size_update_request

## 函数签名

```cpp
JE_API void je_io_framebuffer_size_update_request(int x, int y);
```

## 描述

请求将屏幕缓冲区调整为指定像素尺寸。

* 可在窗口创建前调用以指定初始分辨率，也可在运行时调用；
* 图形后端按平台像素比把像素分辨率换算为窗口尺寸并调整窗口；
* 跟随窗口模式下，窗口尺寸变化同步带动帧缓冲尺寸变化；
* 固定分辨率模式下，该请求更新固定分辨率（并按同一换算调整窗口尺寸）；
* 会置位窗口共用更新标记，图形后端通过 `je_io_window_fetch_update_request` 取得请求快照。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| x | int | 期望的屏幕缓冲区像素宽度（需大于 0） |
| y | int | 期望的屏幕缓冲区像素高度（需大于 0） |

## 返回值

无

## 用法示例

```cpp
// 在 Retina（2x）屏幕上得到 1920x1080 的后备像素分辨率（窗口约 960x540 点）
je_io_framebuffer_size_update_request(1920, 1080);
```

## 注意事项

- 窗口尺寸换算公式：`窗口尺寸 = 帧缓冲像素分辨率 / 平台像素比`
- 与 [je_io_window_size_update_request](je_io_window_size_update_request.md) 互斥：最后一次请求生效
- 该请求为一次性快照，被 `je_io_window_fetch_update_request` 取走后清零

## 相关接口

- [je_io_framebuffer_size_load](je_io_framebuffer_size_load.md) - 获取屏幕缓冲区像素尺寸
- [je_io_window_size_update_request](je_io_window_size_update_request.md) - 请求调整窗口尺寸（窗口坐标）
- [je_io_window_fetch_update_request](je_io_window_fetch_update_request.md) - 获取窗口属性更新请求
