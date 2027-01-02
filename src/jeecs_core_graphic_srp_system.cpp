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
#include "jeecs_srp_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace jeecs::graphic
{
    using namespace slice_requirement;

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

        // 由 view_projection 提取 6 个归一化视锥平面。平面法向指向视锥内部（测试约定：内部为正）。
        // 顺序：左、右、下、上、近、远。
        //
        // 每个平面是裁剪空间的一个边界：ndc[axis] = edge，即 clip[axis] - edge * clip[w] = 0。
        // 行向量约定（v * M）下 clip[k] = v · M[:, k]，所以平面系数是 M 的列组合：
        // M[:, axis] - edge * M[:, 3]，对 (x, y, z, 1) 取值即为该点到平面的（带符号）距离。
        //
        // 引擎的裁剪体是 x, y ∈ [-1, 1]，z ∈ [0, 1]（D3D 风格；投影函数按此生成）。
        // GL 后端的 [−1, 1] 由 spirv-cross 的 fixup_depth_convention 在着色器里做 2z - w
        // 重新编号得到，不改变哪个面是近平面——所有后端的近平面都是 clip.z = 0。
        // 注意近平面因此不是 w + z（那是 GL 的 ndc.z = -1，在裁剪范围之外）：透视相机落在
        // 视图空间 z = znear；正交相机落在 z = 0（ortho_projection 的 m[3][2] = 0，GPU 也不在
        // znear 裁），这里如实提取 GPU 实际裁剪的位置。
        void extract_frustum_planes(
            const float (&view_projection)[4][4],
            float (&normals)[6][3],
            float (&distances)[6])
        {
            constexpr struct { size_t axis; float edge; } planes[] = {
                { 0, -1.0f }, { 0, +1.0f },    // 左、右
                { 1, -1.0f }, { 1, +1.0f },    // 下、上
                { 2,  0.0f }, { 2, +1.0f },    // 近、远
            };

            for (size_t i = 0; i < 6; ++i)
            {
                const auto [axis, edge] = planes[i];
                float plane[4];
                for (size_t k = 0; k < 4; ++k)
                    plane[k] = view_projection[k][axis] - edge * view_projection[k][3];

                // 内部为正：上界平面（edge > 0）的边界函数在内部为负（clip[axis] < edge * clip[w]），取反
                if (edge > 0.f)
                    for (float& coefficient : plane)
                        coefficient = -coefficient;

                const float length = std::sqrt(plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]);
                normals[i][0] = plane[0] / length;
                normals[i][1] = plane[1] / length;
                normals[i][2] = plane[2] / length;
                distances[i] = plane[3] / length;
            }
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

        je_srp_camera_data_t make_camera_data(
            const srp_detail::FrameCamera& camera,
            const je_srp_pipeline_t& pipeline,
            size_t row)
        {
            const Camera::Projection& projection = *camera.projection;

            je_srp_camera_data_t data{};
            data.camera = camera.entity;
            data.components = pipeline.row_components.data() + row * pipeline.camera_view_count;
            data.component_count = pipeline.camera_view_count;

            // 事实
            data.final_target = camera.final_target;
            data.target_width = camera.target_width;
            data.target_height = camera.target_height;
            data.display_width = camera.display_width;
            data.display_height = camera.display_height;
            data.pixel_scale_x = (float)camera.target_width / (float)camera.display_width;
            data.pixel_scale_y = (float)camera.target_height / (float)camera.display_height;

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

            std::memcpy(data.view, projection.view, sizeof(data.view));
            std::memcpy(data.projection, projection.projection, sizeof(data.projection));
            std::memcpy(data.view_projection, projection.view_projection,
                sizeof(data.view_projection));
            std::memcpy(data.inv_projection, projection.inv_projection,
                sizeof(data.inv_projection));
            data.znear = projection.znear;
            data.zfar = projection.zfar;

            data.world_position[0] = camera.translation->world_position.x;
            data.world_position[1] = camera.translation->world_position.y;
            data.world_position[2] = camera.translation->world_position.z;

            std::memcpy(data.frustum_plane_normals, camera.frustum_plane_normals,
                sizeof(data.frustum_plane_normals));
            std::memcpy(data.frustum_plane_distances, camera.frustum_plane_distances,
                sizeof(data.frustum_plane_distances));

            data.camera_uniform = projection.default_uniform_buffer->resource();

            // 设置：缺省直接画到 final_target；清屏意图取自 Camera::Clear（有则清颜色），深度总是清
            data.scene_target = nullptr;
            data.clear = camera.clear != nullptr ? JE_SRP_CLEAR_COLOR_DEPTH : JE_SRP_CLEAR_DEPTH;
            if (camera.clear != nullptr)
            {
                const math::vec4 color = camera.clear->color.to_linear();
                data.clear_color_value[0] = color.x;
                data.clear_color_value[1] = color.y;
                data.clear_color_value[2] = color.z;
                data.clear_color_value[3] = color.w;
            }
            data.skip = false;

            return data;
        }
    }

    ScriptableRenderPipelineSystem::impl& SrpAccess::impl_of(je_srp_t& srp)
    {
        return *srp.m_impl;
    }

    // ======================================================================
    // 帧流程
    // ======================================================================

    void ScriptableRenderPipelineSystem::impl::render(ScriptableRenderPipelineSystem& system)
    {
        // 其他线程的注册 / 解除 / 开关在帧首落地；回调内发起的在帧末落地
        apply_pending();

        const auto screen_size = jeecs::input::screensize();
        const auto framebuffer_size = jeecs::input::framebuffersize();
        shader_time = current_shader_time();

        system.branch_allocate_begin();
        ++frame_index;
        frame_context = ++next_context;   // 帧的租约上下文：FRAME_PRE 与 FRAME_POST 共用
        frame_branch = nullptr;

        frame = je_srp_frame_data_t{};
        frame.srp = &system;
        frame.world = system.get_world().handle();
        frame.graphic_context = je_graphic_uhost_get_context(system._m_graphic_host);
        frame.update_command = system.update_command();
        frame.screen_width = (size_t)screen_size.x;
        frame.screen_height = (size_t)screen_size.y;
        frame.framebuffer_width = (size_t)framebuffer_size.x;
        frame.framebuffer_height = (size_t)framebuffer_size.y;
        frame.time[0] = shader_time.x;
        frame.time[1] = shader_time.y;
        frame.time[2] = shader_time.z;
        frame.time[3] = shader_time.w;

        for (je_srp_pipeline_t* pipeline : pipelines)
            dispatch(*pipeline, JE_SRP_PASS_EVENT_FRAME_PRE, nullptr, frame_context);

        // 相机矩阵在渲染前 pass 之后更新：渲染前 pass 对相机的修改在本帧生效
        collect_cameras(system);

        for (je_srp_pipeline_t* pipeline : pipelines)
            render_pipeline(system, *pipeline);

        for (je_srp_pipeline_t* pipeline : pipelines)
            dispatch(*pipeline, JE_SRP_PASS_EVENT_FRAME_POST, nullptr, frame_context);

        system.branch_allocate_end();
        end_frame_targets();
        apply_pending();
    }

    void ScriptableRenderPipelineSystem::impl::collect_cameras(
        ScriptableRenderPipelineSystem& system)
    {
        cameras.clear();

        for (auto&& [
            entity,
            translation,
            projection,
            ortho,
            perspective,
            viewport,
            rendbuf,
            frustum_culling,
            clear,
            rendqueue
        ] :
            system.query_entity<
                view typesof(
                    Transform::Translation&,
                    Camera::Projection&,
                    Camera::OrthoProjection*,
                    Camera::PerspectiveProjection*,
                    Camera::Viewport*,
                    Camera::RendToFramebuffer*,
                    Camera::FrustumCulling*,
                    Camera::Clear*,
                    Renderer::Rendqueue*
                ),
                anyof typesof(
                    Camera::OrthoProjection,
                    Camera::PerspectiveProjection
                )
            >())
        {
            graphic::framebuffer* rend_aim_buffer =
                rendbuf != nullptr && rendbuf->framebuffer.has_value()
                ? rendbuf->framebuffer.value().get()
                : nullptr;

            const size_t target_width =
                rend_aim_buffer != nullptr ? rend_aim_buffer->width() : frame.framebuffer_width;
            const size_t target_height =
                rend_aim_buffer != nullptr ? rend_aim_buffer->height() : frame.framebuffer_height;

            // 投影尺寸 = 视口 × 目标
            const size_t width = (size_t)std::llround(
                (viewport != nullptr ? viewport->viewport.z : 1.0f) * (float)target_width);
            const size_t height = (size_t)std::llround(
                (viewport != nullptr ? viewport->viewport.w : 1.0f) * (float)target_height);

            // 投影尺寸为 0（窗口最小化）：矩阵与视锥保留上一帧结果，本帧不渲染该相机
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

            srp_detail::FrameCamera camera{};
            camera.entity = entity._m_raw;
            camera.projection = &projection;
            camera.viewport = viewport;
            camera.clear = clear;
            camera.translation = &translation;
            camera.queue = rendqueue != nullptr ? rendqueue->rend_queue : 0;

            extract_frustum_planes(projection.view_projection,
                camera.frustum_plane_normals, camera.frustum_plane_distances);
            if (frustum_culling != nullptr)
            {
                for (size_t i = 0; i < 6; ++i)
                {
                    frustum_culling->frustum_plane_normals[i] = math::vec3(
                        camera.frustum_plane_normals[i][0],
                        camera.frustum_plane_normals[i][1],
                        camera.frustum_plane_normals[i][2]);
                    frustum_culling->frustum_plane_distance[i] = camera.frustum_plane_distances[i];
                }
            }

            // RendToFramebuffer 存在但未指定帧缓冲：本帧跳过该相机
            if (rendbuf != nullptr && !rendbuf->framebuffer.has_value())
                continue;

            // 画面显示 / 布局尺寸：屏幕目标取画面逻辑尺寸，离屏目标即目标像素尺寸
            const size_t display_width =
                rend_aim_buffer != nullptr ? target_width : frame.screen_width;
            const size_t display_height =
                rend_aim_buffer != nullptr ? target_height : frame.screen_height;
            if (target_width == 0 || target_height == 0 || display_width == 0 || display_height == 0)
                continue;

            camera.final_target = rend_aim_buffer != nullptr ? rend_aim_buffer->resource() : nullptr;
            camera.target_width = target_width;
            camera.target_height = target_height;
            camera.display_width = display_width;
            camera.display_height = display_height;
            camera.branch = nullptr;
            camera.pipeline_row = SIZE_MAX;
            cameras.push_back(camera);
        }

        // 同队列保持切片收集顺序
        std::stable_sort(cameras.begin(), cameras.end(),
            [](const srp_detail::FrameCamera& a, const srp_detail::FrameCamera& b)
            {
                return a.queue < b.queue;
            });
    }

    je_requirement_collection_t* ScriptableRenderPipelineSystem::impl::pipeline_camera_collection(
        ScriptableRenderPipelineSystem& system,
        je_srp_pipeline_t& pipeline)
    {
        je_game_world_t* world = system.get_world().handle();

        je_requirement_collection_t* collection = nullptr;
        if (!je_ecs_world_slice_dependence_query(world, &system, pipeline.slice_key, &collection))
        {
            // 首次使用：初始化需求并刷新切片缓存（与系统 query 首次使用时的处理一致）。
            // 新建的缓存经世界命令缓冲登记、下一次世界更新才落到系统名下，所以同一帧内首次
            // 使用的同 key 管线会各自初始化一份；ECS 登记时按 key 去重，多余的随命令释放，
            // 之后都命中同一份。
            slice_requirement::init_slice_cache(
                world, collection,
                pipeline.camera_requirements.data(),
                pipeline.camera_view_count,
                pipeline.camera_requirements.size() - pipeline.camera_view_count);
        }
        return collection;
    }

    void ScriptableRenderPipelineSystem::impl::render_pipeline(
        ScriptableRenderPipelineSystem& system,
        je_srp_pipeline_t& pipeline)
    {
        pipeline.row_components.clear();
        size_t row_count = 0;
        for (srp_detail::FrameCamera& camera : cameras)
            camera.pipeline_row = SIZE_MAX;

        // 迭代管线相机切片：行 = 组件指针。按实体键在 SRP 相机列表中确定归属；
        // 不在列表中的实体（SRP 无法处理的相机）不交给管线。
        // 归属查找是对 cameras 的线性扫描（句柄只做相等比较），整体 O(切片实体数 × 相机数)；
        // 假设一个世界的相机数很小（个位到十位数），没有为它建索引——相机规模上去后再换。
        const je_requirement_collection_t* collection = pipeline_camera_collection(system, pipeline);
        const size_t view_count = pipeline.camera_view_count;

        // 视图项在当前 arch 上的布局缓存（同 slice_base 进入 arch 时的缓存）；
        // 组件地址交由 ECS 的同一份实现计算，MAYNOT 项在该 arch 上不存在时为 nullptr
        std::vector<slice_requirement::base::view_base::component_info> view_infos(view_count);
        for (size_t a = 0; a < collection->m_cached_arch_count; ++a)
        {
            const je_dependence_arch_infos_t& arch = collection->m_cached_archs[a];
            for (size_t v = 0; v < view_count; ++v)
            {
                view_infos[v].m_component_offset_in_chunk = arch.m_view_component_offset[v];
                view_infos[v].m_component_offset_of_unit = arch.m_view_component_size[v];
            }

            for (je_chunk_t* chunk = je_arch_chunk_get(arch.m_arch);
                chunk != nullptr; chunk = je_arch_chunk_next(chunk))
            {
                const je_game_entity_meta_t* entity_meta = je_arch_entity_meta_addr_in_chunk(chunk);
                for (size_t i = 0; i < arch.m_entity_count; ++i)
                {
                    if (entity_meta[i].m_stat != JE_ENTITY_STAT_READY)
                        continue;

                    srp_detail::FrameCamera* owner = nullptr;
                    for (srp_detail::FrameCamera& camera : cameras)
                    {
                        if (camera.entity._m_in_chunk == chunk
                            && camera.entity._m_id == (je_entity_id_in_chunk_t)i
                            && camera.entity._m_version == entity_meta[i].m_version)
                        {
                            owner = &camera;
                            break;
                        }
                    }
                    if (owner == nullptr)
                        continue;

                    owner->pipeline_row = row_count++;
                    for (size_t v = 0; v < view_count; ++v)
                    {
                        pipeline.row_components.push_back(
                            slice_requirement::base::view_base::get_component_by_cached_info(
                                &view_infos[v], chunk, (je_entity_id_in_chunk_t)i));
                    }
                }
            }
        }

        for (srp_detail::FrameCamera& camera : cameras)
        {
            if (camera.pipeline_row == SIZE_MAX)
                continue;

            je_srp_camera_data_t data = make_camera_data(camera, pipeline, camera.pipeline_row);
            const uint64_t target_context = ++next_context;

            dispatch(pipeline, JE_SRP_PASS_EVENT_CAMERA_SETUP, &data, target_context);
            if (data.skip)
                continue;

            // 首次真正渲染该相机：上传共用 UBO，分配本帧的渲染分支（同相机的多条管线共用）
            if (camera.branch == nullptr)
            {
                update_camera_uniform_buffer(system, *camera.projection, shader_time);
                camera.branch = system.allocate_branch(camera.queue);
            }
            data._m_branch = camera.branch;

            dispatch(pipeline, JE_SRP_PASS_EVENT_CAMERA_CULL, &data, target_context);
            dispatch(pipeline, JE_SRP_PASS_EVENT_CAMERA_PRE_RENDER, &data, target_context);
            dispatch(pipeline, JE_SRP_PASS_EVENT_CAMERA_RENDER, &data, target_context);
            dispatch(pipeline, JE_SRP_PASS_EVENT_CAMERA_POST_RENDER, &data, target_context);
            dispatch(pipeline, JE_SRP_PASS_EVENT_CAMERA_AFTER_RENDER, &data, target_context);
        }
    }

    void ScriptableRenderPipelineSystem::impl::dispatch(
        je_srp_pipeline_t& pipeline,
        je_srp_pass_event_t event,
        je_srp_camera_data_t* camera,
        uint64_t target_context)
    {
        // 回调内各接口所需的状态全部挂在 context 上，dispatch 不再持有"当前 pass / 相机"
        je_srp_context_t context{ event, &frame, &pipeline, camera, target_context };

        // passes 按 (event, queue_index, sequence) 升序：越过当前事件即可停止
        for (je_srp_pass_t* pass : pipeline.passes)
        {
            if (pass->event != event)
            {
                if (pass->event > event)
                    break;
                continue;
            }
            if (!pass->enabled)
                continue;

            pass->execute(&context, pass->userdata);
        }
    }

    // ======================================================================
    // 系统本体
    // ======================================================================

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

bool je_srp_slice_collection_query(
    je_srp_t* srp,
    je_type_hash_t slice_type_hash,
    je_requirement_collection_t** out_collection)
{
    assert(srp != nullptr);
    assert(out_collection != nullptr);

    return je_ecs_world_slice_dependence_query(
        srp->get_world().handle(), srp, slice_type_hash, out_collection);
}
