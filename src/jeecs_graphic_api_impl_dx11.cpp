#define JE_IMPL
#include "jeecs/basic.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/gui.hpp"
#include "jeecs/io.hpp"
#include "jeecs/logging.hpp"
#include "jeecs/prefix.hpp"

#include "jeecs_graphic_render_internal.hpp"

#ifdef JE_ENABLE_DX11_GAPI

#include "jeecs_graphic_imgui_backend_api.hpp"

#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#ifndef NDEBUG
#include <dxgidebug.h>
#endif

#include "jeecs_graphic_api_interface_glfw.hpp"

#undef max
#undef min

#define JERCHECK(RC)                                           \
    if (FAILED(RC))                                            \
    {                                                          \
        jeecs::debug::logfatal("JoyEngine DX11 Failed: " #RC); \
    }

namespace jeecs::graphic::api::dx11
{
    struct jedx11_texture;
    struct jedx11_shader;
    struct jedx11_vertex;
    struct jedx11_uniformbuf;
    struct jedx11_framebuffer;

    constexpr size_t MAX_TEXTURE_SLOTS = 128;
    constexpr size_t MAX_SAMPLER_SLOTS = 16;
    constexpr size_t MAX_CONSTANT_BUFFER_SLOTS = 14;

    struct jegl_dx11_context
    {
        JECS_DISABLE_MOVE_AND_COPY(jegl_dx11_context);
        jegl_dx11_context()
            : m_current_vertex(nullptr)
        {
        }
        ~jegl_dx11_context() = default;

        graphic::glfw* m_interface;

        template <class T>
        using MSWRLComPtr = Microsoft::WRL::ComPtr<T>;

        // Direct3D 11
        MSWRLComPtr<ID3D11Device> m_dx_device;
        MSWRLComPtr<ID3D11DeviceContext> m_dx_context;
        MSWRLComPtr<IDXGISwapChain> m_dx_swapchain;

        size_t RESOLUTION_WIDTH;
        size_t RESOLUTION_HEIGHT;

        size_t MSAA_LEVEL;
        size_t MSAA_QUALITY;

        size_t FPS;

        HWND WINDOWS_HANDLE;

        MSWRLComPtr<ID3D11DepthStencilView> m_dx_main_renderer_target_depth_view; // 深度模板视图
        MSWRLComPtr<ID3D11Texture2D> m_dx_main_renderer_target_depth_buffer;      // 深度模板缓冲区
        MSWRLComPtr<ID3D11RenderTargetView> m_dx_main_renderer_target_view;       // 渲染目标视图

        // 固定分辨率模式：屏幕目标自持的离屏目标与线性采样呈递资源
        bool m_fixed_framebuffer;
        size_t m_fixed_screen_width;
        size_t m_fixed_screen_height;
        MSWRLComPtr<ID3D11Texture2D> m_dx_fixed_screen_color;
        MSWRLComPtr<ID3D11RenderTargetView> m_dx_fixed_screen_rtv;
        MSWRLComPtr<ID3D11ShaderResourceView> m_dx_fixed_screen_srv;
        MSWRLComPtr<ID3D11Texture2D> m_dx_fixed_screen_depth_buffer;
        MSWRLComPtr<ID3D11DepthStencilView> m_dx_fixed_screen_depth_view;
        MSWRLComPtr<ID3D11VertexShader> m_dx_present_vertex_shader;
        MSWRLComPtr<ID3D11PixelShader> m_dx_present_pixel_shader;
        MSWRLComPtr<ID3D11SamplerState> m_dx_present_sampler;
        MSWRLComPtr<ID3D11RasterizerState> m_dx_present_rasterizer;
        MSWRLComPtr<ID3D11DepthStencilState> m_dx_present_depth_state;

        jegl_dx11_context::MSWRLComPtr<ID3D11RasterizerState> m_rasterizers[3];
        jegl_dx11_context::MSWRLComPtr<ID3D11RasterizerState> m_rasterizers_r2b[3];

        bool m_dx_context_finished;
        bool m_lock_resolution_for_fullscreen;
        bool m_pending_resize;

        jedx11_shader* m_current_target_shader;
        jedx11_framebuffer* m_current_target_framebuffer;
        jedx11_vertex* m_current_vertex;
    };

    struct jedx11_texture
    {
        JECS_DISABLE_MOVE_AND_COPY(jedx11_texture);
        jedx11_texture() = default;
        ~jedx11_texture() = default;

        // 二维/数组/立方体/MSAA 纹理使用 m_texture；三维纹理使用 m_texture_3d，
        // 两者互斥（未使用的一者为空）
        jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> m_texture;
        jegl_dx11_context::MSWRLComPtr<ID3D11Texture3D> m_texture_3d;
        jegl_dx11_context::MSWRLComPtr<ID3D11ShaderResourceView> m_texture_view;

        // 当前持有的纹理资源（作为通用资源视图使用）
        ID3D11Resource* texture_resource() const noexcept
        {
            return m_texture_3d.Get() != nullptr
                ? static_cast<ID3D11Resource*>(m_texture_3d.Get())
                : static_cast<ID3D11Resource*>(m_texture.Get());
        }
    };
    struct jedx11_shader
    {
        JECS_DISABLE_MOVE_AND_COPY(jedx11_shader);
        jedx11_shader() = default;
        ~jedx11_shader() = default;

        jegl_dx11_context::MSWRLComPtr<ID3D11InputLayout> m_vao; // WTF?
        jegl_dx11_context::MSWRLComPtr<ID3D11VertexShader> m_vertex;
        jegl_dx11_context::MSWRLComPtr<ID3D11PixelShader> m_fragment;

        jegl_dx11_context::MSWRLComPtr<ID3D11Buffer> m_uniforms;
        size_t m_uniform_buffer_size;

        uint32_t m_ndc_scale_uniform_id;

        jegl_dx11_context::MSWRLComPtr<ID3D11RasterizerState> m_rasterizer;
        jegl_dx11_context::MSWRLComPtr<ID3D11RasterizerState> m_rasterizer_r2b;
        jegl_dx11_context::MSWRLComPtr<ID3D11DepthStencilState> m_depth;
        jegl_dx11_context::MSWRLComPtr<ID3D11BlendState> m_blend;
        struct sampler_structs
        {
            uint32_t m_sampler_id;
            jegl_dx11_context::MSWRLComPtr<ID3D11SamplerState> m_sampler;
        };
        std::vector<sampler_structs> m_samplers;
    };
    struct jedx11_vertex
    {
        JECS_DISABLE_MOVE_AND_COPY(jedx11_vertex);
        jedx11_vertex() = default;
        ~jedx11_vertex() = default;

        bool m_modifiable_vertex_buffer;
        jegl_dx11_context::MSWRLComPtr<ID3D11Buffer> m_vbo;
        jegl_dx11_context::MSWRLComPtr<ID3D11Buffer> m_ebo;
        UINT m_stride;
        D3D_PRIMITIVE_TOPOLOGY m_method;
    };
    struct jedx11_modifiable_vertex : public jedx11_vertex
    {
        JECS_DISABLE_MOVE_AND_COPY(jedx11_modifiable_vertex);
        jedx11_modifiable_vertex() = default;
        ~jedx11_modifiable_vertex() = default;

        jedx11_vertex* m_obsoluted_vertex;
    };
    struct jedx11_uniformbuf
    {
        JECS_DISABLE_MOVE_AND_COPY(jedx11_uniformbuf);
        jedx11_uniformbuf() = default;
        ~jedx11_uniformbuf() = default;

        jegl_dx11_context::MSWRLComPtr<ID3D11Buffer> m_uniformbuf;
        UINT m_binding_place;
    };
    struct jedx11_readback
    {
        JECS_DISABLE_MOVE_AND_COPY(jedx11_readback);
        // m_flip_rows：屏幕后备缓冲区自顶向下存储，回读契约要求第 0 行为画面底部
        jedx11_readback(bool flip_rows)
            : m_flip_rows(flip_rows)
        {
        }
        ~jedx11_readback() = default;

        jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> m_staging;
        bool m_flip_rows;
    };
    struct jedx11_framebuffer
    {
        size_t m_frame_width;
        size_t m_frame_height;

        JECS_DISABLE_MOVE_AND_COPY(jedx11_framebuffer);
        jedx11_framebuffer(size_t w, size_t h)
            : m_frame_width(w)
            , m_frame_height(h)
        {
        }
        ~jedx11_framebuffer() = default;

        std::vector<jegl_dx11_context::MSWRLComPtr<ID3D11RenderTargetView>> m_rend_views;
        jegl_dx11_context::MSWRLComPtr<ID3D11DepthStencilView> m_depth_view;

        std::vector<ID3D11RenderTargetView*> m_target_views;
        ID3D11DepthStencilView* m_target_depth_view_may_null;
        UINT m_color_target_count;
    };

    template <typename T>
    void _jedx11_trace_debug(T& ob, const std::string& obname)
    {
        if (ob.Get() != nullptr)
            ob->SetPrivateData(WKPDID_D3DDebugObjectName,
                obname.size(), obname.c_str());
    }

#ifdef NDEBUG
#define JEDX11_TRACE_DEBUG_NAME(OB, NAME) ((void)0)
#else
#define JEDX11_TRACE_DEBUG_NAME(OB, NAME) _jedx11_trace_debug(OB, NAME)
#endif

    void dx11_ensure_present_resources(jegl_dx11_context* context)
    {
        if (context->m_dx_present_vertex_shader.Get() != nullptr)
            return;

        const char* vertex_src = R"(
struct vs_out
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};
vs_out vs_main(uint vertex_id : SV_VertexID)
{
    float2 uv = float2((float)((vertex_id << 1) & 2), (float)(vertex_id & 2));
    vs_out result;
    result.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    result.uv = uv;
    return result;
}
)";
        const char* pixel_src = R"(
struct vs_out
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};
Texture2D source_texture : register(t0);
SamplerState source_sampler : register(s0);
float4 ps_main(vs_out input) : SV_Target
{
    return source_texture.Sample(source_sampler, input.uv);
}
)";
        jegl_dx11_context::MSWRLComPtr<ID3DBlob> vertex_blob;
        jegl_dx11_context::MSWRLComPtr<ID3DBlob> pixel_blob;
        ID3DBlob* error_blob = nullptr;

        auto compile = [&error_blob](
            const char* source, const char* entry, const char* target,
            jegl_dx11_context::MSWRLComPtr<ID3DBlob>& blob) -> bool
        {
            HRESULT hr = D3DCompile(
                source, strlen(source), entry, nullptr, nullptr,
                entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0,
                blob.GetAddressOf(), &error_blob);
            if (FAILED(hr))
            {
                if (error_blob != nullptr)
                {
                    jeecs::debug::logfatal(
                        "DX11 present shader compile failed: %s",
                        static_cast<const char*>(error_blob->GetBufferPointer()));
                    error_blob->Release();
                    error_blob = nullptr;
                }
                return false;
            }
            if (error_blob != nullptr)
            {
                error_blob->Release();
                error_blob = nullptr;
            }
            return true;
        };

        if (!compile(vertex_src, "vs_main", "vs_5_0", vertex_blob)
            || !compile(pixel_src, "ps_main", "ps_5_0", pixel_blob))
        {
            abort();
        }

        JERCHECK(context->m_dx_device->CreateVertexShader(
            vertex_blob->GetBufferPointer(),
            vertex_blob->GetBufferSize(),
            nullptr,
            context->m_dx_present_vertex_shader.GetAddressOf()));
        JERCHECK(context->m_dx_device->CreatePixelShader(
            pixel_blob->GetBufferPointer(),
            pixel_blob->GetBufferSize(),
            nullptr,
            context->m_dx_present_pixel_shader.GetAddressOf()));

        D3D11_SAMPLER_DESC sampler_desc = {};
        sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler_desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampler_desc.MinLOD = 0;
        sampler_desc.MaxLOD = D3D11_FLOAT32_MAX;
        JERCHECK(context->m_dx_device->CreateSamplerState(
            &sampler_desc,
            context->m_dx_present_sampler.GetAddressOf()));

        D3D11_RASTERIZER_DESC rasterizer_desc = {};
        rasterizer_desc.FillMode = D3D11_FILL_SOLID;
        rasterizer_desc.CullMode = D3D11_CULL_NONE;
        rasterizer_desc.FrontCounterClockwise = TRUE;
        rasterizer_desc.DepthClipEnable = TRUE;
        rasterizer_desc.MultisampleEnable = FALSE;
        JERCHECK(context->m_dx_device->CreateRasterizerState(
            &rasterizer_desc,
            context->m_dx_present_rasterizer.GetAddressOf()));

        D3D11_DEPTH_STENCIL_DESC depth_desc = {};
        depth_desc.DepthEnable = FALSE;
        depth_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depth_desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
        depth_desc.StencilEnable = FALSE;
        JERCHECK(context->m_dx_device->CreateDepthStencilState(
            &depth_desc,
            context->m_dx_present_depth_state.GetAddressOf()));
    }

    void dx11_ensure_fixed_screen_target(jegl_dx11_context* context)
    {
        if (!context->m_fixed_framebuffer)
            return;

        int framebuffer_width = 0, framebuffer_height = 0;
        je_io_framebuffer_size_load(&framebuffer_width, &framebuffer_height);
        if (framebuffer_width <= 0 || framebuffer_height <= 0)
            return;

        if (context->m_dx_fixed_screen_color.Get() != nullptr
            && context->m_fixed_screen_width == (size_t)framebuffer_width
            && context->m_fixed_screen_height == (size_t)framebuffer_height)
            return;

        context->m_dx_fixed_screen_rtv.Reset();
        context->m_dx_fixed_screen_srv.Reset();
        context->m_dx_fixed_screen_depth_view.Reset();
        context->m_dx_fixed_screen_depth_buffer.Reset();
        context->m_dx_fixed_screen_color.Reset();

        dx11_ensure_present_resources(context);

        D3D11_TEXTURE2D_DESC color_desc = {};
        color_desc.Width = (UINT)framebuffer_width;
        color_desc.Height = (UINT)framebuffer_height;
        color_desc.MipLevels = 1;
        color_desc.ArraySize = 1;
        color_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        color_desc.SampleDesc.Count = 1;
        color_desc.SampleDesc.Quality = 0;
        color_desc.Usage = D3D11_USAGE_DEFAULT;
        color_desc.BindFlags =
            D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

        JERCHECK(context->m_dx_device->CreateTexture2D(
            &color_desc, nullptr,
            context->m_dx_fixed_screen_color.GetAddressOf()));
        JERCHECK(context->m_dx_device->CreateRenderTargetView(
            context->m_dx_fixed_screen_color.Get(), nullptr,
            context->m_dx_fixed_screen_rtv.GetAddressOf()));
        JERCHECK(context->m_dx_device->CreateShaderResourceView(
            context->m_dx_fixed_screen_color.Get(), nullptr,
            context->m_dx_fixed_screen_srv.GetAddressOf()));

        D3D11_TEXTURE2D_DESC depth_desc = color_desc;
        depth_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        JERCHECK(context->m_dx_device->CreateTexture2D(
            &depth_desc, nullptr,
            context->m_dx_fixed_screen_depth_buffer.GetAddressOf()));
        JERCHECK(context->m_dx_device->CreateDepthStencilView(
            context->m_dx_fixed_screen_depth_buffer.Get(), nullptr,
            context->m_dx_fixed_screen_depth_view.GetAddressOf()));

        JEDX11_TRACE_DEBUG_NAME(
            context->m_dx_fixed_screen_color, "JoyEngineDx11FixedScreenColor");
        JEDX11_TRACE_DEBUG_NAME(
            context->m_dx_fixed_screen_rtv, "JoyEngineDx11FixedScreenRtv");

        context->m_fixed_screen_width = (size_t)framebuffer_width;
        context->m_fixed_screen_height = (size_t)framebuffer_height;
    }

    void dx11_callback_windows_size_changed(jegl_dx11_context* context)
    {
        if (context->m_dx_context_finished == false)
            return;

        int framebuffer_width = 0, framebuffer_height = 0;
        je_io_framebuffer_size_load(&framebuffer_width, &framebuffer_height);
        if (framebuffer_width <= 0 || framebuffer_height <= 0)
            return;

        context->RESOLUTION_WIDTH = (size_t)framebuffer_width;
        context->RESOLUTION_HEIGHT = (size_t)framebuffer_height;

        int present_width = 0, present_height = 0;
        context->m_interface->get_present_size(&present_width, &present_height);
        if (present_width <= 0 || present_height <= 0)
            return;

        // 释放渲染管线输出用到的相关资源
        context->m_dx_main_renderer_target_depth_view.Reset();
        context->m_dx_main_renderer_target_depth_buffer.Reset();
        context->m_dx_main_renderer_target_view.Reset();

        // 重设交换链并且重新创建渲染目标视图（呈递表面始终为窗口 backing 像素）
        jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> back_buffer;

        // sRGB swapchain: shaders render linear and the backbuffer write
        // performs the final linear-to-sRGB encode.
        JERCHECK(context->m_dx_swapchain->ResizeBuffers(
            1, (UINT)present_width, (UINT)present_height,
            DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 0));
        JERCHECK(context->m_dx_swapchain->GetBuffer(
            0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(back_buffer.GetAddressOf())));
        JERCHECK(context->m_dx_device->CreateRenderTargetView(
            back_buffer.Get(), nullptr, context->m_dx_main_renderer_target_view.GetAddressOf()));

        // 设置调试对象名
        JEDX11_TRACE_DEBUG_NAME(back_buffer, "JoyEngineDx11TargetBuffer");
        JEDX11_TRACE_DEBUG_NAME(context->m_dx_main_renderer_target_view, "JoyEngineDx11TargetView");
        back_buffer.Reset();

        D3D11_TEXTURE2D_DESC depthStencilDesc;

        depthStencilDesc.Width = (UINT)present_width;
        depthStencilDesc.Height = (UINT)present_height;
        depthStencilDesc.MipLevels = 1;
        depthStencilDesc.ArraySize = 1;
        depthStencilDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;

        // 要使用 MSAA? --需要给交换链设置MASS参数
        if (context->MSAA_QUALITY > 0)
        {
            depthStencilDesc.SampleDesc.Count = (UINT)context->MSAA_LEVEL;
            depthStencilDesc.SampleDesc.Quality = (UINT)context->MSAA_QUALITY - 1;
        }
        else
        {
            depthStencilDesc.SampleDesc.Count = 1;
            depthStencilDesc.SampleDesc.Quality = 0;
        }

        depthStencilDesc.Usage = D3D11_USAGE_DEFAULT;
        depthStencilDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        depthStencilDesc.CPUAccessFlags = 0;
        depthStencilDesc.MiscFlags = 0;

        // 创建深度缓冲区以及深度模板视图
        JERCHECK(context->m_dx_device->CreateTexture2D(
            &depthStencilDesc,
            nullptr,
            context->m_dx_main_renderer_target_depth_buffer.GetAddressOf()));

        JERCHECK(context->m_dx_device->CreateDepthStencilView(
            context->m_dx_main_renderer_target_depth_buffer.Get(),
            nullptr,
            context->m_dx_main_renderer_target_depth_view.GetAddressOf()));

        JEDX11_TRACE_DEBUG_NAME(
            context->m_dx_main_renderer_target_depth_buffer,
            "JoyEngineDx11TargetDepthBuffer");
        JEDX11_TRACE_DEBUG_NAME(
            context->m_dx_main_renderer_target_depth_view,
            "JoyEngineDx11TargetDepthView");

        // 将渲染目标视图和深度/模板缓冲区结合到管线
        context->m_dx_context->OMSetRenderTargets(1,
            context->m_dx_main_renderer_target_view.GetAddressOf(),
            context->m_dx_main_renderer_target_depth_view.Get());

        // 设置视口变换
        D3D11_VIEWPORT viewport;
        viewport.TopLeftX = 0;
        viewport.TopLeftY = 0;
        viewport.Width = (float)present_width;
        viewport.Height = (float)present_height;
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;

        context->m_dx_context->RSSetViewports(1, &viewport);

        if (context->m_fixed_framebuffer)
            dx11_ensure_fixed_screen_target(context);
    }

    void dx11_create_rasterizer_states(jegl_dx11_context* context)
    {
        D3D11_RASTERIZER_DESC rasterizer_describe;
        rasterizer_describe.FillMode = D3D11_FILL_SOLID;
        rasterizer_describe.DepthBias = 0;
        rasterizer_describe.DepthBiasClamp = 0.0f;
        rasterizer_describe.SlopeScaledDepthBias = 0.0f;
        rasterizer_describe.DepthClipEnable = TRUE;
        rasterizer_describe.ScissorEnable = FALSE;
        rasterizer_describe.MultisampleEnable = FALSE;
        rasterizer_describe.AntialiasedLineEnable = FALSE;

        rasterizer_describe.FrontCounterClockwise = TRUE;

        rasterizer_describe.CullMode = D3D11_CULL_NONE;
        JERCHECK(context->m_dx_device->CreateRasterizerState(
            &rasterizer_describe,
            context->m_rasterizers[
                static_cast<size_t>(
                    je_gl_shader_cull_mode_t::NONE)].ReleaseAndGetAddressOf()));
        rasterizer_describe.CullMode = D3D11_CULL_FRONT;
        JERCHECK(context->m_dx_device->CreateRasterizerState(
            &rasterizer_describe,
            context->m_rasterizers[
                static_cast<size_t>(
                    je_gl_shader_cull_mode_t::FRONT)].ReleaseAndGetAddressOf()));
        rasterizer_describe.CullMode = D3D11_CULL_BACK;
        JERCHECK(context->m_dx_device->CreateRasterizerState(
            &rasterizer_describe,
            context->m_rasterizers[
                static_cast<size_t>(
                    je_gl_shader_cull_mode_t::BACK)].ReleaseAndGetAddressOf()));

        rasterizer_describe.FrontCounterClockwise = FALSE;

        rasterizer_describe.CullMode = D3D11_CULL_NONE;
        JERCHECK(context->m_dx_device->CreateRasterizerState(
            &rasterizer_describe,
            context->m_rasterizers_r2b[
                static_cast<size_t>(
                    je_gl_shader_cull_mode_t::NONE)].ReleaseAndGetAddressOf()));
        rasterizer_describe.CullMode = D3D11_CULL_FRONT;
        JERCHECK(context->m_dx_device->CreateRasterizerState(
            &rasterizer_describe,
            context->m_rasterizers_r2b[
                static_cast<size_t>(
                    je_gl_shader_cull_mode_t::FRONT)].ReleaseAndGetAddressOf()));
        rasterizer_describe.CullMode = D3D11_CULL_BACK;
        JERCHECK(context->m_dx_device->CreateRasterizerState(
            &rasterizer_describe,
            context->m_rasterizers_r2b[
                static_cast<size_t>(
                    je_gl_shader_cull_mode_t::BACK)].ReleaseAndGetAddressOf()));
    }

    je_graphic_impl_context_t dx11_startup(je_gl_context_t* gthread, const je_gl_interface_config_t* config, bool reboot)
    {
        jegl_dx11_context* context = new jegl_dx11_context;

        context->m_interface = new glfw(reboot ? glfw::HOLD : glfw::DIRECTX11);
        context->m_interface->create_interface(config);

        int initial_framebuffer_width = 0, initial_framebuffer_height = 0;
        je_io_framebuffer_size_load(&initial_framebuffer_width, &initial_framebuffer_height);
        assert(initial_framebuffer_width > 0 && initial_framebuffer_height > 0);
        context->RESOLUTION_WIDTH = (size_t)initial_framebuffer_width;
        context->RESOLUTION_HEIGHT = (size_t)initial_framebuffer_height;

        int initial_present_width = 0, initial_present_height = 0;
        context->m_interface->get_present_size(&initial_present_width, &initial_present_height);
        assert(initial_present_width > 0 && initial_present_height > 0);

        context->m_fixed_framebuffer = config->m_framebuffer_width != 0
            && config->m_framebuffer_height != 0;
        context->m_fixed_screen_width = 0;
        context->m_fixed_screen_height = 0;

        context->WINDOWS_HANDLE =
            glfwGetWin32Window(
                static_cast<GLFWwindow*>(
                    context->m_interface->interface_handle()));

        context->m_current_target_shader = nullptr;
        context->m_current_target_framebuffer = nullptr;
        context->m_dx_context_finished = false;
        context->m_lock_resolution_for_fullscreen = false;
        context->m_pending_resize = false;
        context->MSAA_LEVEL = config->m_msaa;
        context->FPS = config->m_fps;

        if (!reboot)
        {
            jeecs::debug::log("Graphic thread (DX11) start!");
            // ...
        }

        D3D_DRIVER_TYPE dx_driver_types[] =
        {
            D3D_DRIVER_TYPE_HARDWARE,
            D3D_DRIVER_TYPE_WARP,
            D3D_DRIVER_TYPE_REFERENCE,
        };
        D3D_FEATURE_LEVEL dx_feature_levels[] =
        {
            // D3D_FEATURE_LEVEL_11_1,// Only support dx11
            D3D_FEATURE_LEVEL_11_0 };

        UINT dx_device_flag =
#ifdef NDEBUG
            0;
#else
            D3D11_CREATE_DEVICE_DEBUG;
#endif
        const size_t dx_driver_type_count = ARRAYSIZE(dx_driver_types);
        const size_t dx_feature_level_count = ARRAYSIZE(dx_feature_levels);

        D3D_FEATURE_LEVEL dx_used_feature_level;
        D3D_DRIVER_TYPE dx_used_driver_type;

        HRESULT result;

        for (size_t i = 0; i < dx_driver_type_count; i++)
        {
            dx_used_driver_type = dx_driver_types[i];
            result = D3D11CreateDevice(
                nullptr,
                dx_used_driver_type,
                nullptr,
                dx_device_flag,
                dx_feature_levels,
                dx_feature_level_count,
                D3D11_SDK_VERSION,
                context->m_dx_device.GetAddressOf(),
                &dx_used_feature_level,
                context->m_dx_context.GetAddressOf());

            if (SUCCEEDED(result))
                break;
        }

        // 如果因为系统未安装 D3D11 SDK Layers（例如未开启 "图形工具" 可选组件的 Win10）
        // 导致 D3D11_CREATE_DEVICE_DEBUG 失败，则去掉该标志后重试一次。
        if (!SUCCEEDED(result) && (dx_device_flag & D3D11_CREATE_DEVICE_DEBUG))
        {
            dx_device_flag &= ~D3D11_CREATE_DEVICE_DEBUG;
            jeecs::debug::logwarn(
                "D3D11 debug layer is not available on this system. "
                "Retrying D3D11CreateDevice without D3D11_CREATE_DEVICE_DEBUG.");

            for (size_t i = 0; i < dx_driver_type_count; i++)
            {
                dx_used_driver_type = dx_driver_types[i];
                result = D3D11CreateDevice(
                    nullptr,
                    dx_used_driver_type,
                    nullptr,
                    dx_device_flag,
                    dx_feature_levels,
                    dx_feature_level_count,
                    D3D11_SDK_VERSION,
                    context->m_dx_device.GetAddressOf(),
                    &dx_used_feature_level,
                    context->m_dx_context.GetAddressOf());

                if (SUCCEEDED(result))
                    break;
            }
        }

        if (!SUCCEEDED(result) || dx_used_feature_level != D3D_FEATURE_LEVEL_11_0)
        {
            jeecs::debug::logfatal("Failed to create dx11 device.");
            return nullptr;
        }

        //
        jegl_dx11_context::MSWRLComPtr<IDXGIDevice> dxgiDevice = nullptr;
        jegl_dx11_context::MSWRLComPtr<IDXGIAdapter> dxgiAdapter = nullptr;
        jegl_dx11_context::MSWRLComPtr<IDXGIFactory1> dxgiFactory1 = nullptr; // D3D11.0(包含DXGI1.1)的接口类

        // 为了正确创建 DXGI交换链，首先我们需要获取创建 D3D设备 的 DXGI工厂，否则会引发报错：
        // "IDXGIFactory::CreateSwapChain: This function is being called with a device from a different IDXGIFactory."
        JERCHECK(context->m_dx_device.As(&dxgiDevice));
        JERCHECK(dxgiDevice->GetAdapter(dxgiAdapter.GetAddressOf()));
        JERCHECK(dxgiAdapter->GetParent(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(dxgiFactory1.GetAddressOf())));

        // 填充DXGI_SWAP_CHAIN_DESC用以描述交换链
        DXGI_SWAP_CHAIN_DESC sd;
        ZeroMemory(&sd, sizeof(sd));
        sd.BufferDesc.Width = (UINT)initial_present_width;
        sd.BufferDesc.Height = (UINT)initial_present_height;
        sd.BufferDesc.RefreshRate.Numerator = (UINT)context->FPS;
        sd.BufferDesc.RefreshRate.Denominator = 1;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        sd.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
        sd.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;

        // 是否开启多重采样？
        UINT msaa_quality = 0;
        if (context->MSAA_LEVEL != 0)
        {
            context->m_dx_device->CheckMultisampleQualityLevels(
                DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, (UINT)context->MSAA_LEVEL, &msaa_quality);
        }

        if (msaa_quality > 0)
        {
            sd.SampleDesc.Count = (UINT)context->MSAA_LEVEL;
            sd.SampleDesc.Quality = msaa_quality - 1;
        }
        else
        {
            sd.SampleDesc.Count = 1;
            sd.SampleDesc.Quality = 0;
        }
        context->MSAA_LEVEL = (size_t)sd.SampleDesc.Count;
        context->MSAA_QUALITY = (size_t)msaa_quality;

        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.OutputWindow = context->WINDOWS_HANDLE;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        sd.Flags = 0;
        JERCHECK(dxgiFactory1->CreateSwapChain(
            context->m_dx_device.Get(), &sd, context->m_dx_swapchain.GetAddressOf()));

        // 可以禁止alt+enter全屏
        dxgiFactory1->MakeWindowAssociation(sd.OutputWindow,
            DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);

        // 设置调试对象名
        JEDX11_TRACE_DEBUG_NAME(context->m_dx_context, "JoyEngineDx11Context");
        JEDX11_TRACE_DEBUG_NAME(context->m_dx_swapchain, "JoyEngineDx11SwapChain");

        context->m_dx_context_finished = true;

        // Rasterizer states do not depend on window size, create them only once.
        dx11_create_rasterizer_states(context);

        dx11_callback_windows_size_changed(context);

        // Fullscreen?
        if (context->m_lock_resolution_for_fullscreen)
            context->m_dx_swapchain->SetFullscreenState(true, nullptr);

        jegui_init_dx11(
            gthread,
            [](je_gl_context_t*, je_gl_texture_2d_t* res)
            {
                auto* resource = static_cast<jedx11_texture*>(res->m_handle.m_ptr);
                return (uint64_t)resource->m_texture_view.Get();
            },
            [](je_gl_context_t* ctx, je_gl_shader_t* res)
            {
                auto* context = static_cast<jegl_dx11_context*>(ctx->m_graphic_impl_context);
                auto* shader = static_cast<jedx11_shader*>(res->m_handle.m_ptr);

                for (auto& sampler : shader->m_samplers)
                {
                    context->m_dx_context->VSSetSamplers(
                        sampler.m_sampler_id, 1, sampler.m_sampler.GetAddressOf());
                    context->m_dx_context->PSSetSamplers(
                        sampler.m_sampler_id, 1, sampler.m_sampler.GetAddressOf());
                }
            },
            context->m_interface->interface_handle(),
            context->m_dx_device.Get(),
            context->m_dx_context.Get(),
            reboot);

        return context;
    }
    void dx11_pre_shutdown(je_gl_context_t*, je_graphic_impl_context_t, bool)
    {
    }
    void dx11_shutdown(je_gl_context_t*, je_graphic_impl_context_t userdata, bool reboot)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(userdata);

        if (!reboot)
            jeecs::debug::log("Graphic thread (DX11) shutdown!");
       
        // 确保退出全屏模式
        if (context->m_dx_swapchain)
        {
            BOOL isFullscreen = FALSE;
            Microsoft::WRL::ComPtr<IDXGIOutput> ignoredOutput;
            if (SUCCEEDED(context->m_dx_swapchain->GetFullscreenState(&isFullscreen, ignoredOutput.GetAddressOf())) && isFullscreen)
                context->m_dx_swapchain->SetFullscreenState(FALSE, nullptr);
        }

        jegui_shutdown_dx11(reboot);

        if (context->m_dx_context)
        {
            context->m_dx_context->ClearState();
            context->m_dx_context->Flush(); // 确保所有命令完成
        }

        context->m_interface->shutdown(reboot);
        delete context->m_interface;
        delete context;

