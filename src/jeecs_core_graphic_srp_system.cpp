#define JE_IMPL
#include "jeecs/basic.hpp"
#include "jeecs/clock.hpp"
#include "jeecs/components.hpp"
#include "jeecs/ecs.hpp"
#include "jeecs/game.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/io.hpp"
#include "jeecs/math.hpp"
#include "jeecs/srp.hpp"
#include "jeecs/typing.hpp"
#include "jeecs_core_graphic_srp_system.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <vector>

namespace jeecs::graphic
{
    using namespace slice_requirement;

    struct SrpCameraView
    {
        je_game_entity_t entity;
        const Camera::Projection* projection;
        const Camera::FrustumCulling* frustum_culling;
        const Renderer::Rendqueue* rendqueue;
        const Camera::Viewport* viewport;
        const Camera::RendToFramebuffer* rend_to_framebuffer;
        const Camera::Clear* clear;
    };

    struct SrpCameraTarget
    {
        framebuffer* target_framebuffer;
        size_t width;
        size_t height;
        size_t display_width;
        size_t display_height;
        float pixel_scale_x;
        float pixel_scale_y;
    };

    // 渲染任务：回调、解除注册时的清理回调与用户数据。
    template <typename Callback>
    struct SrpTask
    {
        Callback callback;
        je_srp_free_func_t on_remove;
        void* userdata;
    };

    namespace
    {
        math::vec4 current_shader_time()
        {
            const double time = je_clock_time();
            const auto triangle = [](double phase)
            {
                const double fract = phase - std::floor(phase);
                return (float)std::abs(2.0 * (fract - 0.5));
            };

            return math::vec4(
                (float)time,
                triangle(time * 2.0),
                triangle(time),
                triangle(time / 2.0));
        }

        void update_camera_matrices(
            ScriptableRenderPipelineSystem& system,
            size_t framebuffer_width,
            size_t framebuffer_height)
        {
            for (auto&& [
                translation,
                projection,
                ortho,
                perspective,
                viewport,
                rendbuf,
                frustum_culling
            ] :
            system.query<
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
                framebuffer* rend_aim_buffer =
                    rendbuf != nullptr && rendbuf->framebuffer.has_value()
                    ? rendbuf->framebuffer.value().get()
                    : nullptr;

                const size_t width = (size_t)std::llround(
                    (viewport != nullptr ? viewport->viewport.z : 1.0f) *
                    (rend_aim_buffer != nullptr
                            ? rend_aim_buffer->width()
                            : framebuffer_width));
                const size_t height = (size_t)std::llround(
                    (viewport != nullptr ? viewport->viewport.w : 1.0f) *
                    (rend_aim_buffer != nullptr
                            ? rend_aim_buffer->height()
                            : framebuffer_height));

                // 目标尺寸为 0（窗口最小化）：矩阵与视锥保留上一帧结果。
                if (width == 0 || height == 0)
                    continue;

                float inv_rotation[4][4];
                translation.world_rotation.create_inv_matrix(inv_rotation);

                float inv_position[4][4] = {};
                inv_position[0][0] = inv_position[1][1] = inv_position[2][2] = inv_position[3][3] = 1.0f;
                inv_position[3][0] = -translation.world_position.x;
                inv_position[3][1] = -translation.world_position.y;
                inv_position[3][2] = -translation.world_position.z;

                math::mat4xmat4(projection.view, inv_rotation, inv_position);

                if (ortho != nullptr)
                {
                    graphic::ortho_projection(projection.projection,
                        (float)width, (float)height,
                        ortho->scale, projection.znear, projection.zfar);
                    graphic::ortho_inv_projection(projection.inv_projection,
                        (float)width, (float)height,
                        ortho->scale, projection.znear, projection.zfar);
                }
                else
                {
                    assert(perspective != nullptr);
                    graphic::perspective_projection(projection.projection,
                        (float)width, (float)height,
                        perspective->angle, projection.znear, projection.zfar);
                    graphic::perspective_inv_projection(projection.inv_projection,
                        (float)width, (float)height,
                        perspective->angle, projection.znear, projection.zfar);
                }

                math::mat4xmat4(projection.view_projection,
                    projection.projection, projection.view);

                if (frustum_culling == nullptr)
                    continue;

                // 左、右、上、下、近、远：第 3 行与第 0/1/2 行的组合。
                constexpr struct { size_t axis; float sign; } planes[] = {
                    { 0, +1.0f }, { 0, -1.0f },
                    { 1, -1.0f }, { 1, +1.0f },
                    { 2, +1.0f }, { 2, -1.0f },
                };
                const auto& vp = projection.view_projection;
                for (size_t i = 0; i < 6; ++i)
                {
                    const auto [axis, sign] = planes[i];
                    frustum_culling->set_plane_normal_and_distance(
                        i,
                        vp[0][3] + sign * vp[0][axis],
                        vp[1][3] + sign * vp[1][axis],
                        vp[2][3] + sign * vp[2][axis],
                        vp[3][3] + sign * vp[3][axis]);
                }
            }
        }

