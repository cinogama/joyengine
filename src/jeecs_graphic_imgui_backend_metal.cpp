#define JE_IMPL
#include "jeecs/graphic.hpp"
#include "jeecs/gui.hpp"

#ifdef JE_ENABLE_METAL_GAPI
#include "jeecs_graphic_imgui_backend_api.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_metal.h>

void jegui_init_metal(
    je_gl_context_t* ctx,
    je_gui_user_image_loader_t get_img_res,
    je_gui_user_sampler_loader_t apply_shader_sampler,
    void* window_handle,
    MTL::Device* device)
{
    je_gui_backend_init(ctx, get_img_res, apply_shader_sampler);
    ImGui_ImplGlfw_InitForOther((GLFWwindow*)window_handle, true);
    ImGui_ImplMetal_Init(device);

    // 立即创建字体纹理与深度模板状态：ImGui 在 NewFrame 时就要读取字体纹理 ID，
    // 而 ImGui_ImplMetal_NewFrame 已推迟到渲染阶段（frame_render_begin），不能再靠它懒创建
    ImGui_ImplMetal_CreateDeviceObjects(device);
}

void jegui_logic_metal(double screen_scale)
{
    ImGui_ImplGlfw_NewFrame();

    // 屏幕的 drawable 由引擎自建的 CAMetalLayer 提供，像素密度是 layer 的 contentsScale。
    // ImGui_ImplGlfw 取的 glfwGetFramebufferSize 来自视图的后备换算，未必与之一致，
    // 所以以引擎实际应用到 drawable 的缩放为准
    ImGui::GetIO().DisplayFramebufferScale =
        ImVec2((float)screen_scale, (float)screen_scale);

    je_gui_backend_logic_update();
}

void jegui_render_begin_metal(MTL::RenderPassDescriptor* rend_pass_desc)
{
    ImGui_ImplMetal_NewFrame(rend_pass_desc);
}

void jegui_render_metal(
    MTL::CommandBuffer* command_buffer,
    MTL::RenderCommandEncoder* command_encoder)
{
    struct MetalRendCommandStates
    {
        MTL::CommandBuffer* m_command_buffer;
        MTL::RenderCommandEncoder* m_command_encoder;
    } metal_states = { command_buffer, command_encoder };

    je_gui_backend_render_update(
        [](void* state)
        { 
            MetalRendCommandStates* metal_states =
                static_cast<MetalRendCommandStates*>(state);

            ImGui_ImplMetal_RenderDrawData(
                ImGui::GetDrawData(),
                metal_states->m_command_buffer,
                metal_states->m_command_encoder); 
        },
        &metal_states);
}

void jegui_shutdown_metal(bool reboot)
{
    je_gui_backend_shutdown(reboot);
    ImGui_ImplMetal_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}
#endif