#ifndef NDEBUG
        if (!reboot)
        {
            if (auto* debug_module = GetModuleHandle("Dxgidebug.dll"))
            {
                if (auto* get_debug_interface_f =
                    reinterpret_cast<decltype(&DXGIGetDebugInterface)>(
                        GetProcAddress(debug_module, "DXGIGetDebugInterface")))
                {
                    IDXGIDebug* pDxgiDebug;
                    get_debug_interface_f(__uuidof(IDXGIDebug), (void**)&pDxgiDebug);
                    pDxgiDebug->ReportLiveObjects(DXGI_DEBUG_ALL, DXGI_DEBUG_RLO_ALL);
                }
            }
        }
#endif
    }

    je_gl_update_action_t dx11_logic_update(je_graphic_impl_context_t ctx)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        // 交换链尺寸调整可能阻塞，延后到 dx11_render_begin 执行
        const auto action = jegl_poll_frame_action(
            context->m_interface, [context] { context->m_pending_resize = true; });

        jegui_logic_dx11();
        return action;
    }

    je_gl_update_action_t dx11_render_begin(
        je_graphic_impl_context_t ctx, je_gl_update_action_t action)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        context->m_current_target_framebuffer = nullptr;
        context->m_current_target_shader = nullptr;

        if (context->m_pending_resize)
        {
            context->m_pending_resize = false;
            dx11_callback_windows_size_changed(context);
        }
        return action;
    }

    je_gl_update_action_t dx11_render_end(
        je_graphic_impl_context_t ctx, je_gl_update_action_t action)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        if (action != je_gl_update_action_t::JE_GL_UPDATE_CONTINUE)
            return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;

        // 回到屏幕目标（固定分辨率模式下为固定离屏目标）
        context->m_current_target_framebuffer = nullptr;
        if (context->m_fixed_framebuffer)
        {
            dx11_ensure_fixed_screen_target(context);
            context->m_dx_context->OMSetRenderTargets(1,
                context->m_dx_fixed_screen_rtv.GetAddressOf(),
                context->m_dx_fixed_screen_depth_view.Get());
        }
        else
        {
            context->m_dx_context->OMSetRenderTargets(1,
                context->m_dx_main_renderer_target_view.GetAddressOf(),
                context->m_dx_main_renderer_target_depth_view.Get());
        }

        jegui_render_dx11();
        return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;
    }

    je_gl_update_action_t dx11_present(
        je_graphic_impl_context_t ctx, je_gl_update_action_t action)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        if (action != je_gl_update_action_t::JE_GL_UPDATE_CONTINUE)
            return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;

        if (context->m_fixed_framebuffer)
        {
            dx11_ensure_fixed_screen_target(context);

            // 把固定分辨率画面线性缩放铺满交换链后备缓冲区（暂不做宽高比适配/黑边）
            jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> back_buffer;
            JERCHECK(context->m_dx_swapchain->GetBuffer(
                0, __uuidof(ID3D11Texture2D),
                reinterpret_cast<void**>(back_buffer.GetAddressOf())));

            D3D11_TEXTURE2D_DESC back_buffer_desc;
            back_buffer->GetDesc(&back_buffer_desc);

            ID3D11RenderTargetView* back_buffer_rtv =
                context->m_dx_main_renderer_target_view.Get();
            context->m_dx_context->OMSetRenderTargets(
                1, &back_buffer_rtv, nullptr);

            const float clear_color[4] = { 0.f, 0.f, 0.f, 1.f };
            context->m_dx_context->ClearRenderTargetView(
                back_buffer_rtv, clear_color);

            D3D11_VIEWPORT viewport = {};
            viewport.Width = (float)back_buffer_desc.Width;
            viewport.Height = (float)back_buffer_desc.Height;
            viewport.MinDepth = 0.0f;
            viewport.MaxDepth = 1.0f;
            context->m_dx_context->RSSetViewports(1, &viewport);

            context->m_dx_context->IASetInputLayout(nullptr);
            context->m_dx_context->IASetPrimitiveTopology(
                D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->m_dx_context->VSSetShader(
                context->m_dx_present_vertex_shader.Get(), nullptr, 0);
            context->m_dx_context->PSSetShader(
                context->m_dx_present_pixel_shader.Get(), nullptr, 0);
            context->m_dx_context->GSSetShader(nullptr, nullptr, 0);
            context->m_dx_context->HSSetShader(nullptr, nullptr, 0);
            context->m_dx_context->DSSetShader(nullptr, nullptr, 0);
            context->m_dx_context->CSSetShader(nullptr, nullptr, 0);

            context->m_dx_context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
            context->m_dx_context->OMSetDepthStencilState(
                context->m_dx_present_depth_state.Get(), 0);
            context->m_dx_context->RSSetState(
                context->m_dx_present_rasterizer.Get());

            ID3D11ShaderResourceView* source_srv =
                context->m_dx_fixed_screen_srv.Get();
            context->m_dx_context->PSSetShaderResources(0, 1, &source_srv);
            context->m_dx_context->PSSetSamplers(
                0, 1, context->m_dx_present_sampler.GetAddressOf());

            context->m_dx_context->Draw(3, 0);

            ID3D11ShaderResourceView* null_srv = nullptr;
            context->m_dx_context->PSSetShaderResources(0, 1, &null_srv);
        }

        JERCHECK(context->m_dx_swapchain->Present(context->FPS == 0 ? 1 : 0, 0));
        return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;
    }

    struct dx11_resource_shader_blob
    {
        jegl_dx11_context::MSWRLComPtr<ID3D11InputLayout> m_vao;
        jegl_dx11_context::MSWRLComPtr<ID3D11VertexShader> m_vertex;
        jegl_dx11_context::MSWRLComPtr<ID3D11PixelShader> m_fragment;

        jegl_dx11_context::MSWRLComPtr<ID3D11RasterizerState> m_rasterizer;
        jegl_dx11_context::MSWRLComPtr<ID3D11RasterizerState> m_rasterizer_r2b;
        jegl_dx11_context::MSWRLComPtr<ID3D11DepthStencilState> m_depth;
        jegl_dx11_context::MSWRLComPtr<ID3D11BlendState> m_blend;

        std::vector<jedx11_shader::sampler_structs> m_samplers;
        std::unordered_map<std::string, uint32_t> m_uniform_locations;

        size_t m_uniform_size;

        uint32_t get_built_in_location(const std::string& name) const
        {
            auto fnd = m_uniform_locations.find(name);
            if (fnd != m_uniform_locations.end())
                return fnd->second;

            return jeecs::graphic::INVALID_UNIFORM_LOCATION;
        }
    };

    je_gl_resource_blob_t dx11_shader_create_blob(
        je_graphic_impl_context_t ctx,
        je_gl_shader_t* shader)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        bool shader_load_failed = false;

        dx11_resource_shader_blob* blob = new dx11_resource_shader_blob;
        std::string error_informations;
        ID3DBlob* error_blob = nullptr;

        jegl_dx11_context::MSWRLComPtr<ID3DBlob> vertex_blob;
        jegl_dx11_context::MSWRLComPtr<ID3DBlob> fragment_blob;

        std::string string_path =
            shader->m_handle.m_path_may_null_if_builtin != nullptr
            ? shader->m_handle.m_path_may_null_if_builtin
            : "__joyengine_builtin_vshader" + std::to_string((intptr_t)shader) + "__";

        auto compile_result = D3DCompile(
            shader->m_vertex_hlsl_src,
            strlen(shader->m_vertex_hlsl_src),
            (string_path + ".vhlsl").c_str(),
            nullptr,
            D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "vertex_main",
            "vs_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS
#ifdef _DEBUG
            // 设置 D3DCOMPILE_DEBUG 标志用于获取着色器调试信息。该标志可以提升调试体验，
            // 但仍然允许着色器进行优化操作
            | D3DCOMPILE_DEBUG
            // 在Debug环境下禁用优化以避免出现一些不合理的情况
            | D3DCOMPILE_SKIP_OPTIMIZATION
#endif
            ,
            0,
            vertex_blob.GetAddressOf(),
            &error_blob);

        if (FAILED(compile_result))
        {
            shader_load_failed = true;
            error_informations += "In vertex shader: \n";
            if (error_blob != nullptr)
            {
                error_informations += static_cast<const char*>(error_blob->GetBufferPointer());
                error_blob->Release();
                error_blob = nullptr;
            }
            else
                error_informations += "Unknown vertex shader failed.";
        }
        else
        {
            UINT layout_begin_offset = 0;

            std::vector<D3D11_INPUT_ELEMENT_DESC> vertex_in_layout(
                shader->m_vertex_in_count);

            // VIN
            size_t INT_COUNT = 0;
            size_t FLOAT_COUNT = 0;
            size_t FLOAT2_COUNT = 0;
            size_t FLOAT3_4_COUNT = 0;

            for (size_t i = 0; i < shader->m_vertex_in_count; ++i)
            {
                auto& vlayout = vertex_in_layout[i];

                vlayout.InputSlot = 0;
                vlayout.AlignedByteOffset = layout_begin_offset;
                vlayout.InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
                vlayout.InstanceDataStepRate = 0;

                switch (shader->m_vertex_in[i])
                {
                case JE_GL_SHADER_UNIFORM_TYPE_INT:
                    vlayout.SemanticIndex = INT_COUNT++;
                    vlayout.SemanticName = "BLENDINDICES";
                    vlayout.Format = DXGI_FORMAT_R32_SINT;
                    layout_begin_offset += 4;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT2:
                    vlayout.SemanticIndex = INT_COUNT++;
                    vlayout.SemanticName = "BLENDINDICES";
                    vlayout.Format = DXGI_FORMAT_R32G32_SINT;
                    layout_begin_offset += 8;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT3:
                    vlayout.SemanticIndex = INT_COUNT++;
                    vlayout.SemanticName = "BLENDINDICES";
                    vlayout.Format = DXGI_FORMAT_R32G32B32_SINT;
                    layout_begin_offset += 12;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT4:
                    vlayout.SemanticIndex = INT_COUNT++;
                    vlayout.SemanticName = "BLENDINDICES";
                    vlayout.Format = DXGI_FORMAT_R32G32B32A32_SINT;
                    layout_begin_offset += 16;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT:
                    vlayout.SemanticIndex = FLOAT_COUNT++;
                    vlayout.SemanticName = "BLENDWEIGHT";
                    vlayout.Format = DXGI_FORMAT_R32_FLOAT;
                    layout_begin_offset += 4;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT2:
                    vlayout.SemanticIndex = FLOAT2_COUNT++;
                    vlayout.SemanticName = "TEXCOORD";
                    vlayout.Format = DXGI_FORMAT_R32G32_FLOAT;
                    layout_begin_offset += 8;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT3:
                {
                    vlayout.SemanticIndex = FLOAT3_4_COUNT++;
                    if (vlayout.SemanticIndex == 0)
                        vlayout.SemanticName = "POSITION";
                    else if (vlayout.SemanticIndex == 1)
                    {
                        vlayout.SemanticIndex = 0;
                        vlayout.SemanticName = "NORMAL";
                    }
                    else if (vlayout.SemanticIndex == 2)
                    {
                        vlayout.SemanticIndex = 0;
                        vlayout.SemanticName = "TANGENT";
                    }
                    else
                    {
                        vlayout.SemanticIndex -= 3;
                        vlayout.SemanticName = "COLOR";
                    }
                    vlayout.Format = DXGI_FORMAT_R32G32B32_FLOAT;
                    layout_begin_offset += 12;
                    break;
                }
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT4:
                {
                    vlayout.SemanticIndex = FLOAT3_4_COUNT++;
                    if (vlayout.SemanticIndex == 0)
                        vlayout.SemanticName = "POSITION";
                    else if (vlayout.SemanticIndex == 1)
                    {
                        vlayout.SemanticIndex = 0;
                        vlayout.SemanticName = "NORMAL";
                    }
                    else if (vlayout.SemanticIndex == 2)
                    {
                        vlayout.SemanticIndex = 0;
                        vlayout.SemanticName = "TANGENT";
                    }
                    else
                    {
                        vlayout.SemanticIndex -= 3;
                        vlayout.SemanticName = "COLOR";
                    }
                    vlayout.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
                    layout_begin_offset += 16;
                    break;
                }
                default:
                    abort();
                }
            }
            JERCHECK(context->m_dx_device->CreateInputLayout(
                vertex_in_layout.data(),
                vertex_in_layout.size(),
                vertex_blob->GetBufferPointer(),
                vertex_blob->GetBufferSize(),
                blob->m_vao.GetAddressOf()));
            JEDX11_TRACE_DEBUG_NAME(blob->m_vao, string_path + "_Vao");
        }

        compile_result = D3DCompile(
            shader->m_fragment_hlsl_src,
            strlen(shader->m_fragment_hlsl_src),
            (string_path + ".fhlsl").c_str(),
            nullptr,
            D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "fragment_main",
            "ps_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS
#ifdef _DEBUG
            // 设置 D3DCOMPILE_DEBUG 标志用于获取着色器调试信息。该标志可以提升调试体验，
            // 但仍然允许着色器进行优化操作
            | D3DCOMPILE_DEBUG
            // 在Debug环境下禁用优化以避免出现一些不合理的情况
            | D3DCOMPILE_SKIP_OPTIMIZATION
#endif
            ,
            0,
            fragment_blob.GetAddressOf(),
            &error_blob);

        if (FAILED(compile_result))
        {
            shader_load_failed = true;
            error_informations += "In fragment shader: \n";
            if (error_blob != nullptr)
            {
                error_informations += static_cast<const char*>(error_blob->GetBufferPointer());
                error_blob->Release();
                error_blob = nullptr;
            }
            else
                error_informations += "Unknown fragment shader failed.";
        }

        // Generate uniform locations here.
        if (shader_load_failed)
        {
            delete blob;
            jeecs::debug::logerr("Some error happend when tring compile shader %p, please check.\n %s",
                shader, error_informations.c_str());
        }
        else
        {
            JERCHECK(context->m_dx_device->CreateVertexShader(
                vertex_blob->GetBufferPointer(),
                vertex_blob->GetBufferSize(),
                nullptr,
                blob->m_vertex.GetAddressOf()));

            JERCHECK(context->m_dx_device->CreatePixelShader(
                fragment_blob->GetBufferPointer(),
                fragment_blob->GetBufferSize(),
                nullptr,
                blob->m_fragment.GetAddressOf()));

            uint32_t last_elem_end_place = 0;
            constexpr size_t DX11_ALLIGN_BASE = 16; // 128bit allign in dx11

            auto* uniforms = shader->m_custom_uniforms;
            while (uniforms != nullptr)
            {
                size_t unit_size = 0;
                switch (uniforms->m_uniform_type)
                {
                case JE_GL_SHADER_UNIFORM_TYPE_INT:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT:
                    unit_size = 4;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT2:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT2:
                    unit_size = 8;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT3:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT3:
                    unit_size = 12;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_INT4:
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT4:
                    unit_size = 16;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT2X2:
                    unit_size = 16;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT3X3:
                    unit_size = 48;
                    break;
                case JE_GL_SHADER_UNIFORM_TYPE_FLOAT4X4:
                    unit_size = 64;
                    break;
                default:
                    unit_size = 0;
                    break;
                }

                if (unit_size != 0)
                {
                    auto next_edge = last_elem_end_place / DX11_ALLIGN_BASE * DX11_ALLIGN_BASE + DX11_ALLIGN_BASE;

                    if (last_elem_end_place + std::min((size_t)16, unit_size) > next_edge)
                        last_elem_end_place = next_edge;

                    blob->m_uniform_locations[uniforms->m_name] = last_elem_end_place;

                    last_elem_end_place += unit_size;
                }
                uniforms = uniforms->m_next;
            }

            if (last_elem_end_place % DX11_ALLIGN_BASE != 0)
                last_elem_end_place = last_elem_end_place / DX11_ALLIGN_BASE * DX11_ALLIGN_BASE + DX11_ALLIGN_BASE;

            blob->m_uniform_size = last_elem_end_place;

            blob->m_rasterizer = context->m_rasterizers[
                static_cast<size_t>(shader->m_cull_mode)];
            blob->m_rasterizer_r2b = context->m_rasterizers_r2b[
                static_cast<size_t>(shader->m_cull_mode)];

            D3D11_DEPTH_STENCIL_DESC depth_describe;
            depth_describe.DepthEnable = TRUE;
            switch (shader->m_depth_test)
            {
            case je_gl_shader_depth_test_method_t::NEVER:
                depth_describe.DepthFunc = D3D11_COMPARISON_NEVER;
                break;
            case je_gl_shader_depth_test_method_t::LESS: /* DEFAULT */
                depth_describe.DepthFunc = D3D11_COMPARISON_LESS;
                break;
            case je_gl_shader_depth_test_method_t::EQUAL:
                depth_describe.DepthFunc = D3D11_COMPARISON_EQUAL;
                break;
            case je_gl_shader_depth_test_method_t::LESS_EQUAL:
                depth_describe.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
                break;
            case je_gl_shader_depth_test_method_t::GREATER:
                depth_describe.DepthFunc = D3D11_COMPARISON_GREATER;
                break;
            case je_gl_shader_depth_test_method_t::NOT_EQUAL:
                depth_describe.DepthFunc = D3D11_COMPARISON_NOT_EQUAL;
                break;
            case je_gl_shader_depth_test_method_t::GREATER_EQUAL:
                depth_describe.DepthFunc = D3D11_COMPARISON_GREATER_EQUAL;
                break;
            case je_gl_shader_depth_test_method_t::ALWAYS:
                depth_describe.DepthFunc = D3D11_COMPARISON_ALWAYS;
                break;
            }
            switch (shader->m_depth_mask)
            {
            case je_gl_shader_depth_mask_method_t::ENABLE:
                depth_describe.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
                break;
            case je_gl_shader_depth_mask_method_t::DISABLE:
                depth_describe.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
                break;
            }
            depth_describe.StencilEnable = FALSE;
            depth_describe.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
            depth_describe.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
            depth_describe.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
            depth_describe.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
            depth_describe.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
            depth_describe.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
            depth_describe.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
            depth_describe.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
            depth_describe.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
            depth_describe.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
            JERCHECK(context->m_dx_device->CreateDepthStencilState(
                &depth_describe, blob->m_depth.GetAddressOf()));

            JEDX11_TRACE_DEBUG_NAME(blob->m_depth,
                string_path + "_DepthStencilState");

            D3D11_BLEND_DESC blend_describe = {};
            blend_describe.AlphaToCoverageEnable = FALSE;
            // OpenGL咋没这么牛逼的选项呢…… 只能含泪关掉
            blend_describe.IndependentBlendEnable = FALSE;

            blend_describe.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            if (shader->m_blend_equation == je_gl_shader_blend_equation_t::DISABLED)
                blend_describe.RenderTarget[0].BlendEnable = FALSE;
            else
            {
                blend_describe.RenderTarget[0].BlendEnable = TRUE;

                auto parse_dx11_enum_blend_method = [](je_gl_shader_blend_method_t method)
                    {
                        switch (method)
                        {
                        case je_gl_shader_blend_method_t::ZERO:
                            return D3D11_BLEND_ZERO;
                        case je_gl_shader_blend_method_t::ONE:
                            return D3D11_BLEND_ONE;
                        case je_gl_shader_blend_method_t::SRC_COLOR:
                            return D3D11_BLEND_SRC_COLOR;
                        case je_gl_shader_blend_method_t::SRC_ALPHA:
                            return D3D11_BLEND_SRC_ALPHA;
                        case je_gl_shader_blend_method_t::ONE_MINUS_SRC_ALPHA:
                            return D3D11_BLEND_INV_SRC_ALPHA;
                        case je_gl_shader_blend_method_t::ONE_MINUS_SRC_COLOR:
                            return D3D11_BLEND_INV_SRC_COLOR;
                        case je_gl_shader_blend_method_t::DST_COLOR:
                            return D3D11_BLEND_DEST_COLOR;
                        case je_gl_shader_blend_method_t::DST_ALPHA:
                            return D3D11_BLEND_DEST_ALPHA;
                        case je_gl_shader_blend_method_t::ONE_MINUS_DST_ALPHA:
                            return D3D11_BLEND_INV_DEST_ALPHA;
                        case je_gl_shader_blend_method_t::ONE_MINUS_DST_COLOR:
                            return D3D11_BLEND_INV_DEST_COLOR;
                        default:
                            jeecs::debug::logerr("Invalid blend src method.");
                            return D3D11_BLEND_ONE;
                        }
                    };
                auto parse_dx11_enum_blend_equation = [](je_gl_shader_blend_equation_t eq)
                    {
                        switch (eq)
                        {
                        case je_gl_shader_blend_equation_t::ADD:
                            return D3D11_BLEND_OP_ADD;
                        case je_gl_shader_blend_equation_t::SUBTRACT:
                            return D3D11_BLEND_OP_SUBTRACT;
                        case je_gl_shader_blend_equation_t::REVERSE_SUBTRACT:
                            return D3D11_BLEND_OP_REV_SUBTRACT;
                        case je_gl_shader_blend_equation_t::MIN:
                            return D3D11_BLEND_OP_MIN;
                        case je_gl_shader_blend_equation_t::MAX:
                            return D3D11_BLEND_OP_MAX;
                        default:
                            jeecs::debug::logerr("Invalid blend equation.");
                            return D3D11_BLEND_OP_ADD;
                        }
                    };

                blend_describe.RenderTarget[0].BlendOp
                    = blend_describe.RenderTarget[0].BlendOpAlpha
                    = parse_dx11_enum_blend_equation(
                        shader->m_blend_equation);

                blend_describe.RenderTarget[0].SrcBlend
                    = blend_describe.RenderTarget[0].SrcBlendAlpha
                    = parse_dx11_enum_blend_method(shader->m_blend_src_mode);
                blend_describe.RenderTarget[0].DestBlend
                    = blend_describe.RenderTarget[0].DestBlendAlpha
                    = parse_dx11_enum_blend_method(shader->m_blend_dst_mode);
            }
            JERCHECK(context->m_dx_device->CreateBlendState(
                &blend_describe, blob->m_blend.GetAddressOf()));

            JEDX11_TRACE_DEBUG_NAME(blob->m_blend,
                string_path + "_BlendState");

            blob->m_samplers.resize(shader->m_sampler_count);
            for (size_t i = 0; i < shader->m_sampler_count; ++i)
            {
                auto& dxsampler = blob->m_samplers[i];
                auto& sampler = shader->m_sampler_methods[i];
                dxsampler.m_sampler_id = sampler.m_sampler_id;

                D3D11_SAMPLER_DESC sampler_describe;

                sampler_describe.MipLODBias = 0.0f;
                sampler_describe.MaxAnisotropy = 0;
                sampler_describe.BorderColor[0] = 0.0f;
                sampler_describe.BorderColor[1] = 0.0f;
                sampler_describe.BorderColor[2] = 0.0f;
                sampler_describe.BorderColor[3] = 0.0f;

                // Apply fliter setting
                if (sampler.m_min == JE_GL_SHADER_FILTER_MODE_LINEAR)
                {
                    if (sampler.m_mag == JE_GL_SHADER_FILTER_MODE_LINEAR)
                    {
                        if (sampler.m_mip == JE_GL_SHADER_FILTER_MODE_LINEAR)
                            sampler_describe.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
                        else
                            sampler_describe.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
                    }
                    else
                    {
                        if (sampler.m_mip == JE_GL_SHADER_FILTER_MODE_LINEAR)
                            sampler_describe.Filter = D3D11_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR;
                        else
                            sampler_describe.Filter = D3D11_FILTER_MIN_LINEAR_MAG_MIP_POINT;
                    }
                }
                else
                {
                    if (sampler.m_mag == JE_GL_SHADER_FILTER_MODE_LINEAR)
                    {
                        if (sampler.m_mip == JE_GL_SHADER_FILTER_MODE_LINEAR)
                            sampler_describe.Filter = D3D11_FILTER_MIN_POINT_MAG_MIP_LINEAR;
                        else
                            sampler_describe.Filter = D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT;
                    }
                    else
                    {
                        if (sampler.m_mip == JE_GL_SHADER_FILTER_MODE_LINEAR)
                            sampler_describe.Filter = D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR;
                        else
                            sampler_describe.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
                    }
                }

                if (sampler.m_uwrap == JE_GL_SHADER_WRAP_MODE_CLAMP)
                    sampler_describe.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
                else
                    sampler_describe.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;

                if (sampler.m_vwrap == JE_GL_SHADER_WRAP_MODE_CLAMP)
                    sampler_describe.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
                else
                    sampler_describe.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;

                sampler_describe.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
                sampler_describe.ComparisonFunc = D3D11_COMPARISON_NEVER;
                sampler_describe.MinLOD = 0;
                sampler_describe.MaxLOD = D3D11_FLOAT32_MAX;
                JERCHECK(context->m_dx_device->CreateSamplerState(
                    &sampler_describe,
                    dxsampler.m_sampler.GetAddressOf()));
            }
            return blob;
        }

        return nullptr;
    }
    void dx11_shader_close_blob(
        je_graphic_impl_context_t ctx,
        je_gl_resource_blob_t blob)
    {
        delete static_cast<dx11_resource_shader_blob*>(blob);
    }

    template<typename TexT>
    je_gl_resource_blob_t dx11_texture_create_blob(
        je_graphic_impl_context_t,
        TexT*)
    {
        return nullptr;
    }
    void dx11_texture_close_blob(
        je_graphic_impl_context_t,
        je_gl_resource_blob_t)
    {
        // No need to do anything.
    }

    je_gl_resource_blob_t dx11_vertex_create_blob(
        je_graphic_impl_context_t,
        je_gl_vertex_t*)
    {
        return nullptr;
    }
    void dx11_vertex_close_blob(
        je_graphic_impl_context_t,
        je_gl_resource_blob_t)
    {
        // No need to do anything.
    }

    void dx11_shader_init(
        je_graphic_impl_context_t ctx,
        je_gl_resource_blob_t blob,
        je_gl_shader_t* shader)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);
        if (blob != nullptr)
        {
            auto* shader_blob =
                static_cast<dx11_resource_shader_blob*>(blob);

            jedx11_shader* jedx11_shader_res = new jedx11_shader;

            auto& builtin_uniforms = shader->m_builtin_uniforms;

            builtin_uniforms.m_builtin_uniform_ndc_scale =
                shader_blob->get_built_in_location("JE_NDC_SCALE");
            jedx11_shader_res->m_ndc_scale_uniform_id =
                builtin_uniforms.m_builtin_uniform_ndc_scale;

            builtin_uniforms.m_builtin_uniform_m =
                shader_blob->get_built_in_location("JE_M");
            builtin_uniforms.m_builtin_uniform_mv =
                shader_blob->get_built_in_location("JE_MV");
            builtin_uniforms.m_builtin_uniform_mvp =
                shader_blob->get_built_in_location("JE_MVP");

            builtin_uniforms.m_builtin_uniform_tiling =
                shader_blob->get_built_in_location("JE_UV_TILING");
            builtin_uniforms.m_builtin_uniform_offset =
                shader_blob->get_built_in_location("JE_UV_OFFSET");

            builtin_uniforms.m_builtin_uniform_light2d_resolution =
                shader_blob->get_built_in_location("JE_LIGHT2D_RESOLUTION");
            builtin_uniforms.m_builtin_uniform_light2d_decay =
                shader_blob->get_built_in_location("JE_LIGHT2D_DECAY");
            builtin_uniforms.m_builtin_uniform_shadow_ellipse =
                shader_blob->get_built_in_location("JE_SHADOW_ELLIPSE");

            // ATTENTION: 注意，以下参数特殊shader可能挪作他用
            builtin_uniforms.m_builtin_uniform_local_scale =
                shader_blob->get_built_in_location("JE_LOCAL_SCALE");
            builtin_uniforms.m_builtin_uniform_color =
                shader_blob->get_built_in_location("JE_COLOR");

            auto* uniforms = shader->m_custom_uniforms;
            while (uniforms != nullptr)
            {
                uniforms->m_index = shader_blob->get_built_in_location(uniforms->m_name);
                uniforms = uniforms->m_next;
            }

            jedx11_shader_res->m_uniform_buffer_size = shader_blob->m_uniform_size;
            if (jedx11_shader_res->m_uniform_buffer_size != 0)
            {
                D3D11_BUFFER_DESC const_buffer_describe;

                const_buffer_describe.ByteWidth = (UINT)jedx11_shader_res->m_uniform_buffer_size;
                const_buffer_describe.Usage = D3D11_USAGE_DYNAMIC;
                const_buffer_describe.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
                const_buffer_describe.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                const_buffer_describe.MiscFlags = 0;
                const_buffer_describe.StructureByteStride = 0;

                // 新建常量缓冲区，不使用初始数据
                JERCHECK(context->m_dx_device->CreateBuffer(
                    &const_buffer_describe, nullptr,
                    jedx11_shader_res->m_uniforms.GetAddressOf()));
            }

            jedx11_shader_res->m_vao = shader_blob->m_vao;
            jedx11_shader_res->m_vertex = shader_blob->m_vertex;
            jedx11_shader_res->m_fragment = shader_blob->m_fragment;

            jedx11_shader_res->m_rasterizer = shader_blob->m_rasterizer;
            jedx11_shader_res->m_rasterizer_r2b = shader_blob->m_rasterizer_r2b;
            jedx11_shader_res->m_depth = shader_blob->m_depth;
            jedx11_shader_res->m_blend = shader_blob->m_blend;

            jedx11_shader_res->m_samplers = shader_blob->m_samplers;

            shader->m_handle.m_ptr = jedx11_shader_res;
        }
        else
        {
            shader->m_handle.m_ptr = nullptr;
        }
    }
    void dx11_shader_update(
        je_graphic_impl_context_t,
        je_gl_shader_t*)
    {
        // No need to do anything.
    }
    void dx11_shader_close(
        je_graphic_impl_context_t,
        je_gl_shader_t* shader)
    {
        auto* dx11_shader = static_cast<jedx11_shader*>(shader->m_handle.m_ptr);
        if (dx11_shader != nullptr)
            delete dx11_shader;
    }

    template<typename TexT>
    static DXGI_FORMAT _dx11_pick_texture_format(const TexT* resource)
    {
        const bool float16 =
            0 != (resource->m_format & JE_GL_TEXTURE_FORMAT_FLOAT16);
        const bool srgb =
            0 != (resource->m_format & JE_GL_TEXTURE_FORMAT_SRGB);

        switch (resource->m_format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK)
        {
        case JE_GL_TEXTURE_FORMAT_MONO:
            return float16 ? DXGI_FORMAT_R16_FLOAT : DXGI_FORMAT_R8_UNORM;
        case JE_GL_TEXTURE_FORMAT_RGBA:
            return float16
                ? DXGI_FORMAT_R16G16B16A16_FLOAT
                : (srgb
                    ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
                    : DXGI_FORMAT_R8G8B8A8_UNORM);
        default:
            return DXGI_FORMAT_UNKNOWN;
        }
    }

    template<typename TexT>
    jedx11_texture* dx11_create_texture_instance(jegl_dx11_context* context, TexT* resource)
    {
        constexpr bool is_3d = std::is_same_v<TexT, je_gl_texture_3d_t>;
        constexpr bool is_array = std::is_same_v<TexT, je_gl_texture_array_t>;
        constexpr bool is_cube = std::is_same_v<TexT, je_gl_texture_cube_t>;
        constexpr bool is_msaa = std::is_same_v<TexT, je_gl_texture_msaa_t>;

        const bool is_framebuf =
            0 != (resource->m_format & JE_GL_TEXTURE_FORMAT_FRAMEBUF);
        const bool is_depth =
            0 != (resource->m_format & JE_GL_TEXTURE_FORMAT_DEPTH);

        DXGI_FORMAT texture_format = _dx11_pick_texture_format(resource);

        // 纹理统一使用 DEFAULT usage：区段上传通过 UpdateSubresource 完成，
        // 由驱动负责与仍在执行的帧同步（渲染目标附件同样要求 DEFAULT）。
        const D3D11_USAGE usage = D3D11_USAGE_DEFAULT;
        const UINT cpu_access = 0;

        jedx11_texture* jedx11_texture_res = new jedx11_texture;

        UINT bind_flags = D3D11_BIND_SHADER_RESOURCE;
        UINT misc_flags = 0;
        UINT sample_count = 1;

        if constexpr (is_cube)
            misc_flags |= D3D11_RESOURCE_MISC_TEXTURECUBE;
        if constexpr (is_msaa)
            sample_count = (UINT)resource->m_samples;

        if (is_depth)
        {
            texture_format = DXGI_FORMAT_R24G8_TYPELESS;
            bind_flags |= D3D11_BIND_DEPTH_STENCIL;
        }
        else if (is_framebuf)
        {
            bind_flags |= D3D11_BIND_RENDER_TARGET;
        }

        D3D11_SUBRESOURCE_DATA texture_sub_data;
        D3D11_SUBRESOURCE_DATA* texture_sub_data_ptr = nullptr;
        // 2D 数组/立方体贴图的初始数据要求每个数组切片一个条目
        //（子资源数 = MipLevels × ArraySize）；SysMemSlicePitch 仅适用
        // 于 3D 纹理。漏配会让运行时越界读取条目数组导致崩溃。
        std::vector<D3D11_SUBRESOURCE_DATA> texture_sub_data_array;

        if (resource->m_initial_pixels != nullptr)
        {
            const UINT bytes_per_row =
                (UINT)resource->m_width
                * ((UINT)resource->m_format
                    & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK)
                * ((resource->m_format & JE_GL_TEXTURE_FORMAT_FLOAT16) ? 2 : 1);
            const UINT bytes_per_slice = bytes_per_row * (UINT)resource->m_height;

            if constexpr (is_array || is_cube)
            {
                UINT slice_count = 0;
                if constexpr (is_array)
                    slice_count = (UINT)resource->m_layers;
                else
                    slice_count = 6;
                texture_sub_data_array.resize(slice_count);
                for (UINT s = 0; s < slice_count; ++s)
                {
                    texture_sub_data_array[s].pSysMem =
                        resource->m_initial_pixels + (size_t)s * bytes_per_slice;
                    texture_sub_data_array[s].SysMemPitch = bytes_per_row;
                    texture_sub_data_array[s].SysMemSlicePitch = 0;
                }
                texture_sub_data_ptr = texture_sub_data_array.data();
            }
            else
            {
                texture_sub_data.pSysMem = resource->m_initial_pixels;
                texture_sub_data.SysMemPitch = bytes_per_row;
                texture_sub_data.SysMemSlicePitch =
                    is_3d ? bytes_per_slice : 0u;
                texture_sub_data_ptr = &texture_sub_data;
            }
        }

        assert(DXGI_FORMAT_UNKNOWN != texture_format);

        if constexpr (is_3d)
        {
            D3D11_TEXTURE3D_DESC texture_describe;
            texture_describe.Width = (UINT)resource->m_width;
            texture_describe.Height = (UINT)resource->m_height;
            texture_describe.Depth = (UINT)resource->m_depth;
            texture_describe.MipLevels = 1;
            texture_describe.Format = texture_format;
            texture_describe.Usage = usage;
            texture_describe.BindFlags = bind_flags;
            texture_describe.CPUAccessFlags = cpu_access;
            texture_describe.MiscFlags = misc_flags;

            JERCHECK(context->m_dx_device->CreateTexture3D(
                &texture_describe, texture_sub_data_ptr,
                jedx11_texture_res->m_texture_3d.GetAddressOf()));
        }
        else
        {
            D3D11_TEXTURE2D_DESC texture_describe;
            texture_describe.Width = (UINT)resource->m_width;
            texture_describe.Height = (UINT)resource->m_height;
            texture_describe.MipLevels = 1;

            if constexpr (is_array)
                texture_describe.ArraySize = (UINT)resource->m_layers;
            else if constexpr (is_cube)
                texture_describe.ArraySize = 6;
            else
                texture_describe.ArraySize = 1;

            texture_describe.Format = texture_format;
            texture_describe.SampleDesc.Count = sample_count;
            texture_describe.SampleDesc.Quality = 0;
            texture_describe.Usage = usage;
            texture_describe.BindFlags = bind_flags;
            texture_describe.CPUAccessFlags = cpu_access;
            texture_describe.MiscFlags = misc_flags;

            JERCHECK(context->m_dx_device->CreateTexture2D(
                &texture_describe, texture_sub_data_ptr,
                jedx11_texture_res->m_texture.GetAddressOf()));
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC texture_shader_view_describe;
        texture_shader_view_describe.Format = is_depth
            ? DXGI_FORMAT_R24_UNORM_X8_TYPELESS
            : texture_format;

        if constexpr (is_3d)
        {
            texture_shader_view_describe.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
            texture_shader_view_describe.Texture3D.MostDetailedMip = 0;
            texture_shader_view_describe.Texture3D.MipLevels = 1;
        }
        else if constexpr (is_array)
        {
            texture_shader_view_describe.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            texture_shader_view_describe.Texture2DArray.MostDetailedMip = 0;
            texture_shader_view_describe.Texture2DArray.MipLevels = 1;
            texture_shader_view_describe.Texture2DArray.FirstArraySlice = 0;
            texture_shader_view_describe.Texture2DArray.ArraySize = (UINT)resource->m_layers;
        }
        else if constexpr (is_cube)
        {
            texture_shader_view_describe.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
            texture_shader_view_describe.TextureCube.MostDetailedMip = 0;
            texture_shader_view_describe.TextureCube.MipLevels = 1;
        }
        else if constexpr (is_msaa)
        {
            texture_shader_view_describe.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        }
        else
        {
            texture_shader_view_describe.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            texture_shader_view_describe.Texture2D.MipLevels = 1;
            texture_shader_view_describe.Texture2D.MostDetailedMip = 0;
        }

        assert(DXGI_FORMAT_UNKNOWN != texture_shader_view_describe.Format);

        JERCHECK(context->m_dx_device->CreateShaderResourceView(
            jedx11_texture_res->texture_resource(),
            &texture_shader_view_describe,
            jedx11_texture_res->m_texture_view.GetAddressOf()));

        JEDX11_TRACE_DEBUG_NAME(jedx11_texture_res->m_texture_view,
            std::string(
                resource->m_handle.m_path_may_null_if_builtin != nullptr
                ? resource->m_handle.m_path_may_null_if_builtin
                : "_builtin_texture_") + "_View");

        // 无创建期像素的渲染目标纹理内容未定义：与 Metal 后端一致，创建即清屏
        //（黑 α1 / 深度 1.0），保证被采样前内容有定义（如编辑器视口 resize 后，
        // GUI 同帧先于相机 pass 采样新附件）。清屏通过临时视图完成，不改动
        // 当前绑定的渲染目标。
        if (resource->m_initial_pixels == nullptr && (is_depth || is_framebuf))
        {
            if (is_depth)
            {
                D3D11_DEPTH_STENCIL_VIEW_DESC depth_view_describe;
                depth_view_describe.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
                depth_view_describe.ViewDimension = is_msaa
                    ? D3D11_DSV_DIMENSION_TEXTURE2DMS
                    : D3D11_DSV_DIMENSION_TEXTURE2D;
                depth_view_describe.Texture2D.MipSlice = 0;
                depth_view_describe.Flags = 0;

                jegl_dx11_context::MSWRLComPtr<ID3D11DepthStencilView> depth_view;
                JERCHECK(context->m_dx_device->CreateDepthStencilView(
                    jedx11_texture_res->texture_resource(),
                    &depth_view_describe,
                    depth_view.GetAddressOf()));
                context->m_dx_context->ClearDepthStencilView(
                    depth_view.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
            }
            else
            {
                jegl_dx11_context::MSWRLComPtr<ID3D11RenderTargetView> target_view;
                JERCHECK(context->m_dx_device->CreateRenderTargetView(
                    jedx11_texture_res->texture_resource(),
                    nullptr,
                    target_view.GetAddressOf()));
                const float clear_color[4] = { 0.f, 0.f, 0.f, 1.f };
                context->m_dx_context->ClearRenderTargetView(
                    target_view.Get(), clear_color);
            }
        }

        return jedx11_texture_res;
    }

    template<typename TexT>
    void dx11_texture_init(
        je_graphic_impl_context_t ctx,
        je_gl_resource_blob_t,
        TexT* resource)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);
        resource->m_handle.m_ptr = dx11_create_texture_instance(
            context, resource);
    }

    // 单个像素的字节数：格式低 4 位为通道字节数，FLOAT16 时每通道 2 字节
    static UINT _dx11_texture_pixel_bytes(je_gl_texture_format_t format) noexcept
    {
        return (UINT)(format & JE_GL_TEXTURE_FORMAT_COLOR_DEPTH_MASK)
            * ((format & JE_GL_TEXTURE_FORMAT_FLOAT16) ? 2 : 1);
    }

    // 2D 类区段上传：subresource 为目标层/面（2D 为 0），box 限定区段。
    // 源数据按区段行连续排布（行跨度 = 区段宽 × 像素字节数）。
    // UpdateSubresource 不会从 box 推导源行跨度，SrcRowPitch/SrcDepthPitch 必须
    // 显式给出；传 0 会让驱动的每一行都从源首行读取（字形等区段上传会变成首行
    // 纵向涂满）。
    template<typename TexT>
    void dx11_texture_upload_2d_like(
        jegl_dx11_context* context,
        TexT* resource,
        UINT subresource,
        UINT x, UINT y, UINT width, UINT height,
        const je_gl_texture_pixel_data_t* pixels)
    {
        jedx11_texture* texture_instance =
            static_cast<jedx11_texture*>(resource->m_handle.m_ptr);

        D3D11_BOX box;
        box.left = x;
        box.top = y;
        box.front = 0;
        box.right = x + width;
        box.bottom = y + height;
        box.back = 1;

        context->m_dx_context->UpdateSubresource(
            texture_instance->texture_resource(), subresource, &box,
            pixels,
            width * _dx11_texture_pixel_bytes(resource->m_format),
            0);
    }

    void dx11_texture_2d_upload(
        je_graphic_impl_context_t ctx,
        je_gl_texture_2d_t* resource,
        size_t x, size_t y, size_t width, size_t height,
        const je_gl_texture_pixel_data_t* pixels)
    {
        dx11_texture_upload_2d_like(
            static_cast<jegl_dx11_context*>(ctx), resource, 0,
            (UINT)x, (UINT)y, (UINT)width, (UINT)height, pixels);
    }

    void dx11_texture_3d_upload(
        je_graphic_impl_context_t ctx,
        je_gl_texture_3d_t* resource,
        size_t x, size_t y, size_t z,
        size_t width, size_t height, size_t depth,
        const je_gl_texture_pixel_data_t* pixels)
    {
        jedx11_texture* texture_instance =
            static_cast<jedx11_texture*>(resource->m_handle.m_ptr);

        D3D11_BOX box;
        box.left = (UINT)x;
        box.top = (UINT)y;
        box.front = (UINT)z;
        box.right = (UINT)(x + width);
        box.bottom = (UINT)(y + height);
        box.back = (UINT)(z + depth);

        const UINT row_pitch =
            (UINT)width * _dx11_texture_pixel_bytes(resource->m_format);
        static_cast<jegl_dx11_context*>(ctx)->m_dx_context->UpdateSubresource(
            texture_instance->texture_resource(), 0, &box,
            pixels, row_pitch, row_pitch * (UINT)height);
    }

    void dx11_texture_array_upload(
        je_graphic_impl_context_t ctx,
        je_gl_texture_array_t* resource,
        size_t x, size_t y, size_t layer,
        size_t width, size_t height, size_t layers,
        const je_gl_texture_pixel_data_t* pixels)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);

        const size_t plane_size =
            width * height * _dx11_texture_pixel_bytes(resource->m_format);

        for (size_t i = 0; i < layers; ++i)
        {
            dx11_texture_upload_2d_like(
                context, resource, (UINT)(layer + i),
                (UINT)x, (UINT)y, (UINT)width, (UINT)height,
                pixels + i * plane_size);
        }
    }

    void dx11_texture_cube_upload(
        je_graphic_impl_context_t ctx,
        je_gl_texture_cube_t* resource,
        size_t face,
        size_t x, size_t y, size_t width, size_t height,
        const je_gl_texture_pixel_data_t* pixels)
    {
        assert(face < 6);

        dx11_texture_upload_2d_like(
            static_cast<jegl_dx11_context*>(ctx), resource, (UINT)face,
            (UINT)x, (UINT)y, (UINT)width, (UINT)height, pixels);
    }

    template<typename TexT>
    void dx11_texture_close(
        je_graphic_impl_context_t,
        TexT* resource)
    {
        delete static_cast<jedx11_texture*>(resource->m_handle.m_ptr);
    }

    jedx11_vertex* dx11_create_vertex_instance(
        jegl_dx11_context* context, je_gl_vertex_t* resource, bool is_dynamic)
    {
        jedx11_vertex* vertex =
            is_dynamic ? new jedx11_modifiable_vertex : new jedx11_vertex;

        const static D3D_PRIMITIVE_TOPOLOGY DRAW_METHODS[] = {
            D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP,
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST,
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP,
        };
        vertex->m_method =
            DRAW_METHODS[resource->m_type];

        vertex->m_stride = resource->m_data_size_per_point;

        // 默认 IMMUTABLE（静态网格占绝大多数）；首次录制更新时重建为 DYNAMIC，
        // 之后通过 Map/WRITE_DISCARD 整块重写，由驱动负责与仍在执行的帧隔离
        vertex->m_modifiable_vertex_buffer = is_dynamic;

        // 新建顶点缓冲区
        D3D11_BUFFER_DESC vertex_buffer_describe;
        vertex_buffer_describe.ByteWidth =
            (UINT)resource->m_vertex_length;

        vertex_buffer_describe.Usage =
            is_dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE;
        vertex_buffer_describe.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vertex_buffer_describe.CPUAccessFlags =
            is_dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
        vertex_buffer_describe.MiscFlags = 0;
        vertex_buffer_describe.StructureByteStride = 0;

        D3D11_SUBRESOURCE_DATA vertex_buffer_data;
        vertex_buffer_data.pSysMem = resource->m_initial_vertexs;
        vertex_buffer_data.SysMemPitch = 0;
        vertex_buffer_data.SysMemSlicePitch = 0;
        JERCHECK(context->m_dx_device->CreateBuffer(
            &vertex_buffer_describe,
            &vertex_buffer_data,
            vertex->m_vbo.GetAddressOf()));

        JEDX11_TRACE_DEBUG_NAME(vertex->m_vbo,
            std::string(
                resource->m_handle.m_path_may_null_if_builtin != nullptr
                ? resource->m_handle.m_path_may_null_if_builtin
                : "_builtin_vertex_") + "_Vbo");

        // 新建索引缓冲区
        static_assert(sizeof(uint32_t) == sizeof(UINT));

        // 按分配容量创建；D3D11 不允许 ByteWidth 为 0
        D3D11_BUFFER_DESC index_buffer_describe;
        index_buffer_describe.ByteWidth =
            (UINT)resource->m_index_capacity * sizeof(uint32_t);
        index_buffer_describe.Usage = D3D11_USAGE_IMMUTABLE;
        index_buffer_describe.BindFlags = D3D11_BIND_INDEX_BUFFER;
        index_buffer_describe.CPUAccessFlags = 0;
        index_buffer_describe.MiscFlags = 0;
        index_buffer_describe.StructureByteStride = 0;

        D3D11_SUBRESOURCE_DATA index_buffer_data;
        index_buffer_data.pSysMem = resource->m_initial_indices;
        index_buffer_data.SysMemPitch = 0;
        index_buffer_data.SysMemSlicePitch = 0;
        JERCHECK(context->m_dx_device->CreateBuffer(
            &index_buffer_describe,
            &index_buffer_data,
            vertex->m_ebo.GetAddressOf()));

        JEDX11_TRACE_DEBUG_NAME(vertex->m_ebo,
            std::string(
                resource->m_handle.m_path_may_null_if_builtin != nullptr
                ? resource->m_handle.m_path_may_null_if_builtin
                : "_builtin_vertex_") + "_Ebo");

        return vertex;
    }
    void dx11_vertex_init(
        je_graphic_impl_context_t ctx,
        je_gl_resource_blob_t,
        je_gl_vertex_t* resource)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);
        resource->m_handle.m_ptr = dx11_create_vertex_instance(
            context, resource, false /* Immutable as default */);
    }
    void dx11_vertex_update(
        je_graphic_impl_context_t ctx,
        je_gl_vertex_t* resource,
        const void* vertices, size_t vertex_length)
    {
        jegl_dx11_context* context =
            static_cast<jegl_dx11_context*>(ctx);
        jedx11_vertex* vertex_instance =
            static_cast<jedx11_vertex*>(resource->m_handle.m_ptr);

        assert(vertex_length <= resource->m_vertex_length);

        // 只调整激活索引数量：绘制数量随绘制命令携带，不触碰顶点缓冲
        //（Map/WRITE_DISCARD 会让缓冲原有内容变为未定义）
        if (vertex_length == 0)
            return;

        assert(vertices != nullptr);

        if (!vertex_instance->m_modifiable_vertex_buffer)
        {
            // This vertex buffer is immutable, we need to recreate it as dynamic
            jedx11_modifiable_vertex* modifiable_vertex_instance =
                static_cast<jedx11_modifiable_vertex*>(
                    dx11_create_vertex_instance(
                        context, resource, true /* Regenerate it as dynamic */));

            modifiable_vertex_instance->m_obsoluted_vertex = vertex_instance;
            resource->m_handle.m_ptr = modifiable_vertex_instance;

            vertex_instance = modifiable_vertex_instance;
        }

        // 整块重写本帧顶点内容（索引缓冲内容不变）
        D3D11_MAPPED_SUBRESOURCE mappedData;
        JERCHECK(context->m_dx_context->Map(
            vertex_instance->m_vbo.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedData));

        memcpy(mappedData.pData, vertices, vertex_length);
        context->m_dx_context->Unmap(vertex_instance->m_vbo.Get(), 0);
    }
    void dx11_vertex_close(
        je_graphic_impl_context_t,
        je_gl_vertex_t* resource)
    {
        jedx11_vertex* vertex_instance =
            static_cast<jedx11_vertex*>(resource->m_handle.m_ptr);

        if (vertex_instance->m_modifiable_vertex_buffer)
        {
            auto* dynamic_vertex_instance =
                static_cast<jedx11_modifiable_vertex*>(vertex_instance);
            delete dynamic_vertex_instance->m_obsoluted_vertex;
            delete dynamic_vertex_instance;
        }
        else
            delete vertex_instance;
    }

    void dx11_framebuf_init(
        je_graphic_impl_context_t ctx,
        je_gl_frame_buffer_t* resource)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);
        jedx11_framebuffer* jedx11_framebuffer_res =
            new jedx11_framebuffer(
                resource->m_width,
                resource->m_height);

        jeecs::basic::resource<jeecs::graphic::texture2d>* attachments =
            reinterpret_cast<jeecs::basic::resource<jeecs::graphic::texture2d> *>(
                resource->m_output_attachments);

        size_t color_attachment_count = 0;
        for (size_t i = 0; i < resource->m_attachment_count; ++i)
        {
            auto& attachment = attachments[i];
            if (0 == (
                attachment->resource()->m_format
                & JE_GL_TEXTURE_FORMAT_DEPTH))
                ++color_attachment_count;
        }

        jedx11_framebuffer_res->m_rend_views.resize(color_attachment_count);
        color_attachment_count = 0;

        for (size_t i = 0; i < resource->m_attachment_count; ++i)
        {
            auto& attachment = attachments[i];
            (void)prepare_texture_2d_resource(attachment->resource());

            if (0 != (
                attachment->resource()->m_format
                & JE_GL_TEXTURE_FORMAT_DEPTH))
            {
                if (jedx11_framebuffer_res->m_depth_view.Get() == nullptr)
                {
                    D3D11_DEPTH_STENCIL_VIEW_DESC depth_view_describe;
                    depth_view_describe.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
                    depth_view_describe.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
                    depth_view_describe.Texture2D.MipSlice = 0;
                    depth_view_describe.Flags = 0;

                    JERCHECK(context->m_dx_device->CreateDepthStencilView(
                            static_cast<jedx11_texture*>(
                                attachment->resource()->m_handle.m_ptr)->m_texture.Get(),
                        &depth_view_describe,
                        jedx11_framebuffer_res->m_depth_view.GetAddressOf()));

                    JEDX11_TRACE_DEBUG_NAME(jedx11_framebuffer_res->m_depth_view, "Framebuffer_DepthView");
                }
                else
                    jeecs::debug::logerr("Framebuffer(%p) attach depth buffer repeatedly.", resource);
            }
            else
            {
                JERCHECK(context->m_dx_device->CreateRenderTargetView(
                        static_cast<jedx11_texture*>(
                            attachment->resource()->m_handle.m_ptr)->m_texture.Get(),
                    nullptr,
                    jedx11_framebuffer_res->m_rend_views[color_attachment_count].GetAddressOf()));

                JEDX11_TRACE_DEBUG_NAME(
                    jedx11_framebuffer_res->m_rend_views[color_attachment_count],
                    "Framebuffer_Color");

                ++color_attachment_count;
            }
        }

        for (auto& v : jedx11_framebuffer_res->m_rend_views)
            jedx11_framebuffer_res->m_target_views.push_back(v.Get());

        jedx11_framebuffer_res->m_target_depth_view_may_null =
            jedx11_framebuffer_res->m_depth_view.Get();

        jedx11_framebuffer_res->m_color_target_count = (UINT)color_attachment_count;
        assert(
            jedx11_framebuffer_res->m_target_views.size()
            == jedx11_framebuffer_res->m_rend_views.size());
        assert(
            jedx11_framebuffer_res->m_target_views.size()
            == color_attachment_count);

        resource->m_handle.m_ptr = jedx11_framebuffer_res;
    }
    void dx11_framebuf_update(
        je_graphic_impl_context_t,
        je_gl_frame_buffer_t*)
    {
        // No need to do anything.
    }
    void dx11_framebuf_close(
        je_graphic_impl_context_t,
        je_gl_frame_buffer_t* resource)
    {
        delete static_cast<jedx11_framebuffer*>(resource->m_handle.m_ptr);
    }

    // 屏幕回读的回读源：交换链后备缓冲区的单采样副本。后备缓冲区的尺寸在此才确定，
    // 写入回执并分配像素；开启 MSAA 时交换链是多采样的，需先 resolve。
    jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> dx11_screen_readback_source(
        jegl_dx11_context* context, je_gl_readback_t* readback)
    {
        if (context->m_fixed_framebuffer)
        {
            dx11_ensure_fixed_screen_target(context);
            readback->m_width = context->m_fixed_screen_width;
            readback->m_height = context->m_fixed_screen_height;
            readback->m_pixels.resize(
                context->m_fixed_screen_width * context->m_fixed_screen_height * 4);
            return context->m_dx_fixed_screen_color;
        }

        jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> back_buffer;
        JERCHECK(context->m_dx_swapchain->GetBuffer(
            0, __uuidof(ID3D11Texture2D),
            reinterpret_cast<void**>(back_buffer.GetAddressOf())));

        D3D11_TEXTURE2D_DESC back_buffer_desc;
        back_buffer->GetDesc(&back_buffer_desc);

        readback->m_width = back_buffer_desc.Width;
        readback->m_height = back_buffer_desc.Height;
        readback->m_pixels.resize(
            (size_t)back_buffer_desc.Width * back_buffer_desc.Height * 4);

        if (back_buffer_desc.SampleDesc.Count == 1)
            return back_buffer;

        D3D11_TEXTURE2D_DESC resolve_desc = back_buffer_desc;
        resolve_desc.SampleDesc.Count = 1;
        resolve_desc.SampleDesc.Quality = 0;
        resolve_desc.Usage = D3D11_USAGE_DEFAULT;
        resolve_desc.BindFlags = 0;
        resolve_desc.CPUAccessFlags = 0;
        resolve_desc.MiscFlags = 0;

        jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> resolved;
        JERCHECK(context->m_dx_device->CreateTexture2D(
            &resolve_desc, nullptr, resolved.GetAddressOf()));

        // resolve 时源与目标都不能处于绑定状态；此后到 Present 之间不再绘制，
        // 解绑渲染目标不影响本帧画面
        context->m_dx_context->OMSetRenderTargets(0, nullptr, nullptr);
        context->m_dx_context->ResolveSubresource(
            resolved.Get(), 0, back_buffer.Get(), 0, back_buffer_desc.Format);
        return resolved;
    }

    je_gl_readback_state_t dx11_framebuf_readback_begin(
        je_graphic_impl_context_t ctx,
        je_gl_readback_t* readback,
        je_gl_frame_buffer_t* framebuffer,
        size_t attachment_index)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);

        // 回读源：帧缓冲区附件，或屏幕后备缓冲区
        jegl_dx11_context::MSWRLComPtr<ID3D11Texture2D> screen_source;
        ID3D11Texture2D* source = nullptr;
        if (framebuffer == nullptr)
        {
            screen_source = dx11_screen_readback_source(context, readback);
            source = screen_source.Get();
        }
        else
        {
            auto* attachments =
                reinterpret_cast<jeecs::basic::resource<jeecs::graphic::texture2d>*>(
                    framebuffer->m_output_attachments);
            auto& attachment = attachments[attachment_index];
            auto* source_texture = static_cast<jedx11_texture*>(
                attachment->resource()->m_handle.m_ptr);
            if (source_texture != nullptr)
                source = source_texture->m_texture.Get();
        }
        if (source == nullptr)
            return je_gl_readback_state_t::FAILED;

        D3D11_TEXTURE2D_DESC source_desc;
        source->GetDesc(&source_desc);
        if (source_desc.SampleDesc.Count != 1)
            return je_gl_readback_state_t::FAILED;

        D3D11_TEXTURE2D_DESC staging_desc = source_desc;
        staging_desc.Usage = D3D11_USAGE_STAGING;
        staging_desc.BindFlags = 0;
        staging_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        staging_desc.MiscFlags = 0;

        auto* state = new jedx11_readback(framebuffer == nullptr);
        HRESULT hr = context->m_dx_device->CreateTexture2D(
            &staging_desc, nullptr, state->m_staging.GetAddressOf());
        if (FAILED(hr))
        {
            delete state;
            return je_gl_readback_state_t::FAILED;
        }

        context->m_dx_context->CopyResource(state->m_staging.Get(), source);
        context->m_dx_context->Flush();

        readback->m_backend_data = state;
        return je_gl_readback_state_t::PENDING;
    }

    je_gl_readback_state_t dx11_framebuf_readback_poll(
        je_graphic_impl_context_t ctx,
        je_gl_readback_t* readback)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* state = static_cast<jedx11_readback*>(readback->m_backend_data);
        if (state == nullptr)
            return je_gl_readback_state_t::FAILED;

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        HRESULT hr = context->m_dx_context->Map(
            state->m_staging.Get(),
            0,
            D3D11_MAP_READ,
            D3D11_MAP_FLAG_DO_NOT_WAIT,
            &mapped);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING)
            return je_gl_readback_state_t::PENDING;

        if (FAILED(hr))
        {
            delete state;
            readback->m_backend_data = nullptr;
            return je_gl_readback_state_t::FAILED;
        }

        const size_t row_bytes = readback->m_width * 4;
        const uint8_t* src = static_cast<const uint8_t*>(mapped.pData);
        for (size_t y = 0; y < readback->m_height; ++y)
        {
            const size_t src_y = state->m_flip_rows ? readback->m_height - 1 - y : y;
            memcpy(readback->m_pixels.data() + y * row_bytes,
                src + src_y * mapped.RowPitch,
                row_bytes);
        }

        context->m_dx_context->Unmap(state->m_staging.Get(), 0);
        delete state;
        readback->m_backend_data = nullptr;
        return je_gl_readback_state_t::READY;
    }

    void dx11_framebuf_readback_abort(
        je_graphic_impl_context_t,
        je_gl_readback_t* readback)
    {
        delete static_cast<jedx11_readback*>(readback->m_backend_data);
        readback->m_backend_data = nullptr;
    }

    void dx11_ubuffer_init(
        je_graphic_impl_context_t ctx,
        je_gl_uniform_buffer_t* resource)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);
        auto* jedx11_uniformbuf_res = new jedx11_uniformbuf;

        D3D11_BUFFER_DESC const_buffer_describe;

        const_buffer_describe.ByteWidth =
            (UINT)resource->m_buffer_size;
        const_buffer_describe.Usage = D3D11_USAGE_DYNAMIC;
        const_buffer_describe.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        const_buffer_describe.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        const_buffer_describe.MiscFlags = 0;
        const_buffer_describe.StructureByteStride = 0;

        D3D11_SUBRESOURCE_DATA const_buffer_resource_describe;
        const_buffer_resource_describe.pSysMem =
            resource->m_initial_buffer;
        const_buffer_resource_describe.SysMemPitch = 0;
        const_buffer_resource_describe.SysMemSlicePitch = 0;

        // 新建常量缓冲区，初始内容取自创建期快照
        JERCHECK(context->m_dx_device->CreateBuffer(
            &const_buffer_describe, &const_buffer_resource_describe,
            jedx11_uniformbuf_res->m_uniformbuf.GetAddressOf()));

        jedx11_uniformbuf_res->m_binding_place =
            // 0 has been used as shader uniforms
            (UINT)resource->m_buffer_binding_place + 1;

        resource->m_handle.m_ptr = jedx11_uniformbuf_res;
    }
    void dx11_ubuffer_update(
        je_graphic_impl_context_t ctx,
        je_gl_uniform_buffer_t* resource,
        const void* data, size_t data_length)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        auto* uniformbuf_instance = static_cast<jedx11_uniformbuf*>(resource->m_handle.m_ptr);
        assert(data != nullptr);
        assert(data_length == resource->m_buffer_size);

        D3D11_MAPPED_SUBRESOURCE mappedData;
        JERCHECK(context->m_dx_context->Map(
            uniformbuf_instance->m_uniformbuf.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedData));

        // DX11 不支持常量缓冲的局部更新，整块重写本帧完整内容
        memcpy((void*)((intptr_t)mappedData.pData), data, data_length);

        context->m_dx_context->Unmap(uniformbuf_instance->m_uniformbuf.Get(), 0);
    }
    void dx11_ubuffer_close(
        je_graphic_impl_context_t,
        je_gl_uniform_buffer_t* resource)
    {
        delete static_cast<jedx11_uniformbuf*>(resource->m_handle.m_ptr);
    }

                void dx11_bind_uniform_buffer(je_graphic_impl_context_t ctx, je_gl_uniform_buffer_t* uniformbuf)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        auto* uniformbuf_instance = static_cast<jedx11_uniformbuf*>(uniformbuf->m_handle.m_ptr);
        context->m_dx_context->VSSetConstantBuffers(
            uniformbuf_instance->m_binding_place, 1, uniformbuf_instance->m_uniformbuf.GetAddressOf());
        context->m_dx_context->PSSetConstantBuffers(
            uniformbuf_instance->m_binding_place, 1, uniformbuf_instance->m_uniformbuf.GetAddressOf());
    }

    template<typename TexT>
    void dx11_bind_texture(je_graphic_impl_context_t ctx, TexT* texture, size_t pass)
    {
        jegl_dx11_context* context = static_cast<jegl_dx11_context*>(ctx);

        auto* texture_instance = static_cast<jedx11_texture*>(texture->m_handle.m_ptr);
        if (texture_instance->m_texture_view.Get() != nullptr)
        {
            context->m_dx_context->VSSetShaderResources(
                (UINT)pass, 1, texture_instance->m_texture_view.GetAddressOf());
            context->m_dx_context->PSSetShaderResources(
                (UINT)pass, 1, texture_instance->m_texture_view.GetAddressOf());
        }
    }

            /////////////////////////////////////////////////////////////////////////
    // Render API (v2)
    /////////////////////////////////////////////////////////////////////////

    struct jegl_dx11_render_pipeline
    {
        jegl_dx11_context::MSWRLComPtr<ID3D11DepthStencilState> m_depth;
        jegl_dx11_context::MSWRLComPtr<ID3D11BlendState> m_blend;
    };

    struct jegl_dx11_render_sampler
    {
        jegl_dx11_context::MSWRLComPtr<ID3D11SamplerState> m_sampler;
    };

    D3D11_COMPARISON_FUNC dx11_render_depth_func(
        je_gl_shader_depth_test_method_t method)
    {
        switch (method)
        {
        case je_gl_shader_depth_test_method_t::NEVER: return D3D11_COMPARISON_NEVER;
        case je_gl_shader_depth_test_method_t::LESS: return D3D11_COMPARISON_LESS;
        case je_gl_shader_depth_test_method_t::EQUAL: return D3D11_COMPARISON_EQUAL;
        case je_gl_shader_depth_test_method_t::LESS_EQUAL: return D3D11_COMPARISON_LESS_EQUAL;
        case je_gl_shader_depth_test_method_t::GREATER: return D3D11_COMPARISON_GREATER;
        case je_gl_shader_depth_test_method_t::NOT_EQUAL: return D3D11_COMPARISON_NOT_EQUAL;
        case je_gl_shader_depth_test_method_t::GREATER_EQUAL: return D3D11_COMPARISON_GREATER_EQUAL;
        case je_gl_shader_depth_test_method_t::ALWAYS: return D3D11_COMPARISON_ALWAYS;
        default:
            assert(false);
            return D3D11_COMPARISON_LESS;
        }
    }

    D3D11_BLEND_OP dx11_render_blend_op(
        je_gl_shader_blend_equation_t equation)
    {
        switch (equation)
        {
        case je_gl_shader_blend_equation_t::ADD: return D3D11_BLEND_OP_ADD;
        case je_gl_shader_blend_equation_t::SUBTRACT: return D3D11_BLEND_OP_SUBTRACT;
        case je_gl_shader_blend_equation_t::REVERSE_SUBTRACT: return D3D11_BLEND_OP_REV_SUBTRACT;
        case je_gl_shader_blend_equation_t::MIN: return D3D11_BLEND_OP_MIN;
        case je_gl_shader_blend_equation_t::MAX: return D3D11_BLEND_OP_MAX;
        default:
            assert(false);
            return D3D11_BLEND_OP_ADD;
        }
    }

    D3D11_BLEND dx11_render_blend_factor(
        je_gl_shader_blend_method_t method)
    {
        switch (method)
        {
        case je_gl_shader_blend_method_t::ZERO: return D3D11_BLEND_ZERO;
        case je_gl_shader_blend_method_t::ONE: return D3D11_BLEND_ONE;
        case je_gl_shader_blend_method_t::SRC_COLOR: return D3D11_BLEND_SRC_COLOR;
        case je_gl_shader_blend_method_t::SRC_ALPHA: return D3D11_BLEND_SRC_ALPHA;
        case je_gl_shader_blend_method_t::ONE_MINUS_SRC_ALPHA: return D3D11_BLEND_INV_SRC_ALPHA;
        case je_gl_shader_blend_method_t::ONE_MINUS_SRC_COLOR: return D3D11_BLEND_INV_SRC_COLOR;
        case je_gl_shader_blend_method_t::DST_COLOR: return D3D11_BLEND_DEST_COLOR;
        case je_gl_shader_blend_method_t::DST_ALPHA: return D3D11_BLEND_DEST_ALPHA;
        case je_gl_shader_blend_method_t::ONE_MINUS_DST_ALPHA: return D3D11_BLEND_INV_DEST_ALPHA;
        case je_gl_shader_blend_method_t::ONE_MINUS_DST_COLOR: return D3D11_BLEND_INV_DEST_COLOR;
        default:
            assert(false);
            return D3D11_BLEND_ONE;
        }
    }

    D3D11_CULL_MODE dx11_render_cull_mode(je_gl_shader_cull_mode_t mode)
    {
        switch (mode)
        {
        case je_gl_shader_cull_mode_t::NONE: return D3D11_CULL_NONE;
        case je_gl_shader_cull_mode_t::FRONT: return D3D11_CULL_FRONT;
        case je_gl_shader_cull_mode_t::BACK: return D3D11_CULL_BACK;
        default:
            assert(false);
            return D3D11_CULL_NONE;
        }
    }

    void dx11_render_pipeline_init(je_graphic_impl_context_t ctx, je_gl_pipeline_t* pipeline)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* shader_instance = static_cast<jedx11_shader*>(
            pipeline->m_shader->m_handle.m_ptr);

        assert(shader_instance != nullptr);

        auto* dxpipeline = new jegl_dx11_render_pipeline();

        D3D11_DEPTH_STENCIL_DESC depth_desc = {};
        depth_desc.DepthEnable = pipeline->m_state.m_depth_test ? TRUE : FALSE;
        depth_desc.DepthWriteMask = pipeline->m_state.m_depth_write
            ? D3D11_DEPTH_WRITE_MASK_ALL
            : D3D11_DEPTH_WRITE_MASK_ZERO;
        depth_desc.DepthFunc = dx11_render_depth_func(pipeline->m_state.m_depth_func);
        depth_desc.StencilEnable = FALSE;
        depth_desc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
        depth_desc.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
        depth_desc.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        depth_desc.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        depth_desc.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        depth_desc.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        depth_desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        depth_desc.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        depth_desc.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        depth_desc.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;

        JERCHECK(context->m_dx_device->CreateDepthStencilState(
            &depth_desc, dxpipeline->m_depth.GetAddressOf()));

        D3D11_BLEND_DESC blend_desc = {};
        blend_desc.AlphaToCoverageEnable = FALSE;
        blend_desc.IndependentBlendEnable = FALSE;

        auto& render_target = blend_desc.RenderTarget[0];
        render_target.RenderTargetWriteMask =
            pipeline->m_state.m_color_write_mask & 0x0F;
        render_target.BlendEnable = pipeline->m_state.m_blend ? TRUE : FALSE;
        render_target.BlendOp = pipeline->m_state.m_blend
            ? dx11_render_blend_op(pipeline->m_state.m_blend_equation)
            : D3D11_BLEND_OP_ADD;
        render_target.BlendOpAlpha = render_target.BlendOp;
        render_target.SrcBlend = dx11_render_blend_factor(pipeline->m_state.m_blend_src_color);
        render_target.DestBlend = dx11_render_blend_factor(pipeline->m_state.m_blend_dst_color);
        render_target.SrcBlendAlpha = dx11_render_blend_factor(pipeline->m_state.m_blend_src_alpha);
        render_target.DestBlendAlpha = dx11_render_blend_factor(pipeline->m_state.m_blend_dst_alpha);

        JERCHECK(context->m_dx_device->CreateBlendState(
            &blend_desc, dxpipeline->m_blend.GetAddressOf()));

        pipeline->m_backend_ptr = dxpipeline;
    }

    void dx11_render_pipeline_close(je_graphic_impl_context_t, je_gl_pipeline_t* pipeline)
    {
        delete static_cast<jegl_dx11_render_pipeline*>(pipeline->m_backend_ptr);
        pipeline->m_backend_ptr = nullptr;
    }

    void dx11_render_pipeline_bind(je_graphic_impl_context_t ctx, je_gl_pipeline_t* pipeline)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* shader_instance = static_cast<jedx11_shader*>(
            pipeline->m_shader->m_handle.m_ptr);
        auto* dxpipeline = static_cast<jegl_dx11_render_pipeline*>(
            pipeline->m_backend_ptr);

        assert(shader_instance != nullptr);
        assert(dxpipeline != nullptr);

        context->m_current_target_shader = shader_instance;

        context->m_dx_context->VSSetShader(shader_instance->m_vertex.Get(), nullptr, 0);
        context->m_dx_context->PSSetShader(shader_instance->m_fragment.Get(), nullptr, 0);
        context->m_dx_context->IASetInputLayout(shader_instance->m_vao.Get());

        const size_t cull_index =
            static_cast<size_t>(pipeline->m_state.m_cull);
        assert(cull_index < 3);

        context->m_dx_context->RSSetState(
            (context->m_current_target_framebuffer == nullptr
                ? context->m_rasterizers[cull_index]
                : context->m_rasterizers_r2b[cull_index]).Get());

        float blend_factor[4] = {};
        context->m_dx_context->OMSetBlendState(
            dxpipeline->m_blend.Get(), blend_factor, 0xFFFFFFFF);
        context->m_dx_context->OMSetDepthStencilState(
            dxpipeline->m_depth.Get(), 0);

        for (auto& sampler : shader_instance->m_samplers)
        {
            context->m_dx_context->VSSetSamplers(
                sampler.m_sampler_id, 1, sampler.m_sampler.GetAddressOf());
            context->m_dx_context->PSSetSamplers(
                sampler.m_sampler_id, 1, sampler.m_sampler.GetAddressOf());
        }
    }

    void dx11_render_sampler_init(je_graphic_impl_context_t ctx, je_gl_sampler_t* sampler)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* native = new jegl_dx11_render_sampler();

        D3D11_SAMPLER_DESC desc = {};
        desc.Filter = (sampler->m_desc.m_min_filter == je_gl_filter_t::LINEAR
            ? (sampler->m_desc.m_mag_filter == je_gl_filter_t::LINEAR
                ? (sampler->m_desc.m_mip_filter == je_gl_mip_filter_t::LINEAR
                    ? D3D11_FILTER_MIN_MAG_MIP_LINEAR
                    : D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT)
                : (sampler->m_desc.m_mip_filter == je_gl_mip_filter_t::LINEAR
                    ? D3D11_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR
                    : D3D11_FILTER_MIN_LINEAR_MAG_MIP_POINT))
            : (sampler->m_desc.m_mag_filter == je_gl_filter_t::LINEAR
                ? (sampler->m_desc.m_mip_filter == je_gl_mip_filter_t::LINEAR
                    ? D3D11_FILTER_MIN_POINT_MAG_MIP_LINEAR
                    : D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT)
                : (sampler->m_desc.m_mip_filter == je_gl_mip_filter_t::LINEAR
                    ? D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR
                    : D3D11_FILTER_MIN_MAG_MIP_POINT)));

        auto cmp_wrap = [](je_gl_wrap_mode_t wrap) -> D3D11_TEXTURE_ADDRESS_MODE
        {
            switch (wrap)
            {
            case je_gl_wrap_mode_t::CLAMP_TO_EDGE: return D3D11_TEXTURE_ADDRESS_CLAMP;
            case je_gl_wrap_mode_t::REPEAT: return D3D11_TEXTURE_ADDRESS_WRAP;
            case je_gl_wrap_mode_t::MIRRORED_REPEAT: return D3D11_TEXTURE_ADDRESS_MIRROR;
            default:
                assert(false);
                return D3D11_TEXTURE_ADDRESS_CLAMP;
            }
        };

        desc.AddressU = cmp_wrap(sampler->m_desc.m_u_wrap);
        desc.AddressV = cmp_wrap(sampler->m_desc.m_v_wrap);
        desc.AddressW = cmp_wrap(sampler->m_desc.m_w_wrap);
        desc.MipLODBias = 0.0f;
        desc.MaxAnisotropy = 0;
        desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        desc.BorderColor[0] = 0.0f;
        desc.BorderColor[1] = 0.0f;
        desc.BorderColor[2] = 0.0f;
        desc.BorderColor[3] = 0.0f;
        desc.MinLOD = 0.0f;
        desc.MaxLOD = D3D11_FLOAT32_MAX;

        JERCHECK(context->m_dx_device->CreateSamplerState(
            &desc, native->m_sampler.GetAddressOf()));

        sampler->m_backend_ptr = native;
    }

    void dx11_render_sampler_close(je_graphic_impl_context_t, je_gl_sampler_t* sampler)
    {
        delete static_cast<jegl_dx11_render_sampler*>(sampler->m_backend_ptr);
        sampler->m_backend_ptr = nullptr;
    }

    void dx11_render_sampler_bind(
        je_graphic_impl_context_t ctx, uint32_t sampler_id, je_gl_sampler_t* sampler)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* native = static_cast<jegl_dx11_render_sampler*>(
            sampler->m_backend_ptr);

        assert(native != nullptr);
        context->m_dx_context->VSSetSamplers(
            sampler_id, 1, native->m_sampler.GetAddressOf());
        context->m_dx_context->PSSetSamplers(
            sampler_id, 1, native->m_sampler.GetAddressOf());
    }

    void dx11_render_begin_pass(
        je_graphic_impl_context_t ctx,
        /* OPTIONAL */ je_gl_frame_buffer_t* target,
        const je_gl_viewport_t* viewport)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);

        context->m_current_target_shader = nullptr;
        context->m_current_vertex = nullptr;

        if (target == nullptr)
        {
            context->m_current_target_framebuffer = nullptr;
            if (context->m_fixed_framebuffer)
            {
                dx11_ensure_fixed_screen_target(context);
                context->m_dx_context->OMSetRenderTargets(
                    1,
                    context->m_dx_fixed_screen_rtv.GetAddressOf(),
                    context->m_dx_fixed_screen_depth_view.Get());
            }
            else
            {
                context->m_dx_context->OMSetRenderTargets(
                    1,
                    context->m_dx_main_renderer_target_view.GetAddressOf(),
                    context->m_dx_main_renderer_target_depth_view.Get());
            }
        }
        else
        {
            context->m_current_target_framebuffer =
                static_cast<jedx11_framebuffer*>(target->m_handle.m_ptr);

            context->m_dx_context->OMSetRenderTargets(
                context->m_current_target_framebuffer->m_color_target_count,
                context->m_current_target_framebuffer->m_target_views.data(),
                context->m_current_target_framebuffer->m_target_depth_view_may_null);
        }

        const int32_t buf_h = static_cast<int32_t>(
            context->m_current_target_framebuffer != nullptr
            ? context->m_current_target_framebuffer->m_frame_height
            : context->RESOLUTION_HEIGHT);

        D3D11_VIEWPORT dx_viewport = {};
        dx_viewport.MinDepth = 0.0f;
        dx_viewport.MaxDepth = 1.0f;
        dx_viewport.Width = (float)viewport->width;
        dx_viewport.TopLeftX = (float)viewport->x;
        dx_viewport.Height = (float)viewport->height;
        dx_viewport.TopLeftY =
            (float)(buf_h - (int32_t)viewport->y - (int32_t)viewport->height);

        context->m_dx_context->RSSetViewports(1, &dx_viewport);
    }

    void dx11_render_clear_color(
        je_graphic_impl_context_t ctx, uint32_t attachment, const float rgba[4])
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);

        if (context->m_current_target_framebuffer == nullptr)
        {
            if (attachment == 0)
            {
                if (context->m_fixed_framebuffer)
                {
                    dx11_ensure_fixed_screen_target(context);
                    context->m_dx_context->ClearRenderTargetView(
                        context->m_dx_fixed_screen_rtv.Get(), rgba);
                }
                else
                    context->m_dx_context->ClearRenderTargetView(
                        context->m_dx_main_renderer_target_view.Get(), rgba);
            }
        }
        else if (attachment
            < context->m_current_target_framebuffer->m_target_views.size())
        {
            context->m_dx_context->ClearRenderTargetView(
                context->m_current_target_framebuffer->m_target_views[attachment],
                rgba);
        }
    }

    void dx11_render_clear_depth(je_graphic_impl_context_t ctx, float depth)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);

        if (context->m_current_target_framebuffer == nullptr)
        {
            if (context->m_fixed_framebuffer)
            {
                dx11_ensure_fixed_screen_target(context);
                context->m_dx_context->ClearDepthStencilView(
                    context->m_dx_fixed_screen_depth_view.Get(),
                    D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL,
                    depth, 0);
            }
            else
                context->m_dx_context->ClearDepthStencilView(
                    context->m_dx_main_renderer_target_depth_view.Get(),
                    D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL,
                    depth, 0);
        }
        else if (context->m_current_target_framebuffer->m_target_depth_view_may_null != nullptr)
            context->m_dx_context->ClearDepthStencilView(
                context->m_current_target_framebuffer->m_target_depth_view_may_null,
                D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL,
                depth, 0);
    }

    void dx11_render_end_pass(je_graphic_impl_context_t)
    {}

    void dx11_render_bind_vertex(je_graphic_impl_context_t ctx, je_gl_vertex_t* vertex)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* vertex_instance = static_cast<jedx11_vertex*>(
            vertex->m_handle.m_ptr);

        assert(vertex_instance != nullptr);
        context->m_current_vertex = vertex_instance;
    }

    void dx11_render_bind_uniform_buffer(
        je_graphic_impl_context_t ctx, je_gl_uniform_buffer_t* uniform_buffer)
    {
        dx11_bind_uniform_buffer(ctx, uniform_buffer);
    }

    void dx11_render_bind_texture_2d(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_2d_t* texture)
    {
        dx11_bind_texture<je_gl_texture_2d_t>(ctx, texture, pass);
    }

    void dx11_render_bind_texture_3d(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_3d_t* texture)
    {
        dx11_bind_texture<je_gl_texture_3d_t>(ctx, texture, pass);
    }

    void dx11_render_bind_texture_array(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_array_t* texture)
    {
        dx11_bind_texture<je_gl_texture_array_t>(ctx, texture, pass);
    }

    void dx11_render_bind_texture_cube(
        je_graphic_impl_context_t ctx, uint32_t pass, je_gl_texture_cube_t* texture)
    {
        dx11_bind_texture<je_gl_texture_cube_t>(ctx, texture, pass);
    }

    void dx11_render_upload_uniform_block(
        jegl_dx11_context* context,
        jedx11_shader* shader_instance,
        const void* uniform_data,
        uint32_t uniform_size)
    {
        assert(uniform_data != nullptr);
        assert(shader_instance->m_uniform_buffer_size != 0);
        assert(uniform_size == shader_instance->m_uniform_buffer_size);

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        JERCHECK(context->m_dx_context->Map(
            shader_instance->m_uniforms.Get(),
            0,
            D3D11_MAP_WRITE_DISCARD,
            0,
            &mapped));

        memcpy(mapped.pData, uniform_data, uniform_size);

        patch_ndc_scale(
            mapped.pData, uniform_size,
            shader_instance->m_ndc_scale_uniform_id,
            context->m_current_target_framebuffer != nullptr);

        context->m_dx_context->Unmap(shader_instance->m_uniforms.Get(), 0);

        context->m_dx_context->VSSetConstantBuffers(
            0, 1, shader_instance->m_uniforms.GetAddressOf());
        context->m_dx_context->PSSetConstantBuffers(
            0, 1, shader_instance->m_uniforms.GetAddressOf());
    }

    void dx11_render_draw_indexed(
        je_graphic_impl_context_t ctx,
        uint32_t index_count,
        uint32_t first_index,
        uint32_t instance_count,
        const void* uniform_data,
        uint32_t uniform_size)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* shader_instance = context->m_current_target_shader;
        auto* vertex_instance = context->m_current_vertex;

        assert(shader_instance != nullptr);
        assert(vertex_instance != nullptr);

        if (shader_instance->m_uniform_buffer_size != 0)
            dx11_render_upload_uniform_block(
                context, shader_instance, uniform_data, uniform_size);
        else
            assert(uniform_size == 0);

        const UINT offset = 0;
        const UINT stride = vertex_instance->m_stride;

        context->m_dx_context->IASetIndexBuffer(
            vertex_instance->m_ebo.Get(), DXGI_FORMAT_R32_UINT, 0);
        context->m_dx_context->IASetVertexBuffers(
            0, 1, vertex_instance->m_vbo.GetAddressOf(), &stride, &offset);
        context->m_dx_context->IASetPrimitiveTopology(vertex_instance->m_method);

        if (instance_count > 1)
            context->m_dx_context->DrawIndexedInstanced(
                index_count, instance_count, first_index, 0, 0);
        else
            context->m_dx_context->DrawIndexed(
                index_count, first_index, 0);
    }

    void dx11_render_draw(
        je_graphic_impl_context_t ctx,
        uint32_t vertex_count,
        uint32_t first_vertex,
        uint32_t instance_count,
        const void* uniform_data,
        uint32_t uniform_size)
    {
        auto* context = static_cast<jegl_dx11_context*>(ctx);
        auto* shader_instance = context->m_current_target_shader;
        auto* vertex_instance = context->m_current_vertex;

        assert(shader_instance != nullptr);
        assert(vertex_instance != nullptr);

        if (shader_instance->m_uniform_buffer_size != 0)
            dx11_render_upload_uniform_block(
                context, shader_instance, uniform_data, uniform_size);
        else
            assert(uniform_size == 0);

        const UINT offset = 0;
        const UINT stride = vertex_instance->m_stride;

        context->m_dx_context->IASetVertexBuffers(
            0, 1, vertex_instance->m_vbo.GetAddressOf(), &stride, &offset);
        context->m_dx_context->IASetPrimitiveTopology(vertex_instance->m_method);

        if (instance_count > 1)
            context->m_dx_context->DrawInstanced(
                vertex_count, instance_count, first_vertex, 0);
        else
            context->m_dx_context->Draw(vertex_count, first_vertex);
    }

    void dx11_render_commit_begin(je_graphic_impl_context_t)
    {}

    void dx11_render_commit_end(je_graphic_impl_context_t)
    {}
}

