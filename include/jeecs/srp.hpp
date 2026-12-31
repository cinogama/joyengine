#pragma once

// ============================================================================
// jeecs/srp.hpp —— 脚本化渲染管线（Scriptable Render Pipeline，SRP）：
// je_srp_* C API（从世界获取 SRP 系统、按阶段与优先级注册/解除渲染任务）
// ============================================================================

#include "jeecs/prefix.hpp"
#include "jeecs/basic.hpp"
#include "jeecs/ecs.hpp"
#include "jeecs/graphic.hpp"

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
SRP 传递给渲染任务的帧上下文不透明指针
    * 仅在任务回调执行期间有效，由 SRP 系统持有；不可跨帧保存或跨线程使用
    * 摄像机帧内任务执行期间额外包含当前摄像机信息
请参见：
    je_srp_frame_func_t
    je_srp_camera_func_t
*/
typedef jeecs::graphic::SrpFrameContext je_srp_frame_context_t;
typedef je_srp_frame_context_t je_SrpFrameContext;

/*
je_srp_frame_func_t [类型别名]
摄像机渲染前 / 摄像机渲染后任务回调函数类型
    * context 是当前帧的帧上下文（不透明）
    * userdata 是注册时传入的用户数据，原样回传（可为 nullptr）
请参见：
    je_srp_camera_pre_register
    je_srp_camera_post_register
*/
typedef void (*je_srp_frame_func_t)(je_srp_frame_context_t* context, void* userdata);
typedef je_srp_frame_func_t je_SrpFrameFunc;

/*
je_srp_camera_func_t [类型别名]
摄像机帧内任务回调函数类型
    * context 是当前帧的帧上下文（不透明），包含当前摄像机信息
    * rend_chain 是 SRP 为该摄像机开启的渲染命令缓冲（已绑定摄像机目标、
      视口、清屏与共用 UBO）；回调可直接向其录制绘制命令
    * userdata 是注册时传入的用户数据，原样回传（可为 nullptr）
请参见：
    je_srp_camera_frame_register
*/
typedef void (*je_srp_camera_func_t)(
    je_srp_frame_context_t* context,
    je_gl_command_buffer_t* rend_chain,
    void* userdata);
typedef je_srp_camera_func_t je_SrpCameraFunc;

/*
je_srp_free_func_t [类型别名]
渲染任务解除注册时的清理回调函数类型
    * 解除注册（或 SRP 系统销毁时任务仍处于注册状态）时以注册时传入的
      userdata 调用一次，用于释放任务持有的资源
    * 仅成功注册的任务会被回调；注册失败不会调用
请参见：
    je_srp_camera_pre_register
    je_srp_camera_frame_register
    je_srp_camera_post_register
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
je_srp_camera_pre_register [基本接口]
注册摄像机渲染前任务（每帧所有摄像机之前执行一次）
    * 同一任务表内优先级唯一：该优先级已被注册时注册失败，返回 false
    * free_func 在任务解除注册时（或 SRP 系统销毁时任务仍注册）以 userdata
      调用一次；可为 nullptr 表示不需要清理
    * 注册/解除由读写锁保护，可从任意线程调用；SRP 绘制期间任务表持读锁，
      此时的注册/解除阻塞到绘制结束。回调由 SRP 在其 GraphicUpdate 所在线程
      按优先级升序执行
    * 绘制任务回调中不得调用任何 je_srp_* 注册/解除接口：读锁不可重入，
      否则会死锁
请参见：
    je_srp_camera_pre_unregister
    je_srp_frame_func_t
*/
JE_API bool je_srp_camera_pre_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_frame_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata);

/*
je_srp_camera_pre_unregister [基本接口]
解除指定优先级的摄像机渲染前任务
    * 该优先级未注册时返回 false
    * 移除后以注册时的 userdata 调用一次 free_func（若有）
请参见：
    je_srp_camera_pre_register
*/
JE_API bool je_srp_camera_pre_unregister(
    je_srp_t* srp,
    int32_t priority);

/*
je_srp_camera_frame_register [基本接口]
注册摄像机帧内任务（SRP 遍历每个摄像机时执行）
    * 同一任务表内优先级唯一：该优先级已被注册时注册失败，返回 false
    * SRP 遍历每个摄像机：准备目标、更新该摄像机共用 UBO、开启摄像机 pass 后，
      将 rend_chain 传给按优先级升序执行的全部帧内任务回调
    * free_func 在任务解除注册时（或 SRP 系统销毁时任务仍注册）以 userdata
      调用一次；可为 nullptr 表示不需要清理
    * 注册/解除由读写锁保护，可从任意线程调用；SRP 绘制期间任务表持读锁，
      此时的注册/解除阻塞到绘制结束。回调由 SRP 在其 GraphicUpdate 所在线程
      按优先级升序执行
    * 绘制任务回调中不得调用任何 je_srp_* 注册/解除接口：读锁不可重入，
      否则会死锁
请参见：
    je_srp_camera_frame_unregister
    je_srp_camera_func_t
*/
JE_API bool je_srp_camera_frame_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_camera_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata);

/*
je_srp_camera_frame_unregister [基本接口]
解除指定优先级的摄像机帧内任务
    * 该优先级未注册时返回 false
    * 移除后以注册时的 userdata 调用一次 free_func（若有）
请参见：
    je_srp_camera_frame_register
*/
JE_API bool je_srp_camera_frame_unregister(
    je_srp_t* srp,
    int32_t priority);

/*
je_srp_camera_post_register [基本接口]
注册摄像机渲染后任务（每帧所有摄像机之后执行一次）
    * 同一任务表内优先级唯一：该优先级已被注册时注册失败，返回 false
    * free_func 在任务解除注册时（或 SRP 系统销毁时任务仍注册）以 userdata
      调用一次；可为 nullptr 表示不需要清理
    * 注册/解除由读写锁保护，可从任意线程调用；SRP 绘制期间任务表持读锁，
      此时的注册/解除阻塞到绘制结束。回调由 SRP 在其 GraphicUpdate 所在线程
      按优先级升序执行
    * 绘制任务回调中不得调用任何 je_srp_* 注册/解除接口：读锁不可重入，
      否则会死锁
请参见：
    je_srp_camera_post_unregister
    je_srp_frame_func_t
*/
JE_API bool je_srp_camera_post_register(
    je_srp_t* srp,
    int32_t priority,
    je_srp_frame_func_t func,
    /* OPTIONAL */ je_srp_free_func_t free_func,
    /* OPTIONAL */ void* userdata);

/*
je_srp_camera_post_unregister [基本接口]
解除指定优先级的摄像机渲染后任务
    * 该优先级未注册时返回 false
    * 移除后以注册时的 userdata 调用一次 free_func（若有）
请参见：
    je_srp_camera_post_register
*/
JE_API bool je_srp_camera_post_unregister(
    je_srp_t* srp,
    int32_t priority);

JE_FORCE_CAPI_END
