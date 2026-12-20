# je_gui_backend_logic_update

## 函数签名

```c
JE_API void je_gui_backend_logic_update(void);
```

## 描述

GUI 逻辑阶段：在本后端 ImGui 的 `NewFrame` 之后调用，构建本帧的 ImGui 绘制数据。

* 执行 `ImGui::NewFrame()` 之后的帧准备：铺主视口停靠宿主窗口、刷新按键状态；
* 恢复全部 GUI 协程（包括编辑器窗口、状态栏、主线程队列中的任务等）；
* 调用 `ImGui::Render()` 生成绘制数据；
* 不执行任何绘制或呈现操作。

此接口返回后，图形同步线程才会释放 GUI 逻辑门，允许宇宙线程进入下一帧世界逻辑，因此在此接口内（包括 GUI 协程中）访问世界数据是安全的。

## 参数

无参数。

## 返回值

无返回值。

## 用法

此接口用于对接自定义渲染 API 时的 GUI 逻辑阶段。必须在同一帧的渲染阶段调用 `je_gui_backend_render_update` 完成绘制。

```cpp
// 逻辑阶段（图形实现 update_frame_ready 中）
ImGui_ImplDX11_NewFrame();
ImGui_ImplGlfw_NewFrame();
je_gui_backend_logic_update();

// ... 随后释放逻辑门，进入渲染阶段 ...

// 渲染阶段（图形实现 update_draw_commit 中）
je_gui_backend_render_update(
    [](void*)
    {
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    },
    nullptr);
```

## 注意事项

- 必须在 `je_gui_backend_init` 之后、且本后端 ImGui 平台的 `NewFrame` 之后调用
- 必须在图形同步线程上与 `je_gui_backend_render_update` 成对调用：先逻辑更新，后渲染更新
- 在此接口内不得执行绘制或呈现
- Debug 构建下，仅允许在图形实现的 `update_frame_ready` 内调用；放到其他阶段（例如 `update_draw_commit`）会触发断言，且已初始化 GUI 的图形实现每帧都必须调用一次

## 相关接口

- [je_gui_backend_render_update](je_gui_backend_render_update.md) - GUI 渲染阶段
- [je_gui_backend_init](je_gui_backend_init.md) - 初始化 ImGUI
- [je_gui_backend_shutdown](je_gui_backend_shutdown.md) - 关闭 ImGUI
