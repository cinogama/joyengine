#define JE_IMPL
#include "jeecs/graphic.hpp"
#include "jeecs/srp.hpp"
#include "jeecs_srp_internal.hpp"

#include <utility>

namespace
{
    constexpr float kIdentity[4][4] = {
        { 1.f, 0.f, 0.f, 0.f },
        { 0.f, 1.f, 0.f, 0.f },
        { 0.f, 0.f, 1.f, 0.f },
        { 0.f, 0.f, 0.f, 1.f },
    };
}

namespace jeecs::graphic::srp_detail
{
    namespace
    {
        je_gl_topology_t topology_of(je_gl_vertex_type_t type)
        {
            switch (type)
            {
            case JE_GL_VERTEX_TYPE_LINESTRIP:
                return je_gl_topology_t::LINE_STRIP;
            case JE_GL_VERTEX_TYPE_TRIANGLES:
                return je_gl_topology_t::TRIANGLES;
            case JE_GL_VERTEX_TYPE_TRIANGLESTRIP:
                return je_gl_topology_t::TRIANGLE_STRIP;
            default:
                assert(false);
                return je_gl_topology_t::TRIANGLES;
            }
        }

        // 全屏四边形：TRIANGLESTRIP，顶点 = pos float3（NDC）+ uv float2
        constexpr float kFullscreenQuadVertices[] = {
            -1.f, -1.f, 0.f,   0.f, 0.f,
            -1.f,  1.f, 0.f,   0.f, 1.f,
             1.f, -1.f, 0.f,   1.f, 0.f,
             1.f,  1.f, 0.f,   1.f, 1.f,
        };
        constexpr uint32_t kFullscreenQuadIndices[] = { 0, 1, 2, 3 };
        constexpr je_gl_vertex_data_layout_t kFullscreenQuadLayout[] = {
            { JE_GL_VERTEX_DATA_TYPE_FLOAT32, 3 },
            { JE_GL_VERTEX_DATA_TYPE_FLOAT32, 2 },
        };
    }

    DrawSupport::~DrawSupport()
    {
        for (auto& [key, pipeline] : pipelines)
            je_graphic_pipeline_close(pipeline);
        if (fullscreen_quad != nullptr)
            je_graphic_vertex_close(fullscreen_quad);
    }

    je_gl_pipeline_t* DrawSupport::pipeline_for(
        je_gl_context_t* context,
        je_gl_shader_t* shader,
        je_gl_vertex_t* vertex)
    {
        assert(context != nullptr);
        assert(shader != nullptr);
        assert(vertex != nullptr);

        const je_gl_topology_t topology = topology_of(vertex->m_type);
        const auto key = std::make_pair(shader, topology);
        const auto found = pipelines.find(key);
        if (found != pipelines.end())
            return found->second;

        // 固定功能状态取自着色器，拓扑取自顶点类型
        je_gl_pipeline_state_t state = je_graphic_pipeline_state_from_shader(shader);
        state.m_topology = topology;
        const je_gl_pipeline_desc_t desc{ shader, &state };
        je_gl_pipeline_t* pipeline = je_graphic_pipeline_create(context, &desc);
        pipelines.emplace(key, pipeline);
        return pipeline;
    }

    je_gl_vertex_t* DrawSupport::quad()
    {
        if (fullscreen_quad == nullptr)
        {
            fullscreen_quad = je_graphic_vertex_create(
                JE_GL_VERTEX_TYPE_TRIANGLESTRIP,
                kFullscreenQuadVertices, sizeof(kFullscreenQuadVertices),
                kFullscreenQuadIndices, 4,
                kFullscreenQuadLayout, 2);
            assert(fullscreen_quad != nullptr);
        }
        return fullscreen_quad;
    }
}

// ======================================================================
// je_srp_* C API：绘制封装、清屏意图与视锥测试（声明见 include/jeecs/srp.hpp）
// ======================================================================

je_srp_clear_t je_srp_camera_clear_flags(const je_srp_camera_data_t* camera)
{
    assert(camera != nullptr);

    je_srp_clear_t clear = JE_SRP_CLEAR_NONE;
    if (camera->clear_color)
        clear = (je_srp_clear_t)(clear | JE_SRP_CLEAR_COLOR);
    if (camera->clear_depth)
        clear = (je_srp_clear_t)(clear | JE_SRP_CLEAR_DEPTH);
    return clear;
}

je_gl_pipeline_t* je_srp_gl_pipeline_get(
    const je_srp_context_t* context,
    je_gl_shader_t* shader,
    je_gl_vertex_t* vertex)
{
    assert(context != nullptr);
    assert(context->frame != nullptr);
    assert(context->frame->graphic_context != nullptr);
    assert(shader != nullptr);
    assert(vertex != nullptr);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*context->frame->srp);
    return state.draw.pipeline_for(context->frame->graphic_context, shader, vertex);
}

