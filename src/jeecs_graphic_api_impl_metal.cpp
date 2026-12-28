#define JE_IMPL
#include "jeecs/basic.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/gui.hpp"
#include "jeecs/io.hpp"
#include "jeecs/logging.hpp"
#include "jeecs/math.hpp"
#include "jeecs/prefix.hpp"

#include "jeecs_graphic_render_internal.hpp"

#ifdef JE_ENABLE_METAL_GAPI

#include "jeecs_graphic_imgui_backend_api.hpp"

#define NS_PRIVATE_IMPLEMENTATION
#define CA_PRIVATE_IMPLEMENTATION
#define MTL_PRIVATE_IMPLEMENTATION
#define MTK_PRIVATE_IMPLEMENTATION

#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <QuartzCore/QuartzCore.hpp>
#include <AppKit/AppKit.hpp>
#include <MetalKit/MetalKit.hpp>

#include "jeecs_graphic_api_interface_glfw.hpp"

namespace jeecs::graphic::api::metal
{
    struct metal_shader;
    struct metal_framebuffer;
    struct metal_vertex;

    struct jegl_metal_context
    {
        JECS_DISABLE_MOVE_AND_COPY(jegl_metal_context);

        graphic::glfw* m_interface;

        MTL::Device* m_metal_device;
        CA::MetalLayer* m_metal_layer;
        MTL::CommandQueue* m_command_queue;
        MTL::Texture* m_main_depth_texture_target;
        NS::AutoreleasePool* m_frame_auto_release;

        // 固定分辨率模式：屏幕目标自持的离屏纹理（颜色 + 深度），呈递时线性缩放铺满 drawable
        bool m_fixed_framebuffer;
        size_t m_fixed_screen_width;
        size_t m_fixed_screen_height;
        MTL::Texture* m_fixed_screen_texture;
        MTL::Texture* m_fixed_depth_texture;
        MTL::RenderPassDescriptor* m_fixed_render_pass_descriptor;
        MTL::RenderPipelineState* m_present_pipeline;
        MTL::SamplerState* m_present_sampler;

        /* Render context */
        struct render_runtime_states
        {
            size_t m_frame_counter;

            int m_screen_width;
            int m_screen_height;

            CA::MetalDrawable* m_main_this_frame_drawable;
            MTL::RenderPassDescriptor* m_main_render_pass_descriptor;

            metal_shader* m_current_target_shader;
            metal_framebuffer* m_current_target_framebuffer_may_null;

            MTL::CommandBuffer* m_current_command_buffer;
            MTL::RenderCommandEncoder* m_current_command_encoder;

            // Render API (v2) deferred encoder state.
            metal_vertex* m_current_vertex;
            bool m_pending_pass;
            metal_framebuffer* m_pending_target;
            int32_t m_pending_viewport[4];
            uint64_t m_pending_color_clear_mask;
            float m_pending_color_clears[8][4];
            bool m_pending_depth_clear;
            float m_pending_depth_clear_value;

            render_runtime_states()
                : m_current_vertex(nullptr)
                , m_pending_pass(false)
                , m_pending_target(nullptr)
                , m_pending_viewport{ 0, 0, 0, 0 }
                , m_pending_color_clear_mask(0)
                , m_pending_color_clears()
                , m_pending_depth_clear(false)
                , m_pending_depth_clear_value(1.f)
            {
            }
        };
        render_runtime_states m_render_states;

        // 每帧共享的瞬态存储（顶点/用户 UBO 的本帧内容）。槽位按帧序号轮转，
        // 复用前等待上一次使用它的命令缓冲完成；帧永远只读自己槽位的内容，
        // 因此不会读到别的帧写入的数据。
        static constexpr size_t STREAM_RING_SLOT_COUNT = 3;
        static constexpr size_t STREAM_RING_SIZE = 8 * 1024 * 1024;

        MTL::Buffer* m_stream_ring_buffers[STREAM_RING_SLOT_COUNT];
        MTL::CommandBuffer* m_stream_ring_last_committed[STREAM_RING_SLOT_COUNT];
        size_t m_stream_ring_offsets[STREAM_RING_SLOT_COUNT];

        size_t stream_ring_slot() const
        {
            return (size_t)(m_render_states.m_frame_counter % STREAM_RING_SLOT_COUNT);
        }

        // 帧开始：确认复用槽位上一次的使用者已完成，重置该槽位的线性分配
        void begin_stream_ring_frame()
        {
            const size_t slot = stream_ring_slot();

            if (m_stream_ring_last_committed[slot] != nullptr)
            {
                m_stream_ring_last_committed[slot]->waitUntilCompleted();
                m_stream_ring_last_committed[slot]->release();
                m_stream_ring_last_committed[slot] = nullptr;
            }

            m_stream_ring_offsets[slot] = 0;

            if (m_stream_ring_buffers[slot] == nullptr)
            {
                m_stream_ring_buffers[slot] = m_metal_device->newBuffer(
                    STREAM_RING_SIZE, MTL::ResourceStorageModeShared);
            }
        }

        MTL::Buffer* current_stream_ring_buffer()
        {
            const size_t slot = stream_ring_slot();
            assert(m_stream_ring_buffers[slot] != nullptr);
            return m_stream_ring_buffers[slot];
        }

        size_t allocate_stream_memory(size_t size, size_t alignment)
        {
            const size_t slot = stream_ring_slot();
            assert(m_stream_ring_buffers[slot] != nullptr);

            const size_t offset =
                (m_stream_ring_offsets[slot] + alignment - 1) & ~(alignment - 1);

            if (offset + size > STREAM_RING_SIZE)
            {
                jeecs::debug::logfatal(
                    "Metal: per-frame stream ring exhausted (need %zu bytes, %zu available). "
                    "Consider increasing STREAM_RING_SIZE.",
                    size, STREAM_RING_SIZE - offset);
                return 0;
            }

            m_stream_ring_offsets[slot] = offset + size;
            return offset;
        }

        // 记录本帧已提交的命令缓冲；槽位复用时等待它完成
        void note_stream_ring_commit(MTL::CommandBuffer* command_buffer)
        {
            const size_t slot = stream_ring_slot();

            if (m_stream_ring_last_committed[slot] == command_buffer)
                return;

            if (m_stream_ring_last_committed[slot] != nullptr)
                m_stream_ring_last_committed[slot]->release();

            command_buffer->retain();
            m_stream_ring_last_committed[slot] = command_buffer;
        }

        // 等待此前所有仍在执行的帧完成（持久纹理上传等稀有路径使用）
        void wait_all_frames_in_flight()
        {
            for (size_t i = 0; i < STREAM_RING_SLOT_COUNT; ++i)
            {
                if (m_stream_ring_last_committed[i] != nullptr)
                {
                    m_stream_ring_last_committed[i]->waitUntilCompleted();
                    m_stream_ring_last_committed[i]->release();
                    m_stream_ring_last_committed[i] = nullptr;
                }
            }
        }

        void create_main_depth_texture(int w, int h)
        {
            MTL::TextureDescriptor* depthTexDesc = MTL::TextureDescriptor::alloc()->init();
            depthTexDesc->setWidth(w);
            depthTexDesc->setHeight(h);
            depthTexDesc->setDepth(1);
            depthTexDesc->setPixelFormat(MTL::PixelFormatDepth16Unorm);
            depthTexDesc->setTextureType(MTL::TextureType2D);
            depthTexDesc->setStorageMode(MTL::StorageModePrivate);
            depthTexDesc->setUsage(MTL::TextureUsageRenderTarget);
            m_main_depth_texture_target = m_metal_device->newTexture(depthTexDesc);
            depthTexDesc->release();
        }
        void recreate_main_depth_texture(int w, int h)
        {
            m_main_depth_texture_target->release();
            create_main_depth_texture(w, h);
        }

        void ensure_present_pipeline()
        {
            if (m_present_pipeline != nullptr)
                return;

            const char* msl_source = R"(
#include <metal_stdlib>
using namespace metal;
struct blit_vertex_out
{
    float4 position [[position]];
    float2 uv;
};
vertex blit_vertex_out blit_vertex(uint vid [[vertex_id]])
{
    float2 uv = float2((float)((vid << 1) & 2), (float)(vid & 2));
    blit_vertex_out out;
    out.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    out.uv = uv;
    return out;
}
fragment float4 blit_fragment(
    blit_vertex_out in [[stage_in]],
    texture2d<float> source [[texture(0)]],
    sampler source_sampler [[sampler(0)]])
{
    return source.sample(source_sampler, in.uv);
}
)";

            NS::Error* error_info = nullptr;
            MTL::Library* library = m_metal_device->newLibrary(
                NS::String::string(
                    msl_source, NS::StringEncoding::UTF8StringEncoding),
                nullptr,
                &error_info);
            if (library == nullptr)
            {
                jeecs::debug::logfatal(
                    "Metal: failed to compile the screen present blit shader.");
                abort();
            }

            MTL::Function* vertex_function = library->newFunction(
                NS::String::string(
                    "blit_vertex", NS::StringEncoding::UTF8StringEncoding));
            MTL::Function* fragment_function = library->newFunction(
                NS::String::string(
                    "blit_fragment", NS::StringEncoding::UTF8StringEncoding));

            MTL::RenderPipelineDescriptor* pipeline_desc =
                MTL::RenderPipelineDescriptor::alloc()->init();
            pipeline_desc->setVertexFunction(vertex_function);
            pipeline_desc->setFragmentFunction(fragment_function);
            pipeline_desc->colorAttachments()->object(0)->setPixelFormat(
                MTL::PixelFormatBGRA8Unorm_sRGB);

            m_present_pipeline = m_metal_device->newRenderPipelineState(
                pipeline_desc, &error_info);
            pipeline_desc->release();
            vertex_function->release();
            fragment_function->release();
            library->release();

            if (m_present_pipeline == nullptr)
            {
                jeecs::debug::logfatal(
                    "Metal: failed to create the screen present blit pipeline.");
                abort();
            }

            MTL::SamplerDescriptor* sampler_desc =
                MTL::SamplerDescriptor::alloc()->init();
            sampler_desc->setMinFilter(MTL::SamplerMinMagFilterLinear);
            sampler_desc->setMagFilter(MTL::SamplerMinMagFilterLinear);
            sampler_desc->setSAddressMode(MTL::SamplerAddressModeClampToEdge);
            sampler_desc->setTAddressMode(MTL::SamplerAddressModeClampToEdge);
            m_present_sampler = m_metal_device->newSamplerState(sampler_desc);
            sampler_desc->release();
        }

        void destroy_fixed_screen_target()
        {
            if (m_fixed_render_pass_descriptor != nullptr)
            {
                m_fixed_render_pass_descriptor->release();
                m_fixed_render_pass_descriptor = nullptr;
            }
            if (m_fixed_screen_texture != nullptr)
            {
                m_fixed_screen_texture->release();
                m_fixed_screen_texture = nullptr;
            }
            if (m_fixed_depth_texture != nullptr)
            {
                m_fixed_depth_texture->release();
                m_fixed_depth_texture = nullptr;
            }
            m_fixed_screen_width = 0;
            m_fixed_screen_height = 0;
        }

        void ensure_fixed_screen_target(size_t width, size_t height)
        {
            if (!m_fixed_framebuffer || width == 0 || height == 0)
                return;

            if (m_fixed_screen_texture != nullptr
                && m_fixed_screen_width == width
                && m_fixed_screen_height == height)
                return;

            destroy_fixed_screen_target();
            ensure_present_pipeline();

            MTL::TextureDescriptor* color_desc =
                MTL::TextureDescriptor::alloc()->init();
            color_desc->setTextureType(MTL::TextureType2D);
            color_desc->setWidth(width);
            color_desc->setHeight(height);
            color_desc->setPixelFormat(MTL::PixelFormatBGRA8Unorm_sRGB);
            color_desc->setUsage(
                MTL::TextureUsageRenderTarget | MTL::TextureUsageShaderRead);
            color_desc->setStorageMode(MTL::StorageModePrivate);
            m_fixed_screen_texture =
                m_metal_device->newTexture(color_desc);
            color_desc->release();

            MTL::TextureDescriptor* depth_desc =
                MTL::TextureDescriptor::alloc()->init();
            depth_desc->setTextureType(MTL::TextureType2D);
            depth_desc->setWidth(width);
            depth_desc->setHeight(height);
            depth_desc->setPixelFormat(MTL::PixelFormatDepth16Unorm);
            depth_desc->setUsage(MTL::TextureUsageRenderTarget);
            depth_desc->setStorageMode(MTL::StorageModePrivate);
            m_fixed_depth_texture =
                m_metal_device->newTexture(depth_desc);
            depth_desc->release();

            m_fixed_render_pass_descriptor =
                MTL::RenderPassDescriptor::renderPassDescriptor();
            m_fixed_render_pass_descriptor->retain();

            MTL::RenderPassColorAttachmentDescriptor* color_attachment =
                m_fixed_render_pass_descriptor->colorAttachments()->object(0);
            color_attachment->setTexture(m_fixed_screen_texture);
            color_attachment->setLoadAction(MTL::LoadActionLoad);
            color_attachment->setStoreAction(MTL::StoreActionStore);

            MTL::RenderPassDepthAttachmentDescriptor* depth_attachment =
                m_fixed_render_pass_descriptor->depthAttachment();
            depth_attachment->setTexture(m_fixed_depth_texture);
            depth_attachment->setLoadAction(MTL::LoadActionLoad);
            depth_attachment->setStoreAction(MTL::StoreActionStore);

            m_fixed_screen_width = width;
            m_fixed_screen_height = height;
        }

