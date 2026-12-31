#pragma once

// ============================================================================
// jeecs/srp.hpp —— 脚本化渲染管线（Scriptable Render Pipeline，SRP）：
// je_srp_* C API（从世界获取 SRP 系统、按优先级注册/解除渲染阶段）
// ============================================================================

#include "jeecs/prefix.hpp"
#include "jeecs/basic.hpp"
#include "jeecs/ecs.hpp"

JE_FORCE_CAPI

namespace jeecs
{
    namespace graphic
    {
        struct ScriptableRenderPipelineSystem;
        struct SrpFrameContext;
    }
}

/*
je_srp_t [类型别名]
ScriptableRenderPipelineSystem（SRP 系统）的不透明实例指针
    * SRP 系统是引擎内置系统类型 `Graphic::ScriptableRenderPipelineSystem`，
      每个世界至多一个实例；通过 je_srp_system_get 从世界获取
    * nullptr 表示世界中未安装 SRP 系统
请参见：
    je_srp_system_get
*/
typedef jeecs::graphic::ScriptableRenderPipelineSystem je_srp_t;
typedef je_srp_t je_Srp;

/*
je_srp_frame_context_t [类型别名]
SRP 每帧传给渲染阶段的帧上下文不透明指针
    * 仅在注册阶段回调执行期间有效，由 SRP 系统持有；不可跨帧保存或跨线程使用
请参见：
    je_srp_stage_func_t
*/
typedef jeecs::graphic::SrpFrameContext je_srp_frame_context_t;
typedef je_srp_frame_context_t je_SrpFrameContext;

/*
je_srp_stage_func_t [类型别名]
渲染阶段回调函数类型
    * context 是当前帧的帧上下文（不透明）
    * userdata 是注册时传入的用户数据，原样回传（可为 nullptr）
请参见：
    je_srp_stage_register
*/
typedef void (*je_srp_stage_func_t)(je_srp_frame_context_t* context, void* userdata);
typedef je_srp_stage_func_t je_SrpStageFunc;

/*
je_srp_free_func_t [类型别名]
渲染阶段解除注册时的清理回调函数类型
    * 解除注册（或 SRP 系统销毁时阶段仍处于注册状态）时以注册时传入的
      userdata 调用一次，用于释放阶段持有的资源
    * 仅成功注册的阶段会被回调；注册失败不会调用
请参见：
    je_srp_stage_register
    je_srp_stage_unregister
*/
typedef void (*je_srp_free_func_t)(void* userdata);
typedef je_srp_free_func_t je_SrpFreeFunc;

/*
je_srp_system_get [基本接口]
从指定世界获取 SRP 系统实例的不透明指针
    * 世界未安装 `Graphic::ScriptableRenderPipelineSystem` 时返回 nullptr
请参见：
    je_srp_t
*/
JE_API /* OPTIONAL */ je_srp_t* je_srp_system_get(je_game_world_t* world);

/*
je_srp_stage_register [基本接口]
向 SRP 注册一个渲染阶段，按优先级升序执行
    * 优先级在同一个 SRP 实例内唯一：该优先级已被注册时注册失败，返回 false
    * free_func 在阶段解除注册时（或 SRP 系统销毁时阶段仍注册）以 userdata
      调用一次；可为 nullptr 表示不需要清理
    * 注册/解除由读写锁保护，可从任意线程调用；回调由 SRP 在其 GraphicUpdate
      所在线程按优先级顺序执行
    * 每帧执行前取一份任务快照，回调执行期间注册/解除的变更从下一帧生效
请参见：
    je_srp_stage_unregister
    je_srp_stage_func_t
    je_srp_free_func_t
*/
JE_API bool je_srp_stage_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_stage_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata);

/*
je_srp_stage_unregister [基本接口]
解除指定优先级的渲染阶段
    * 该优先级未注册时返回 false
    * 解除后从下一帧起不再执行；注册时提供的 free_func 在移除后以 userdata 调用一次
请参见：
    je_srp_stage_register
*/
JE_API bool je_srp_stage_unregister(
    je_srp_t* srp,
    int32_t priority);

JE_FORCE_CAPI_END