        void collect_cameras(
            ScriptableRenderPipelineSystem& system,
            std::vector<SrpCameraView>& cameras)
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
            system.query_entity<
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
                cameras.push_back(SrpCameraView{
                    entity._m_raw,
                    &projection,
                    frustum_culling,
                    rendqueue,
                    viewport,
                    rendbuf,
                    clear });
            }

            std::stable_sort(cameras.begin(), cameras.end(),
                [](const SrpCameraView& a, const SrpCameraView& b)
                {
                    const int a_queue = a.rendqueue != nullptr ? a.rendqueue->rend_queue : 0;
                    const int b_queue = b.rendqueue != nullptr ? b.rendqueue->rend_queue : 0;
                    return a_queue < b_queue;
                });
        }

        std::optional<SrpCameraTarget> resolve_camera_target(
            const SrpCameraView& camera,
            size_t screen_width,
            size_t screen_height,
            size_t framebuffer_width,
            size_t framebuffer_height)
        {
            framebuffer* target_framebuffer = nullptr;
            if (camera.rend_to_framebuffer != nullptr)
            {
                const auto& attached = camera.rend_to_framebuffer->framebuffer;
                if (!attached.has_value())
                    return std::nullopt;
                target_framebuffer = attached.value().get();
            }

            const size_t width = target_framebuffer != nullptr
                ? target_framebuffer->width()
                : framebuffer_width;
            const size_t height = target_framebuffer != nullptr
                ? target_framebuffer->height()
                : framebuffer_height;
            const size_t display_width = target_framebuffer != nullptr
                ? width
                : screen_width;
            const size_t display_height = target_framebuffer != nullptr
                ? height
                : screen_height;

            if (width == 0 || height == 0 || display_width == 0 || display_height == 0)
                return std::nullopt;

            return SrpCameraTarget{
                target_framebuffer,
                width,
                height,
                display_width,
                display_height,
                (float)width / (float)display_width,
                (float)height / (float)display_height };
        }

        void update_camera_uniform_buffer(
            ScriptableRenderPipelineSystem& system,
            const Camera::Projection& projection,
            const math::vec4& shader_time)
        {
            BasePipelineInterface::default_uniform_buffer_data_t data{};
            std::memcpy(data.m_v_float4x4, projection.view, sizeof(projection.view));
            std::memcpy(data.m_p_float4x4, projection.projection, sizeof(projection.projection));
            std::memcpy(data.m_vp_float4x4, projection.view_projection,
                sizeof(projection.view_projection));
            data.m_time[0] = shader_time.x;
            data.m_time[1] = shader_time.y;
            data.m_time[2] = shader_time.z;
            data.m_time[3] = shader_time.w;

            projection.default_uniform_buffer->update_buffer(
                system.update_command(), &data, sizeof(data));
        }

        je_gl_command_buffer_t* begin_camera_pass(
            je_render_branch_t* branch,
            const SrpCameraView& camera,
            const SrpCameraTarget& target)
        {
            const je_gl_viewport_t rect = camera.viewport != nullptr
                ? je_gl_viewport_t{
                      (int32_t)(camera.viewport->viewport.x * (float)target.width),
                      (int32_t)(camera.viewport->viewport.y * (float)target.height),
                      (uint32_t)(camera.viewport->viewport.z * (float)target.width),
                      (uint32_t)(camera.viewport->viewport.w * (float)target.height) }
                : je_gl_viewport_t{
                      0, 0, (uint32_t)target.width, (uint32_t)target.height };
            assert(rect.width > 0 && rect.height > 0);

            je_gl_frame_buffer_t* framebuffer =
                target.target_framebuffer != nullptr ? target.target_framebuffer->resource() : nullptr;
            je_gl_command_buffer_t* command =
                je_graphic_branch_new_command_buffer(branch, framebuffer, &rect);

            if (camera.clear != nullptr)
            {
                const math::vec4 color = camera.clear->color.to_linear();
                const float clear_color[] = { color.x, color.y, color.z, color.w };
                je_graphic_cmd_clear_color(command, 0, clear_color);
            }
            je_graphic_cmd_clear_depth(command, 1.0);
            je_graphic_cmd_bind_uniform_buffer(
                command, camera.projection->default_uniform_buffer->resource());
            return command;
        }

        je_srp_camera_data_t make_camera_data(
            const SrpCameraView& camera,
            const SrpCameraTarget& target,
            je_gl_command_buffer_t* rend_chain)
        {
            je_srp_camera_data_t data{};
            data.rend_chain = rend_chain;
            data.camera = camera.entity;
            data.target_framebuffer =
                target.target_framebuffer != nullptr ? target.target_framebuffer->resource() : nullptr;
            data.target_width = target.width;
            data.target_height = target.height;
            data.display_width = target.display_width;
            data.display_height = target.display_height;
            data.pixel_scale_x = target.pixel_scale_x;
            data.pixel_scale_y = target.pixel_scale_y;

            std::memcpy(data.view, camera.projection->view, sizeof(data.view));
            std::memcpy(data.projection, camera.projection->projection,
                sizeof(data.projection));
            std::memcpy(data.view_projection, camera.projection->view_projection,
                sizeof(data.view_projection));
            data.znear = camera.projection->znear;
            data.zfar = camera.projection->zfar;

            if (camera.viewport != nullptr)
            {
                data.viewport[0] = camera.viewport->viewport.x;
                data.viewport[1] = camera.viewport->viewport.y;
                data.viewport[2] = camera.viewport->viewport.z;
                data.viewport[3] = camera.viewport->viewport.w;
            }
            else
            {
                data.viewport[0] = 0.f;
                data.viewport[1] = 0.f;
                data.viewport[2] = 1.f;
                data.viewport[3] = 1.f;
            }
            return data;
        }

        // 执行任务表中全部任务的清理回调（仅在析构中使用，不加锁）。
        // 与 remove 一致：先移出任务表再回调，清理回调内调用解除接口（含解除自己）安全。
        template <typename Callback>
        void release_all(std::map<int32_t, SrpTask<Callback>>& tasks)
        {
            while (!tasks.empty())
            {
                const SrpTask<Callback> task = tasks.begin()->second;
                tasks.erase(tasks.begin());
                if (task.on_remove != nullptr)
                    task.on_remove(task.userdata);
            }
        }
    }

    struct ScriptableRenderPipelineSystem::impl
    {
        // 任务表读写锁：注册/解除持写锁；每帧绘制全程持读锁（任务表只读）。
        // 解除只有拿到写锁才会执行清理回调，此时不可能有回调正在运行该任务。
        std::shared_mutex task_mutex;
        std::map<int32_t, SrpTask<je_srp_frame_func_t>> camera_pre_tasks;
        std::map<int32_t, SrpTask<je_srp_camera_func_t>> camera_frame_tasks;
        std::map<int32_t, SrpTask<je_srp_frame_func_t>> camera_post_tasks;

        // 摄像机列表缓冲：跨帧复用容量，每帧清空重填（不跨帧保留内容）。
        std::vector<SrpCameraView> cameras;

        ~impl()
        {
            // 系统销毁：仍在任务表中的任务在此清理。
            release_all(camera_pre_tasks);
            release_all(camera_frame_tasks);
            release_all(camera_post_tasks);
        }

        // 注册任务；该优先级已被注册时失败。
        template <typename Callback>
        bool add(
            std::map<int32_t, SrpTask<Callback>>& tasks,
            int32_t priority,
            Callback callback,
            /* OPTIONAL */ je_srp_free_func_t on_remove,
            /* OPTIONAL */ void* userdata)
        {
            std::unique_lock<std::shared_mutex> lock(task_mutex);
            return tasks.emplace(
                priority, SrpTask<Callback>{ callback, on_remove, userdata }).second;
        }

        // 解除任务，并在锁外执行其清理回调（清理回调内可访问任务表）。
        template <typename Callback>
        bool remove(std::map<int32_t, SrpTask<Callback>>& tasks, int32_t priority)
        {
            SrpTask<Callback> removed{};
            {
                std::unique_lock<std::shared_mutex> lock(task_mutex);
                const auto it = tasks.find(priority);
                if (it == tasks.end())
                    return false;

                removed = it->second;
                tasks.erase(it);
            }

            if (removed.on_remove != nullptr)
                removed.on_remove(removed.userdata);
            return true;
        }

        void render(ScriptableRenderPipelineSystem& system)
        {
            const auto screen_size = jeecs::input::screensize();
            const auto framebuffer_size = jeecs::input::framebuffersize();
            const size_t screen_width = (size_t)screen_size.x;
            const size_t screen_height = (size_t)screen_size.y;
            const size_t framebuffer_width = (size_t)framebuffer_size.x;
            const size_t framebuffer_height = (size_t)framebuffer_size.y;
            const math::vec4 shader_time = current_shader_time();

            system.branch_allocate_begin();

            {
                // 绘制全程持读锁：任务表只读，其他线程的注册/解除阻塞到绘制结束。
                // 任务回调内不得调用注册/解除接口：同线程持有读锁时再申请写锁会死锁。
                std::shared_lock<std::shared_mutex> lock(task_mutex);

                for (const auto& [task_priority, task] : camera_pre_tasks)
                    task.callback(task.userdata);

                // 摄像机遍历前的准备：矩阵与视锥在渲染前任务之后更新，
                // 渲染前任务对相机的修改在本帧生效。
                update_camera_matrices(system, framebuffer_width, framebuffer_height);

                collect_cameras(system, cameras);
                for (const auto& camera : cameras)
                {
                    const auto target = resolve_camera_target(
                        camera, screen_width, screen_height, framebuffer_width, framebuffer_height);
                    if (!target.has_value())
                        continue;

                    update_camera_uniform_buffer(system, *camera.projection, shader_time);

                    const int priority = camera.rendqueue != nullptr
                        ? camera.rendqueue->rend_queue
                        : 0;
                    je_render_branch_t* branch = system.allocate_branch(priority);
                    je_gl_command_buffer_t* rend_chain = begin_camera_pass(branch, camera, *target);

                    const je_srp_camera_data_t camera_data =
                        make_camera_data(camera, *target, rend_chain);
                    for (const auto& [task_priority, task] : camera_frame_tasks)
                        task.callback(&camera_data, task.userdata);
                }

                for (const auto& [task_priority, task] : camera_post_tasks)
                    task.callback(task.userdata);
            }

            system.branch_allocate_end();
        }
    };

    ScriptableRenderPipelineSystem::ScriptableRenderPipelineSystem(game_world world)
        : BasePipelineInterface(world, nullptr)
        , m_impl(std::make_unique<impl>())
    {
    }

    ScriptableRenderPipelineSystem::~ScriptableRenderPipelineSystem() = default;

    void ScriptableRenderPipelineSystem::GraphicUpdate()
    {
        m_impl->render(*this);
    }

    struct SrpAccess
    {
        static ScriptableRenderPipelineSystem::impl& impl_of(ScriptableRenderPipelineSystem& system)
        {
            return *system.m_impl;
        }
    };
}

