#pragma once

// ============================================================================
// SRP 内部实现：管线 / pass 记录、帧状态、瞬态目标池、绘制支撑。
// 仅 SRP 实现文件包含；对外接口见 include/jeecs/srp.hpp。
// ============================================================================

#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/game.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/components.hpp"
#include "jeecs/srp.hpp"
#include "jeecs_core_graphic_srp_system.hpp"

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

// ----------------------------------------------------------------------
// 对外句柄的完整定义
// ----------------------------------------------------------------------

// pass 记录。
// * registered 只在注册表锁内读写：unregister 调用后立即为 false
// * enabled 只由渲染线程在帧边界改动
struct je_srp_pass_t
{
    je_srp_pipeline_t* owner_pipeline;

    std::string name;
    je_srp_pass_event_t event;
    int queue_index;
    uint64_t sequence;          // 注册序：同事件同 queue_index 时按此升序
    je_srp_pass_func_t execute;
    je_srp_free_func_t on_release;
    void* userdata;

    bool enabled;
    bool registered;
};

// 管线记录。
// * registered 只在注册表锁内读写
// * passes 只由渲染线程在帧边界改动（改动时持注册表锁，供 unregister 在锁内遍历）
// * row_* 每帧由渲染线程重填
struct je_srp_pipeline_t
{
    jeecs::graphic::ScriptableRenderPipelineSystem* owner_srp;

    std::string name;
    std::vector<je_component_requirement_t> camera_requirements;   // 视图在前
    size_t camera_view_count;
    je_type_hash_t slice_key;   // 借 SRP 系统切片缓存用的键：相机需求的内容哈希，同切片的管线共用

    std::vector<je_srp_pass_t*> passes;    // 按 (event, queue_index, sequence) 升序

    // 本帧该管线相机切片的行数；行 = 组件指针，存在 row_components，stride = camera_view_count
    size_t row_count = 0;
    std::vector<void*> row_components;

    je_srp_free_func_t on_release;
    void* userdata;

    bool registered;
};

namespace jeecs::graphic
{
    // 访问 SRP 系统的内部状态（系统类中 friend 声明）。
    struct SrpAccess
    {
        static ScriptableRenderPipelineSystem::impl& impl_of(je_srp_t& srp);
    };

    namespace srp_detail
    {
        // 瞬态目标闲置多少帧后回收
        constexpr uint64_t TARGET_IDLE_FRAMES = 60;

        // SRP 自己的相机切片中的一行 + 本帧事实
        struct FrameCamera
        {
            je_game_entity_t entity;
            const Camera::Projection* projection;
            const Camera::Viewport* /* OPTIONAL */ viewport;
            const Camera::Clear* /* OPTIONAL */ clear;
            const Renderer::Rendqueue* /* OPTIONAL */ rendqueue;
            const Transform::Translation* translation;

            int queue;                                   // rend_queue，缺省 0
            je_gl_frame_buffer_t* /* OPTIONAL: nullptr 表示屏幕 */ final_target;
            size_t target_width;
            size_t target_height;
            size_t display_width;
            size_t display_height;

            float frustum_plane_normals[6][3];
            float frustum_plane_distances[6];

            // 本帧状态
            je_render_branch_t* /* OPTIONAL: 首次渲染时分配 */ branch;
            size_t pipeline_row;                         // 当前管线相机切片中的行下标；不属于该管线时为 SIZE_MAX
        };

        // 注册表变更：帧边界由渲染线程落地
        struct PendingOperation
        {
            enum class Kind : uint8_t
            {
                ADD_PIPELINE,
                REMOVE_PIPELINE,
                ADD_PASS,
                REMOVE_PASS,
                SET_PASS_ENABLED,
            };

            Kind kind;
            je_srp_pipeline_t* pipeline;
            je_srp_pass_t* /* OPTIONAL */ pass;
            bool enabled;
        };

        // 瞬态目标池中的一个目标
        struct TargetEntry
        {
            ~TargetEntry();

            size_t width = 0;
            size_t height = 0;
            std::vector<je_gl_texture_format_t> color_formats;
            bool depth_attachment = false;

            je_gl_frame_buffer_t* framebuffer = nullptr;
            uint64_t last_used_frame = 0;
            bool leased = false;
        };

        // 管线相机切片缓存键的登记：键 = 相机需求的内容哈希，同内容的管线共用一个键。
        // ECS 的切片缓存没有按键删除的接口，登记项在最后一个使用者解除时移除，而缓存本身
        // 留在 SRP 系统名下；内容哈希保证同样的切片再次注册时落回同一个缓存，不会累积。
        struct SliceKeyEntry
        {
            std::vector<je_component_requirement_t> requirements;
            size_t users;
        };

