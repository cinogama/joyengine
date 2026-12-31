#define JE_IMPL
#include "jeecs/basic.hpp"
#include "jeecs/clock.hpp"
#include "jeecs/components.hpp"
#include "jeecs/ecs.hpp"
#include "jeecs/game.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/io.hpp"
#include "jeecs/math.hpp"
#include "jeecs/prefix.hpp"
#include "jeecs/srp.hpp"
#include "jeecs/typing.hpp"
#include "jeecs_core_graphic_srp_system.hpp"

#include <mutex>
#include <shared_mutex>
#include <vector>

namespace jeecs::graphic
{
    using namespace slice_requirement;

    namespace
    {
        template<typename StageT>
        bool register_stage_entry(
            std::shared_mutex& mx,
            std::map<int32_t, StageT>& stages,
            int32_t priority,
            const StageT& stage)
        {
            std::unique_lock<std::shared_mutex> lock(mx);
            if (stages.find(priority) != stages.end())
                return false;

            stages.emplace(priority, stage);
            return true;
        }

        template<typename StageT>
        bool unregister_stage_entry(
            std::shared_mutex& mx,
            std::map<int32_t, StageT>& stages,
            int32_t priority)
        {
            StageT removed{ nullptr, nullptr, nullptr };
            {
                std::unique_lock<std::shared_mutex> lock(mx);
                auto found = stages.find(priority);
                if (found == stages.end())
                    return false;

                removed = found->second;
                stages.erase(found);
            }

            // 锁外回调：free_func 可安全访问 SRP 的注册/解除接口。
            if (removed.free_func != nullptr)
                removed.free_func(removed.userdata);
            return true;
        }
    }

    SrpCameraContext::SrpCameraContext()
        : camera()
        , projection(nullptr)
        , frustum_culling(nullptr)
        , rendqueue(nullptr)
        , viewport(nullptr)
        , rend_to_framebuffer(nullptr)
        , clear(nullptr)
        , target_framebuffer(nullptr)
        , target_width(0)
        , target_height(0)
        , display_width(0)
        , display_height(0)
        , pixel_scale_x(1.f)
        , pixel_scale_y(1.f)
    {
    }

    SrpFrameContext::SrpFrameContext(game_world w)
        : world(w)
        , graphic_host(nullptr)
        , graphic_context(nullptr)
        , screen_width(0)
        , screen_height(0)
        , framebuffer_width(0)
        , framebuffer_height(0)
        , shader_time(0.f, 0.f, 0.f, 0.f)
        , update_command(nullptr)
        , pipeline(nullptr)
        , camera(nullptr)
    {
    }

    je_render_branch_t* SrpFrameContext::allocate_branch(int priority)
    {
        assert(pipeline != nullptr);
        return pipeline->allocate_branch(priority);
    }

    je_gl_command_buffer_t* SrpFrameContext::new_command_buffer(
        je_render_branch_t* branch,
        je_gl_frame_buffer_t* framebuffer,
        const je_gl_viewport_t* viewport)
    {
        return je_graphic_branch_new_command_buffer(branch, framebuffer, viewport);
    }

    ScriptableRenderPipelineSystem::ScriptableRenderPipelineSystem(game_world w)
        : BasePipelineInterface(w, nullptr)
        , m_screen_width(0)
        , m_screen_height(0)
        , m_framebuffer_width(0)
        , m_framebuffer_height(0)
        , m_camera_context()
        , m_frame_context(w)
    {
        assert(_m_graphic_host != nullptr);
    }

    ScriptableRenderPipelineSystem::~ScriptableRenderPipelineSystem()
    {
        struct pending_free_t
        {
            je_srp_free_func_t free_func;
            void* userdata;
        };

        std::vector<pending_free_t> pending;
        {
            std::unique_lock<std::shared_mutex> lock(m_stages_mx);
            auto collect = [&pending](auto& stages)
            {
                for (auto& entry : stages)
                    pending.push_back(pending_free_t{
                        entry.second.free_func, entry.second.userdata });
                stages.clear();
            };
            collect(m_camera_pre_stages);
            collect(m_camera_frame_stages);
            collect(m_camera_post_stages);
        }

        // 锁外回调：free_func 可安全访问 SRP 的注册/解除接口。
        for (auto& entry : pending)
            if (entry.free_func != nullptr)
                entry.free_func(entry.userdata);
    }

    bool ScriptableRenderPipelineSystem::register_camera_pre_stage(
        int32_t priority,
        je_srp_frame_func_t func,
        je_srp_free_func_t free_func,
        void* userdata)
    {
        assert(func != nullptr);
        return register_stage_entry(
            m_stages_mx, m_camera_pre_stages, priority,
            frame_stage_t{ func, free_func, userdata });
    }

