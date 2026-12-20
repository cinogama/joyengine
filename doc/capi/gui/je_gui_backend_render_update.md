# je_gui_backend_render_update

## 函数签名

```c
JE_API void je_gui_backend_render_update(
    je_gui_platform_draw_callback_t platform_draw_callback,
    void* data);
```

## 描述

GUI 渲染阶段：将 `je_gui_backend_logic_update` 构建的本帧绘制数据交给图形后端绘制。

* 必要时对 ImGui 顶点颜色做 sRGB 线性化，然后调用 `platform_draw_callback(data)` 执行实际绘制；
* 开启多视口时更新并绘制多视口平台窗口。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `platform_draw_callback` | `je_gui_platform_draw_callback_t` | 平台绘制回调函数（不得为空），通常在此调用 ImGui 后端的 `RenderDrawData(ImGui::GetDrawData())` |
| `data` | `void*` | 传递给回调函数的用户数据（可为 `nullptr`） |

### 回调函数类型

```cpp
typedef void (*je_gui_platform_draw_callback_t)(void*);
```

## 返回值

无返回值。

## 用法

此函数用于对接自定义渲染 API 时的 GUI 渲染阶段。

```cpp
void my_draw_callback(void* data) {
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// 在渲染阶段（图形实现 update_draw_commit 中）调用
je_gui_backend_render_update(my_draw_callback, my_data);
```

## 注意事项

- 必须在同一帧的 `je_gui_backend_logic_update` 之后、下一次逻辑更新之前调用
- 不得在此接口中恢复 GUI 协程或访问世界数据
- Debug 构建下，仅允许在 `update_frame_ready` 返回之后的渲染阶段调用，否则触发断言
- 此接口仅适合用于对接自定义渲染 API 时使用

## 相关接口

- [je_gui_backend_logic_update](je_gui_backend_logic_update.md) - GUI 逻辑阶段
- [je_gui_backend_init](je_gui_backend_init.md) - 初始化 ImGUI
- [je_gui_backend_shutdown](je_gui_backend_shutdown.md) - 关闭 ImGUI