        // 相机需求的内容哈希（FNV-1a，逐项混合 kind 与 typeid）与内容比较
        je_type_hash_t requirements_hash(
            const std::vector<je_component_requirement_t>& requirements);
        bool requirements_equal(
            const std::vector<je_component_requirement_t>& a,
            const std::vector<je_component_requirement_t>& b);

        // 目标是否与描述一致（像素尺寸、颜色附件格式与数量、深度附件）
        bool target_entry_matches(
            const TargetEntry& entry,
            size_t width,
            size_t height,
            const je_srp_target_desc_t& desc);

        // 绘制支撑：(着色器, 拓扑) → GPU pipeline 缓存，以及全屏四边形
        struct DrawSupport
        {
            ~DrawSupport();

            // 取 (shader, vertex 拓扑) 对应的 GPU pipeline，首次使用时创建
            je_gl_pipeline_t* pipeline_for(
                je_gl_context_t* context, je_gl_shader_t* shader, je_gl_vertex_t* vertex);

            // 全屏四边形顶点（TRIANGLESTRIP：pos float3 + uv float2），首次使用时创建
            je_gl_vertex_t* quad();

            je_gl_vertex_t* /* OPTIONAL */ fullscreen_quad = nullptr;
            std::map<std::pair<je_gl_shader_t*, je_gl_topology_t>, je_gl_pipeline_t*> pipelines;
        };
    }

    // SRP 系统的内部状态。
    // * 注册表：结构变更只在帧边界由渲染线程落地；registry_mutex 只保护注册表与待落地队列
    // * 其余字段只由渲染线程（GraphicUpdate 所在线程）访问
    struct ScriptableRenderPipelineSystem::impl
    {
        ~impl();

        // ---- 注册表 ----
        std::mutex registry_mutex;
        std::vector<je_srp_pipeline_t*> pipelines;                   // 注册序
        std::deque<srp_detail::PendingOperation> pending_operations;
        uint64_t next_sequence = 0;
        std::unordered_map<je_type_hash_t, srp_detail::SliceKeyEntry> slice_keys;   // 只在锁内改动
        std::atomic<int> frame_priority{ INT32_MAX };

        // ---- 本帧状态 ----
        je_srp_frame_data_t frame{};
        std::vector<srp_detail::FrameCamera> cameras;                // 按 rend_queue 稳定排序；跨帧复用容量
        je_srp_pass_t* /* OPTIONAL */ current_pass = nullptr;        // 正在执行的 pass
        srp_detail::FrameCamera* /* OPTIONAL */ current_camera = nullptr;
        uint64_t next_context = 0;                                   // 租约上下文 id 发号器
        uint64_t frame_context = 0;                                  // 本帧的帧上下文 id（FRAME_PRE 与 FRAME_POST 共用）
        uint64_t current_context = 0;                                // 正在执行的 pass 所在的上下文 id：帧本身，或某个 (管线, 相机)
        je_render_branch_t* /* OPTIONAL */ frame_branch = nullptr;   // 本帧 FRAME_POST 用的分支（按需从池中分配）
        int frame_branch_priority = INT32_MAX;                       // 帧首读取的 frame_priority 快照
        uint64_t frame_index = 0;
        math::vec4 shader_time;

        // ---- 资源 ----
        std::vector<std::unique_ptr<srp_detail::TargetEntry>> target_entries;
        std::map<std::pair<uint64_t, uint32_t>, srp_detail::TargetEntry*> target_leases;   // (上下文, slot) → 目标
        std::vector<slice_requirement::base::view_base::component_info> view_infos;   // 当前 arch 的视图项布局缓存
        srp_detail::DrawSupport draw;

        // 整帧：落地变更 → FRAME_PRE → 相机矩阵 → 各管线相机循环 → FRAME_POST
        void render(ScriptableRenderPipelineSystem& system);

        // 迭代 SRP 自己的相机切片：写回矩阵与视锥，提取本帧相机行并按 rend_queue 稳定排序
        void collect_cameras(ScriptableRenderPipelineSystem& system);

        // 一条管线的相机循环：迭代其相机切片确定归属，逐相机分发事件
        void render_pipeline(ScriptableRenderPipelineSystem& system, je_srp_pipeline_t& pipeline);

        // 执行管线在某事件上的全部已启用 pass
        void dispatch(
            je_srp_pipeline_t& pipeline, je_srp_pass_event_t event,
            /* OPTIONAL: FRAME_* 事件为 nullptr */ je_srp_camera_data_t* camera);

        // 管线相机切片的查询缓存（借 SRP 系统的切片缓存）
        je_requirement_collection_t* pipeline_camera_collection(
            ScriptableRenderPipelineSystem& system, je_srp_pipeline_t& pipeline);

        // 帧末：归还全部瞬态目标租约，回收闲置目标
        void end_frame_targets();

        // 帧边界：落地待处理的注册表变更；on_release 在锁外、本线程调用
        void apply_pending();

        // 析构：释放仍注册的全部 pass 与管线
        void release_all();
    };
}
