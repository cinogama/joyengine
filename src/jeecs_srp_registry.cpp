#define JE_IMPL
#include "jeecs/components.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/srp.hpp"
#include "jeecs/typing.hpp"
#include "jeecs_srp_internal.hpp"

#include <algorithm>
#include <deque>
#include <utility>
#include <vector>

namespace jeecs::graphic
{
    using srp_detail::PendingOperation;
    using OperationKind = srp_detail::PendingOperation::Kind;

    namespace
    {
        // pass 顺序：(event, queue_index, sequence)；sequence 全局唯一，顺序总体确定
        bool pass_before(const je_srp_pass_t* a, const je_srp_pass_t* b)
        {
            if (a->event != b->event)
                return a->event < b->event;
            if (a->queue_index != b->queue_index)
                return a->queue_index < b->queue_index;
            return a->sequence < b->sequence;
        }

        // 回调清理并销毁记录：先各 pass、后管线。
        // 记录已从注册表中移出，清理回调内调用解除接口（含解除自己）安全。
        void release_records(
            const std::vector<je_srp_pass_t*>& passes,
            const std::vector<je_srp_pipeline_t*>& pipelines)
        {
            for (je_srp_pass_t* pass : passes)
            {
                if (pass->on_release != nullptr)
                    pass->on_release(pass->userdata);
                delete pass;
            }
            for (je_srp_pipeline_t* pipeline : pipelines)
            {
                if (pipeline->on_release != nullptr)
                    pipeline->on_release(pipeline->userdata);
                delete pipeline;
            }
        }
    }

    namespace srp_detail
    {
        je_type_hash_t requirements_hash(
            const std::vector<je_component_requirement_t>& requirements)
        {
            uint64_t hash = 0xcbf29ce484222325ull;
            const auto mix = [&hash](uint64_t value)
            {
                for (size_t i = 0; i < 8; ++i)
                {
                    hash ^= value & 0xFF;
                    hash *= 0x100000001b3ull;
                    value >>= 8;
                }
            };
            for (const je_component_requirement_t& requirement : requirements)
            {
                mix((uint64_t)(unsigned)requirement.m_kind);
                mix((uint64_t)requirement.m_typeid);
            }
            return (je_type_hash_t)hash;
        }

        bool requirements_equal(
            const std::vector<je_component_requirement_t>& a,
            const std::vector<je_component_requirement_t>& b)
        {
            return a.size() == b.size()
                && std::equal(a.begin(), a.end(), b.begin(),
                    [](const je_component_requirement_t& x, const je_component_requirement_t& y)
                        { return x.m_kind == y.m_kind && x.m_typeid == y.m_typeid; });
        }
    }

    ScriptableRenderPipelineSystem::impl::~impl()
    {
        release_all();
    }

    // ======================================================================
    // 注册表：变更落地
    // ======================================================================

    void ScriptableRenderPipelineSystem::impl::apply_pending()
    {
        std::deque<PendingOperation> operations;
        {
            std::lock_guard<std::mutex> lock(registry_mutex);
            operations.swap(pending_operations);
        }
        if (operations.empty())
            return;

        std::vector<je_srp_pass_t*> released_passes;
        std::vector<je_srp_pipeline_t*> released_pipelines;
        {
            // 结构变更在锁内：其他线程的 unregister / find 会在锁内读这些表
            std::lock_guard<std::mutex> lock(registry_mutex);
            for (const PendingOperation& operation : operations)
            {
                switch (operation.kind)
                {
                case OperationKind::ADD_PIPELINE:
                    pipelines.push_back(operation.pipeline);
                    break;

                case OperationKind::REMOVE_PIPELINE:
                {
                    const auto it = std::find(pipelines.begin(), pipelines.end(), operation.pipeline);
                    assert(it != pipelines.end());
                    pipelines.erase(it);

                    for (je_srp_pass_t* pass : operation.pipeline->passes)
                        released_passes.push_back(pass);
                    operation.pipeline->passes.clear();
                    released_pipelines.push_back(operation.pipeline);
                    break;
                }

                case OperationKind::ADD_PASS:
                {
                    // passes 有序：定位后插入
                    auto& passes = operation.pass->owner_pipeline->passes;
                    passes.insert(
                        std::upper_bound(passes.begin(), passes.end(), operation.pass, pass_before),
                        operation.pass);
                    break;
                }

                case OperationKind::REMOVE_PASS:
                {
                    auto& passes = operation.pass->owner_pipeline->passes;
                    const auto it = std::find(passes.begin(), passes.end(), operation.pass);
                    assert(it != passes.end());
                    passes.erase(it);

                    released_passes.push_back(operation.pass);
                    break;
                }

                case OperationKind::SET_PASS_ENABLED:
                    operation.pass->enabled = operation.enabled;
                    break;

                case OperationKind::SET_FRAME_PRIORITY:
                    frame_branch_priority = operation.priority;
                    break;
                }
            }
        }

        release_records(released_passes, released_pipelines);
    }