void je_srp_draw_uniforms_set(
    je_gl_command_buffer_t* command,
    je_gl_pipeline_t* pipeline,
    const je_srp_draw_uniforms_t* uniforms)
{
    assert(command != nullptr);
    assert(pipeline != nullptr);
    assert(uniforms != nullptr);

    const je_gl_builtin_uniform_slots_t* slots =
        je_graphic_pipeline_builtin_uniform_slots(pipeline);

    // 矩阵项可选：nullptr 表示不设置；着色器未声明的项（槽位为 NONE）跳过
    const auto set_matrix = [command](
        je_gl_uniform_slot_t slot, const float (*matrix)[4])
    {
        if (matrix != nullptr && slot.m_offset != JE_GL_UNIFORM_SLOT_NONE)
            je_graphic_cmd_set_uniform_float4x4(command, slot, matrix);
    };
    set_matrix(slots->m_model, uniforms->model);
    set_matrix(slots->m_model_view, uniforms->model_view);
    set_matrix(slots->m_model_view_projection, uniforms->model_view_projection);

    if (slots->m_local_scale.m_offset != JE_GL_UNIFORM_SLOT_NONE)
        je_graphic_cmd_set_uniform_float3(
            command, slots->m_local_scale,
            uniforms->local_scale[0], uniforms->local_scale[1], uniforms->local_scale[2]);
    if (slots->m_uv_tiling.m_offset != JE_GL_UNIFORM_SLOT_NONE)
        je_graphic_cmd_set_uniform_float2(
            command, slots->m_uv_tiling, uniforms->uv_tiling[0], uniforms->uv_tiling[1]);
    if (slots->m_uv_offset.m_offset != JE_GL_UNIFORM_SLOT_NONE)
        je_graphic_cmd_set_uniform_float2(
            command, slots->m_uv_offset, uniforms->uv_offset[0], uniforms->uv_offset[1]);
    if (slots->m_color.m_offset != JE_GL_UNIFORM_SLOT_NONE)
        je_graphic_cmd_set_uniform_float4(
            command, slots->m_color,
            uniforms->color[0], uniforms->color[1], uniforms->color[2], uniforms->color[3]);
    if (slots->m_array_layer.m_offset != JE_GL_UNIFORM_SLOT_NONE)
        je_graphic_cmd_set_uniform_float(command, slots->m_array_layer, uniforms->array_layer);
}

void je_srp_mesh_draw(
    const je_srp_context_t* context,
    const je_srp_mesh_draw_desc_t* desc)
{
    assert(context != nullptr);
    assert(desc != nullptr);
    assert(desc->command != nullptr);
    assert(desc->vertex != nullptr);
    assert(desc->shader != nullptr);
    assert(desc->uniforms != nullptr);
    assert(desc->instance_count > 0);

    je_gl_pipeline_t* pipeline = desc->override_pipeline != nullptr
        ? desc->override_pipeline
        : je_srp_gl_pipeline_get(context, desc->shader, desc->vertex);

    je_graphic_cmd_bind_pipeline(desc->command, pipeline);
    je_graphic_cmd_bind_vertex(desc->command, desc->vertex);
    je_srp_draw_uniforms_set(desc->command, pipeline, desc->uniforms);
    je_graphic_cmd_draw_indexed(
        desc->command, desc->vertex->m_index_count, 0, desc->instance_count);
}

void je_srp_fullscreen_draw(
    const je_srp_context_t* context,
    je_gl_command_buffer_t* command,
    je_gl_shader_t* shader)
{
    assert(context != nullptr);
    assert(context->frame != nullptr);
    assert(command != nullptr);
    assert(shader != nullptr);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*context->frame->srp);
    assert(context->frame->graphic_context != nullptr);

    je_gl_vertex_t* quad = state.draw.quad();
    je_gl_pipeline_t* pipeline = state.draw.pipeline_for(
        context->frame->graphic_context, shader, quad);

    je_graphic_cmd_bind_pipeline(command, pipeline);
    je_graphic_cmd_bind_vertex(command, quad);

    // 矩阵置单位矩阵、其余内建 uniform 取缺省值：着色器直接以 NDC 坐标出顶点
    const je_srp_draw_uniforms_t uniforms{
        kIdentity, kIdentity, kIdentity,
        { 1.f, 1.f, 1.f },
        { 1.f, 1.f },
        { 0.f, 0.f },
        { 1.f, 1.f, 1.f, 1.f },
        0.f };
    je_srp_draw_uniforms_set(command, pipeline, &uniforms);

    je_graphic_cmd_draw_indexed(command, quad->m_index_count, 0, 1);
}

bool je_srp_camera_frustum_test_sphere(
    const je_srp_camera_data_t* camera,
    const float center[3],
    float radius)
{
    assert(camera != nullptr);
    assert(center != nullptr);

    for (size_t i = 0; i < 6; ++i)
    {
        const float* normal = camera->frustum_plane_normals[i];
        const float distance =
            normal[0] * center[0]
            + normal[1] * center[1]
            + normal[2] * center[2]
            + camera->frustum_plane_distances[i];
        if (distance < -radius)
            return false;
    }
    return true;
}

bool je_srp_camera_frustum_test_aabb(
    const je_srp_camera_data_t* camera,
    const float min[3],
    const float max[3])
{
    assert(camera != nullptr);
    assert(min != nullptr);
    assert(max != nullptr);

    // 每个平面取包围盒的正向顶点：它在平面负侧则整个包围盒在视锥外
    for (size_t i = 0; i < 6; ++i)
    {
        const float* normal = camera->frustum_plane_normals[i];
        const float x = normal[0] >= 0.f ? max[0] : min[0];
        const float y = normal[1] >= 0.f ? max[1] : min[1];
        const float z = normal[2] >= 0.f ? max[2] : min[2];
        if (normal[0] * x + normal[1] * y + normal[2] * z
            + camera->frustum_plane_distances[i] < 0.f)
            return false;
    }
    return true;
}