    bool ScriptableRenderPipelineSystem::unregister_camera_pre_stage(int32_t priority)
    {
        return unregister_stage_entry(m_stages_mx, m_camera_pre_stages, priority);
    }

    bool ScriptableRenderPipelineSystem::register_camera_frame_stage(
        int32_t priority,
        je_srp_camera_func_t func,
        je_srp_free_func_t free_func,
        void* userdata)
    {
        assert(func != nullptr);
        return register_stage_entry(
            m_stages_mx, m_camera_frame_stages, priority,
            camera_stage_t{ func, free_func, userdata });
    }

    bool ScriptableRenderPipelineSystem::unregister_camera_frame_stage(int32_t priority)
    {
        return unregister_stage_entry(m_stages_mx, m_camera_frame_stages, priority);
    }

    bool ScriptableRenderPipelineSystem::register_camera_post_stage(
        int32_t priority,
        je_srp_frame_func_t func,
        je_srp_free_func_t free_func,
        void* userdata)
    {
        assert(func != nullptr);
        return register_stage_entry(
            m_stages_mx, m_camera_post_stages, priority,
            frame_stage_t{ func, free_func, userdata });
    }

    bool ScriptableRenderPipelineSystem::unregister_camera_post_stage(int32_t priority)
    {
        return unregister_stage_entry(m_stages_mx, m_camera_post_stages, priority);
    }

    void ScriptableRenderPipelineSystem::begin_frame()
    {
        const auto screen_size = jeecs::input::screensize();
        m_screen_width = (size_t)screen_size.x;
        m_screen_height = (size_t)screen_size.y;

        const auto framebuffer_size = jeecs::input::framebuffersize();
        m_framebuffer_width = (size_t)framebuffer_size.x;
        m_framebuffer_height = (size_t)framebuffer_size.y;

        branch_allocate_begin();
        update_camera_matrices();

        m_frame_context.world = get_world();
        m_frame_context.graphic_host = _m_graphic_host;
        m_frame_context.graphic_context = je_graphic_uhost_get_context(_m_graphic_host);
        m_frame_context.screen_width = m_screen_width;
        m_frame_context.screen_height = m_screen_height;
        m_frame_context.framebuffer_width = m_framebuffer_width;
        m_frame_context.framebuffer_height = m_framebuffer_height;
        m_frame_context.shader_time = current_shader_time();
        m_frame_context.update_command = update_command();
        m_frame_context.pipeline = this;
        m_frame_context.camera = nullptr;
    }

    void ScriptableRenderPipelineSystem::end_frame()
    {
        branch_allocate_end();
    }

    math::vec4 ScriptableRenderPipelineSystem::current_shader_time()
    {
        const double current_time = je_clock_time();
        return math::vec4(
            (float)current_time,
            (float)std::abs(2.0 * (current_time * 2.0 - double(int(current_time * 2.0)) - 0.5)),
            (float)std::abs(2.0 * (current_time - double(int(current_time)) - 0.5)),
            (float)std::abs(2.0 * (current_time / 2.0 - double(int(current_time / 2.0)) - 0.5)));
    }

    void ScriptableRenderPipelineSystem::update_default_uniform_buffer(
        const Camera::Projection& projection,
        const float(&view)[4][4],
        const float(&proj)[4][4],
        const float(&vp)[4][4],
        const math::vec4& shader_time)
    {
        BasePipelineInterface::default_uniform_buffer_data_t data;

        memcpy(data.m_v_float4x4, view, sizeof(view));
        memcpy(data.m_p_float4x4, proj, sizeof(proj));
        memcpy(data.m_vp_float4x4, vp, sizeof(vp));
        data.m_time[0] = shader_time.x;
        data.m_time[1] = shader_time.y;
        data.m_time[2] = shader_time.z;
        data.m_time[3] = shader_time.w;

        projection.default_uniform_buffer->update_buffer(
            update_command(), &data, sizeof(data));
    }

    void ScriptableRenderPipelineSystem::collect_cameras(std::vector<camera_arch_t>& cameras)
    {
        cameras.clear();
        for (auto&& [
            entity,
            projection,
            rendqueue,
            viewport,
            rendbuf,
            frustum_culling,
            clear
        ] :
        query_entity<
            view typesof(
                Camera::Projection&,
                Renderer::Rendqueue*,
                Camera::Viewport*,
                Camera::RendToFramebuffer*,
                Camera::FrustumCulling*,
                Camera::Clear*
            )
        >())
        {
            cameras.push_back(camera_arch_t{
                entity,
                &projection,
                rendqueue,
                viewport,
                rendbuf,
                frustum_culling,
                clear });
        }

        std::stable_sort(cameras.begin(), cameras.end(),
            [](const camera_arch_t& a, const camera_arch_t& b)
            {
                const int a_queue = a.rendqueue ? a.rendqueue->rend_queue : 0;
                const int b_queue = b.rendqueue ? b.rendqueue->rend_queue : 0;
                return a_queue < b_queue;
            });
    }