    void ScriptableRenderPipelineSystem::impl::release_all()
    {
        // 系统销毁：仍在注册表与待落地队列中的记录都在此清理（析构路径，不加锁）。
        // REMOVE_* 操作引用的记录尚未落地，仍留在表中，随表一起收集。
        std::vector<je_srp_pass_t*> released_passes;
        std::vector<je_srp_pipeline_t*> released_pipelines;

        released_pipelines = std::move(pipelines);
        pipelines.clear();
        for (const PendingOperation& operation : pending_operations)
        {
            switch (operation.kind)
            {
            case OperationKind::ADD_PIPELINE:
                released_pipelines.push_back(operation.pipeline);
                break;
            case OperationKind::ADD_PASS:
                released_passes.push_back(operation.pass);
                break;
            case OperationKind::REMOVE_PIPELINE:
            case OperationKind::REMOVE_PASS:
            case OperationKind::SET_PASS_ENABLED:
            case OperationKind::SET_FRAME_PRIORITY:
                break;
            }
        }
        pending_operations.clear();

        for (je_srp_pipeline_t* pipeline : released_pipelines)
        {
            for (je_srp_pass_t* pass : pipeline->passes)
                released_passes.push_back(pass);
            pipeline->passes.clear();
        }

        release_records(released_passes, released_pipelines);

        // 回调内的解除（含解除自己）是允许的：压入的 REMOVE_* 引用的记录已在上面释放，
        // 操作本身随 deque 析构丢弃即可。但回调内不得注册——系统正在销毁，不会再有帧边界
        // 落地，新记录会随 deque 析构被静默丢弃、其 on_release 永不调用（泄漏）。契约违反要响亮失败。
        for (const PendingOperation& operation : pending_operations)
        {
            assert(operation.kind != OperationKind::ADD_PIPELINE
                && operation.kind != OperationKind::ADD_PASS
                && "je_srp_*_register must not be called from on_release while the SRP system is being destroyed");
        }
    }
}

// ======================================================================
// je_srp_* C API：管线 / pass 注册（声明见 include/jeecs/srp.hpp）
// ======================================================================

using jeecs::graphic::srp_detail::PendingOperation;
using OperationKind = jeecs::graphic::srp_detail::PendingOperation::Kind;
using jeecs::graphic::srp_detail::SliceKeyEntry;

