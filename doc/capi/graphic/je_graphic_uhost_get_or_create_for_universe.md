# je_graphic_uhost_get_or_create_for_universe

## 函数签名

```c
JE_API jeecs::graphic_uhost* je_graphic_uhost_get_or_create_for_universe(
    void* universe,
    const je_gl_interface_config_t* config);
```

## 描述

获取或创建指定 Universe 的可编程图形上下文接口 (uhost)。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `universe` | `void*` | Universe 实例指针 |
| `config` | `const je_gl_interface_config_t*` | 图形配置（可为 `nullptr`） |

## 返回值

| 类型 | 描述 |
|------|------|
| `jeecs::graphic_uhost*` | 可编程图形上下文接口指针 |

## 用法

此函数用于为 Universe 获取或创建图形上下文管理器。

### 示例

```cpp
je_universe* universe = je_ecs_universe_create();

// 使用默认配置
jeecs::graphic_uhost* host = je_graphic_uhost_get_or_create_for_universe(universe, nullptr);

// 或指定图形上下文配置
je_gl_interface_config_t config = {};
config.m_msaa = 4;
config.m_fps = 0;

// 窗口属性通过 je_io_window_* 预设或运行时修改，不需要通过图形配置传入
je_io_window_size_update_request(1920, 1080);
je_io_window_state_update_request(JE_IO_WINDOW_STATE_MAXIMIZED);

jeecs::graphic_uhost* host = je_graphic_uhost_get_or_create_for_universe(universe, &config);
```

## 注意事项

- `config` 只包含图形上下文配置（MSAA、帧率限制、平台用户数据等）
- 若图形接口已经创建且传入非空 `config`，则调用 `je_graphic_thread_reboot` 以应用图形配置
- 窗口尺寸、标题、状态、是否可调整大小属于窗口属性，通过 `je_io_window_*` 在创建前预设或在运行时修改，无需重启图形线程
- 若需要使用默认配置或不改变图形设置，请传入 `nullptr`
- 创建出的 uhost 将通过 `je_ecs_universe_exit_callback_register` 注册退出回调

## 相关接口

- [je_graphic_uhost_get_context](je_graphic_uhost_get_context.md) - 获取图形上下文
- [je_graphic_uhost_alloc_branch](je_graphic_uhost_alloc_branch.md) - 分配绘制组
