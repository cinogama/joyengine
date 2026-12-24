# je_graphic_update

## 函数签名

```c
JE_API bool je_graphic_update(
    je_gl_context_t* thread_handle,
    je_gl_update_sync_mode_t mode,
    je_gl_update_sync_callback_t callback_after_wait_may_null,
    void* callback_param);
```

## 描述

调度图形线程更新一帧。图形帧分为两个阶段：先执行 **GUI 逻辑阶段**（轮询事件、恢复 GUI 协程、构建 ImGui 绘制数据），随后释放 GUI 逻辑门，再执行 **渲染阶段**（提交命令、绘制、Present/swap）。

发出本帧请求前，此函数总会先等待上一帧渲染完毕（若上一帧仍在进行），然后调用回调（通常用于翻转双缓冲的链缓冲），再发出本帧请求。

## 参数

| 参数名 | 类型 | 描述 |
|--------|------|------|
| `thread_handle` | `je_gl_context_t*` | 图形上下文指针 |
| `mode` | `je_gl_update_sync_mode_t` | 发出请求后的同步模式 |
| `callback_after_wait_may_null` | `je_gl_update_sync_callback_t` | 等待上一帧渲染完毕后、发出本帧请求前调用的回调函数（可为 `nullptr`） |
| `callback_param` | `void*` | 回调函数参数 |

### 同步模式

| 模式 | 描述 |
|------|------|
| `JE_GL_WAIT_THIS_FRAME_END` | 阻塞直到当前帧渲染完毕。同步更简单，但当前帧的渲染/呈现无法与其他逻辑并行 |
| `JE_GL_WAIT_LAST_FRAME_END` | 发出请求后立即返回，不等待当前帧。当前帧的渲染/呈现与下一帧逻辑完全并行；适用于没有 GUI/主线程脚本访问世界数据的场景，调用方需自行保证共享数据完整性 |
| `JE_GL_WAIT_LAST_FRAME_AND_GUI_LOGIC_END` | 发出请求后阻塞直到当前帧的 GUI 逻辑阶段完成（GUI 协程已执行完毕、ImGui 绘制数据已构建），随后返回。GUI 逻辑与世界逻辑严格串行，而当前帧的渲染/呈现阶段继续与下一帧世界逻辑并行 |

## 返回值

| 类型 | 描述 |
|------|------|
| `bool` | 图形未终止且更新请求成功发出时返回 `true`；图形已终止时返回 `false` |

## 用法

此函数用于触发图形线程执行一帧的渲染操作。

### 示例

```cpp
// 简单同步模式
while (running) {
    je_graphic_update(ctx, JE_GL_WAIT_THIS_FRAME_END, nullptr, nullptr);
}

// 双缓冲 + GUI 逻辑门：世界逻辑与 GUI 逻辑串行，渲染/呈现与下一帧逻辑并行
void flip_buffers(void* param) {
    // 在上一帧渲染完毕、本帧请求发出前翻转链缓冲
}

while (running) {
    je_graphic_update(ctx, JE_GL_WAIT_LAST_FRAME_AND_GUI_LOGIC_END, flip_buffers, my_host);

    // GUI 逻辑阶段已完成，可以安全推进下一帧世界逻辑
    do_world_logic();
}
```

## 注意事项

- 所有模式在发出本帧请求前都会先等待上一帧渲染完毕并调用回调
- `JE_GL_WAIT_LAST_FRAME_END` 不等待 GUI 逻辑阶段，存在 GUI/主线程脚本访问世界数据时不得使用（会与世界逻辑并发）
- `JE_GL_WAIT_LAST_FRAME_AND_GUI_LOGIC_END` 依赖图形实现按两阶段协议拆分 `frame_logic` / `frame_render_begin` / `frame_render_end` / `frame_present`；Debug 构建下引擎会断言校验——已初始化 GUI 的图形实现必须在 `frame_logic` 内完成 `je_gui_backend_logic_update`
- 回调在持有内部互斥锁时调用，不应在回调内递归调用图形更新接口

## 相关接口

- [je_graphic_thread_start](je_graphic_thread_start.md) - 创建图形线程