je_srp_pipeline_t* je_srp_pipeline_register(
    je_srp_t* srp,
    const je_srp_pipeline_desc_t* desc)
{
    assert(srp != nullptr);
    assert(desc != nullptr);
    assert(desc->name != nullptr);
    assert(desc->camera_view_count <= desc->camera_requirement_count);
    assert(desc->camera_requirement_count == 0 || desc->camera_requirements != nullptr);

    // 相机切片契约：视图项只能是 CONTAINS / MAYNOT，且必须包含 Camera::Projection
    assert([](const je_srp_pipeline_desc_t& desc)
        {
            bool contains_projection = false;
            for (size_t i = 0; i < desc.camera_requirement_count; ++i)
            {
                const je_component_requirement_t& requirement = desc.camera_requirements[i];
                if (i < desc.camera_view_count
                    && requirement.m_kind != JE_COMPONENT_REQUIRE_CONTAINS
                    && requirement.m_kind != JE_COMPONENT_REQUIRE_MAYNOT)
                    return false;
                if (requirement.m_kind == JE_COMPONENT_REQUIRE_CONTAINS
                    && requirement.m_typeid == jeecs::typing::id<jeecs::Camera::Projection>())
                    contains_projection = true;
            }
            return contains_projection;
        }(*desc));

    auto* pipeline = new je_srp_pipeline_t{};
    pipeline->owner_srp = srp;
    pipeline->name = desc->name;
    pipeline->camera_requirements.assign(
        desc->camera_requirements,
        desc->camera_requirements + desc->camera_requirement_count);
    pipeline->camera_view_count = desc->camera_view_count;
    pipeline->on_release = desc->on_release;
    pipeline->userdata = desc->userdata;
    pipeline->registered = true;

    auto& state = jeecs::graphic::SrpAccess::impl_of(*srp);
    {
        std::lock_guard<std::mutex> lock(state.registry_mutex);

        // 切片缓存键：按需求内容去重，同切片的管线共用；哈希撞上不同内容时向后探测到空闲键。
        // 登记项永不擦除，因此一个键只对应一种内容——ECS 缓存按键命中时不校验内容
        je_type_hash_t key = jeecs::graphic::srp_detail::requirements_hash(
            pipeline->camera_requirements);
        for (;;)
        {
            const auto found = state.slice_keys.find(key);
            if (found == state.slice_keys.end())
            {
                state.slice_keys.emplace(
                    key, SliceKeyEntry{ pipeline->camera_requirements });
                break;
            }
            if (jeecs::graphic::srp_detail::requirements_equal(
                    found->second.requirements, pipeline->camera_requirements))
            {
                break;
            }
            ++key;
        }
        pipeline->slice_key = key;

        state.pending_operations.push_back(PendingOperation{
            OperationKind::ADD_PIPELINE, pipeline, nullptr, false });
    }
    return pipeline;
}

bool je_srp_pipeline_unregister(
    je_srp_t* srp,
    je_srp_pipeline_t* pipeline)
{
    assert(srp != nullptr);
    assert(pipeline != nullptr);
    assert(pipeline->owner_srp == srp);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*srp);
    std::lock_guard<std::mutex> lock(state.registry_mutex);
    if (!pipeline->registered)
        return false;

    // 管线及其全部 pass（含尚未落地的）从此不再接受操作
    pipeline->registered = false;
    for (je_srp_pass_t* pass : pipeline->passes)
        pass->registered = false;
    for (const PendingOperation& operation : state.pending_operations)
    {
        if (operation.kind == OperationKind::ADD_PASS
            && operation.pass->owner_pipeline == pipeline)
        {
            operation.pass->registered = false;
        }
    }

    state.pending_operations.push_back(PendingOperation{
        OperationKind::REMOVE_PIPELINE, pipeline, nullptr, false });
    return true;
}

/* OPTIONAL */ je_srp_pipeline_t* je_srp_pipeline_find(je_srp_t* srp, const char* name)
{
    assert(srp != nullptr);
    assert(name != nullptr);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*srp);
    std::lock_guard<std::mutex> lock(state.registry_mutex);
    for (je_srp_pipeline_t* pipeline : state.pipelines)
    {
        if (pipeline->registered && pipeline->name == name)
            return pipeline;
    }
    for (const PendingOperation& operation : state.pending_operations)
    {
        // 同帧注册又解除的管线不再返回
        if (operation.kind == OperationKind::ADD_PIPELINE
            && operation.pipeline->registered
            && operation.pipeline->name == name)
        {
            return operation.pipeline;
        }
    }
    return nullptr;
}

