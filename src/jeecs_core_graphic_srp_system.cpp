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
        , m_frame_context(w)
    {
    }

    ScriptableRenderPipelineSystem::~ScriptableRenderPipelineSystem()
    {
        std::vector<stage_t> remaining;
        {
            std::unique_lock<std::shared_mutex> lock(m_stages_mx);
            remaining.reserve(m_stages.size());
            for (auto& entry : m_stages)
                remaining.push_back(entry.second);
            m_stages.clear();
        }

        // 锁外回调：free_func 可安全访问 SRP 的注册/解除接口。
        for (auto& stage : remaining)
            if (stage.free_func != nullptr)
                stage.free_func(stage.userdata);
    }

    bool ScriptableRenderPipelineSystem::register_stage(
        int32_t priority,
        je_srp_stage_func_t func,
        je_srp_free_func_t free_func,
        void* userdata)
    {
        assert(func != nullptr);

        std::unique_lock<std::shared_mutex> lock(m_stages_mx);
        if (m_stages.find(priority) != m_stages.end())
            return false;

        m_stages.emplace(priority, stage_t{ func, free_func, userdata });
        return true;
    }

    bool ScriptableRenderPipelineSystem::unregister_stage(int32_t priority)
    {
        stage_t removed{ nullptr, nullptr, nullptr };
        {
            std::unique_lock<std::shared_mutex> lock(m_stages_mx);
            auto found = m_stages.find(priority);
            if (found == m_stages.end())
                return false;

            removed = found->second;
            m_stages.erase(found);
        }

        // 锁外回调：free_func 可安全访问 SRP 的注册/解除接口。
        if (removed.free_func != nullptr)
            removed.free_func(removed.userdata);
        return true;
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
        m_frame_context.update_command = BasePipelineInterface::update_command();
        m_frame_context.pipeline = this;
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

    void ScriptableRenderPipelineSystem::GraphicUpdate()
    {
        begin_frame();

        std::vector<stage_t> stages;
        {
            std::shared_lock<std::shared_mutex> lock(m_stages_mx);
            stages.reserve(m_stages.size());
            for (auto& entry : m_stages)
                stages.push_back(entry.second);
        }

        for (auto& stage : stages)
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

bool je_srp_stage_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_stage_func_t func,
    je_srp_free_func_t free_func,
    void* userdata)
{
    assert(srp != nullptr);
    assert(func != nullptr);
    return srp->register_stage(priority, func, free_func, userdata);
}

bool je_srp_stage_unregister(je_srp_t* srp, int32_t priority)
{
    assert(srp != nullptr);
    return srp->unregister_stage(priority);
}