        jegl_metal_context(bool reboot, const je_gl_interface_config_t* config)
        {
            m_metal_device =
                MTL::CreateSystemDefaultDevice();
            m_command_queue = m_metal_device->newCommandQueue();

            m_interface = new glfw(reboot ? glfw::HOLD : glfw::METAL);

            m_metal_layer = CA::MetalLayer::layer();
            // CA::MetalLayer::layer() 返回 autoreleased 对象，需要显式 retain
            // 否则在跨 autorelease pool 边界后会变成野指针。
            m_metal_layer->retain();
            m_metal_layer->setDevice(m_metal_device);
            // sRGB drawable: shaders render linear and the layer performs
            // the final linear-to-sRGB encode on write.
            m_metal_layer->setPixelFormat(MTL::PixelFormatBGRA8Unorm_sRGB);

            m_render_states.m_screen_width = 0;
            m_render_states.m_screen_height = 0;
            m_main_depth_texture_target = nullptr;

            m_fixed_framebuffer = config->m_framebuffer_width != 0
                && config->m_framebuffer_height != 0;
            m_fixed_screen_width = 0;
            m_fixed_screen_height = 0;
            m_fixed_screen_texture = nullptr;
            m_fixed_depth_texture = nullptr;
            m_fixed_render_pass_descriptor = nullptr;
            m_present_pipeline = nullptr;
            m_present_sampler = nullptr;

            m_frame_auto_release = nullptr;
            m_render_states.m_frame_counter = 1;

            for (size_t i = 0; i < STREAM_RING_SLOT_COUNT; ++i)
            {
                m_stream_ring_buffers[i] = nullptr;
                m_stream_ring_last_committed[i] = nullptr;
                m_stream_ring_offsets[i] = 0;
            }
        }
        ~jegl_metal_context()
        {
            // Must release window before device.
            delete m_interface;

            for (size_t i = 0; i < STREAM_RING_SLOT_COUNT; ++i)
            {
                if (m_stream_ring_last_committed[i] != nullptr)
                    m_stream_ring_last_committed[i]->release();
                if (m_stream_ring_buffers[i] != nullptr)
                    m_stream_ring_buffers[i]->release();
            }

            m_command_queue->release();
            if (m_main_depth_texture_target != nullptr)
                m_main_depth_texture_target->release();
            destroy_fixed_screen_target();
            if (m_present_pipeline != nullptr)
                m_present_pipeline->release();
            if (m_present_sampler != nullptr)
                m_present_sampler->release();
            m_metal_device->release();
            m_metal_layer->release();
        }
    };

    static void _metal_layer_set_contents_scale(CA::MetalLayer* layer, double scale)
    {
        // metal-cpp 的 CA::MetalLayer 未暴露 CALayer 的 contentsScale 属性，
        // 直接向 Objective-C 对象发送 setContentsScale:
        using set_contents_scale_fn_t = void (*)(id, SEL, double);
        reinterpret_cast<set_contents_scale_fn_t>(objc_msgSend)(
            reinterpret_cast<id>(layer),
            sel_registerName("setContentsScale:"),
            scale);
    }

    struct metal_resource_shader_blob
    {
        JECS_DISABLE_MOVE_AND_COPY(metal_resource_shader_blob);

        struct shared_state
        {
            JECS_DISABLE_MOVE_AND_COPY(shared_state);

            jegl_metal_context* m_context;
            MTL::Function* m_vertex_function;
            MTL::Function* m_fragment_function;

            MTL::VertexDescriptor* m_vertex_descriptor;
            MTL::DepthStencilState* m_depth_stencil_state;

            bool m_blend_enabled;
            MTL::BlendFactor m_blend_src_factor;
            MTL::BlendFactor m_blend_dst_factor;
            MTL::BlendOperation m_blend_operation;

            MTL::CullMode m_cull_mode;

            struct sampler_structs
            {
                MTL::SamplerState* m_sampler;
                uint32_t m_sampler_id;
            };
            std::vector<sampler_structs> m_samplers;
            std::unordered_map<metal_framebuffer*, MTL::RenderPipelineState*>
                m_pipeline_states;

            shared_state(
                jegl_metal_context* ctx,
                MTL::Function* vert,
                MTL::Function* frag,
                MTL::VertexDescriptor* vdesc,
                MTL::DepthStencilState* dstate,
                bool blend_enabled,
                MTL::BlendFactor src_bdesc,
                MTL::BlendFactor dst_bdesc,
                MTL::BlendOperation op_bdesc,
                MTL::CullMode cmode)
                : m_context(ctx)
                , m_vertex_function(vert)
                , m_fragment_function(frag)
                , m_vertex_descriptor(vdesc)
                , m_depth_stencil_state(dstate)
                , m_blend_enabled(blend_enabled)
                , m_blend_src_factor(src_bdesc)
                , m_blend_dst_factor(dst_bdesc)
                , m_blend_operation(op_bdesc)
                , m_cull_mode(cmode)
            {
            }
            ~shared_state();
        };

        basic::resource<shared_state> m_shared_state;

        std::unordered_map<std::string, uint32_t>
            m_uniform_locations;
        size_t m_uniform_size;

        metal_resource_shader_blob(
            jegl_metal_context* ctx,
            MTL::Function* vert,
            MTL::Function* frag,
            MTL::VertexDescriptor* vdesc,
            MTL::DepthStencilState* dstate,
            bool blend_enabled,
            MTL::BlendFactor src_bdesc,
            MTL::BlendFactor dst_bdesc,
            MTL::BlendOperation op_bdesc,
            MTL::CullMode cmode)
            : m_shared_state(
                new shared_state(
                    ctx,
                    vert,
                    frag,
                    vdesc,
                    dstate,
                    blend_enabled,
                    src_bdesc,
                    dst_bdesc,
                    op_bdesc,
                    cmode))
        {
        }
        ~metal_resource_shader_blob() = default;

        uint32_t get_built_in_location(const std::string& name) const
        {
            auto fnd = m_uniform_locations.find(name);
            if (fnd != m_uniform_locations.end())
                return fnd->second;

            return jeecs::graphic::INVALID_UNIFORM_LOCATION;
        }
    };
    struct metal_shader
    {
        JECS_DISABLE_MOVE_AND_COPY(metal_shader);

        basic::resource<metal_resource_shader_blob::shared_state> m_shared_state;

        size_t m_uniform_cpu_buffer_size;
        bool m_uniform_buffer_updated;
        void* m_uniform_cpu_buffer;

        size_t m_command_commit_round;
        size_t m_next_allocate_uniform_buffer_index;
        std::vector<MTL::Buffer*> m_allocated_uniform_buffers;

        uint32_t m_ndc_scale_uniform_id;

        MTL::Buffer* allocate_buffer_to_update(jegl_metal_context* ctx)
        {
            // 每帧开始时重置索引，使 buffer 池可以被复用，
            // 避免 each frame 都分配新 buffer 导致的显存泄漏。
            if (m_command_commit_round != ctx->m_render_states.m_frame_counter)
            {
                m_command_commit_round = ctx->m_render_states.m_frame_counter;
                m_next_allocate_uniform_buffer_index = 0;
            }

            if (m_next_allocate_uniform_buffer_index >= m_allocated_uniform_buffers.size())
            {
                auto* buf = ctx->m_metal_device->newBuffer(
                    m_uniform_cpu_buffer_size,
                    MTL::ResourceStorageModeShared);

                m_allocated_uniform_buffers.push_back(buf);
            }

            return m_allocated_uniform_buffers[m_next_allocate_uniform_buffer_index++];
        }
        MTL::Buffer* get_last_usable_buffer(jegl_metal_context* ctx)
        {
            if (m_next_allocate_uniform_buffer_index == 0)
                return allocate_buffer_to_update(ctx);
            else if (m_command_commit_round != ctx->m_render_states.m_frame_counter)
            {
                if (m_next_allocate_uniform_buffer_index != 0)
                    // Make sure use the newest UBO first.
                    std::swap(
                        m_allocated_uniform_buffers[0],
                        m_allocated_uniform_buffers[m_next_allocate_uniform_buffer_index - 1]);

                m_command_commit_round = ctx->m_render_states.m_frame_counter;
                m_next_allocate_uniform_buffer_index = 1;
            }
            return m_allocated_uniform_buffers[m_next_allocate_uniform_buffer_index - 1];
        }

        metal_shader(
            metal_resource_shader_blob* blob)
            : m_shared_state(blob->m_shared_state)
            , m_uniform_cpu_buffer_size(blob->m_uniform_size)
            , m_uniform_buffer_updated(false)
            , m_command_commit_round(0)
            , m_next_allocate_uniform_buffer_index(0)
        {
            if (m_uniform_cpu_buffer_size != 0)
            {
                m_uniform_cpu_buffer = malloc(m_uniform_cpu_buffer_size);
                assert(m_uniform_cpu_buffer != nullptr);

                memset(m_uniform_cpu_buffer, 0, m_uniform_cpu_buffer_size);
            }
            else
                m_uniform_cpu_buffer = nullptr;
        }
        ~metal_shader()
        {
            if (m_uniform_cpu_buffer != nullptr)
            {
                free(m_uniform_cpu_buffer);

                for (auto buf : m_allocated_uniform_buffers)
                    buf->release();
                m_allocated_uniform_buffers.clear();
            }
            assert(m_allocated_uniform_buffers.size() == 0);
        }
    };
    struct metal_uniform_buffer
    {
        JECS_DISABLE_MOVE_AND_COPY(metal_uniform_buffer);

        MTL::Buffer* m_uniform_buffer;
        uint32_t m_binding_place;

        // 本帧流式内容所在的 frame ring 偏移；serial 与当前帧序号一致时有效
        uint64_t m_stream_frame_serial;
        size_t m_stream_offset;

        metal_uniform_buffer(jegl_metal_context* ctx, je_gl_uniform_buffer_t* res)
            : m_stream_frame_serial(0)
            , m_stream_offset(0)
        {
            m_uniform_buffer =
                ctx->m_metal_device->newBuffer(
                    res->m_initial_buffer,
                    res->m_buffer_size,
                    MTL::ResourceStorageModeShared);
            m_binding_place =
                (uint32_t)(res->m_buffer_binding_place + 2);
        }
        ~metal_uniform_buffer()
        {
            m_uniform_buffer->release();
        }
    };
    struct metal_vertex
    {
        JECS_DISABLE_MOVE_AND_COPY(metal_vertex);

        MTL::PrimitiveType m_primitive_type;
        MTL::Buffer* m_vertex_buffer;
        MTL::Buffer* m_index_buffer;
        uint32_t m_index_count;
        uint32_t m_vertex_stride; // 添加实际顶点步长信息

        // 本帧流式内容所在的 frame ring 偏移；serial 与当前帧序号一致时有效
        uint64_t m_stream_frame_serial;
        size_t m_stream_offset;

        metal_vertex(
            MTL::PrimitiveType primitive_type,
            MTL::Buffer* vertex_buffer,
            MTL::Buffer* index_buffer,
            uint32_t index_count,
            uint32_t vertex_stride)
            : m_primitive_type(primitive_type)
            , m_vertex_buffer(vertex_buffer)
            , m_index_buffer(index_buffer)
            , m_index_count(index_count)
            , m_vertex_stride(vertex_stride)
            , m_stream_frame_serial(0)
            , m_stream_offset(0)
        {
        }
        ~metal_vertex()
        {
            if (m_vertex_buffer)
                m_vertex_buffer->release();
            if (m_index_buffer)
                m_index_buffer->release();
        }
    };
    struct metal_texture
    {
        JECS_DISABLE_MOVE_AND_COPY(metal_texture);

        MTL::Texture* m_texture;
        MTL::PixelFormat m_pixel_format;

        metal_texture(MTL::Texture* tex, MTL::PixelFormat fmt)
            : m_texture(tex)
            , m_pixel_format(fmt)
        {
        }
        ~metal_texture()
        {
            m_texture->release();
        }
    };
    struct metal_framebuffer
    {
        JECS_DISABLE_MOVE_AND_COPY(metal_framebuffer);

        MTL::RenderPassDescriptor* m_render_pass_descriptor;

        size_t m_frame_width;
        size_t m_frame_height;

        bool m_has_depth_attachment;
        std::vector<MTL::PixelFormat> m_color_attachment_formats;

        std::unordered_set<metal_resource_shader_blob::shared_state*>
            m_linked_shaders;

        metal_framebuffer(size_t w, size_t h)
            : m_frame_width(w)
            , m_frame_height(h)
            , m_has_depth_attachment(false)
        {
            m_render_pass_descriptor = MTL::RenderPassDescriptor::alloc()->init();
        }
        ~metal_framebuffer()
        {
            m_render_pass_descriptor->release();
            for (auto* linked_state : m_linked_shaders)
            {
                auto fnd = linked_state->m_pipeline_states.find(this);
                if (fnd != linked_state->m_pipeline_states.end())
                {
                    fnd->second->release();
                    linked_state->m_pipeline_states.erase(fnd);
                }
            }
        }
    };
    // 回读源的像素布局：离屏附件是自底向上的 RGBA8；屏幕 drawable 是自顶向下的 BGRA8。
    enum class metal_readback_source : uint8_t
    {
        OFFSCREEN_ATTACHMENT,
        SCREEN_DRAWABLE,
    };
    struct metal_readback
    {
        JECS_DISABLE_MOVE_AND_COPY(metal_readback);

        MTL::Buffer* m_buffer;
        MTL::CommandBuffer* m_command_buffer;
        size_t m_bytes_per_row;
        metal_readback_source m_source;

        metal_readback(
            MTL::Buffer* buffer,
            MTL::CommandBuffer* command_buffer,
            size_t bytes_per_row,
            metal_readback_source source)
            : m_buffer(buffer)
            , m_command_buffer(command_buffer)
            , m_bytes_per_row(bytes_per_row)
            , m_source(source)
        {
        }
        ~metal_readback() = default;
    };

    metal_resource_shader_blob::shared_state::~shared_state()
    {
        for (auto& [fb, state] : m_pipeline_states)
        {
            if (fb != nullptr)
                fb->m_linked_shaders.erase(this);

            state->release();
        }

        for (auto& sampler : m_samplers)
            sampler.m_sampler->release();

        m_vertex_function->release();
        m_fragment_function->release();
        m_vertex_descriptor->release();
        m_depth_stencil_state->release();
    }

    je_graphic_impl_context_t
        startup(je_gl_context_t* glthread, const je_gl_interface_config_t* cfg, bool reboot)
    {
        if (!reboot)
            jeecs::debug::log("Graphic thread (Metal) start!");

        jegl_metal_context* context = new jegl_metal_context(reboot, cfg);

        // If glfw enabled.
        context->m_interface->create_interface(cfg);

        int framebuffer_width = 0, framebuffer_height = 0;
        je_io_framebuffer_size_load(&framebuffer_width, &framebuffer_height);
        assert(framebuffer_width > 0 && framebuffer_height > 0);
        context->m_render_states.m_screen_width = framebuffer_width;
        context->m_render_states.m_screen_height = framebuffer_height;

        int present_width = 0, present_height = 0;
        context->m_interface->get_present_size(&present_width, &present_height);
        assert(present_width > 0 && present_height > 0);

        GLFWwindow* glfw_window =
            static_cast<GLFWwindow*>(context->m_interface->interface_handle());
        float content_scale_x = 1.f, content_scale_y = 1.f;
        glfwGetWindowContentScale(glfw_window, &content_scale_x, &content_scale_y);
        _metal_layer_set_contents_scale(context->m_metal_layer, (double)content_scale_x);
        context->m_metal_layer->setDrawableSize(
            CGSizeMake(present_width, present_height));

        if (context->m_fixed_framebuffer)
            context->ensure_fixed_screen_target(
                (size_t)framebuffer_width, (size_t)framebuffer_height);
        else
            context->create_main_depth_texture(present_width, present_height);

        NS::Window* metal_window =
            reinterpret_cast<NS::Window*>(glfwGetCocoaWindow(glfw_window));

        NS::View* metal_content_view = metal_window->contentView();

        metal_content_view->setLayer(context->m_metal_layer);
        metal_content_view->setWantsLayer(true);
        metal_content_view->setOpaque(true);

        jegui_init_metal(
            glthread,
            [](je_gl_context_t*, je_gl_texture_2d_t* res)
            {
                metal_texture* tex =
                    static_cast<metal_texture*>(res->m_handle.m_ptr);

                return (uint64_t)tex->m_texture;
            },
            [](je_gl_context_t* /*ctx*/, je_gl_shader_t* /*res*/)
            {
                // TODO: Metal + IMGUI 暂不支持运行时切换采样方式。
                // 原因：imgui_impl_metal.mm 的片元着色器使用了 `constexpr sampler`
                //（min/mag_filter 硬编码为 linear），constexpr sampler 是编译期常量，
                // 完全忽略 setFragmentSamplerState 的绑定，因此本回调无效。
                // 若要支持，需将 imgui 子模块的 metal 着色器改为 [[sampler(0)]] 参数形式，
                // 并在 ImGui_ImplMetal_SetupRenderState 中绑定默认 linear sampler（参考 dx11 后端）。
#if 0
                auto* metal_context =
                    reinterpret_cast<jegl_metal_context*>(ctx->m_graphic_impl_context);
                auto* shader_instance = reinterpret_cast<metal_shader*>(res->m_handle.m_ptr);
                auto& shader_shared_state = *shader_instance->m_shared_state;
                for (const auto& sampler_struct : shader_shared_state.m_samplers)
                {
                    metal_context->m_render_states.m_current_command_encoder->setFragmentSamplerState(
                        sampler_struct.m_sampler,
                        sampler_struct.m_sampler_id);
                }
#endif
            },
            // If glfw enabled.
            glfw_window,
            context->m_metal_device);

        return context;
    }
    void pre_shutdown(je_gl_context_t*, je_graphic_impl_context_t, bool)
    {
    }
    void shutdown(je_gl_context_t*, je_graphic_impl_context_t ctx, bool reboot)
    {
        jegl_metal_context* metal_context = static_cast<jegl_metal_context*>(ctx);

        if (!reboot)
            jeecs::debug::log("Graphic thread (Metal) shutdown!");

        jegui_shutdown_metal(reboot);

        // If glfw enabled.
        metal_context->m_interface->shutdown(reboot);

        delete metal_context;
    }

    je_gl_update_action_t logic_update(je_graphic_impl_context_t ctx)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        // 每帧开始之前，创建新的自动释放池
        metal_context->m_frame_auto_release = NS::AutoreleasePool::alloc()->init();

        // Update frame counter.
        ++metal_context->m_render_states.m_frame_counter;

        const auto action = jegl_poll_frame_action(metal_context->m_interface, [metal_context]
        {
            int framebuffer_width = 0, framebuffer_height = 0;
            je_io_framebuffer_size_load(&framebuffer_width, &framebuffer_height);
            metal_context->m_render_states.m_screen_width = framebuffer_width;
            metal_context->m_render_states.m_screen_height = framebuffer_height;

            int present_width = 0, present_height = 0;
            metal_context->m_interface->get_present_size(&present_width, &present_height);

            GLFWwindow* glfw_window = static_cast<GLFWwindow*>(
                metal_context->m_interface->interface_handle());
            if (glfw_window != nullptr)
            {
                float content_scale_x = 1.f, content_scale_y = 1.f;
                glfwGetWindowContentScale(glfw_window, &content_scale_x, &content_scale_y);
                _metal_layer_set_contents_scale(
                    metal_context->m_metal_layer, (double)content_scale_x);
            }
            if (present_width > 0 && present_height > 0)
            {
                metal_context->m_metal_layer->setDrawableSize(
                    CGSizeMake(present_width, present_height));
            }

            if (metal_context->m_fixed_framebuffer)
            {
                metal_context->ensure_fixed_screen_target(
                    (size_t)framebuffer_width, (size_t)framebuffer_height);
            }
            else if (present_width > 0 && present_height > 0)
            {
                if (metal_context->m_main_depth_texture_target == nullptr
                    || metal_context->m_main_depth_texture_target->width() != (NS::UInteger)present_width
                    || metal_context->m_main_depth_texture_target->height() != (NS::UInteger)present_height)
                    metal_context->recreate_main_depth_texture(present_width, present_height);
            }
        });

        jegui_logic_metal();
        return action;
    }

    void bind_framebuffer(
        je_graphic_impl_context_t ctx,
        je_gl_frame_buffer_t* fb,
        const int32_t(*viewport_xywh)[4],
        const je_gl_frame_buffer_clear_operation_t* clear_operations);

    je_gl_update_action_t render_begin(
        je_graphic_impl_context_t ctx, je_gl_update_action_t action)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        // 准备本帧的瞬态存储槽位（等待上一次使用者完成）
        metal_context->begin_stream_ring_frame();

        // Reset render target states.
        metal_context->m_render_states.m_current_target_framebuffer_may_null = nullptr;
        metal_context->m_render_states.m_current_target_shader = nullptr;
        metal_context->m_render_states.m_current_command_buffer = nullptr;
        metal_context->m_render_states.m_current_command_encoder = nullptr;
        metal_context->m_render_states.m_main_this_frame_drawable = nullptr;
        metal_context->m_render_states.m_main_render_pass_descriptor = nullptr;

        if (action == je_gl_update_action_t::JE_GL_UPDATE_CONTINUE)
        {
            metal_context->m_render_states.m_main_this_frame_drawable =
                metal_context->m_metal_layer->nextDrawable();

            // nextDrawable 超时（如 drawable 尺寸为 0、呈现被系统挂起）时返回 nullptr：
            // 本帧降级为跳过渲染，避免对空 drawable 解引用
            if (metal_context->m_render_states.m_main_this_frame_drawable == nullptr)
                return je_gl_update_action_t::JE_GL_UPDATE_SKIP;

            if (metal_context->m_fixed_framebuffer)
            {
                int framebuffer_width = 0, framebuffer_height = 0;
                je_io_framebuffer_size_load(&framebuffer_width, &framebuffer_height);
                metal_context->m_render_states.m_screen_width = framebuffer_width;
                metal_context->m_render_states.m_screen_height = framebuffer_height;
                metal_context->ensure_fixed_screen_target(
                    (size_t)framebuffer_width, (size_t)framebuffer_height);
                metal_context->m_render_states.m_main_render_pass_descriptor =
                    metal_context->m_fixed_render_pass_descriptor;
            }
            else
            {
                MTL::Texture* drawable_texture =
                    metal_context->m_render_states.m_main_this_frame_drawable->texture();
                if (metal_context->m_main_depth_texture_target == nullptr
                    || metal_context->m_main_depth_texture_target->width() != drawable_texture->width()
                    || metal_context->m_main_depth_texture_target->height() != drawable_texture->height())
                    metal_context->recreate_main_depth_texture(
                        (int)drawable_texture->width(),
                        (int)drawable_texture->height());

                metal_context->m_render_states.m_main_render_pass_descriptor =
                    MTL::RenderPassDescriptor::renderPassDescriptor();

                metal_context->m_render_states.m_main_render_pass_descriptor
                    ->colorAttachments()
                    ->object(0)
                    ->setTexture(drawable_texture);
                metal_context->m_render_states.m_main_render_pass_descriptor
                    ->depthAttachment()
                    ->setTexture(metal_context->m_main_depth_texture_target);
            }

            // ImGui 的 Metal NewFrame 只读取附件格式与 sampleCount 来备好管线状态，
            // 不依赖 ImGui 帧状态，因此在这里拿到真实渲染通道后调用即可；
            // 被跳过的帧不会执行 ImGui_ImplMetal_RenderDrawData，无需调用
            jegui_render_begin_metal(
                metal_context->m_render_states.m_main_render_pass_descriptor);
        }
        return action;
    }

    je_gl_update_action_t render_end(
        je_graphic_impl_context_t ctx, je_gl_update_action_t action)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        if (action == je_gl_update_action_t::JE_GL_UPDATE_CONTINUE)
        {
            // 渲染工作结束：切回默认帧缓冲绘制 GUI，然后结束当前编码器；
            // 命令缓冲区的呈递与提交由 present 负责
            bind_framebuffer(ctx, nullptr, nullptr, nullptr);

            jegui_render_metal(
                metal_context->m_render_states.m_current_command_buffer,
                metal_context->m_render_states.m_current_command_encoder);

            metal_context->m_render_states.m_current_command_encoder->endEncoding();

            if (metal_context->m_fixed_framebuffer)
            {
                // 固定分辨率模式：先提交固定画面（含 GUI）的渲染命令，再把固定画面
                // 线性采样、拉伸铺满整个 drawable 呈递出去
                metal_context->note_stream_ring_commit(
                    metal_context->m_render_states.m_current_command_buffer);
                metal_context->m_render_states.m_current_command_buffer->commit();
                metal_context->m_render_states.m_current_command_encoder = nullptr;

                CA::MetalDrawable* drawable =
                    metal_context->m_render_states.m_main_this_frame_drawable;
                MTL::Texture* drawable_texture = drawable->texture();

                metal_context->m_render_states.m_main_render_pass_descriptor =
                    MTL::RenderPassDescriptor::renderPassDescriptor();
                MTL::RenderPassColorAttachmentDescriptor* color_attachment =
                    metal_context->m_render_states.m_main_render_pass_descriptor
                        ->colorAttachments()
                        ->object(0);
                color_attachment->setTexture(drawable_texture);
                color_attachment->setLoadAction(MTL::LoadActionClear);
                color_attachment->setClearColor(MTL::ClearColor{ 0.f, 0.f, 0.f, 1.f });
                color_attachment->setStoreAction(MTL::StoreActionStore);

                MTL::CommandBuffer* present_command_buffer =
                    metal_context->m_command_queue->commandBuffer();
                MTL::RenderCommandEncoder* present_encoder =
                    present_command_buffer->renderCommandEncoder(
                        metal_context->m_render_states.m_main_render_pass_descriptor);

                MTL::Viewport viewport;
                viewport.originX = 0.0;
                viewport.originY = 0.0;
                viewport.width = (double)drawable_texture->width();
                viewport.height = (double)drawable_texture->height();
                viewport.znear = 0.0;
                viewport.zfar = 1.0;
                present_encoder->setViewport(viewport);
                present_encoder->setRenderPipelineState(
                    metal_context->m_present_pipeline);
                present_encoder->setFragmentTexture(
                    metal_context->m_fixed_screen_texture, 0);
                present_encoder->setFragmentSamplerState(
                    metal_context->m_present_sampler, 0);
                present_encoder->drawPrimitives(
                    MTL::PrimitiveTypeTriangle,
                    (NS::UInteger)0, (NS::UInteger)3);
                present_encoder->endEncoding();

                metal_context->m_render_states.m_current_command_buffer =
                    present_command_buffer;
            }
        }

        return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;
    }

    je_gl_update_action_t present(
        je_graphic_impl_context_t ctx, je_gl_update_action_t action)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        if (action == je_gl_update_action_t::JE_GL_UPDATE_CONTINUE)
        {
            metal_context->m_render_states.m_current_command_buffer->presentDrawable(
                metal_context->m_render_states.m_main_this_frame_drawable);
            metal_context->note_stream_ring_commit(
                metal_context->m_render_states.m_current_command_buffer);
            metal_context->m_render_states.m_current_command_buffer->commit();
        }

        // 帧结束后释放自动释放池
        metal_context->m_frame_auto_release->release();
        metal_context->m_frame_auto_release = nullptr;

        return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;
    }


    je_gl_resource_blob_t create_shader_blob(je_graphic_impl_context_t ctx, je_gl_shader_t* shader)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        NS::Error* error_info = nullptr;
        MTL::Library* vertex_library = nullptr;
        MTL::Library* fragment_library = nullptr;

        bool shader_load_failed = false;
        std::string error_informations;

        // 安全地提取 NS::Error 的描述信息，避免 nullptr 解引用。
        auto safe_error_description = [](NS::Error* err) -> std::string
            {
                if (err == nullptr)
                    return "<no error info>";
                auto* desc = err->localizedDescription();
                if (desc == nullptr)
                    return "<no error info>";
                const char* utf8 = desc->utf8String();
                return utf8 != nullptr ? std::string(utf8) : std::string("<no error info>");
            };

        vertex_library = metal_context->m_metal_device->newLibrary(
            NS::String::string(shader->m_vertex_msl_mac_src, NS::StringEncoding::UTF8StringEncoding),
            nullptr,
            &error_info);

        if (vertex_library == nullptr)
        {
            shader_load_failed = true;
            error_informations += "In vertex shader: \n";

            error_informations += safe_error_description(error_info);
        }

        fragment_library = metal_context->m_metal_device->newLibrary(
            NS::String::string(shader->m_fragment_msl_mac_src, NS::StringEncoding::UTF8StringEncoding),
            nullptr,
            &error_info);

        if (fragment_library == nullptr)
        {
            shader_load_failed = true;
            error_informations += "In fragment shader: \n";
            error_informations += safe_error_description(error_info);
        }

        if (shader_load_failed)
        {
            jeecs::debug::logerr(
                "Fail to load shader '%s':\n%s",
                shader->m_handle.m_path_may_null_if_builtin != nullptr
                ? shader->m_handle.m_path_may_null_if_builtin
                : "<builtin>",
                error_informations.c_str());
            if (vertex_library != nullptr)
                vertex_library->release();
            if (fragment_library != nullptr)
                fragment_library->release();

            return nullptr;
        }
        else
        {
            MTL::Function* vertex_main_function =
                vertex_library->newFunction(
                    NS::String::string("vertex_main", NS::StringEncoding::UTF8StringEncoding));
            MTL::Function* fragment_main_function =
                fragment_library->newFunction(
                    NS::String::string("fragment_main", NS::StringEncoding::UTF8StringEncoding));

            assert(
                vertex_main_function != nullptr
                && fragment_main_function != nullptr);

            vertex_library->release();
            fragment_library->release();

            MTL::VertexDescriptor* vertex_descriptor =
                MTL::VertexDescriptor::alloc()->init();

            // 计算实际的顶点数据布局
            unsigned int current_offset = 0;

            for (size_t i = 0; i < shader->m_vertex_in_count; ++i)
            {
                auto* attribute = vertex_descriptor->attributes()->object(i);
                attribute->setBufferIndex(0);
                attribute->setOffset(current_offset);

                unsigned int attribute_size = 0;

                switch (shader->m_vertex_in[i])
                {
                case JE_GL_SHADER_UNIFORM_TYPE_INT:
                    attribute->setFormat(MTL::VertexFormatInt);
                    attribute_size = sizeof(int);
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT2:
                    attribute->setFormat(MTL::VertexFormatInt2);
                    attribute_size = 2 * sizeof(int);
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT3:
                    attribute->setFormat(MTL::VertexFormatInt3);
                    attribute_size = 3 * sizeof(int);
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT4:
                    attribute->setFormat(MTL::VertexFormatInt4);
                    attribute_size = 4 * sizeof(int);
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT:
                    attribute->setFormat(MTL::VertexFormatFloat);
                    attribute_size = sizeof(float);
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT2:
                    attribute->setFormat(MTL::VertexFormatFloat2);
                    attribute_size = 2 * sizeof(float);
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT3:
                    attribute->setFormat(MTL::VertexFormatFloat3);
                    attribute_size = 3 * sizeof(float);
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT4:
                    attribute->setFormat(MTL::VertexFormatFloat4);
                    attribute_size = 4 * sizeof(float);
                    break;
                default:
                    abort();
                }

                current_offset += attribute_size;
            }

            // 设置buffer layout，使用动态stride
            if (shader->m_vertex_in_count > 0)
            {
                auto* layout = vertex_descriptor->layouts()->object(0);
                layout->setStride(MTL::BufferLayoutStrideDynamic); // 使用动态stride
                layout->setStepFunction(MTL::VertexStepFunctionPerVertex);
            }

            MTL::DepthStencilDescriptor* depth_stencil_descriptor =
                MTL::DepthStencilDescriptor::alloc()->init();

            switch (shader->m_depth_mask)
            {
            case je_gl_shader_depth_mask_method_t::DISABLE:
                depth_stencil_descriptor->setDepthWriteEnabled(false);
                break;
            case je_gl_shader_depth_mask_method_t::ENABLE:
                depth_stencil_descriptor->setDepthWriteEnabled(true);
                break;
            default:
                jeecs::debug::logfatal("Unsupported depth mask mode.");
                abort();
                break;
            }

            switch (shader->m_depth_test)
            {
            case je_gl_shader_depth_test_method_t::NEVER:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionNever);
                break;
            case je_gl_shader_depth_test_method_t::LESS:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionLess);
                break;
            case je_gl_shader_depth_test_method_t::EQUAL:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionEqual);
                break;
            case je_gl_shader_depth_test_method_t::LESS_EQUAL:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionLessEqual);
                break;
            case je_gl_shader_depth_test_method_t::GREATER:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionGreater);
                break;
            case je_gl_shader_depth_test_method_t::NOT_EQUAL:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionNotEqual);
                break;
            case je_gl_shader_depth_test_method_t::GREATER_EQUAL:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionGreaterEqual);
                break;
            case je_gl_shader_depth_test_method_t::ALWAYS:
                depth_stencil_descriptor->setDepthCompareFunction(MTL::CompareFunctionAlways);
                break;
            default:
                jeecs::debug::logfatal("Unsupported depth test mode.");
                abort();
                break;
            }

            MTL::DepthStencilState* depth_stencil_state =
                metal_context->m_metal_device->newDepthStencilState(depth_stencil_descriptor);
            depth_stencil_descriptor->release();

            auto blend_equation_cvt = [](je_gl_shader_blend_equation_t eq)
                {
                    switch (eq)
                    {
                    case je_gl_shader_blend_equation_t::DISABLED:
                        return MTL::BlendOperationAdd; // Not used.
                    case je_gl_shader_blend_equation_t::ADD:
                        return MTL::BlendOperationAdd;
                    case je_gl_shader_blend_equation_t::SUBTRACT:
                        return MTL::BlendOperationSubtract;
                    case je_gl_shader_blend_equation_t::REVERSE_SUBTRACT:
                        return MTL::BlendOperationReverseSubtract;
                    case je_gl_shader_blend_equation_t::MIN:
                        return MTL::BlendOperationMin;
                    case je_gl_shader_blend_equation_t::MAX:
                        return MTL::BlendOperationMax;
                    default:
                        jeecs::debug::logfatal("Unsupported blend equation.");
                        abort();
                    }
                };

            auto blend_method_cvt = [](je_gl_shader_blend_method_t method)
                {
                    switch (method)
                    {
                    case je_gl_shader_blend_method_t::ZERO:
                        return MTL::BlendFactorZero;
                    case je_gl_shader_blend_method_t::ONE:
                        return MTL::BlendFactorOne;
                    case je_gl_shader_blend_method_t::SRC_COLOR:
                        return MTL::BlendFactorSourceColor;
                    case je_gl_shader_blend_method_t::SRC_ALPHA:
                        return MTL::BlendFactorSourceAlpha;
                    case je_gl_shader_blend_method_t::ONE_MINUS_SRC_ALPHA:
                        return MTL::BlendFactorOneMinusSourceAlpha;
                    case je_gl_shader_blend_method_t::ONE_MINUS_SRC_COLOR:
                        return MTL::BlendFactorOneMinusSourceColor;
                    case je_gl_shader_blend_method_t::DST_COLOR:
                        return MTL::BlendFactorDestinationColor;
                    case je_gl_shader_blend_method_t::DST_ALPHA:
                        return MTL::BlendFactorDestinationAlpha;
                    case je_gl_shader_blend_method_t::ONE_MINUS_DST_ALPHA:
                        return MTL::BlendFactorOneMinusDestinationAlpha;
                    case je_gl_shader_blend_method_t::ONE_MINUS_DST_COLOR:
                        return MTL::BlendFactorOneMinusDestinationColor;
                    default:
                        jeecs::debug::logfatal("Unsupported blend method.");
                        abort();
                    }
                };

            MTL::CullMode cull_mode;

            switch (shader->m_cull_mode)
            {
            case je_gl_shader_cull_mode_t::NONE:
                cull_mode = MTL::CullModeNone;
                break;
            case je_gl_shader_cull_mode_t::FRONT:
                cull_mode = MTL::CullModeFront;
                break;
            case je_gl_shader_cull_mode_t::BACK:
                cull_mode = MTL::CullModeBack;
                break;
            default:
                jeecs::debug::logfatal("Unsupported cull mode.");
                abort();
                break;
            }

            bool blend_enabled = true;

            if (shader->m_blend_equation == je_gl_shader_blend_equation_t::DISABLED)
                blend_enabled = false;

            metal_resource_shader_blob* shader_blob =
                new metal_resource_shader_blob(
                    metal_context,
                    vertex_main_function,
                    fragment_main_function,
                    vertex_descriptor,
                    depth_stencil_state,
                    blend_enabled,
                    blend_method_cvt(shader->m_blend_src_mode),
                    blend_method_cvt(shader->m_blend_dst_mode),
                    blend_equation_cvt(shader->m_blend_equation),
                    cull_mode);

            // Update uniforms layout.
            uint32_t last_elem_end_place = 0;
            size_t max_allign = 4;
            auto* uniforms = shader->m_custom_uniforms;
            while (uniforms != nullptr)
            {
                size_t unit_size = 0;
                size_t allign_base = 0;
                switch (uniforms->m_uniform_type)
                {
                case JE_GL_SHADER_UNIFORM_TYPE_INT:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT:
                    unit_size = 4;
                    allign_base = 4;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT2:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT2:
                    unit_size = 8;
                    allign_base = 8;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT3:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT3:
                    unit_size = 12;
                    allign_base = 16;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT4:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT4:
                    unit_size = 16;
                    allign_base = 16;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT2X2:
                    unit_size = 16;
                    allign_base = 8;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT3X3:
                    unit_size = 48;
                    allign_base = 16;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT4X4:
                    unit_size = 64;
                    allign_base = 16;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_TEXTURE:
                    break;
                }

                if (unit_size != 0)
                {
                    max_allign = std::max(max_allign, allign_base);

                    last_elem_end_place =
                        jeecs::basic::allign_size(last_elem_end_place, allign_base);
                    shader_blob->m_uniform_locations[uniforms->m_name] = last_elem_end_place;
                    last_elem_end_place += unit_size;
                }
                uniforms = uniforms->m_next;
            }
            shader_blob->m_uniform_size =
                jeecs::basic::allign_size(last_elem_end_place, max_allign);

            // Create samplers
            for (size_t i = 0; i < shader->m_sampler_count; ++i)
            {
                const auto& sampler_method = shader->m_sampler_methods[i];

                auto filter_mode_cvt = [](je_gl_shader_filter_mode_t fmode)
                    {
                        switch (fmode)
                        {
                        case JE_GL_SHADER_FILTER_MODE_NEAREST:
                            return MTL::SamplerMinMagFilterNearest;
                        case JE_GL_SHADER_FILTER_MODE_LINEAR:
                            return MTL::SamplerMinMagFilterLinear;
                        default:
                            jeecs::debug::logfatal("Unsupported filter mode.");
                            return MTL::SamplerMinMagFilterNearest;
                        }
                    };
                auto wrap_mode_cvt = [](je_gl_shader_wrap_mode_t wmode)
                    {
                        switch (wmode)
                        {
                        case JE_GL_SHADER_WRAP_MODE_REPEAT:
                            return MTL::SamplerAddressModeRepeat;
                        case JE_GL_SHADER_WRAP_MODE_CLAMP:
                            return MTL::SamplerAddressModeClampToEdge;
                        default:
                            jeecs::debug::logfatal("Unsupported wrap mode.");
                            return MTL::SamplerAddressModeClampToEdge;
                        }
                    };

                MTL::SamplerDescriptor* sampler_desc =
                    MTL::SamplerDescriptor::alloc()->init();

                sampler_desc->setMinFilter(filter_mode_cvt(sampler_method.m_min));
                sampler_desc->setMagFilter(filter_mode_cvt(sampler_method.m_mag));
                sampler_desc->setSAddressMode(wrap_mode_cvt(sampler_method.m_uwrap));
                sampler_desc->setTAddressMode(wrap_mode_cvt(sampler_method.m_vwrap));

                MTL::SamplerState* sampler_state =
                    metal_context->m_metal_device->newSamplerState(sampler_desc);

                sampler_desc->release();

                metal_resource_shader_blob::shared_state::sampler_structs sampler_struct;
                sampler_struct.m_sampler = sampler_state;
                sampler_struct.m_sampler_id = sampler_method.m_sampler_id;

                shader_blob->m_shared_state->m_samplers.push_back(sampler_struct);
            }
            return shader_blob;
        }
    }
    void close_shader_blob(je_graphic_impl_context_t, je_gl_resource_blob_t blob)
    {
        delete static_cast<metal_resource_shader_blob*>(blob);
    }
    template<typename TexT>
    je_gl_resource_blob_t create_texture_blob(je_graphic_impl_context_t, TexT*)
    {
        return nullptr;
    }
    void close_texture_blob(je_graphic_impl_context_t, je_gl_resource_blob_t)
    {
    }
    je_gl_resource_blob_t create_vertex_blob(je_graphic_impl_context_t, je_gl_vertex_t*)
    {
        return nullptr;
    }
    void close_vertex_blob(je_graphic_impl_context_t, je_gl_resource_blob_t)
    {
    }

    void init_shader(je_graphic_impl_context_t, je_gl_resource_blob_t blob, je_gl_shader_t* shader)
    {
        if (blob != nullptr)
        {
            auto* shader_blob = static_cast<metal_resource_shader_blob*>(blob);

            metal_shader* metal_shader_instance = new metal_shader(shader_blob);
            shader->m_handle.m_ptr = metal_shader_instance;

            // Read and fetch uniform locations.
            auto& builtin_uniforms = shader->m_builtin_uniforms;

            builtin_uniforms.m_builtin_uniform_ndc_scale = shader_blob->get_built_in_location("JE_NDC_SCALE");
            builtin_uniforms.m_builtin_uniform_m = shader_blob->get_built_in_location("JE_M");
            builtin_uniforms.m_builtin_uniform_mv = shader_blob->get_built_in_location("JE_MV");
            builtin_uniforms.m_builtin_uniform_mvp = shader_blob->get_built_in_location("JE_MVP");
            builtin_uniforms.m_builtin_uniform_tiling = shader_blob->get_built_in_location("JE_UV_TILING");
            builtin_uniforms.m_builtin_uniform_offset = shader_blob->get_built_in_location("JE_UV_OFFSET");
            builtin_uniforms.m_builtin_uniform_light2d_resolution =
                shader_blob->get_built_in_location("JE_LIGHT2D_RESOLUTION");
            builtin_uniforms.m_builtin_uniform_light2d_decay =
                shader_blob->get_built_in_location("JE_LIGHT2D_DECAY");
            builtin_uniforms.m_builtin_uniform_shadow_ellipse =
                shader_blob->get_built_in_location("JE_SHADOW_ELLIPSE");

            metal_shader_instance->m_ndc_scale_uniform_id =
                builtin_uniforms.m_builtin_uniform_ndc_scale;

            // ATTENTION: 注意，以下参数特殊shader可能挪作他用
            builtin_uniforms.m_builtin_uniform_local_scale = shader_blob->get_built_in_location("JE_LOCAL_SCALE");
            builtin_uniforms.m_builtin_uniform_color = shader_blob->get_built_in_location("JE_COLOR");

            auto* uniforms = shader->m_custom_uniforms;
            while (uniforms != nullptr)
            {
                uniforms->m_index = shader_blob->get_built_in_location(uniforms->m_name);
                uniforms = uniforms->m_next;
            }
        }
        else
            shader->m_handle.m_ptr = nullptr;
    }
    template<typename TexT>
    void init_texture(je_graphic_impl_context_t ctx, je_gl_resource_blob_t, TexT* texture)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        constexpr bool is_3d = std::is_same_v<TexT, je_gl_texture_3d_t>;
        constexpr bool is_array = std::is_same_v<TexT, je_gl_texture_array_t>;
        constexpr bool is_cube = std::is_same_v<TexT, je_gl_texture_cube_t>;
        constexpr bool is_msaa = std::is_same_v<TexT, je_gl_texture_msaa_t>;

        MTL::TextureDescriptor* texture_desc = MTL::TextureDescriptor::alloc()->init();

        bool float16 = 0 != (texture->m_format & JE_GL_TEXTURE_FORMAT_FLOAT16);
        bool is_framebuf = 0 != (texture->m_format & JE_GL_TEXTURE_FORMAT_FRAMEBUF);
        bool is_depth = 0 != (texture->m_format & JE_GL_TEXTURE_FORMAT_DEPTH);

        texture_desc->setWidth((uint32_t)texture->m_width);
        texture_desc->setHeight((uint32_t)texture->m_height);

        uint32_t slice_count = 1;
        if constexpr (is_3d)
        {
            texture_desc->setDepth((uint32_t)texture->m_depth);
            texture_desc->setTextureType(MTL::TextureType3D);
            slice_count = (uint32_t)texture->m_depth;
        }
        else if constexpr (is_array)
        {
            texture_desc->setArrayLength((uint32_t)texture->m_layers);
            texture_desc->setTextureType(MTL::TextureType2DArray);
            slice_count = (uint32_t)texture->m_layers;
        }
        else if constexpr (is_cube)
        {
            texture_desc->setTextureType(MTL::TextureTypeCube);
            slice_count = 6;
        }
        else if constexpr (is_msaa)
        {
            texture_desc->setTextureType(MTL::TextureType2DMultisample);
            texture_desc->setSampleCount(
                (uint32_t)(texture->m_samples == 0 ? 1 : texture->m_samples));
        }
        else
        {
            texture_desc->setTextureType(MTL::TextureType2D);
        }

        if (is_framebuf || is_msaa)
        {
            texture_desc->setUsage(
                MTL::TextureUsageRenderTarget | MTL::TextureUsageShaderRead);
            texture_desc->setStorageMode(MTL::StorageModePrivate);
        }
        else
        {
            texture_desc->setUsage(MTL::TextureUsageShaderRead);
            texture_desc->setStorageMode(MTL::StorageModeManaged);
        }

        MTL::PixelFormat texture_format;

        if (is_depth)
        {
            assert(is_framebuf);
            texture_format = MTL::PixelFormatDepth16Unorm;
        }
        else
        {
            const bool srgb =
                0 != (texture->m_format & JE_GL_TEXTURE_FORMAT_SRGB);
            switch (texture->m_format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK)
            {
            case JE_GL_TEXTURE_FORMAT_MONO:
                texture_format =
                    float16 ? MTL::PixelFormatR16Float : MTL::PixelFormatR8Unorm;
                break;
            case JE_GL_TEXTURE_FORMAT_RGBA:
                texture_format = float16
                    ? MTL::PixelFormatRGBA16Float
                    : (srgb
                        ? MTL::PixelFormatRGBA8Unorm_sRGB
                        : MTL::PixelFormatRGBA8Unorm);
                break;
            default:
                jeecs::debug::logfatal("Unsupported texture color format.");
                abort();
                break;
            }
        }

        texture_desc->setPixelFormat(texture_format);

        MTL::Texture* texture_instance =
            metal_context->m_metal_device->newTexture(texture_desc);

        if ((texture->m_format & JE_GL_TEXTURE_FORMAT_FRAMEBUF)
            || texture->m_initial_pixels == nullptr)
        {
            // GPU 侧纹理 / 无创建期像素：不执行初始上传。
            // 渲染目标纹理（StorageModePrivate，无法 replaceRegion 初始化）内容
            // 未定义，macOS 会把未初始化显存显示成品红：新纹理可能在被首个渲染
            // pass 写入前就被采样（如编辑器视口 resize 后，GUI 同帧先于相机 pass
            // 采样新附件），闪一帧品红。这里创建即提交一个清屏 pass，保证内容从
            // 创建起有定义；同队列命令缓冲按提交序执行，先于后续对该纹理的使用。
            if (is_framebuf || is_msaa)
            {
                // init_texture 只在图形线程命令回放期执行（logic_update 建立的帧
                // autorelease 池内），autorelease 对象随帧池释放。
                MTL::RenderPassDescriptor* clear_desc =
                    MTL::RenderPassDescriptor::renderPassDescriptor();

                if (is_depth)
                {
                    clear_desc->depthAttachment()->setTexture(texture_instance);
                    clear_desc->depthAttachment()->setLoadAction(MTL::LoadActionClear);
                    clear_desc->depthAttachment()->setStoreAction(MTL::StoreActionStore);
                    clear_desc->depthAttachment()->setClearDepth(1.0);
                }
                else
                {
                    clear_desc->colorAttachments()->object(0)->setTexture(texture_instance);
                    clear_desc->colorAttachments()->object(0)->setLoadAction(
                        MTL::LoadActionClear);
                    clear_desc->colorAttachments()->object(0)->setStoreAction(
                        MTL::StoreActionStore);
                    clear_desc->colorAttachments()->object(0)->setClearColor(
                        MTL::ClearColor{ 0.0, 0.0, 0.0, 1.0 });
                }

                MTL::CommandBuffer* init_clear_buffer =
                    metal_context->m_command_queue->commandBuffer();
                MTL::RenderCommandEncoder* init_clear_encoder =
                    init_clear_buffer->renderCommandEncoder(clear_desc);
                init_clear_encoder->endEncoding();
                init_clear_buffer->commit();
            }
        }
        else
        {
            const uint32_t bytes_per_row =
                (uint32_t)texture->m_width
                * (float16 ? 2 : 1)
                * (texture->m_format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK);
            const uint32_t bytes_per_slice = bytes_per_row * (uint32_t)texture->m_height;

            if constexpr (is_3d)
            {
                // 3D 纹理走 slice 重载：slice 固定为 0，bytesPerImage 为每个深度平面的字节数
                texture_instance->replaceRegion(
                    MTL::Region(
                        0, 0, 0,
                        (uint32_t)texture->m_width,
                        (uint32_t)texture->m_height,
                        (uint32_t)texture->m_depth),
                    0,
                    0,
                    texture->m_initial_pixels,
                    bytes_per_row,
                    bytes_per_slice);
            }
            else
            {
                // 2D / 数组 / 立方体贴图：逐层 replaceRegion，level 恒为 0
                for (uint32_t slice = 0; slice < slice_count; ++slice)
                {
                    texture_instance->replaceRegion(
                        MTL::Region(
                            0, 0, 0,
                            (uint32_t)texture->m_width,
                            (uint32_t)texture->m_height,
                            1),
                        0,
                        slice,
                        texture->m_initial_pixels + (size_t)slice * bytes_per_slice,
                        bytes_per_row,
                        bytes_per_slice);
                }
            }
        }
        texture->m_handle.m_ptr = new metal_texture(texture_instance, texture_format);
        texture_desc->release();
    }
    void init_vertex(je_graphic_impl_context_t ctx, je_gl_resource_blob_t, je_gl_vertex_t* vertex)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        // Create vertex buffer
        MTL::Buffer* vertex_buffer = metal_context->m_metal_device->newBuffer(
            vertex->m_initial_vertexs,
            vertex->m_vertex_length,
            MTL::ResourceStorageModeShared);

        // Create index buffer: sized by allocation capacity (索引内容创建后不变)
        MTL::Buffer* index_buffer = metal_context->m_metal_device->newBuffer(
            vertex->m_initial_indices,
            vertex->m_index_capacity * sizeof(uint32_t),
            MTL::ResourceStorageModeShared);

        // Map primitive types
        MTL::PrimitiveType primitive_type;
        switch (vertex->m_type)
        {
        case JE_GL_VERTEX_TYPE_LINESTRIP:
            primitive_type = MTL::PrimitiveTypeLineStrip;
            break;
        case JE_GL_VERTEX_TYPE_TRIANGLES:
            primitive_type = MTL::PrimitiveTypeTriangle;
            break;
        case JE_GL_VERTEX_TYPE_TRIANGLESTRIP:
            primitive_type = MTL::PrimitiveTypeTriangleStrip;
            break;
        default:
            jeecs::debug::logfatal("Unsupported vertex primitive type.");
            primitive_type = MTL::PrimitiveTypePoint;
            break;
        }

        vertex->m_handle.m_ptr = new metal_vertex(
            primitive_type,
            vertex_buffer,
            index_buffer,
            vertex->m_index_count,
            vertex->m_data_size_per_point);
    }
    void init_framebuffer(je_graphic_impl_context_t, je_gl_frame_buffer_t* fbuffer)
    {
        metal_framebuffer* framebuf = new metal_framebuffer(
            fbuffer->m_width,
            fbuffer->m_height);

        jeecs::basic::resource<jeecs::graphic::texture2d>* attachments =
            reinterpret_cast<jeecs::basic::resource<jeecs::graphic::texture2d> *>(
                fbuffer->m_output_attachments);

        size_t color_attachment_count = 0;

        for (size_t i = 0; i < fbuffer->m_attachment_count; ++i)
        {
            auto* attachment_resource = attachments[i]->resource();
            (void)prepare_texture_2d_resource(attachment_resource);

            if (attachment_resource->m_format & JE_GL_TEXTURE_FORMAT_DEPTH)
            {
                // Is depth attachment.
                framebuf->m_has_depth_attachment = true;

                MTL::RenderPassDepthAttachmentDescriptor* depth_attachment_desc = framebuf
                    ->m_render_pass_descriptor
                    ->depthAttachment();

                auto* texture_instance = static_cast<metal_texture*>(
                    attachment_resource->m_handle.m_ptr);
                depth_attachment_desc->setTexture(texture_instance->m_texture);
                depth_attachment_desc->setLoadAction(MTL::LoadActionDontCare);
                depth_attachment_desc->setStoreAction(MTL::StoreActionStore);
                depth_attachment_desc->setClearDepth(1.0);
            }
            else
            {
                // Is color attachment.
                MTL::RenderPassColorAttachmentDescriptor* color_attachment_desc = framebuf
                    ->m_render_pass_descriptor
                    ->colorAttachments()
                    ->object(color_attachment_count);

                auto* texture_instance = static_cast<metal_texture*>(
                    attachment_resource->m_handle.m_ptr);

                framebuf->m_color_attachment_formats.push_back(
                    texture_instance->m_pixel_format);

                color_attachment_desc->setTexture(texture_instance->m_texture);
                color_attachment_desc->setLoadAction(MTL::LoadActionDontCare);
                color_attachment_desc->setStoreAction(MTL::StoreActionStore);
                color_attachment_desc->setClearColor(
                    MTL::ClearColor{
                        0.0, 0.0, 0.0, 1.0 });

                ++color_attachment_count;
            }
        }
        // 附件纹理的内容已在 init_texture 创建期清屏（见其"无初始上传"分支），
        // 这里无需再处理未初始化显存问题。
        fbuffer->m_handle.m_ptr = framebuf;
    }
    void init_ubuffer(je_graphic_impl_context_t ctx, je_gl_uniform_buffer_t* ubuffer)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        ubuffer->m_handle.m_ptr = new metal_uniform_buffer(metal_context, ubuffer);
    }

    void update_shader(je_graphic_impl_context_t, je_gl_shader_t*)
    {
    }

    // 持久纹理区段上传：Metal 的共享/托管纹理可直接 replaceRegion，
    // 但必须确保没有在飞帧仍在采样它（稀有路径，等待此前所有帧完成）
    void update_texture_2d(
        je_graphic_impl_context_t ctx,
        je_gl_texture_2d_t* texture,
        size_t x, size_t y, size_t width, size_t height,
        const je_gl_texture_pixel_data_t* pixels)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        metal_context->wait_all_frames_in_flight();

        metal_texture* texture_instance =
            static_cast<metal_texture*>(texture->m_handle.m_ptr);

        const size_t pixel_size =
            (size_t)(texture->m_format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK);

        texture_instance->m_texture->replaceRegion(
            MTL::Region(
                (size_t)x, (size_t)y, 0,
                (size_t)width, (size_t)height, 1),
            0,
            0,
            pixels,
            (size_t)(width * pixel_size),
            (size_t)(width * height * pixel_size));
    }
    void update_texture_3d(
        je_graphic_impl_context_t ctx,
        je_gl_texture_3d_t* texture,
        size_t x, size_t y, size_t z,
        size_t width, size_t height, size_t depth,
        const je_gl_texture_pixel_data_t* pixels)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        metal_context->wait_all_frames_in_flight();

        metal_texture* texture_instance =
            static_cast<metal_texture*>(texture->m_handle.m_ptr);

        const size_t pixel_size =
            (size_t)(texture->m_format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK);

        texture_instance->m_texture->replaceRegion(
            MTL::Region(
                (size_t)x, (size_t)y, (size_t)z,
                (size_t)width, (size_t)height, (size_t)depth),
            0,
            0,
            pixels,
            (size_t)(width * pixel_size),
            (size_t)(width * height * pixel_size));
    }
    void update_texture_array(
        je_graphic_impl_context_t ctx,
        je_gl_texture_array_t* texture,
        size_t x, size_t y, size_t layer,
        size_t width, size_t height, size_t layers,
        const je_gl_texture_pixel_data_t* pixels)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        metal_context->wait_all_frames_in_flight();

        metal_texture* texture_instance =
            static_cast<metal_texture*>(texture->m_handle.m_ptr);

        const size_t pixel_size =
            (size_t)(texture->m_format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK);
        const size_t plane_bytes = width * height * pixel_size;

        for (size_t i = 0; i < layers; ++i)
        {
            texture_instance->m_texture->replaceRegion(
                MTL::Region(
                    (size_t)x, (size_t)y, 0,
                    (size_t)width, (size_t)height, 1),
                0,
                (size_t)(layer + i),
                pixels + i * plane_bytes,
                (size_t)(width * pixel_size),
                (size_t)plane_bytes);
        }
    }
    void update_texture_cube(
        je_graphic_impl_context_t ctx,
        je_gl_texture_cube_t* texture,
        size_t face,
        size_t x, size_t y, size_t width, size_t height,
        const je_gl_texture_pixel_data_t* pixels)
    {
        assert(face < 6);

        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        metal_context->wait_all_frames_in_flight();

        metal_texture* texture_instance =
            static_cast<metal_texture*>(texture->m_handle.m_ptr);

        const size_t pixel_size =
            (size_t)(texture->m_format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK);

        texture_instance->m_texture->replaceRegion(
            MTL::Region(
                (size_t)x, (size_t)y, 0,
                (size_t)width, (size_t)height, 1),
            0,
            (size_t)face,
            pixels,
            (size_t)(width * pixel_size),
            (size_t)(width * height * pixel_size));
    }

    void update_vertex(
        je_graphic_impl_context_t ctx,
        je_gl_vertex_t* resource,
        const void* vertices, size_t vertex_length)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        metal_vertex* vertex =
            static_cast<metal_vertex*>(resource->m_handle.m_ptr);

        assert(vertex_length <= resource->m_vertex_length);

        // 只调整激活索引数量：绘制数量随绘制命令携带，不录制顶点切片
        //（空切片会让本帧绑定读到 ring 中的无关数据）
        if (vertex_length == 0)
            return;

        assert(vertices != nullptr);

        // 本帧内容写进 frame ring，本帧的绑定改用它
        const size_t offset =
            metal_context->allocate_stream_memory(vertex_length, 16);

        memcpy(
            (uint8_t*)metal_context->current_stream_ring_buffer()->contents() + offset,
            vertices,
            vertex_length);

        vertex->m_stream_frame_serial =
            metal_context->m_render_states.m_frame_counter;
        vertex->m_stream_offset = offset;
    }
    void update_framebuffer(je_graphic_impl_context_t, je_gl_frame_buffer_t*)
    {
    }
    void update_ubuffer(
        je_graphic_impl_context_t ctx,
        je_gl_uniform_buffer_t* ubuffer,
        const void* data, size_t data_length)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        metal_uniform_buffer* ubuf =
            static_cast<metal_uniform_buffer*>(ubuffer->m_handle.m_ptr);

        assert(data != nullptr);
        assert(data_length == ubuffer->m_buffer_size);

        const size_t offset =
            metal_context->allocate_stream_memory(data_length, 16);

        memcpy(
            (uint8_t*)metal_context->current_stream_ring_buffer()->contents() + offset,
            data,
            data_length);

        ubuf->m_stream_frame_serial =
            metal_context->m_render_states.m_frame_counter;
        ubuf->m_stream_offset = offset;
    }

    void close_shader(je_graphic_impl_context_t, je_gl_shader_t* shader)
    {
        delete static_cast<metal_shader*>(shader->m_handle.m_ptr);
    }
    template<typename TexT>
    void close_texture(je_graphic_impl_context_t, TexT* texture)
    {
        delete static_cast<metal_texture*>(texture->m_handle.m_ptr);
    }
    void close_vertex(je_graphic_impl_context_t, je_gl_vertex_t* vertex)
    {
        delete static_cast<metal_vertex*>(vertex->m_handle.m_ptr);
    }
    void close_framebuffer(je_graphic_impl_context_t, je_gl_frame_buffer_t* fbuffer)
    {
        delete static_cast<metal_framebuffer*>(fbuffer->m_handle.m_ptr);
    }

    je_gl_readback_state_t framebuf_readback_begin(
        je_graphic_impl_context_t ctx,
        je_gl_readback_t* readback,
        je_gl_frame_buffer_t* framebuffer,
        size_t attachment_index)
    {
        jegl_metal_context* metal_context =
            static_cast<jegl_metal_context*>(ctx);

        // 回读源：帧缓冲区附件，或本帧的屏幕 drawable（尺寸此时才确定）
        MTL::Texture* source = nullptr;
        metal_readback_source source_kind =
            metal_readback_source::OFFSCREEN_ATTACHMENT;
        if (framebuffer == nullptr)
        {
            if (metal_context->m_fixed_framebuffer)
            {
                int framebuffer_width = 0, framebuffer_height = 0;
                je_io_framebuffer_size_load(&framebuffer_width, &framebuffer_height);
                metal_context->ensure_fixed_screen_target(
                    (size_t)framebuffer_width, (size_t)framebuffer_height);
                source = metal_context->m_fixed_screen_texture;
            }
            else
                source = metal_context->m_render_states.m_main_this_frame_drawable->texture();
            source_kind = metal_readback_source::SCREEN_DRAWABLE;

            readback->m_width = source->width();
            readback->m_height = source->height();
            readback->m_pixels.resize(readback->m_width * readback->m_height * 4);
        }
        else
        {
            auto* attachments =
                reinterpret_cast<jeecs::basic::resource<jeecs::graphic::texture2d>*>(
                    framebuffer->m_output_attachments);
            auto& attachment = attachments[attachment_index];
            auto* metal_tex = static_cast<metal_texture*>(
                attachment->resource()->m_handle.m_ptr);
            if (metal_tex == nullptr || metal_tex->m_texture == nullptr)
                return je_gl_readback_state_t::FAILED;
            source = metal_tex->m_texture;
        }

        const size_t width = readback->m_width;
        const size_t height = readback->m_height;
        const size_t row_bytes = width * 4;
        // Metal 的 texture -> buffer 拷贝要求行跨度按 256 字节对齐。
        const size_t aligned_row_bytes = (row_bytes + 255) & ~size_t(255);
        const size_t buffer_size = aligned_row_bytes * height;

        MTL::Buffer* buffer = metal_context->m_metal_device->newBuffer(
            (NS::UInteger)buffer_size, MTL::ResourceStorageModeShared);
        if (buffer == nullptr)
            return je_gl_readback_state_t::FAILED;

        // 屏幕回读的 blit 必须录在呈递本帧 drawable 的命令缓冲上（由 render_end 稍后提交）；
        // 离屏回读使用独立命令缓冲并立即提交
        MTL::CommandBuffer* command_buffer = nullptr;
        if (source_kind == metal_readback_source::SCREEN_DRAWABLE)
            command_buffer = metal_context->m_render_states.m_current_command_buffer;
        else
            command_buffer = metal_context->m_command_queue->commandBuffer();
        if (command_buffer == nullptr)
        {
            buffer->release();
            return je_gl_readback_state_t::FAILED;
        }
        command_buffer->retain();

        MTL::BlitCommandEncoder* blit = command_buffer->blitCommandEncoder();
        if (blit == nullptr)
        {
            command_buffer->release();
            buffer->release();
            return je_gl_readback_state_t::FAILED;
        }

        blit->copyFromTexture(
            source,
            0, 0,
            MTL::Origin(0, 0, 0),
            MTL::Size((NS::UInteger)width, (NS::UInteger)height, 1),
            buffer,
            0,
            (NS::UInteger)aligned_row_bytes,
            (NS::UInteger)buffer_size);
        blit->endEncoding();
        if (source_kind == metal_readback_source::OFFSCREEN_ATTACHMENT)
            command_buffer->commit();

        readback->m_backend_data = new metal_readback(
            buffer, command_buffer, aligned_row_bytes, source_kind);
        return je_gl_readback_state_t::PENDING;
    }

    je_gl_readback_state_t framebuf_readback_poll(
        je_graphic_impl_context_t,
        je_gl_readback_t* readback)
    {
        auto* state = static_cast<metal_readback*>(readback->m_backend_data);
        if (state == nullptr)
            return je_gl_readback_state_t::FAILED;

        const MTL::CommandBufferStatus status =
            state->m_command_buffer->status();
        if (status == MTL::CommandBufferStatusCompleted)
        {
            const size_t row_bytes = readback->m_width * 4;
            const uint8_t* src =
                static_cast<const uint8_t*>(state->m_buffer->contents());
            // 回读契约要求第 0 行为画面底部的 RGBA8：屏幕 drawable 自顶向下存储且为 BGRA，
            // 需翻转行序并交换 R/B；离屏附件直接按行拷贝
            const bool from_screen =
                state->m_source == metal_readback_source::SCREEN_DRAWABLE;
            for (size_t y = 0; y < readback->m_height; ++y)
            {
                const size_t src_y = from_screen ? readback->m_height - 1 - y : y;
                const uint8_t* row = src + src_y * state->m_bytes_per_row;
                uint8_t* dst = readback->m_pixels.data() + y * row_bytes;
                if (from_screen)
                    for (size_t x = 0; x < row_bytes; x += 4)
                    {
                        dst[x] = row[x + 2];
                        dst[x + 1] = row[x + 1];
                        dst[x + 2] = row[x];
                        dst[x + 3] = row[x + 3];
                    }
                else
                    memcpy(dst, row, row_bytes);
            }

            state->m_command_buffer->release();
            state->m_buffer->release();
            delete state;
            readback->m_backend_data = nullptr;
            return je_gl_readback_state_t::READY;
        }
        if (status == MTL::CommandBufferStatusError)
        {
            state->m_command_buffer->release();
            state->m_buffer->release();
            delete state;
            readback->m_backend_data = nullptr;
            return je_gl_readback_state_t::FAILED;
        }
        return je_gl_readback_state_t::PENDING;
    }

    void framebuf_readback_abort(
        je_graphic_impl_context_t,
        je_gl_readback_t* readback)
    {
        auto* state = static_cast<metal_readback*>(readback->m_backend_data);
        if (state != nullptr)
        {
            state->m_command_buffer->waitUntilCompleted();
            state->m_command_buffer->release();
            state->m_buffer->release();
            delete state;
            readback->m_backend_data = nullptr;
        }
    }

    void close_ubuffer(je_graphic_impl_context_t, je_gl_uniform_buffer_t* ubuffer)
    {
        delete static_cast<metal_uniform_buffer*>(ubuffer->m_handle.m_ptr);
    }

    void bind_uniform_buffer(je_graphic_impl_context_t ctx, je_gl_uniform_buffer_t* res)
    {
        metal_uniform_buffer* ubuf =
            static_cast<metal_uniform_buffer*>(res->m_handle.m_ptr);

        auto* metal_context = static_cast<jegl_metal_context*>(ctx);

        MTL::Buffer* buffer = ubuf->m_uniform_buffer;
        size_t offset = 0;

        // 本帧录制过更新则绑定 frame ring 切片，否则绑定创建期持久缓冲
        if (ubuf->m_stream_frame_serial
            == metal_context->m_render_states.m_frame_counter)
        {
            buffer = metal_context->current_stream_ring_buffer();
            offset = ubuf->m_stream_offset;
        }

        metal_context->m_render_states.m_current_command_encoder->setVertexBuffer(
            buffer, offset, ubuf->m_binding_place);
        metal_context->m_render_states.m_current_command_encoder->setFragmentBuffer(
            buffer, offset, ubuf->m_binding_place);
    }
    bool bind_shader(je_graphic_impl_context_t ctx, je_gl_shader_t* res)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        auto* shader_instance = static_cast<metal_shader*>(res->m_handle.m_ptr);

        if (metal_context->m_render_states.m_current_target_shader == shader_instance)
            return shader_instance != nullptr;

        metal_context->m_render_states.m_current_target_shader = shader_instance;
        if (shader_instance == nullptr)
            return false;

        auto& shader_shared_state = *shader_instance->m_shared_state;
        auto* current_target_framebuffer =
            metal_context->m_render_states.m_current_target_framebuffer_may_null;

        MTL::RenderPipelineState* pso;

        auto fnd = shader_shared_state.m_pipeline_states.find(
            current_target_framebuffer);

        if (fnd != shader_shared_state.m_pipeline_states.end())
            pso = fnd->second;
        else
        {
            auto apply_blend_setting_to_attachment =
                [&](MTL::RenderPipelineColorAttachmentDescriptor* desc)
                {
                    desc->setBlendingEnabled(shader_shared_state.m_blend_enabled);
                    if (shader_shared_state.m_blend_enabled)
                    {
                        desc->setRgbBlendOperation(shader_shared_state.m_blend_operation);
                        desc->setAlphaBlendOperation(shader_shared_state.m_blend_operation);
                        desc->setSourceRGBBlendFactor(shader_shared_state.m_blend_src_factor);
                        desc->setSourceAlphaBlendFactor(shader_shared_state.m_blend_src_factor);
                        desc->setDestinationRGBBlendFactor(shader_shared_state.m_blend_dst_factor);
                        desc->setDestinationAlphaBlendFactor(shader_shared_state.m_blend_dst_factor);
                    }
                };

            MTL::RenderPipelineDescriptor* pDesc =
                MTL::RenderPipelineDescriptor::alloc()->init();

            pDesc->setVertexFunction(shader_shared_state.m_vertex_function);
            pDesc->setFragmentFunction(shader_shared_state.m_fragment_function);
            pDesc->setVertexDescriptor(shader_shared_state.m_vertex_descriptor);

            if (current_target_framebuffer != nullptr)
            {
                for (size_t i = 0; i < current_target_framebuffer->m_color_attachment_formats.size(); ++i)
                {
                    auto* desc = pDesc->colorAttachments()->object(i);
                    desc->setPixelFormat(
                        current_target_framebuffer->m_color_attachment_formats[i]);

                    apply_blend_setting_to_attachment(desc);
                }
                if (current_target_framebuffer->m_has_depth_attachment)
                    pDesc->setDepthAttachmentPixelFormat(
                        MTL::PixelFormatDepth16Unorm);
            }
            else
            {
                // Create pso for main framebuffer
                auto* desc = pDesc->colorAttachments()->object(0);
                desc->setPixelFormat(
                    MTL::PixelFormat::PixelFormatBGRA8Unorm_sRGB);

                apply_blend_setting_to_attachment(desc);

                pDesc->setDepthAttachmentPixelFormat(
                    MTL::PixelFormatDepth16Unorm);
            }

            NS::Error* pError = nullptr;
            pso = metal_context->m_metal_device->newRenderPipelineState(pDesc, &pError);
            if (pso == nullptr)
            {
                std::string pso_err_msg = "<no error info>";
                if (pError != nullptr)
                {
                    if (auto* desc = pError->localizedDescription(); desc != nullptr)
                        if (const char* utf8 = desc->utf8String(); utf8 != nullptr)
                            pso_err_msg = utf8;
                }

                jeecs::debug::logfatal(
                    "Fail to create pipeline state object for shader '%s':\n%s",
                    res->m_handle.m_path_may_null_if_builtin != nullptr
                    ? res->m_handle.m_path_may_null_if_builtin
                    : "<builtin>",
                    pso_err_msg.c_str());
                abort();
            }

            do
            {
                auto result = shader_shared_state.m_pipeline_states.emplace(
                    current_target_framebuffer, pso);
                (void)result;
                assert(result.second);
            } while (0);

            if (current_target_framebuffer != nullptr)
            {
                auto result = current_target_framebuffer->m_linked_shaders.emplace(
                    &shader_shared_state);
                (void)result;
                assert(result.second);
            }

            pDesc->release();
        }

        // 开始绑定使用的 PSO, 深度缓冲描述符，面剪裁描述符等
        metal_context->m_render_states.m_current_command_encoder->setRenderPipelineState(pso);

        metal_context->m_render_states.m_current_command_encoder->setDepthStencilState(
            shader_shared_state.m_depth_stencil_state);
        metal_context->m_render_states.m_current_command_encoder->setCullMode(
            shader_shared_state.m_cull_mode);

        if (current_target_framebuffer == nullptr)
            metal_context->m_render_states.m_current_command_encoder->setFrontFacingWinding(
                MTL::WindingCounterClockwise);
        else
            metal_context->m_render_states.m_current_command_encoder->setFrontFacingWinding(
                MTL::WindingClockwise);

        for (const auto& sampler_struct : shader_shared_state.m_samplers)
        {
            metal_context->m_render_states.m_current_command_encoder->setFragmentSamplerState(
                sampler_struct.m_sampler,
                sampler_struct.m_sampler_id);
        }

        return true;
    }
    template<typename TexT>
    void bind_texture(je_graphic_impl_context_t ctx, TexT* res, size_t pass)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        auto* texture_instance = static_cast<metal_texture*>(res->m_handle.m_ptr);

        // 由于其他图形库不支持在顶点着色器中使用纹理采样，所以这里不绑定顶点着色器纹理
        metal_context->m_render_states.m_current_command_encoder->setFragmentTexture(
            texture_instance->m_texture, (uint32_t)pass);
    }
            void set_framebuffer_clear(
        jegl_metal_context* metal_context,
        metal_framebuffer* fb_maynull,
        const je_gl_frame_buffer_clear_operation_t* clear_operations)
    {
        uint64_t color_attachment_cleared_mask = 0;
        bool depth_cleared = false;

        assert(fb_maynull == nullptr || fb_maynull->m_color_attachment_formats.size() < 64);

        while (clear_operations != nullptr)
        {
            switch (clear_operations->m_type)
            {
            case je_gl_frame_buffer_clear_type_t::COLOR:
            {
                color_attachment_cleared_mask
                    |= (1ull << clear_operations->m_color.m_color_attachment_idx);

                MTL::RenderPassColorAttachmentDescriptor* color_attachment_desc = nullptr;
                if (fb_maynull == nullptr)
                {
                    if (clear_operations->m_color.m_color_attachment_idx == 0)
                    {
                        color_attachment_desc =
                            metal_context->m_render_states.m_main_render_pass_descriptor
                            ->colorAttachments()
                            ->object(0);
                    }
                }
                else
                {
                    if (clear_operations->m_color.m_color_attachment_idx <
                        fb_maynull->m_color_attachment_formats.size())
                    {
                        color_attachment_desc =
                            fb_maynull->m_render_pass_descriptor
                            ->colorAttachments()
                            ->object(clear_operations->m_color.m_color_attachment_idx);
                    }
                }

                if (color_attachment_desc != nullptr)
                {
                    color_attachment_desc->setLoadAction(MTL::LoadActionClear);
                    color_attachment_desc->setClearColor(
                        MTL::ClearColor{
                            clear_operations->m_color.m_clear_color_rgba[0],
                            clear_operations->m_color.m_clear_color_rgba[1],
                            clear_operations->m_color.m_clear_color_rgba[2],
                            clear_operations->m_color.m_clear_color_rgba[3] });
                }
                break;
            }
            case je_gl_frame_buffer_clear_type_t::DEPTH:
            {
                MTL::RenderPassDepthAttachmentDescriptor* depth_attachment_desc = nullptr;
                depth_cleared = true;

                if (fb_maynull == nullptr)
                {
                    depth_attachment_desc = metal_context
                        ->m_render_states
                        .m_main_render_pass_descriptor
                        ->depthAttachment();
                }
                else
                {
                    if (fb_maynull->m_has_depth_attachment)
                    {
                        depth_attachment_desc = fb_maynull
                            ->m_render_pass_descriptor
                            ->depthAttachment();
                    }
                }

                if (depth_attachment_desc != nullptr)
                {
                    depth_attachment_desc->setLoadAction(MTL::LoadActionClear);
                    depth_attachment_desc->setClearDepth(clear_operations->m_depth.m_clear_depth);
                }

                break;
            }
            default:
                jeecs::debug::logfatal("Unknown framebuffer clear operation.");
                abort();
                break;
            }
            clear_operations = clear_operations->m_next;
        }

        if (!depth_cleared)
        {
            if (fb_maynull == nullptr)
            {
                metal_context
                    ->m_render_states
                    .m_main_render_pass_descriptor
                    ->depthAttachment()
                    ->setLoadAction(MTL::LoadActionLoad);
            }
            else
            {
                if (fb_maynull->m_has_depth_attachment)
                {
                    fb_maynull
                        ->m_render_pass_descriptor
                        ->depthAttachment()
                        ->setLoadAction(MTL::LoadActionLoad);
                }
            }
        }

        size_t i = fb_maynull == nullptr ? 1 : fb_maynull->m_color_attachment_formats.size();
        for (; i > 0; --i)
        {
            if ((color_attachment_cleared_mask & (1ull << (i - 1))) == 0)
            {
                MTL::RenderPassColorAttachmentDescriptor* color_attachment_desc = nullptr;
                if (fb_maynull == nullptr)
                {
                    assert(i - 1 == 0);
                    color_attachment_desc =
                        metal_context->m_render_states.m_main_render_pass_descriptor
                        ->colorAttachments()
                        ->object(0);
                }
                else
                {
                    color_attachment_desc =
                        fb_maynull->m_render_pass_descriptor
                        ->colorAttachments()
                        ->object(i - 1);
                }
                color_attachment_desc->setLoadAction(MTL::LoadActionLoad);
            }
        }
    }

    void bind_framebuffer(
        je_graphic_impl_context_t ctx,
        je_gl_frame_buffer_t* fb,
        const int32_t(*viewport_xywh)[4],
        const je_gl_frame_buffer_clear_operation_t* clear_operations)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);

        // Reset current binded shader.
        metal_context->m_render_states.m_current_target_shader = nullptr;

        // Finish last command encoder and buffer if any.
        if (metal_context->m_render_states.m_current_command_encoder != nullptr)
        {
            assert(metal_context->m_render_states.m_current_command_buffer != nullptr);

            metal_context->m_render_states.m_current_command_encoder->endEncoding();
            metal_context->note_stream_ring_commit(
                metal_context->m_render_states.m_current_command_buffer);
            metal_context->m_render_states.m_current_command_buffer->commit();
        }

        metal_framebuffer* target_framebuf_may_null = fb == nullptr
            ? nullptr
            : static_cast<metal_framebuffer*>(fb->m_handle.m_ptr);

        set_framebuffer_clear(metal_context, target_framebuf_may_null, clear_operations);

        // Create a new command buffer and encoder for the new framebuffer
        auto* target_framebuffer_desc = target_framebuf_may_null != nullptr
            ? target_framebuf_may_null->m_render_pass_descriptor
            : metal_context->m_render_states.m_main_render_pass_descriptor;

        metal_context->m_render_states.m_current_command_buffer =
            metal_context->m_command_queue->commandBuffer();
        metal_context->m_render_states.m_current_command_encoder =
            metal_context->m_render_states.m_current_command_buffer->renderCommandEncoder(
                target_framebuffer_desc);

        // Set viewport
        int32_t x = 0, y = 0, w = 0, h = 0;
        if (viewport_xywh != nullptr)
        {
            auto& v = *viewport_xywh;
            x = v[0];
            y = v[1];
            w = v[2];
            h = v[3];
        }

        const int32_t buf_h =
            static_cast<int32_t>(
                target_framebuf_may_null != nullptr
                ? target_framebuf_may_null->m_frame_height
                : metal_context->m_render_states.m_screen_height);

        if (w == 0)
        {
            w = static_cast<int32_t>(
                target_framebuf_may_null != nullptr
                ? target_framebuf_may_null->m_frame_width
                : metal_context->m_render_states.m_screen_width);
        }
        if (h == 0)
            h = buf_h;

        MTL::Viewport viewport;
        viewport.originX = (double)x;
        viewport.originY = (double)(buf_h - y - h);
        viewport.width = w;
        viewport.height = h;
        viewport.znear = 0.0;
        viewport.zfar = 1.0;

        metal_context->m_render_states.m_current_command_encoder->setViewport(
            viewport);

        metal_context->m_render_states.m_current_target_framebuffer_may_null =
            target_framebuf_may_null;
    }

    /////////////////////////////////////////////////////////////////////////
    // Render API (v2)
    /////////////////////////////////////////////////////////////////////////

    struct jegl_metal_render_sampler
    {
        MTL::SamplerState* m_sampler;
    };

    void finish_render_encoder(jegl_metal_context* ctx)
    {
        auto& states = ctx->m_render_states;

        if (states.m_current_command_encoder != nullptr)
        {
            states.m_current_command_encoder->endEncoding();
            ctx->note_stream_ring_commit(states.m_current_command_buffer);
            states.m_current_command_buffer->commit();

            states.m_current_command_encoder = nullptr;
            states.m_current_command_buffer = nullptr;
        }
    }

    void ensure_render_encoder(jegl_metal_context* ctx)
    {
        auto& states = ctx->m_render_states;

        if (!states.m_pending_pass)
            return;

        je_gl_frame_buffer_clear_operation_t clear_ops[9];
        je_gl_frame_buffer_clear_operation_t* first_clear = nullptr;
        size_t clear_count = 0;

        for (size_t i = 0; i < 8; ++i)
        {
            if ((states.m_pending_color_clear_mask & (1ull << i)) == 0)
                continue;

            auto& op = clear_ops[clear_count++];
            op.m_type = je_gl_frame_buffer_clear_type_t::COLOR;
            op.m_color = je_gl_frame_buffer_clear_color_attachment_t{
                i,
                {
                    states.m_pending_color_clears[i][0],
                    states.m_pending_color_clears[i][1],
                    states.m_pending_color_clears[i][2],
                    states.m_pending_color_clears[i][3],
                } };
            op.m_next = first_clear;
            first_clear = &op;
        }

        if (states.m_pending_depth_clear)
        {
            auto& op = clear_ops[clear_count++];
            op.m_type = je_gl_frame_buffer_clear_type_t::DEPTH;
            op.m_depth = je_gl_frame_buffer_clear_depth_attachment_t{
                states.m_pending_depth_clear_value };
            op.m_next = first_clear;
            first_clear = &op;
        }

        set_framebuffer_clear(ctx, states.m_pending_target, first_clear);

        auto* target_descriptor = states.m_pending_target != nullptr
            ? states.m_pending_target->m_render_pass_descriptor
            : states.m_main_render_pass_descriptor;

        states.m_current_command_buffer =
            ctx->m_command_queue->commandBuffer();
        states.m_current_command_encoder =
            states.m_current_command_buffer->renderCommandEncoder(target_descriptor);

        const int32_t buffer_height = states.m_pending_target != nullptr
            ? (int32_t)states.m_pending_target->m_frame_height
            : states.m_screen_height;

        MTL::Viewport viewport;
        viewport.originX = (double)states.m_pending_viewport[0];
        viewport.originY = (double)(
            buffer_height
            - states.m_pending_viewport[1]
            - states.m_pending_viewport[3]);
        viewport.width = states.m_pending_viewport[2];
        viewport.height = states.m_pending_viewport[3];
        viewport.znear = 0.0;
        viewport.zfar = 1.0;

        states.m_current_command_encoder->setViewport(viewport);

        states.m_current_target_framebuffer_may_null = states.m_pending_target;
        states.m_pending_pass = false;
    }

    void render_pipeline_init(je_graphic_impl_context_t, je_gl_pipeline_t*)
    {}

    void render_pipeline_close(je_graphic_impl_context_t, je_gl_pipeline_t*)
    {}

    void render_pipeline_bind(
        je_graphic_impl_context_t ctx, je_gl_pipeline_t* pipeline)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        ensure_render_encoder(metal_context);

        bind_shader(ctx, pipeline->m_shader);
    }

    void render_sampler_init(je_graphic_impl_context_t ctx, je_gl_sampler_t* sampler)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        auto* native = new jegl_metal_render_sampler{ nullptr };

        auto cvt_filter = [](je_gl_filter_t filter) -> MTL::SamplerMinMagFilter
        {
            return filter == je_gl_filter_t::LINEAR
                ? MTL::SamplerMinMagFilterLinear
                : MTL::SamplerMinMagFilterNearest;
        };
        auto cvt_wrap = [](je_gl_wrap_mode_t wrap) -> MTL::SamplerAddressMode
        {
            switch (wrap)
            {
            case je_gl_wrap_mode_t::CLAMP_TO_EDGE:
                return MTL::SamplerAddressModeClampToEdge;
            case je_gl_wrap_mode_t::REPEAT:
                return MTL::SamplerAddressModeRepeat;
            case je_gl_wrap_mode_t::MIRRORED_REPEAT:
                return MTL::SamplerAddressModeMirrorRepeat;
            default:
                assert(false);
                return MTL::SamplerAddressModeClampToEdge;
            }
        };

        MTL::SamplerDescriptor* desc =
            MTL::SamplerDescriptor::alloc()->init();
        desc->setMinFilter(cvt_filter(sampler->m_desc.m_min_filter));
        desc->setMagFilter(cvt_filter(sampler->m_desc.m_mag_filter));
        desc->setSAddressMode(cvt_wrap(sampler->m_desc.m_u_wrap));
        desc->setTAddressMode(cvt_wrap(sampler->m_desc.m_v_wrap));
        desc->setRAddressMode(cvt_wrap(sampler->m_desc.m_w_wrap));

        native->m_sampler =
            metal_context->m_metal_device->newSamplerState(desc);
        desc->release();

        sampler->m_backend_ptr = native;
    }

    void render_sampler_close(je_graphic_impl_context_t, je_gl_sampler_t* sampler)
    {
        auto* native = static_cast<jegl_metal_render_sampler*>(
            sampler->m_backend_ptr);

        if (native != nullptr)
        {
            if (native->m_sampler != nullptr)
                native->m_sampler->release();
            delete native;
            sampler->m_backend_ptr = nullptr;
        }
    }

    void render_sampler_bind(
        je_graphic_impl_context_t ctx, uint32_t sampler_id, je_gl_sampler_t* sampler)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        auto* native = static_cast<jegl_metal_render_sampler*>(
            sampler->m_backend_ptr);

        ensure_render_encoder(metal_context);

        assert(native != nullptr);
        metal_context->m_render_states.m_current_command_encoder
            ->setFragmentSamplerState(native->m_sampler, sampler_id);
    }

    void render_begin_pass(
        je_graphic_impl_context_t ctx,
        /* OPTIONAL */ je_gl_frame_buffer_t* target,
        const je_gl_viewport_t* viewport)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        auto& states = metal_context->m_render_states;

        finish_render_encoder(metal_context);

        states.m_current_target_shader = nullptr;
        states.m_current_vertex = nullptr;

        states.m_pending_pass = true;
        states.m_pending_target = target != nullptr
            ? static_cast<metal_framebuffer*>(target->m_handle.m_ptr)
            : nullptr;
        states.m_pending_viewport[0] = viewport->x;
        states.m_pending_viewport[1] = viewport->y;
        states.m_pending_viewport[2] = (int32_t)viewport->width;
        states.m_pending_viewport[3] = (int32_t)viewport->height;
        states.m_pending_color_clear_mask = 0;
        states.m_pending_depth_clear = false;
        states.m_pending_depth_clear_value = 1.f;
    }

    void render_clear_color(
        je_graphic_impl_context_t ctx, uint32_t attachment, const float rgba[4])
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        auto& states = metal_context->m_render_states;

        if (attachment >= 8)
        {
            jeecs::debug::logfatal(
                "Metal render API supports at most 8 color clear attachments.");
            return;
        }

        states.m_pending_color_clear_mask |= (1ull << attachment);
        for (size_t i = 0; i < 4; ++i)
            states.m_pending_color_clears[attachment][i] = rgba[i];
    }

    void render_clear_depth(je_graphic_impl_context_t ctx, float depth)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        auto& states = metal_context->m_render_states;

        states.m_pending_depth_clear = true;
        states.m_pending_depth_clear_value = depth;
    }

    void render_end_pass(je_graphic_impl_context_t ctx)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        ensure_render_encoder(metal_context);
    }

    void render_bind_vertex(je_graphic_impl_context_t ctx, je_gl_vertex_t* vertex)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        ensure_render_encoder(metal_context);

        metal_context->m_render_states.m_current_vertex =
            static_cast<metal_vertex*>(vertex->m_handle.m_ptr);
    }

    void render_bind_uniform_buffer(
        je_graphic_impl_context_t ctx, je_gl_uniform_buffer_t* uniform_buffer)
    {
        ensure_render_encoder(static_cast<jegl_metal_context*>(ctx));
        bind_uniform_buffer(ctx, uniform_buffer);
    }

    void render_bind_texture_2d(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_2d_t* texture)
    {
        ensure_render_encoder(static_cast<jegl_metal_context*>(ctx));
        bind_texture<je_gl_texture_2d_t>(ctx, texture, pass);
    }

    void render_bind_texture_3d(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_3d_t* texture)
    {
        ensure_render_encoder(static_cast<jegl_metal_context*>(ctx));
        bind_texture<je_gl_texture_3d_t>(ctx, texture, pass);
    }

    void render_bind_texture_array(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_array_t* texture)
    {
        ensure_render_encoder(static_cast<jegl_metal_context*>(ctx));
        bind_texture<je_gl_texture_array_t>(ctx, texture, pass);
    }

    void render_bind_texture_cube(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_cube_t* texture)
    {
        ensure_render_encoder(static_cast<jegl_metal_context*>(ctx));
        bind_texture<je_gl_texture_cube_t>(ctx, texture, pass);
    }

    void render_prepare_uniform_block(
        jegl_metal_context* metal_context,
        const void* uniform_data,
        uint32_t uniform_size)
    {
        auto* shader = metal_context->m_render_states.m_current_target_shader;
        assert(shader != nullptr);

        if (shader->m_uniform_cpu_buffer_size == 0)
        {
            assert(uniform_size == 0);
            return;
        }

        assert(uniform_data != nullptr);
        assert(uniform_size == shader->m_uniform_cpu_buffer_size);

        memcpy(shader->m_uniform_cpu_buffer, uniform_data, uniform_size);

        patch_ndc_scale(
            shader->m_uniform_cpu_buffer, uniform_size,
            shader->m_ndc_scale_uniform_id,
            metal_context->m_render_states.m_current_target_framebuffer_may_null != nullptr);

        shader->m_uniform_buffer_updated = true;
    }

    void render_bind_draw_state(jegl_metal_context* metal_context)
    {
        auto& states = metal_context->m_render_states;
        auto* shader = states.m_current_target_shader;
        auto* vertex = states.m_current_vertex;

        assert(shader != nullptr);
        assert(vertex != nullptr);
        assert(states.m_current_command_encoder != nullptr);

        MTL::Buffer* vertex_buffer = vertex->m_vertex_buffer;
        size_t vertex_buffer_offset = 0;

        // 本帧录制过更新则绑定 frame ring 切片，否则绑定创建期持久缓冲
        if (vertex->m_stream_frame_serial
            == metal_context->m_render_states.m_frame_counter)
        {
            vertex_buffer = metal_context->current_stream_ring_buffer();
            vertex_buffer_offset = vertex->m_stream_offset;
        }

        states.m_current_command_encoder->setVertexBuffer(
            vertex_buffer, vertex_buffer_offset, vertex->m_vertex_stride, 0);

        if (shader->m_uniform_cpu_buffer_size != 0)
        {
            MTL::Buffer* uniform_buffer;

            if (shader->m_uniform_buffer_updated)
            {
                shader->m_uniform_buffer_updated = false;
                uniform_buffer = shader->allocate_buffer_to_update(metal_context);

                memcpy(
                    uniform_buffer->contents(),
                    shader->m_uniform_cpu_buffer,
                    shader->m_uniform_cpu_buffer_size);
            }
            else
                uniform_buffer = shader->get_last_usable_buffer(metal_context);

            states.m_current_command_encoder->setVertexBuffer(
                uniform_buffer, 0, 1);
            states.m_current_command_encoder->setFragmentBuffer(
                uniform_buffer, 0, 1);
        }
    }

    void render_draw_indexed(
        je_graphic_impl_context_t ctx,
        uint32_t index_count,
        uint32_t first_index,
        uint32_t instance_count,
        const void* uniform_data,
        uint32_t uniform_size)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        ensure_render_encoder(metal_context);

        assert(metal_context->m_render_states.m_current_vertex != nullptr);
        assert(index_count > 0);
        assert(instance_count > 0);

        render_prepare_uniform_block(metal_context, uniform_data, uniform_size);
        render_bind_draw_state(metal_context);

        auto* vertex = metal_context->m_render_states.m_current_vertex;
        metal_context->m_render_states.m_current_command_encoder
            ->drawIndexedPrimitives(
                vertex->m_primitive_type,
                index_count,
                MTL::IndexType::IndexTypeUInt32,
                vertex->m_index_buffer,
                (NS::UInteger)first_index * sizeof(uint32_t),
                instance_count);
    }

    void render_draw(
        je_graphic_impl_context_t ctx,
        uint32_t vertex_count,
        uint32_t first_vertex,
        uint32_t instance_count,
        const void* uniform_data,
        uint32_t uniform_size)
    {
        auto* metal_context = static_cast<jegl_metal_context*>(ctx);
        ensure_render_encoder(metal_context);

        assert(metal_context->m_render_states.m_current_vertex != nullptr);
        assert(vertex_count > 0);
        assert(instance_count > 0);

        render_prepare_uniform_block(metal_context, uniform_data, uniform_size);
        render_bind_draw_state(metal_context);

        auto* vertex = metal_context->m_render_states.m_current_vertex;
        metal_context->m_render_states.m_current_command_encoder
            ->drawPrimitives(
                vertex->m_primitive_type,
                first_vertex,
                vertex_count,
                instance_count);
    }

    void render_commit_begin(je_graphic_impl_context_t)
    {}

    void render_commit_end(je_graphic_impl_context_t)
    {}
}

