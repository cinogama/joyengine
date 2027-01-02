#define JE_IMPL
#include "jeecs/graphic.hpp"
#include "jeecs/srp.hpp"
#include "jeecs_srp_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace jeecs::graphic::srp_detail
{
    bool target_entry_matches(
        const TargetEntry& entry,
        size_t width,
        size_t height,
        const je_srp_target_desc_t& desc)
    {
        return entry.width == width
            && entry.height == height
            && entry.depth_attachment == desc.depth_attachment
            && entry.color_formats.size() == desc.color_attachment_count
            && std::memcmp(
                entry.color_formats.data(), desc.color_formats,
                sizeof(je_gl_texture_format_t) * desc.color_attachment_count) == 0;
    }

    TargetEntry::~TargetEntry()
    {
        je_graphic_framebuf_close(framebuffer);
    }
}

namespace jeecs::graphic
{
    using srp_detail::TargetEntry;

    void ScriptableRenderPipelineSystem::impl::end_frame_targets()
    {
        target_leases.clear();
        for (auto it = target_entries.begin(); it != target_entries.end();)
        {
            TargetEntry& entry = **it;
            entry.leased = false;

            // 闲置回收：仍在飞的帧由帧缓冲的引用计数保护
            if (frame_index - entry.last_used_frame >= srp_detail::TARGET_IDLE_FRAMES)
                it = target_entries.erase(it);
            else
                ++it;
        }
    }
}

// ======================================================================
// je_srp_* C API：命令缓冲申请与瞬态目标（声明见 include/jeecs/srp.hpp）
// ======================================================================

using jeecs::graphic::srp_detail::TargetEntry;
using jeecs::graphic::srp_detail::target_entry_matches;

je_gl_command_buffer_t* je_srp_camera_pass_begin(
    const je_srp_context_t* context,
    je_gl_frame_buffer_t* target,
    je_srp_clear_t clear,
    const float clear_color[4])
{
    assert(context != nullptr);
    assert(context->frame != nullptr);
    assert(context->camera != nullptr);
    assert(clear_color != nullptr || (clear & JE_SRP_CLEAR_COLOR) == JE_SRP_CLEAR_NONE);

    // 回调所需的状态都在 context 上：这里不再回头查 SRP 的"当前相机"
    const je_srp_camera_data_t& camera = *context->camera;
    je_gl_frame_buffer_t* framebuffer = target != nullptr ? target : camera.final_target;

    je_gl_viewport_t viewport;
    if (target == nullptr || target == camera.final_target)
    {
        // 相机视口矩形：归一化视口 × 目标像素尺寸（与投影尺寸同一取整规则）
        viewport = je_gl_viewport_t{
            (int32_t)std::llround(camera.viewport[0] * (float)camera.target_width),
            (int32_t)std::llround(camera.viewport[1] * (float)camera.target_height),
            (uint32_t)std::llround(camera.viewport[2] * (float)camera.target_width),
            (uint32_t)std::llround(camera.viewport[3] * (float)camera.target_height) };
    }
    else
    {
        viewport = je_gl_viewport_t{
            0, 0, (uint32_t)framebuffer->m_width, (uint32_t)framebuffer->m_height };
    }
    assert(viewport.width > 0 && viewport.height > 0);

    // 渲染分支在 CAMERA_SETUP 之后、首次渲染该相机时分配：SETUP 阶段没有命令缓冲
    assert(camera._m_branch != nullptr);
    je_gl_command_buffer_t* command = je_graphic_branch_new_command_buffer(
        camera._m_branch, framebuffer, &viewport);

    if ((clear & JE_SRP_CLEAR_COLOR) != JE_SRP_CLEAR_NONE)
        je_graphic_cmd_clear_color(command, 0,
            clear_color != nullptr ? clear_color : camera.clear_color_value);
    if ((clear & JE_SRP_CLEAR_DEPTH) != JE_SRP_CLEAR_NONE)
        je_graphic_cmd_clear_depth(command, 1.0f);

    // 相机 UBO（绑定位置 0）；pass 可再绑定其它 UBO 覆盖
    je_graphic_cmd_bind_uniform_buffer(command, camera.camera_uniform);
    return command;
}