void je_graphic_using_dx11_apis(je_gl_graphic_api_t* write_to_apis)
{
    using namespace jeecs::graphic::api::dx11;

    write_to_apis->interface_startup = dx11_startup;
    write_to_apis->interface_shutdown_before_resource_release = dx11_pre_shutdown;
    write_to_apis->interface_shutdown = dx11_shutdown;

    write_to_apis->frame_logic = dx11_logic_update;
    write_to_apis->frame_render_begin = dx11_render_begin;
    write_to_apis->frame_render_end = dx11_render_end;
    write_to_apis->frame_present = dx11_present;

    write_to_apis->shader_create_blob = dx11_shader_create_blob;
    write_to_apis->texture_2d_create_blob = dx11_texture_create_blob<je_gl_texture_2d_t>;
    write_to_apis->texture_3d_create_blob = dx11_texture_create_blob<je_gl_texture_3d_t>;
    write_to_apis->texture_array_create_blob = dx11_texture_create_blob<je_gl_texture_array_t>;
    write_to_apis->texture_cube_create_blob = dx11_texture_create_blob<je_gl_texture_cube_t>;
    write_to_apis->texture_msaa_create_blob = dx11_texture_create_blob<je_gl_texture_msaa_t>;
    write_to_apis->vertex_create_blob = dx11_vertex_create_blob;

    write_to_apis->shader_close_blob = dx11_shader_close_blob;
    write_to_apis->texture_close_blob = dx11_texture_close_blob;
    write_to_apis->vertex_close_blob = dx11_vertex_close_blob;

    write_to_apis->shader_init = dx11_shader_init;
    write_to_apis->texture_2d_init = dx11_texture_init<je_gl_texture_2d_t>;
    write_to_apis->texture_3d_init = dx11_texture_init<je_gl_texture_3d_t>;
    write_to_apis->texture_array_init = dx11_texture_init<je_gl_texture_array_t>;
    write_to_apis->texture_cube_init = dx11_texture_init<je_gl_texture_cube_t>;
    write_to_apis->texture_msaa_init = dx11_texture_init<je_gl_texture_msaa_t>;
    write_to_apis->vertex_init = dx11_vertex_init;
    write_to_apis->framebuffer_init = dx11_framebuf_init;
    write_to_apis->ubuffer_init = dx11_ubuffer_init;

    write_to_apis->shader_update = dx11_shader_update;
    write_to_apis->texture_2d_upload = dx11_texture_2d_upload;
    write_to_apis->texture_3d_upload = dx11_texture_3d_upload;
    write_to_apis->texture_array_upload = dx11_texture_array_upload;
    write_to_apis->texture_cube_upload = dx11_texture_cube_upload;
    write_to_apis->vertex_update = dx11_vertex_update;
    write_to_apis->framebuffer_update = dx11_framebuf_update;
    write_to_apis->ubuffer_update = dx11_ubuffer_update;

    write_to_apis->framebuffer_readback_begin = dx11_framebuf_readback_begin;
    write_to_apis->framebuffer_readback_poll = dx11_framebuf_readback_poll;
    write_to_apis->framebuffer_readback_abort = dx11_framebuf_readback_abort;

    write_to_apis->shader_close = dx11_shader_close;
    write_to_apis->texture_2d_close = dx11_texture_close<je_gl_texture_2d_t>;
    write_to_apis->texture_3d_close = dx11_texture_close<je_gl_texture_3d_t>;
    write_to_apis->texture_array_close = dx11_texture_close<je_gl_texture_array_t>;
    write_to_apis->texture_cube_close = dx11_texture_close<je_gl_texture_cube_t>;
    write_to_apis->texture_msaa_close = dx11_texture_close<je_gl_texture_msaa_t>;
    write_to_apis->vertex_close = dx11_vertex_close;
    write_to_apis->framebuffer_close = dx11_framebuf_close;
    write_to_apis->ubuffer_close = dx11_ubuffer_close;

    write_to_apis->pipeline_init = dx11_render_pipeline_init;
    write_to_apis->pipeline_close = dx11_render_pipeline_close;
    write_to_apis->pipeline_bind = dx11_render_pipeline_bind;

    write_to_apis->sampler_init = dx11_render_sampler_init;
    write_to_apis->sampler_close = dx11_render_sampler_close;
    write_to_apis->sampler_bind = dx11_render_sampler_bind;

    write_to_apis->begin_pass = dx11_render_begin_pass;
    write_to_apis->clear_color = dx11_render_clear_color;
    write_to_apis->clear_depth = dx11_render_clear_depth;
    write_to_apis->end_pass = dx11_render_end_pass;

    write_to_apis->bind_vertex = dx11_render_bind_vertex;
    write_to_apis->bind_uniform_buffer = dx11_render_bind_uniform_buffer;
    write_to_apis->bind_texture_2d = dx11_render_bind_texture_2d;
    write_to_apis->bind_texture_3d = dx11_render_bind_texture_3d;
    write_to_apis->bind_texture_array = dx11_render_bind_texture_array;
    write_to_apis->bind_texture_cube = dx11_render_bind_texture_cube;

    write_to_apis->draw_indexed = dx11_render_draw_indexed;
    write_to_apis->draw = dx11_render_draw;

    write_to_apis->commit_begin = dx11_render_commit_begin;
    write_to_apis->commit_end = dx11_render_commit_end;
}

#else
void je_graphic_using_dx11_apis(je_gl_graphic_api_t* write_to_apis)
{
    jeecs::debug::logfatal("DX11 not available.");
}
#endif