    std::optional<ScriptableRenderPipelineSystem::camera_target_t>
    ScriptableRenderPipelineSystem::resolve_camera_target(
        const camera_arch_t& camera) const
    {
        framebuffer* target_framebuffer = nullptr;
        if (camera.rend_to_framebuffer != nullptr)
        {
            if (!camera.rend_to_framebuffer->framebuffer.has_value())
                return std::nullopt;
            target_framebuffer =
                camera.rend_to_framebuffer->framebuffer.value().get();
        }

        const size_t target_width =
            target_framebuffer != nullptr ? target_framebuffer->width() : m_framebuffer_width;
        const size_t target_height =
            target_framebuffer != nullptr ? target_framebuffer->height() : m_framebuffer_height;

        const size_t display_width =
            target_framebuffer != nullptr ? target_width : m_screen_width;
        const size_t display_height =
            target_framebuffer != nullptr ? target_height : m_screen_height;

        // 目标尺寸为 0（窗口最小化）或显示区尺寸为 0 时没有可绘制区域，
        // 本帧跳过该摄像机。
        if (target_width == 0 || target_height == 0
            || display_width == 0 || display_height == 0)
            return std::nullopt;

        return camera_target_t{
            target_framebuffer,
            target_width,
            target_height,
            display_width,
            display_height,
            (float)target_width / (float)display_width,
            (float)target_height / (float)display_height };
    }

    je_gl_command_buffer_t* ScriptableRenderPipelineSystem::begin_camera_pass(
        je_render_branch_t* branch,
        const Camera::Viewport* viewport,
        framebuffer* rend_aim_buffer,
        size_t width,
        size_t height,
        const Camera::Clear* clear,
        const Camera::Projection& projection)
    {
        assert(width > 0 && height > 0);

        je_gl_frame_buffer_t* fb =
            rend_aim_buffer != nullptr ? rend_aim_buffer->resource() : nullptr;

        je_gl_viewport_t vp{};
        if (viewport != nullptr)
        {
            vp.x = (int32_t)(viewport->viewport.x * (float)width);
            vp.y = (int32_t)(viewport->viewport.y * (float)height);
            vp.width = (uint32_t)(viewport->viewport.z * (float)width);
            vp.height = (uint32_t)(viewport->viewport.w * (float)height);
        }
        else
        {
            vp.x = 0;
            vp.y = 0;
            vp.width = (uint32_t)width;
            vp.height = (uint32_t)height;
        }

        assert(vp.width > 0 && vp.height > 0);
        je_gl_command_buffer_t* cmd =
            je_graphic_branch_new_command_buffer(branch, fb, &vp);

        if (clear != nullptr)
        {
            const math::vec4 clear_color = clear->color.to_linear();
            const float clear_buffer_color[] = {
                clear_color.x, clear_color.y, clear_color.z, clear_color.w };
            je_graphic_cmd_clear_color(cmd, 0, clear_buffer_color);
        }
        je_graphic_cmd_clear_depth(cmd, 1.0);
        je_graphic_cmd_bind_uniform_buffer(cmd,
            projection.default_uniform_buffer->resource());
        return cmd;
    }