je_gl_command_buffer_t* je_srp_frame_pass_begin(
    const je_srp_context_t* context,
    je_gl_frame_buffer_t* target,
    const je_gl_viewport_t* viewport,
    je_srp_clear_t clear,
    const float clear_color[4])
{
    assert(context != nullptr);
    assert(context->frame != nullptr);
    assert(context->event == JE_SRP_PASS_EVENT_FRAME_POST);
    assert(clear_color != nullptr || (clear & JE_SRP_CLEAR_COLOR) == JE_SRP_CLEAR_NONE);

    auto& system = *context->frame->srp;
    auto& state = jeecs::graphic::SrpAccess::impl_of(system);

    // 帧分支：本帧首次申请时从池中分配；优先级随注册变更在帧边界落地（je_srp_frame_priority_set）
    if (state.frame_branch == nullptr)
        state.frame_branch = system.allocate_branch(state.frame_branch_priority);

    je_gl_viewport_t rect;
    if (viewport != nullptr)
        rect = *viewport;
    else if (target != nullptr)
        rect = je_gl_viewport_t{ 0, 0, (uint32_t)target->m_width, (uint32_t)target->m_height };
    else
        rect = je_gl_viewport_t{
            0, 0,
            (uint32_t)context->frame->framebuffer_width,
            (uint32_t)context->frame->framebuffer_height };
    assert(rect.width > 0 && rect.height > 0);

    je_gl_command_buffer_t* command =
        je_graphic_branch_new_command_buffer(state.frame_branch, target, &rect);

    if ((clear & JE_SRP_CLEAR_COLOR) != JE_SRP_CLEAR_NONE)
        je_graphic_cmd_clear_color(command, 0, clear_color);
    if ((clear & JE_SRP_CLEAR_DEPTH) != JE_SRP_CLEAR_NONE)
        je_graphic_cmd_clear_depth(command, 1.0f);
    return command;
}

je_gl_frame_buffer_t* je_srp_target_get(
    const je_srp_context_t* context,
    uint32_t slot,
    const je_srp_target_desc_t* desc)
{
    assert(context != nullptr);
    assert(context->frame != nullptr);
    assert(desc != nullptr);
    assert(desc->color_formats != nullptr);
    assert(desc->color_attachment_count > 0);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*context->frame->srp);

    // 像素尺寸：为 0 的轴取相对尺寸（上下文像素尺寸 × scale，最小 1 像素）
    size_t width = desc->width;
    size_t height = desc->height;
    if (width == 0 || height == 0)
    {
        size_t base_width;
        size_t base_height;
        if (context->camera != nullptr)
        {
            // 相机上下文：视口像素尺寸
            const je_srp_camera_data_t& camera = *context->camera;
            base_width = (size_t)std::llround(camera.viewport[2] * (float)camera.target_width);
            base_height = (size_t)std::llround(camera.viewport[3] * (float)camera.target_height);
        }
        else
        {
            // 帧上下文：屏幕缓冲区像素尺寸
            base_width = context->frame->framebuffer_width;
            base_height = context->frame->framebuffer_height;
        }
        if (width == 0)
            width = std::max<size_t>(1, (size_t)std::llround((float)base_width * desc->scale_x));
        if (height == 0)
            height = std::max<size_t>(1, (size_t)std::llround((float)base_height * desc->scale_y));
    }

    // 已有租约：slot 是上下文内的目标名，同上下文的任何 pass 以同 slot 请求都命中同一目标。
    // 上下文 id 由 dispatch 挂在 context 上，不回头查 SRP 的"当前上下文"
    const auto lease = state.target_leases.find({ context->_m_target_context, slot });
    if (lease != state.target_leases.end())
    {
        assert(target_entry_matches(*lease->second, width, height, *desc));
        return lease->second->framebuffer;
    }

    // 复用：描述一致且本帧未被租出的目标
    TargetEntry* entry = nullptr;
    for (const auto& candidate : state.target_entries)
    {
        if (!candidate->leased && target_entry_matches(*candidate, width, height, *desc))
        {
            entry = candidate.get();
            break;
        }
    }
    if (entry == nullptr)
    {
        auto created = std::make_unique<TargetEntry>();
        created->width = width;
        created->height = height;
        created->color_formats.assign(
            desc->color_formats, desc->color_formats + desc->color_attachment_count);
        created->depth_attachment = desc->depth_attachment;
        created->framebuffer = je_graphic_framebuf_create(
            width, height,
            desc->color_formats, desc->color_attachment_count,
            desc->depth_attachment);
        assert(created->framebuffer != nullptr);

        entry = created.get();
        state.target_entries.push_back(std::move(created));
    }

    entry->leased = true;
    entry->last_used_frame = state.frame_index;
    state.target_leases.emplace(
        std::make_pair(context->_m_target_context, slot), entry);
    return entry->framebuffer;
}
