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
}

void jegui_logic_metal(MTL::RenderPassDescriptor* rend_pass_desc)
{
    ImGui_ImplMetal_NewFrame(rend_pass_desc);
    ImGui_ImplGlfw_NewFrame();

    je_gui_backend_logic_update();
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