    void ScriptableRenderPipelineSystem::GraphicUpdate()
    {
        begin_frame();

        std::vector<frame_stage_t> pre_stages;
        std::vector<camera_stage_t> frame_stages;
        std::vector<frame_stage_t> post_stages;
        {
            std::shared_lock<std::shared_mutex> lock(m_stages_mx);

            pre_stages.reserve(m_camera_pre_stages.size());
            for (auto& entry : m_camera_pre_stages)
                pre_stages.push_back(entry.second);

            frame_stages.reserve(m_camera_frame_stages.size());
            for (auto& entry : m_camera_frame_stages)
                frame_stages.push_back(entry.second);

            post_stages.reserve(m_camera_post_stages.size());
            for (auto& entry : m_camera_post_stages)
                post_stages.push_back(entry.second);
        }

        for (auto& stage : pre_stages)
            stage.func(&m_frame_context, stage.userdata);

        collect_cameras(m_cameras);

        for (auto& camera : m_cameras)
        {
            const auto target = resolve_camera_target(camera);
            if (!target.has_value())
                continue;

            m_camera_context.camera = camera.camera;
            m_camera_context.projection = camera.projection;
            m_camera_context.frustum_culling = camera.frustum_culling;
            m_camera_context.rendqueue = camera.rendqueue;
            m_camera_context.viewport = camera.viewport;
            m_camera_context.rend_to_framebuffer = camera.rend_to_framebuffer;
            m_camera_context.clear = camera.clear;
            m_camera_context.target_framebuffer = target->framebuffer;
            m_camera_context.target_width = target->width;
            m_camera_context.target_height = target->height;
            m_camera_context.display_width = target->display_width;
            m_camera_context.display_height = target->display_height;
            m_camera_context.pixel_scale_x = target->pixel_scale_x;
            m_camera_context.pixel_scale_y = target->pixel_scale_y;

            update_default_uniform_buffer(
                *camera.projection,
                camera.projection->view,
                camera.projection->projection,
                camera.projection->view_projection,
                m_frame_context.shader_time);

            const int priority = camera.rendqueue != nullptr ? camera.rendqueue->rend_queue : 0;
            je_render_branch_t* branch = this->allocate_branch(priority);
            je_gl_command_buffer_t* rend_chain = begin_camera_pass(
                branch,
                camera.viewport,
                target->framebuffer,
                target->width,
                target->height,
                camera.clear,
                *camera.projection);

            m_frame_context.camera = &m_camera_context;
            for (auto& stage : frame_stages)
                stage.func(&m_frame_context, rend_chain, stage.userdata);
            m_frame_context.camera = nullptr;
        }

        for (auto& stage : post_stages)
            stage.func(&m_frame_context, stage.userdata);

        end_frame();
    }

    void ScriptableRenderPipelineSystem::update_camera_matrices()
    {
        for (auto&& [
            translation,
            projection,
            ortho,
            perspec,
            viewport,
            rendbuf,
            frustumCulling
        ] :
        query<
            view typesof(
                Transform::Translation&,
                Camera::Projection&,
                Camera::OrthoProjection*,
                Camera::PerspectiveProjection*,
                Camera::Viewport*,
                Camera::RendToFramebuffer*,
                Camera::FrustumCulling*
            ),
            anyof typesof(
                Camera::OrthoProjection,
                Camera::PerspectiveProjection
            )
        >())
        {
            graphic::framebuffer* rend_aim_buffer =
                rendbuf && rendbuf->framebuffer.has_value()
                ? rendbuf->framebuffer.value().get()
                : nullptr;

            const size_t
                RENDAIMBUFFER_WIDTH =
                (size_t)llround(
                    (viewport ? viewport->viewport.z : 1.0f) *
                    (rend_aim_buffer ? rend_aim_buffer->width() : m_framebuffer_width)),
                RENDAIMBUFFER_HEIGHT =
                (size_t)llround(
                    (viewport ? viewport->viewport.w : 1.0f) *
                    (rend_aim_buffer ? rend_aim_buffer->height() : m_framebuffer_height));

            // 目标尺寸为 0（窗口最小化）：投影矩阵会退化为 NaN，视锥平面
            // 也无意义。本帧不会为该相机录制 pass，矩阵组整体保留上一帧结果。
            if (RENDAIMBUFFER_WIDTH == 0 || RENDAIMBUFFER_HEIGHT == 0)
                continue;

            float mat_inv_rotation[4][4];
            translation.world_rotation.create_inv_matrix(mat_inv_rotation);

            float mat_inv_position[4][4] = {};
            mat_inv_position[0][0] = mat_inv_position[1][1] = mat_inv_position[2][2] = mat_inv_position[3][3] = 1.0f;
            mat_inv_position[3][0] = -translation.world_position.x;
            mat_inv_position[3][1] = -translation.world_position.y;
            mat_inv_position[3][2] = -translation.world_position.z;

            // TODO: Optmize
            math::mat4xmat4(projection.view, mat_inv_rotation, mat_inv_position);

            assert(ortho || perspec);
            if (ortho)
            {
                graphic::ortho_projection(projection.projection,
                    (float)RENDAIMBUFFER_WIDTH, (float)RENDAIMBUFFER_HEIGHT,
                    ortho->scale, projection.znear, projection.zfar);
                graphic::ortho_inv_projection(projection.inv_projection,
                    (float)RENDAIMBUFFER_WIDTH, (float)RENDAIMBUFFER_HEIGHT,
                    ortho->scale, projection.znear, projection.zfar);
            }
            else
            {
                graphic::perspective_projection(projection.projection,
                    (float)RENDAIMBUFFER_WIDTH, (float)RENDAIMBUFFER_HEIGHT,
                    perspec->angle, projection.znear, projection.zfar);
                graphic::perspective_inv_projection(projection.inv_projection,
                    (float)RENDAIMBUFFER_WIDTH, (float)RENDAIMBUFFER_HEIGHT,
                    perspec->angle, projection.znear, projection.zfar);
            }

            math::mat4xmat4(projection.view_projection, projection.projection, projection.view);

            if (frustumCulling != nullptr)
            {
                // Left clipping plane
                frustumCulling->set_plane_normal_and_distance(
                    0,
                    projection.view_projection[0][3] + projection.view_projection[0][0],
                    projection.view_projection[1][3] + projection.view_projection[1][0],
                    projection.view_projection[2][3] + projection.view_projection[2][0],
                    projection.view_projection[3][3] + projection.view_projection[3][0]);

                // Right clipping plane
                frustumCulling->set_plane_normal_and_distance(
                    1,
                    projection.view_projection[0][3] - projection.view_projection[0][0],
                    projection.view_projection[1][3] - projection.view_projection[1][0],
                    projection.view_projection[2][3] - projection.view_projection[2][0],
                    projection.view_projection[3][3] - projection.view_projection[3][0]);

                // Top clipping plane
                frustumCulling->set_plane_normal_and_distance(
                    2,
                    projection.view_projection[0][3] - projection.view_projection[0][1],
                    projection.view_projection[1][3] - projection.view_projection[1][1],
                    projection.view_projection[2][3] - projection.view_projection[2][1],
                    projection.view_projection[3][3] - projection.view_projection[3][1]);

                // Bottom clipping plane
                frustumCulling->set_plane_normal_and_distance(
                    3,
                    projection.view_projection[0][3] + projection.view_projection[0][1],
                    projection.view_projection[1][3] + projection.view_projection[1][1],
                    projection.view_projection[2][3] + projection.view_projection[2][1],
                    projection.view_projection[3][3] + projection.view_projection[3][1]);

                // Near clipping plane
                frustumCulling->set_plane_normal_and_distance(
                    4,
                    projection.view_projection[0][3] + projection.view_projection[0][2],
                    projection.view_projection[1][3] + projection.view_projection[1][2],
                    projection.view_projection[2][3] + projection.view_projection[2][2],
                    projection.view_projection[3][3] + projection.view_projection[3][2]);

                // Far clipping plane
                frustumCulling->set_plane_normal_and_distance(
                    5,
                    projection.view_projection[0][3] - projection.view_projection[0][2],
                    projection.view_projection[1][3] - projection.view_projection[1][2],
                    projection.view_projection[2][3] - projection.view_projection[2][2],
                    projection.view_projection[3][3] - projection.view_projection[3][2]);
            }
        }
    }
}

