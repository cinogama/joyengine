#pragma once

// ============================================================================
// jeecs/gui.hpp —— GUI 后端对接：je_gui_backend_*（ImGui 胶水层）C API
// =============================================================================

#include "jeecs/graphic.hpp"

JE_FORCE_CAPI

typedef uint64_t je_gui_user_image_handle_t;
typedef je_gui_user_image_handle_t(*je_gui_user_image_loader_t)(je_gl_context_t*, je_gl_texture_2d_t*);
typedef void  (*je_gui_user_sampler_loader_t)(je_gl_context_t*, je_gl_shader_t*);

/*
je_gui_backend_init [基本接口]
初始化ImGUI
    * 参数1 是一个指向引擎图形上下文的指针
    * 参数2 是一个回调函数指针，用于获取一个纹理对应的底层图形库句柄以供ImGUI使用
    * 参数3 是一个回调函数指针，用于应用一个指定着色器指定的采样设置
    * 此接口仅适合用于对接自定义渲染API时使用
*/
JE_API void je_gui_backend_init(
    je_gl_context_t* gl_context,
    je_gui_user_image_loader_t get_img_res,
    je_gui_user_sampler_loader_t apply_shader_sampler);

typedef void (*je_gui_platform_draw_callback_t)(void*);

/*
je_gui_backend_logic_update [基本接口]
GUI 逻辑阶段：在本后端 ImGui 的 NewFrame 之后调用，构建本帧的 ImGui 绘制数据
    * 依次执行 ImGui::NewFrame() 的帧准备（停靠宿主窗口、按键状态）、恢复全部 GUI 协程、
        并调用 ImGui::Render() 生成绘制数据；不执行任何绘制或呈现
    * 此接口返回后图形同步线程才会释放 GUI 逻辑门，允许下一帧世界逻辑开始；
        因此在此接口内访问世界数据是安全的
    * Debug 构建下，仅允许在图形实现的 update_frame_ready 内调用；
        在其他阶段（例如 update_draw_commit）调用会触发断言
    * 此接口仅适合用于对接自定义渲染API时使用
请参见：
    je_gui_backend_render_update
*/
JE_API void je_gui_backend_logic_update(void);

/*
je_gui_backend_render_update [基本接口]
GUI 渲染阶段：将 je_gui_backend_logic_update 构建的本帧绘制数据交给图形后端绘制
    * 调用 platform_draw_callback(data) 执行实际绘制，随后更新并绘制多视口平台窗口
    * 必须在同一线程上跟随本帧的 je_gui_backend_logic_update 之后、下一次逻辑更新之前调用；
        不得在此恢复 GUI 协程或访问世界数据
    * Debug 构建下，仅允许在 update_frame_ready 返回之后的渲染阶段调用，否则触发断言
    * 此接口仅适合用于对接自定义渲染API时使用
请参见：
    je_gui_backend_logic_update
*/
JE_API void je_gui_backend_render_update(
    je_gui_platform_draw_callback_t platform_draw_callback,
    /* OPTIONAL */ void* data);

/*
je_gui_backend_shutdown [基本接口]
图形接口关闭时，请调用此接口关闭ImGUI
    * 参数reboot用于指示当前是否正在重启图形接口，由统一基础图形接口给出
*/
JE_API void je_gui_backend_shutdown(bool reboot);

/*
je_gui_backend_shutdown_callback [基本接口]
当通过关闭窗口等，请求关闭图形接口时，可以调用此函数用于询问ImGUI注册的
退出回调，获取是否确认关闭
    * 返回 true 表示注册的回调函数不存在或建议关闭图形接口
*/
JE_API bool je_gui_backend_shutdown_callback(void);
typedef je_gui_user_image_handle_t je_GuiUserImageHandle;
typedef je_gui_user_image_loader_t je_GuiUserImageLoader;
typedef je_gui_user_sampler_loader_t je_GuiUserSamplerLoader;
typedef je_gui_platform_draw_callback_t je_GuiPlatformDrawCallback;

JE_FORCE_CAPI_END
