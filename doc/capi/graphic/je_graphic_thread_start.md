# je_graphic_thread_start

## 函数签名

```c
JE_API je_gl_context_t* je_graphic_thread_start(
    je_gl_interface_config_t config,
    je_game_universe_t* universe_instance,
    je_graphic_api_register_func_t register_func,
    je_gl_frame_job_func_t frame_rend_work,
    void* arg);
```

## 描述

创建图形线程。指定配置、图形库接口和帧更新函数创建一个图形绘制线程。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `config` | `je_gl_interface_config_t` | 图形接口配置 |
| `universe_instance` | `je_game_universe_t*` | Universe 实例指针 |
| `register_func` | `je_graphic_api_register_func_t` | API 注册函数 |
| `frame_rend_work` | `je_gl_frame_job_func_t` | 帧渲染工作函数 |
| `arg` | `void*` | 传递给帧渲染函数的用户参数 |

## 返回值

| 类型 | 描述 |
|------|------|
| `je_gl_context_t*` | 图形上下文指针 |

## 用法

此函数用于创建一个独立的图形渲染线程。

### 配置参数说明

```cpp
typedef struct je_gl_interface_config_t {
    size_t m_msaa;                // MSAA 采样数（0 表示关闭）
    size_t m_fps;                 // 帧率限制（0 启用垂直同步）
    void* m_userdata;             // 平台相关的用户数据
    bool m_scale_framebuffer;     // 后备帧缓冲是否跟随显示器内容缩放（false：与窗口坐标 1:1）
} je_gl_interface_config_t;
```

此结构只包含图形上下文/呈现相关的创建配置。窗口属性属于独立于图形线程的持久状态，通过 `je_io_window_*` 接口控制：可在创建图形线程前调用以指定初始窗口大小、标题、状态等，也可在运行时修改，无需重启图形线程。

`m_scale_framebuffer` 只在屏幕坐标可以相对像素缩放的平台上有效（macOS）：为 `false` 时后备帧缓冲与窗口坐标 1:1，各平台一致，Retina 上由系统放大显示；为 `true` 时后备缓冲像素是窗口坐标的内容缩放倍（Retina 为 2 倍），屏幕目标的视口仍以窗口坐标记录，由图形后端换算。

### 示例

```cpp
// 预设初始窗口属性（可选）
je_io_window_size_update_request(1280, 720);
je_io_window_title_update_request("My Game");
je_io_window_state_update_request(JE_IO_WINDOW_STATE_WINDOWED);

je_gl_interface_config_t config = {};
config.m_msaa = 4;
config.m_fps = 60;

je_gl_context_t* ctx = je_graphic_thread_start(
    config,
    universe,
    je_graphic_using_opengl3_apis,
    my_frame_render,
    my_data
);
```

## 注意事项

- 创建出来的图形线程需要使用 `je_graphic_thread_terminate` 释放
- 帧更新操作 `je_graphic_update` 将调用指定的帧更新函数
- 窗口标题、尺寸、状态和是否可调整大小不再由图形配置文件指定，而由 `je_io_window_*` 管理

## 相关接口

- [je_graphic_thread_terminate](je_graphic_thread_terminate.md) - 终止图形线程
- [je_graphic_update](je_graphic_update.md) - 更新图形帧
