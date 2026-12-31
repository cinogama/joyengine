#pragma once

#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/basic.hpp"
#include "jeecs/components.hpp"
#include "jeecs/game.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/math.hpp"
#include "jeecs/srp.hpp"

#include <cstdint>
#include <map>
#include <shared_mutex>

namespace jeecs::graphic
{
    struct ScriptableRenderPipelineSystem;

    /*
    SrpFrameContext [帧上下文]
    SRP 每帧传给已注册渲染阶段的上下文（C API 中为不透明指针
    je_srp_frame_context_t），仅在当前帧的阶段回调执行期间有效。

    帧公共状态由 SRP 在 begin_frame 填充：屏幕画面逻辑尺寸、屏幕缓冲区
    像素尺寸、着色器时间与公共更新命令缓冲（资源上传/UBO 更新，即使窗口
    跳过绘制也会提交）。渲染阶段通过 allocate_branch 申请本帧的渲染分支：
    分支按 priority（通常取相机的 Renderer::Rendqueue）在本帧内复用，
    帧尾回收未用分支。
    */
    struct SrpFrameContext
    {
        game_world world;

        je_graphic_uhost_t* graphic_host;
        je_gl_context_t* graphic_context;

        // 屏幕画面逻辑尺寸（窗口坐标；固定分辨率模式下为固定分辨率）
        size_t screen_width;
        size_t screen_height;
        // 屏幕缓冲区像素尺寸
        size_t framebuffer_width;
        size_t framebuffer_height;

        // 当前着色器时间（见 ScriptableRenderPipelineSystem::current_shader_time）
        math::vec4 shader_time;

        // 公共资源更新命令缓冲（更新分支最低优先级，先于所有绘制分支提交）
        je_gl_command_buffer_t* update_command;

        ScriptableRenderPipelineSystem* pipeline;

        SrpFrameContext(game_world w);

        je_render_branch_t* allocate_branch(int priority);
        je_gl_command_buffer_t* new_command_buffer(
            je_render_branch_t* branch,
            /* OPTIONAL */ je_gl_frame_buffer_t* framebuffer,
            const je_gl_viewport_t* viewport);
    };

    /*
    ScriptableRenderPipelineSystem [系统]
    Scriptable 渲染管线骨架（注册名 `Graphic::ScriptableRenderPipelineSystem`）：
    自身不执行具体绘制，只在 GraphicUpdate 阶段按优先级顺序调用注册的
    渲染阶段；同时负责图形宿主、公共更新分支、渲染分支池与每帧相机矩阵更新。

    渲染阶段由外部经 C API（jeecs/srp.hpp）注册/解除，优先级唯一；
    注册表由读写锁保护。
    */
    struct ScriptableRenderPipelineSystem : public BasePipelineInterface
    {
        struct stage_t
        {
            je_srp_stage_func_t func;
            je_srp_free_func_t free_func;
            void* userdata;
        };

        // 已注册渲染阶段，std::map 迭代顺序即优先级升序。
        std::map<int32_t, stage_t> m_stages;
        mutable std::shared_mutex m_stages_mx;

        size_t m_screen_width;
        size_t m_screen_height;
        size_t m_framebuffer_width;
        size_t m_framebuffer_height;

        SrpFrameContext m_frame_context;

        ScriptableRenderPipelineSystem(game_world world);
        ~ScriptableRenderPipelineSystem();

        bool register_stage(
            int32_t priority,
            je_srp_stage_func_t func,
            /* OPTIONAL */ je_srp_free_func_t free_func,
            /* OPTIONAL */ void* userdata);
        bool unregister_stage(int32_t priority);

        void GraphicUpdate();

        void begin_frame();
        void end_frame();
        void update_camera_matrices();
        static math::vec4 current_shader_time();
    };
}
