#define JE_IMPL
#include "jeecs/graphic.hpp"
#include "jeecs/gui.hpp"
#include "jeecs/prefix.hpp"

#if defined(JE_ENABLE_VK120_GAPI)
#include "jeecs_graphic_imgui_backend_api.hpp"

#include <imgui.h>
#include <imgui_impl_vulkan.h>

#ifdef JE_GL_USE_EGL_INSTEAD_GLFW
#   if JE4_CURRENT_PLATFORM == JE4_PLATFORM_ANDROID
#       include <imgui_impl_android.h>
#       include "jeecs_graphic_imgui_backend_android_api.hpp"
#   endif
#else
#   include <imgui_impl_glfw.h>
#   include <GLFW/glfw3.h>
#endif

void jegui_init_vk120(
    je_gl_context_t *ctx,
    je_gui_user_image_loader_t get_img_res,
    je_gui_user_sampler_loader_t apply_shader_sampler,
    void *window_handle,
    ImGui_ImplVulkan_InitInfo *vkinfo,
    VkRenderPass pass,
    VkCommandBuffer cmdbuf,
    jegui_vkapi_loader_func_t loader_func_maynull,
    void *user_data)
{
    je_gui_backend_init(ctx, get_img_res, apply_shader_sampler);

    if (loader_func_maynull != nullptr)
        ImGui_ImplVulkan_LoadFunctions(loader_func_maynull, user_data);

#ifdef JE_GL_USE_EGL_INSTEAD_GLFW
#   if JE4_CURRENT_PLATFORM == JE4_PLATFORM_ANDROID
    jegui_android_init(window_handle);
#   else
#       error Unsupport platform.
#   endif
#else
    ImGui_ImplGlfw_InitForVulkan((GLFWwindow *)window_handle, true);
#endif
    ImGui_ImplVulkan_Init(vkinfo, pass);

    ImGui_ImplVulkan_CreateFontsTexture(cmdbuf);
}

void jegui_logic_vk120(float screen_scale)
{
#ifdef JE_GL_USE_EGL_INSTEAD_GLFW
#   if JE4_CURRENT_PLATFORM == JE4_PLATFORM_ANDROID
    ImGuiIO &io = ImGui::GetIO();

    jegui_android_PollUnicodeChars();
    // Open on-screen (soft) input if requested by Dear ImGui
    static bool WantTextInputLast = false;
    if (io.WantTextInput && !WantTextInputLast)
        jegui_android_ShowSoftKeyboardInput();
    WantTextInputLast = io.WantTextInput;

    jegui_android_handleInputEvent();

#   else
#       error Unsupport platform.
#   endif
#endif

    ImGui_ImplVulkan_NewFrame();
#ifdef JE_GL_USE_EGL_INSTEAD_GLFW
#   if JE4_CURRENT_PLATFORM == JE4_PLATFORM_ANDROID
    ImGui_ImplAndroid_NewFrame();
#   else
#       error Unsupport platform.
#   endif
#else
    ImGui_ImplGlfw_NewFrame();
#endif

    // 屏幕目标是交换链图像，ImGui 的 framebuffer scale 以「交换链像素 / 窗口坐标」为准
    //（Android 上为 1）。ImGui_ImplGlfw 从 glfwGetFramebufferSize 取的值在 macOS 上未必
    // 与交换链一致，所以不用它
    ImGui::GetIO().DisplayFramebufferScale =
        ImVec2(screen_scale, screen_scale);

    je_gui_backend_logic_update();
}

void jegui_render_vk120(VkCommandBuffer cmdbuf)
{
    je_gui_backend_render_update(
        [](void *p_cmdbuf)
        {
            ImGui_ImplVulkan_RenderDrawData(
                ImGui::GetDrawData(),
                *static_cast<VkCommandBuffer *>(p_cmdbuf));
        },
        &cmdbuf);
}

void jegui_shutdown_vk120(bool reboot)
{
    je_gui_backend_shutdown(reboot);
    ImGui_ImplVulkan_Shutdown();
#ifdef JE_GL_USE_EGL_INSTEAD_GLFW
#   if JE4_CURRENT_PLATFORM == JE4_PLATFORM_ANDROID
    jegui_android_shutdown();
#   else
#   error Unsupport platform.
#   endif
#else
    ImGui_ImplGlfw_Shutdown();
#endif
    ImGui::DestroyContext();
}
#endif