// ======================================================================
// je_srp_* C API 实现（声明见 include/jeecs/srp.hpp）
// ======================================================================

/* OPTIONAL */ je_srp_t* je_srp_system_get(je_game_world_t* world)
{
    assert(world != nullptr);
    return static_cast<je_srp_t*>(
        je_ecs_world_system_instance_get(
            world,
            jeecs::typing::id<jeecs::graphic::ScriptableRenderPipelineSystem>()));
}

bool je_srp_camera_pre_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_frame_func_t func,
    je_srp_free_func_t free_func,
    void* userdata)
{
    assert(srp != nullptr);
    assert(func != nullptr);
    return srp->register_camera_pre_stage(priority, func, free_func, userdata);
}

bool je_srp_camera_pre_unregister(je_srp_t* srp, int32_t priority)
{
    assert(srp != nullptr);
    return srp->unregister_camera_pre_stage(priority);
}

bool je_srp_camera_frame_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_camera_func_t func,
    je_srp_free_func_t free_func,
    void* userdata)
{
    assert(srp != nullptr);
    assert(func != nullptr);
    return srp->register_camera_frame_stage(priority, func, free_func, userdata);
}

bool je_srp_camera_frame_unregister(je_srp_t* srp, int32_t priority)
{
    assert(srp != nullptr);
    return srp->unregister_camera_frame_stage(priority);
}

bool je_srp_camera_post_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_frame_func_t func,
    je_srp_free_func_t free_func,
    void* userdata)
{
    assert(srp != nullptr);
    assert(func != nullptr);
    return srp->register_camera_post_stage(priority, func, free_func, userdata);
}

bool je_srp_camera_post_unregister(je_srp_t* srp, int32_t priority)
{
    assert(srp != nullptr);
    return srp->unregister_camera_post_stage(priority);
}
