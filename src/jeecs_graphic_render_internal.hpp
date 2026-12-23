#pragma once

// Private definitions shared by the render-API recorder
// (jeecs_graphic_cmd.cpp), the resource lifetime layer
// (jeecs_graphic_api_basic.cpp) and the backends.
// Must be included after the public graphic headers with JE_IMPL defined.

#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/graphic.hpp"
#include "jeecs/graphic.hpp"

#include <atomic>
#include <cstdint>
#include <vector>

// Refcounted CPU-side pipeline description. The backend owns any native
// pipeline object and stores it in m_backend_ptr.
struct je_gl_pipeline_t
{
    je_gl_resource_handle_t m_handle;

    je_gl_context_t* m_context;
    je_gl_shader_t* m_shader;
    je_gl_pipeline_state_t m_state;
    je_gl_builtin_uniform_slots_t m_builtin_slots;

    void* m_backend_ptr;
    bool m_backend_initialized;
};
static_assert(offsetof(je_gl_pipeline_t, m_handle) == 0);

// Refcounted sampler description. The backend owns the native sampler object
// and stores it in m_backend_ptr.
struct je_gl_sampler_t
{
    je_gl_resource_handle_t m_handle;

    je_gl_context_t* m_context;
    je_gl_sampler_desc_t m_desc;

    void* m_backend_ptr;
    bool m_backend_initialized;
};
static_assert(offsetof(je_gl_sampler_t, m_handle) == 0);

// 帧缓冲异步像素回读回执。
// 状态与像素由图形线程写入，调用线程通过 m_state 的 acquire/release 同步读取；
// m_ref_count 由调用方句柄与图形线程任务各持有一份，最后一份释放时销毁对象。
struct je_gl_readback_t
{
    je_gl_readback_t()
        : m_ref_count(1)
        , m_state(je_gl_readback_state_t::PENDING)
        , m_framebuffer(nullptr)
        , m_attachment_index(0)
        , m_width(0)
        , m_height(0)
        , m_pixels()
        , m_backend_data(nullptr)
    {
    }
    je_gl_readback_t(const je_gl_readback_t&) = delete;
    je_gl_readback_t& operator=(const je_gl_readback_t&) = delete;

    std::atomic<uint32_t> m_ref_count;
    std::atomic<je_gl_readback_state_t> m_state;

    // 请求发起时保留的帧缓冲区引用；回读完成/取消时释放并置空。
    je_gl_frame_buffer_t* m_framebuffer;
    size_t m_attachment_index;
    size_t m_width;
    size_t m_height;
    // 完成后为 width * height * 4 字节 RGBA8 像素数据（自底向上行序）。
    std::vector<uint8_t> m_pixels;
    // 后端私有回读状态；begin 设置，poll 完成或 abort 时释放并置空。
    void* m_backend_data;
};

namespace jeecs::graphic
{
    // Defined in jeecs_graphic_api_basic.cpp. The command-buffer commit path
    // asserts that it runs on the context's graphic thread.
    extern thread_local je_gl_context_t* _current_graphic_thread;

    // Result of preparing a resource on the graphic thread.
    // READY      : already initialized and not modified
    // UPDATED    : backend *_update hook was called
    // INITIALIZED: backend *_init hook was called
    // INVALID    : wrong graphic thread / invalid resource
    enum class ResourcePrepareResult : uint8_t
    {
        INVALID,
        READY,
        UPDATED,
        INITIALIZED,
    };

    // Resource preparation helpers implemented in jeecs_graphic_api_basic.cpp.
    // They perform lazy init / update on the graphic thread and do not bind or
    // draw anything. The render-API commit loop calls them before issuing the
    // corresponding backend call.
    ResourcePrepareResult prepare_shader_resource(je_gl_shader_t* shader);
    ResourcePrepareResult prepare_pipeline_resource(je_gl_pipeline_t* pipeline);
    ResourcePrepareResult prepare_sampler_resource(je_gl_sampler_t* sampler);
    bool prepare_vertex_resource(je_gl_vertex_t* vertex);
    bool prepare_uniform_buffer_resource(je_gl_uniform_buffer_t* buffer);
    bool prepare_framebuffer_resource(je_gl_frame_buffer_t* framebuffer);

