# je_io_window_fetch_update_request

## 函数签名

```cpp
JE_API bool je_io_window_fetch_update_request(je_io_window_update_t* out_update);
```

## 描述

获取当前是否有待处理的窗口属性更新请求，并填充窗口属性请求快照。此函数供图形后端在创建窗口时及主循环中调用。

窗口尺寸、标题、状态和是否可调整大小共用一个更新标记：任意一项被请求更新都会置位该标记，调用本函数后清除。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| out_update | je_io_window_update_t* | 输出参数，接收当前窗口属性请求快照 |

## 返回值

| 类型 | 描述 |
|------|------|
| bool | true 表示自上次调用后至少有一项属性被请求更新；false 表示无新请求 |

## 窗口属性请求快照

```cpp
typedef struct je_io_window_update_t {
    int m_width;
    int m_height;
    const char* m_title;
    bool m_resizable;
    je_io_window_state_t m_state;
} je_io_window_update_t;
```

## 用法示例

```cpp
je_io_window_update_t update;
if (je_io_window_fetch_update_request(&update)) {
    // 有至少一项窗口属性更新请求，按快照应用
    // update.m_width / update.m_height / update.m_title / update.m_resizable / update.m_state
}
```

## 注意事项

- 无论返回 true 或 false，`out_update` 都会填入当前窗口属性请求快照；创建窗口时可直接用该快照作为初始属性
- 此函数是一次性获取，调用后更新标记被清除
- `out_update->m_title` 指向线程局部的字符串副本，仅在当前线程内有效，直到下一次调用此函数或 `je_io_window_title_load`
- 通常由图形后端在创建窗口时及主循环中调用
- 窗口属性改变后不需要重启图形线程，图形后端在当前窗口上应用即可

## 相关接口

- [je_io_window_size_update_request](je_io_window_size_update_request.md) - 请求调整窗口大小
- [je_io_window_title_update_request](je_io_window_title_update_request.md) - 请求调整窗口标题
- [je_io_window_state_update_request](je_io_window_state_update_request.md) - 请求切换窗口状态
- [je_io_window_resizable_update_request](je_io_window_resizable_update_request.md) - 请求设置窗口是否可调整大小