je_srp_pass_t* je_srp_pass_register(
    je_srp_pipeline_t* pipeline,
    const je_srp_pass_desc_t* desc)
{
    assert(pipeline != nullptr);
    assert(desc != nullptr);
    assert(desc->name != nullptr);
    assert(desc->execute != nullptr);
    // 事件是离散枚举：中间值不会被调度
    assert(desc->event == JE_SRP_PASS_EVENT_FRAME_PRE
        || desc->event == JE_SRP_PASS_EVENT_CAMERA_SETUP
        || desc->event == JE_SRP_PASS_EVENT_CAMERA_CULL
        || desc->event == JE_SRP_PASS_EVENT_CAMERA_PRE_RENDER
        || desc->event == JE_SRP_PASS_EVENT_CAMERA_RENDER
        || desc->event == JE_SRP_PASS_EVENT_CAMERA_POST_RENDER
        || desc->event == JE_SRP_PASS_EVENT_CAMERA_AFTER_RENDER
        || desc->event == JE_SRP_PASS_EVENT_FRAME_POST);

    auto* pass = new je_srp_pass_t{};
    pass->owner_pipeline = pipeline;
    pass->name = desc->name;
    pass->event = desc->event;
    pass->queue_index = desc->queue_index;
    pass->execute = desc->execute;
    pass->on_release = desc->on_release;
    pass->userdata = desc->userdata;
    pass->enabled = true;
    pass->registered = true;

    auto& state = jeecs::graphic::SrpAccess::impl_of(*pipeline->owner_srp);
    {
        std::lock_guard<std::mutex> lock(state.registry_mutex);
        assert(pipeline->registered);
        pass->sequence = state.next_sequence++;
        state.pending_operations.push_back(PendingOperation{
            OperationKind::ADD_PASS, pipeline, pass, false });
    }
    return pass;
}

bool je_srp_pass_unregister(
    je_srp_pipeline_t* pipeline,
    je_srp_pass_t* pass)
{
    assert(pipeline != nullptr);
    assert(pass != nullptr);
    assert(pass->owner_pipeline == pipeline);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*pipeline->owner_srp);
    std::lock_guard<std::mutex> lock(state.registry_mutex);
    if (!pass->registered)
        return false;

    pass->registered = false;
    state.pending_operations.push_back(PendingOperation{
        OperationKind::REMOVE_PASS, pipeline, pass, false });
    return true;
}

void je_srp_pass_enabled_set(
    je_srp_pipeline_t* pipeline,
    je_srp_pass_t* pass,
    bool enabled)
{
    assert(pipeline != nullptr);
    assert(pass != nullptr);
    assert(pass->owner_pipeline == pipeline);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*pipeline->owner_srp);
    std::lock_guard<std::mutex> lock(state.registry_mutex);
    assert(pass->registered);
    state.pending_operations.push_back(PendingOperation{
        OperationKind::SET_PASS_ENABLED, pipeline, pass, enabled });
}

/* OPTIONAL */ je_srp_pass_t* je_srp_pass_find(
    je_srp_pipeline_t* pipeline,
    const char* name)
{
    assert(pipeline != nullptr);
    assert(name != nullptr);

    auto& state = jeecs::graphic::SrpAccess::impl_of(*pipeline->owner_srp);
    std::lock_guard<std::mutex> lock(state.registry_mutex);
    for (je_srp_pass_t* pass : pipeline->passes)
    {
        if (pass->registered && pass->name == name)
            return pass;
    }
    for (const PendingOperation& operation : state.pending_operations)
    {
        // 同帧注册又解除的 pass 不再返回；范围限于本管线
        if (operation.kind == OperationKind::ADD_PASS
            && operation.pass->owner_pipeline == pipeline
            && operation.pass->registered
            && operation.pass->name == name)
        {
            return operation.pass;
        }
    }
    return nullptr;
}

void je_srp_frame_priority_set(je_srp_t* srp, int priority)
{
    assert(srp != nullptr);

    // 与其它注册变更一样走待落地队列，在帧边界生效
    auto& state = jeecs::graphic::SrpAccess::impl_of(*srp);
    std::lock_guard<std::mutex> lock(state.registry_mutex);
    state.pending_operations.push_back(PendingOperation{
        OperationKind::SET_FRAME_PRIORITY, nullptr, nullptr, false, priority });
}