    bool prepare_texture_2d_resource(je_gl_texture_2d_t* texture);
    bool prepare_texture_3d_resource(je_gl_texture_3d_t* texture);
    bool prepare_texture_array_resource(je_gl_texture_array_t* texture);
    bool prepare_texture_cube_resource(je_gl_texture_cube_t* texture);
    bool prepare_texture_msaa_resource(je_gl_texture_msaa_t* texture);

    void init_resource_handle(
        je_gl_resource_handle_t* resource_handle,
        const char* path_may_null_if_builtin);

    // Defined in jeecs_graphic_api_basic.cpp. Opens the texture cache
    // <path>.je4cache of an image; a missing/outdated cache is rebuilt via
    // the internal generator (internal_script::regenerate_image_texture_cache).
    // The cache carries the color space and decoded RGBA8 pixels, keyed by
    // crc64(image file bytes chained with the optional <path>.je4texture
    // bytes). Returns a read-only handle the caller closes (je_file_close);
    // nullptr if it cannot be generated (e.g. exported runtimes without the
    // generator). The graphic-domain policy wrapper that only rebuilds when
    // the image itself exists is _jegl_open_image_texture_cache.
    /* OPTIONAL */ je_file_t* open_or_create_image_texture_cache(const char* path);

    // Defined in jeecs_graphic_api_basic.cpp. Marks the shared-resource cache
    // entry of `path` outdated and drops the loaded instance; returns true if
    // it was newly marked (previously cached and not outdated). Already loaded
    // resources are unaffected; the next load of the path re-reads the source.
    // (Internalized from the je_graphic_shared_resources_mark_outdated C API.)
    bool mark_shared_resources_outdated(je_gl_context_t* context, const char* path);

    // Phase of the graphic frame as driven by je_graphic_sync_update.
    enum class FramePhase : uint8_t
    {
        NONE,    // before the first frame of this sync thread
        LOGIC,   // inside frame_logic
        RENDER,  // after frame_logic returned, until the next frame starts
    };

    // Defined in jeecs_graphic_imgui_basic_impl.cpp. je_graphic_sync_update
    // brackets frame_logic with LOGIC / RENDER so that (Debug only)
    // je_gui_backend_logic_update can assert it runs in the logic phase and
    // je_gui_backend_render_update can assert it runs in the render phase.
    // Entering RENDER also asserts that a backend which called
    // je_gui_backend_init ran je_gui_backend_logic_update in this frame: the
    // GUI logic gate is released as soon as frame_logic returns, so a
    // backend deferring the GUI logic to the render phase would race the next
    // world update silently. No-op in release builds.
    void set_frame_phase(FramePhase phase);

    // Defined in jeecs_graphic_api_basic.cpp. Graphic implementations call it
    // on the graphic thread in frame_render_end, after the GUI draw data is
    // submitted and before the back buffer is presented: it starts every
    // pending screen readback (je_graphic_screen_readback_request) through
    // je_gl_graphic_api_t::framebuffer_readback_begin with a null framebuffer.
    // The back buffer is undefined once presented, and a skipped frame has
    // none to capture, so neither may call it.
    void capture_screen_readbacks(void);

    // Patch the built-in JE_NDC_SCALE uniform inside an already-copied CPU
    // uniform block. DX11/Metal flip y for offscreen targets; Vulkan flips it
    // only for the sRGB encode pass.
    inline void patch_ndc_scale(
        void* uniform_data, uint32_t uniform_size,
        uint32_t ndc_offset, bool flip_y)
    {
        if (ndc_offset == jeecs::graphic::INVALID_UNIFORM_LOCATION
            || ndc_offset + sizeof(float) * 4 > uniform_size)
            return;

        const float ndc_scale[4] = { 1.f, flip_y ? -1.f : 1.f, 1.f, 1.f };
        memcpy(
            static_cast<uint8_t*>(uniform_data) + ndc_offset,
            ndc_scale, sizeof(ndc_scale));
    }
}