// ======================================================================
// je_srp_* C API（声明见 include/jeecs/srp.hpp）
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
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata)
{
    assert(srp != nullptr);
    assert(func != nullptr);
    auto& impl = jeecs::graphic::SrpAccess::impl_of(*srp);
    return impl.add(impl.camera_pre_tasks, priority, func, free_func, userdata);
}

bool je_srp_camera_pre_unregister(je_srp_t* srp, int32_t priority)
{
    assert(srp != nullptr);
    auto& impl = jeecs::graphic::SrpAccess::impl_of(*srp);
    return impl.remove(impl.camera_pre_tasks, priority);
}

bool je_srp_camera_frame_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_camera_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata)
{
    assert(srp != nullptr);
    assert(func != nullptr);
    auto& impl = jeecs::graphic::SrpAccess::impl_of(*srp);
    return impl.add(impl.camera_frame_tasks, priority, func, free_func, userdata);
}

bool je_srp_camera_frame_unregister(je_srp_t* srp, int32_t priority)
{
    assert(srp != nullptr);
    auto& impl = jeecs::graphic::SrpAccess::impl_of(*srp);
    return impl.remove(impl.camera_frame_tasks, priority);
}

bool je_srp_camera_post_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_frame_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata)
{
    assert(srp != nullptr);
    assert(func != nullptr);
    auto& impl = jeecs::graphic::SrpAccess::impl_of(*srp);
    return impl.add(impl.camera_post_tasks, priority, func, free_func, userdata);
}

bool je_srp_camera_post_unregister(je_srp_t* srp, int32_t priority)
{
    assert(srp != nullptr);
    auto& impl = jeecs::graphic::SrpAccess::impl_of(*srp);
    return impl.remove(impl.camera_post_tasks, priority);
}