void je_graphic_using_metal_apis(je_gl_graphic_api_t* write_to_apis)
{
    using namespace jeecs::graphic::api::metal;

    write_to_apis->interface_startup = startup;
    write_to_apis->interface_shutdown_before_resource_release = pre_shutdown;
    write_to_apis->interface_shutdown = shutdown;

    write_to_apis->frame_logic = logic_update;
    write_to_apis->frame_render_begin = render_begin;
    write_to_apis->frame_render_end = render_end;
    write_to_apis->frame_present = present;

    write_to_apis->shader_create_blob = create_shader_blob;
    write_to_apis->texture_2d_create_blob = create_texture_blob<je_gl_texture_2d_t>;
    write_to_apis->texture_3d_create_blob = create_texture_blob<je_gl_texture_3d_t>;
    write_to_apis->texture_array_create_blob = create_texture_blob<je_gl_texture_array_t>;
    write_to_apis->texture_cube_create_blob = create_texture_blob<je_gl_texture_cube_t>;
    write_to_apis->texture_msaa_create_blob = create_texture_blob<je_gl_texture_msaa_t>;
    write_to_apis->vertex_create_blob = create_vertex_blob;

    write_to_apis->shader_close_blob = close_shader_blob;
    write_to_apis->texture_close_blob = close_texture_blob;
    write_to_apis->vertex_close_blob = close_vertex_blob;

    write_to_apis->shader_init = init_shader;
    write_to_apis->texture_2d_init = init_texture<je_gl_texture_2d_t>;
    write_to_apis->texture_3d_init = init_texture<je_gl_texture_3d_t>;
    write_to_apis->texture_array_init = init_texture<je_gl_texture_array_t>;
    write_to_apis->texture_cube_init = init_texture<je_gl_texture_cube_t>;
    write_to_apis->texture_msaa_init = init_texture<je_gl_texture_msaa_t>;
    write_to_apis->vertex_init = init_vertex;
    write_to_apis->framebuffer_init = init_framebuffer;
    write_to_apis->ubuffer_init = init_ubuffer;

    write_to_apis->shader_update = update_shader;
    write_to_apis->texture_2d_upload = update_texture_2d;
    write_to_apis->texture_3d_upload = update_texture_3d;
    write_to_apis->texture_array_upload = update_texture_array;
    write_to_apis->texture_cube_upload = update_texture_cube;
    write_to_apis->vertex_update = update_vertex;
    write_to_apis->framebuffer_update = update_framebuffer;
    write_to_apis->ubuffer_update = update_ubuffer;

    write_to_apis->framebuffer_readback_begin = framebuf_readback_begin;
    write_to_apis->framebuffer_readback_poll = framebuf_readback_poll;
    write_to_apis->framebuffer_readback_abort = framebuf_readback_abort;

    write_to_apis->shader_close = close_shader;
    write_to_apis->texture_2d_close = close_texture<je_gl_texture_2d_t>;
    write_to_apis->texture_3d_close = close_texture<je_gl_texture_3d_t>;
    write_to_apis->texture_array_close = close_texture<je_gl_texture_array_t>;
    write_to_apis->texture_cube_close = close_texture<je_gl_texture_cube_t>;
    write_to_apis->texture_msaa_close = close_texture<je_gl_texture_msaa_t>;
    write_to_apis->vertex_close = close_vertex;
    write_to_apis->framebuffer_close = close_framebuffer;
    write_to_apis->ubuffer_close = close_ubuffer;

    write_to_apis->pipeline_init = render_pipeline_init;
    write_to_apis->pipeline_close = render_pipeline_close;
    write_to_apis->pipeline_bind = render_pipeline_bind;

    write_to_apis->sampler_init = render_sampler_init;
    write_to_apis->sampler_close = render_sampler_close;
    write_to_apis->sampler_bind = render_sampler_bind;

    write_to_apis->begin_pass = render_begin_pass;
    write_to_apis->clear_color = render_clear_color;
    write_to_apis->clear_depth = render_clear_depth;
    write_to_apis->end_pass = render_end_pass;

    write_to_apis->bind_vertex = render_bind_vertex;
    write_to_apis->bind_uniform_buffer = render_bind_uniform_buffer;
    write_to_apis->bind_texture_2d = render_bind_texture_2d;
    write_to_apis->bind_texture_3d = render_bind_texture_3d;
    write_to_apis->bind_texture_array = render_bind_texture_array;
    write_to_apis->bind_texture_cube = render_bind_texture_cube;

    write_to_apis->draw_indexed = render_draw_indexed;
    write_to_apis->draw = render_draw;

    write_to_apis->commit_begin = render_commit_begin;
    write_to_apis->commit_end = render_commit_end;
}

#else
void je_graphic_using_metal_apis(je_gl_graphic_api_t* write_to_apis)
{
    jeecs::debug::logfatal("METAL not available.");
}
#endif
