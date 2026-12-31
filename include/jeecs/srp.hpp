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
je_srp_camera_data_t [类型]
摄像机帧内任务回调收到的当前摄像机数据快照
    * rend_chain 是 SRP 为该摄像机开启的渲染命令缓冲（已绑定摄像机目标、
      视口、清屏与共用 UBO）；回调可直接向其录制绘制命令
    * camera 是当前摄像机实体，供任务读取摄像机上的其它组件
    * target_framebuffer 为 nullptr 时表示渲染到屏幕
    * target_width/height 是渲染目标像素尺寸，display_width/height 是画面
      显示/布局尺寸，pixel_scale_x/y 是二者之比
    * view / projection / view_projection 是本帧摄像机矩阵（行主序 float[4][4]，
      行向量约定 v * M，平移位于第 3 行），与共用 UBO 中的布局一致；
      znear/zfar 为摄像机近/远裁剪面
    * viewport 是归一化视口 (x, y, width, height)，未指定时为 (0, 0, 1, 1)
    * 仅在摄像机帧内任务回调执行期间有效，不可跨帧保存
*/
typedef struct je_srp_camera_data_t
{
    je_gl_command_buffer_t* rend_chain;

    je_game_entity_t camera;

    /* OPTIONAL: nullptr 表示渲染到屏幕 */ je_gl_frame_buffer_t* target_framebuffer;
    size_t target_width;
    size_t target_height;
    size_t display_width;
    size_t display_height;
    float pixel_scale_x;
    float pixel_scale_y;

    float view[4][4];
    float projection[4][4];
    float view_projection[4][4];
    float znear;
    float zfar;
    float viewport[4];
} je_srp_camera_data_t;
typedef je_srp_camera_data_t je_SrpCameraData;

/*
je_srp_frame_func_t [类型别名]
摄像机渲染前 / 摄像机渲染后任务回调函数类型
    * userdata 是注册时传入的用户数据，原样回传（可为 nullptr）
请参见：
    je_srp_camera_pre_register
    je_srp_camera_post_register
*/
typedef void (*je_srp_frame_func_t)(void* userdata);
typedef je_srp_frame_func_t je_SrpFrameFunc;

/*
je_srp_camera_func_t [类型别名]
摄像机帧内任务回调函数类型
    * camera_data 包含当前摄像机数据与渲染命令缓冲；仅在回调执行期间有效
    * userdata 是注册时传入的用户数据，原样回传（可为 nullptr）
请参见：
    je_srp_camera_frame_register
    je_srp_camera_data_t
*/
typedef void (*je_srp_camera_func_t)(
    const je_srp_camera_data_t* camera_data,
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
    * 系统经世界命令缓冲落地：通过 je_ecs_world_system_instance_add 添加后，要到
      下一次世界更新才能在此获取到，此前返回 nullptr
请参见：
    je_srp_t
    je_ecs_world_system_instance_add
*/
JE_API /* OPTIONAL */ je_srp_t* je_srp_system_get(je_game_world_t* world);

/*
je_srp_camera_pre_register [基本接口]
注册摄像机渲染前任务（每帧在所有摄像机更新之前执行一次）
    * SRP 先执行该类任务，再更新相机矩阵与视锥并遍历摄像机：任务对相机的修改
      在本帧生效
    * 同一任务表内优先级唯一：该优先级已被注册时注册失败，返回 false
    * free_func 在任务解除注册时（或 SRP 系统销毁时任务仍注册）以 userdata
      调用一次；可为 nullptr 表示不需要清理
    * 注册/解除由读写锁保护，可从任意线程调用；SRP 绘制期间任务表持读锁，
      此时的注册/解除阻塞到绘制结束。回调由 SRP 在其 GraphicUpdate 所在线程
      按优先级升序执行
    * 绘制任务回调在任务表读锁保护下执行，其中不得调用任何 je_srp_* 注册/解除
      接口：同线程再申请注册/解除所需的写锁会死锁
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
      将当前摄像机数据快照传给按优先级升序执行的全部帧内任务回调
    * free_func 在任务解除注册时（或 SRP 系统销毁时任务仍注册）以 userdata
      调用一次；可为 nullptr 表示不需要清理
    * 注册/解除由读写锁保护，可从任意线程调用；SRP 绘制期间任务表持读锁，
      此时的注册/解除阻塞到绘制结束。回调由 SRP 在其 GraphicUpdate 所在线程
      按优先级升序执行
    * 绘制任务回调在任务表读锁保护下执行，其中不得调用任何 je_srp_* 注册/解除
      接口：同线程再申请注册/解除所需的写锁会死锁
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
    * 绘制任务回调在任务表读锁保护下执行，其中不得调用任何 je_srp_* 注册/解除
      接口：同线程再申请注册/解除所需的写锁会死锁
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
