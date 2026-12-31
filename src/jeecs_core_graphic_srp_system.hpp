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
#include <optional>
#include <shared_mutex>
#include <vector>

namespace jeecs::graphic
{
    struct ScriptableRenderPipelineSystem;

    /*
    SrpCameraContext [摄像机上下文]
    SRP 遍历摄像机时填充的当前摄像机信息（仅在摄像机帧内任务回调执行期间有效）。
    由帧上下文（SrpFrameContext::camera）指向。
    */
    struct SrpCameraContext
    {
        game_entity camera;

        const Camera::Projection* projection;
        const Camera::FrustumCulling* frustum_culling;
        const Renderer::Rendqueue* rendqueue;
        const Camera::Viewport* viewport;
        const Camera::RendToFramebuffer* rend_to_framebuffer;
        const Camera::Clear* clear;

        // 可空：为空时渲染到屏幕
        framebuffer* target_framebuffer;
        size_t target_width;
        size_t target_height;
        size_t display_width;
        size_t display_height;
        float pixel_scale_x;
        float pixel_scale_y;

        SrpCameraContext();
    };

    /*
    SrpFrameContext [帧上下文]
    SRP 每帧传给已注册渲染任务的上下文（C API 中为不透明指针
    je_srp_frame_context_t），仅在当前帧的任务回调执行期间有效。

    帧公共状态由 SRP 在 begin_frame 填充：画面逻辑尺寸、帧缓冲像素尺寸、
    着色器时间、公共资源更新命令缓冲；渲染任务可通过 allocate_branch /
    new_command_buffer 申请本帧的渲染分支。摄像机帧内任务执行期间 camera
    指向当前摄像机上下文。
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

        // 可空：仅在摄像机帧内任务回调期间非空
        const SrpCameraContext* camera;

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
    不负责具体绘制，只做帧编排与渲染前准备：
      * 每帧读取画面/帧缓冲尺寸、更新全部摄像机矩阵、开启公共更新分支；
      * 按优先级执行摄像机渲染前任务（每帧一次）；
      * 遍历摄像机（按 Renderer::Rendqueue 升序）：解析渲染目标、更新该摄像机
        的共用 UBO（Camera::Projection::default_uniform_buffer）、开启摄像机
        pass（清屏/清深度/绑定共用 UBO），再把 rend_chain 传给按优先级执行的
        摄像机帧内任务；
      * 按优先级执行摄像机渲染后任务（每帧一次）；
      * 帧尾回收本帧未使用的渲染分支。

    任务由外部经 C API（jeecs/srp.hpp）注册/解除，各自任务表内优先级唯一；
    注册表由读写锁保护。
    */
    struct ScriptableRenderPipelineSystem : public BasePipelineInterface
    {
        struct frame_stage_t
        {
            je_srp_frame_func_t func;
            je_srp_free_func_t free_func;
            void* userdata;
        };
        struct camera_stage_t
        {
            je_srp_camera_func_t func;
            je_srp_free_func_t free_func;
            void* userdata;
        };
        struct camera_arch_t
        {
            game_entity camera;
            const Camera::Projection* projection;
            const Renderer::Rendqueue* rendqueue;
            const Camera::Viewport* viewport;
            const Camera::RendToFramebuffer* rend_to_framebuffer;
            const Camera::FrustumCulling* frustum_culling;
            const Camera::Clear* clear;
        };
        struct camera_target_t
        {
            framebuffer* framebuffer;
            size_t width;
            size_t height;
            size_t display_width;
            size_t display_height;
            float pixel_scale_x;
            float pixel_scale_y;
        };

        // 三类任务表，各自按优先级升序；优先级在各自表内唯一。
        std::map<int32_t, frame_stage_t> m_camera_pre_stages;
        std::map<int32_t, camera_stage_t> m_camera_frame_stages;
        std::map<int32_t, frame_stage_t> m_camera_post_stages;
        mutable std::shared_mutex m_stages_mx;

        size_t m_screen_width;
        size_t m_screen_height;
        size_t m_framebuffer_width;
        size_t m_framebuffer_height;

        std::vector<camera_arch_t> m_cameras;
        SrpCameraContext m_camera_context;
        SrpFrameContext m_frame_context;

        ScriptableRenderPipelineSystem(game_world world);
        ~ScriptableRenderPipelineSystem();

        bool register_camera_pre_stage(
            int32_t priority,
            je_srp_frame_func_t func,
            /* OPTIONAL */ je_srp_free_func_t free_func,
            /* OPTIONAL */ void* userdata);
        bool unregister_camera_pre_stage(int32_t priority);

        bool register_camera_frame_stage(
            int32_t priority,
            je_srp_camera_func_t func,
            /* OPTIONAL */ je_srp_free_func_t free_func,
            /* OPTIONAL */ void* userdata);
        bool unregister_camera_frame_stage(int32_t priority);

        bool register_camera_post_stage(
            int32_t priority,
            je_srp_frame_func_t func,
            /* OPTIONAL */ je_srp_free_func_t free_func,
            /* OPTIONAL */ void* userdata);
        bool unregister_camera_post_stage(int32_t priority);

        void GraphicUpdate();

        void begin_frame();
        void end_frame();
        void update_camera_matrices();
        void update_default_uniform_buffer(
            const Camera::Projection& projection,
            const float(&view)[4][4],
            const float(&proj)[4][4],
            const float(&vp)[4][4],
            const math::vec4& shader_time);
        void collect_cameras(std::vector<camera_arch_t>& cameras);
        std::optional<camera_target_t> resolve_camera_target(
            const camera_arch_t& camera) const;
        je_gl_command_buffer_t* begin_camera_pass(
            je_render_branch_t* branch,
            /* OPTIONAL */ const Camera::Viewport* viewport,
            /* OPTIONAL */ framebuffer* rend_aim_buffer,
            size_t width, size_t height,
            /* OPTIONAL */ const Camera::Clear* clear,
            const Camera::Projection& projection);
        static math::vec4 current_shader_time();
    };
}
