#pragma once

// ============================================================================
// jeecs/srp.hpp —— 脚本化渲染管线（Scriptable Render Pipeline，SRP）：
// je_srp_* C API（帧结构、相机处理、渲染目标与命令缓冲；渲染管线以
// "管线 + pass" 的方式接入）与 jeecs::graphic::srp C++ 封装
// ============================================================================
//
// SRP 负责渲染中与"画什么"无关的那一半：帧的结构（什么时候、什么顺序）、
// 相机（哪些、什么矩阵、画到哪）、渲染目标与命令缓冲（画到哪里、怎么录）。
// "画什么"完全由各渲染管线以切片决定：管线声明自己的相机切片，pass 迭代
// 自己的切片；SRP 不认识任何渲染物组件，也不替管线做任何筛选。
//
// ECS 约定：
//   * 筛选是切片要求的事——归属由 ECS 求值，不"拿到实体再查组件"；
//   * 数据在切片迭代中取得——回调拿到的相机是它在切片中的行（组件指针），
//     实体句柄只作标识与相等比较，不得用于索引组件；
//   * 跨 pass 共享的是迭代时提取出来的数组，不是实体列表。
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
ScriptableRenderPipelineSystem（SRP 系统）
    * 引擎内置系统类型 Graphic::ScriptableRenderPipelineSystem，每个世界至多一个实例；
      通过 je_srp_system_get 从世界获取
    * SRP 在其 GraphicUpdate 中执行整个帧流程，全部 pass 回调都在该线程执行
请参见：
    je_srp_system_get
*/
typedef jeecs::graphic::ScriptableRenderPipelineSystem je_srp_t;
typedef je_srp_t je_Srp;

/*
je_srp_pipeline_t [类型]
渲染管线的不透明句柄：一个相机切片 + 一组 pass
    * 句柄由 je_srp_pipeline_register 返回，立即可用于注册 pass
    * 解除一经受理（je_srp_pipeline_unregister 返回 true）句柄就不再接受任何操作，
      je_srp_pipeline_find 也不再返回它；其全部 pass 随之解除。on_release（先各 pass、
      后管线）在帧边界调用，记录在回调之后销毁——userdata 须在其中释放
请参见：
    je_srp_pipeline_register
    je_srp_pipeline_desc_t
*/
struct je_srp_pipeline_t;
typedef je_srp_pipeline_t je_SrpPipeline;

/*
je_srp_pass_t [类型]
pass 的不透明注册句柄；解除一经受理就不再接受操作，其 on_release 在帧边界调用，
记录在回调之后销毁
请参见：
    je_srp_pass_register
*/
struct je_srp_pass_t;
typedef je_srp_pass_t je_SrpPass;

/*
je_srp_pass_event_t [枚举]
pass 的注入事件，决定它在帧结构中的执行时机；数值即等级
    * 只能取下列枚举值，分发按相等匹配，中间值没有意义；事件之间的间隔 10000 只是编号上
      的余地——新增事件时可以插在相邻事件之间而不必改动既有值，不是可以自由取值的等级
    * FRAME_*：每帧一次，对全部管线按注册顺序执行
    * CAMERA_*：每相机一次，只对相机切片包含该相机的管线执行，顺序为
      SETUP → CULL → PRE_RENDER → RENDER → POST_RENDER → AFTER_RENDER。
      帧结构以管线为主序：每条管线按注册顺序处理自己的全部相机，一个相机在一条
      管线下完整走完上述事件后，才轮到下一个相机或下一条管线
    * 同一管线、同一事件内按 (queue_index, 注册序) 升序执行；queue_index 不跨管线
请参见：
    je_srp_pipeline_register
*/
typedef enum je_srp_pass_event_t
{
    JE_SRP_PASS_EVENT_FRAME_PRE           = 0,      /* 相机矩阵更新之前：改组件、准备帧级资源 */
    JE_SRP_PASS_EVENT_CAMERA_SETUP        = 10000,  /* 渲染设置：目标、清屏、跳过（无命令缓冲） */
    JE_SRP_PASS_EVENT_CAMERA_CULL         = 20000,  /* 剔除 / 排序 / 合批：管线构建自己的绘制列表 */
    JE_SRP_PASS_EVENT_CAMERA_PRE_RENDER   = 30000,  /* 主几何之前：阴影、预清屏、背景 */
    JE_SRP_PASS_EVENT_CAMERA_RENDER       = 40000,  /* 主几何 */
    JE_SRP_PASS_EVENT_CAMERA_POST_RENDER  = 50000,  /* 后处理：最后一步写回 final_target */
    JE_SRP_PASS_EVENT_CAMERA_AFTER_RENDER = 60000,  /* 后处理之后的叠加：调试、选中框 */
    JE_SRP_PASS_EVENT_FRAME_POST          = 100000, /* 全部相机之后：动态顶点封口、屏幕空间叠加 */
} je_srp_pass_event_t;
typedef je_srp_pass_event_t je_SrpPassEvent;

/*
je_srp_clear_t [枚举]
开启 pass 时的清屏项
    * COLOR 只清颜色附件 0：相机 pass 取 clear_color_value，帧 pass 取调用方给的颜色
    * DEPTH 清深度为 1.0
*/
typedef enum je_srp_clear_t
{
    JE_SRP_CLEAR_NONE        = 0,
    JE_SRP_CLEAR_COLOR       = 1,
    JE_SRP_CLEAR_DEPTH       = 2,
    JE_SRP_CLEAR_COLOR_DEPTH = 3,
} je_srp_clear_t;
typedef je_srp_clear_t je_SrpClear;

/*
je_srp_frame_data_t [类型]
帧事实；全部 pass 回调期间有效，不可跨帧保存
    * update_command 是本帧的资源更新链（je_graphic_cmd_update_* /
      je_graphic_cmd_upload_texture_*），先于本帧全部绘制提交，窗口最小化
      跳过绘制时也会提交
    * screen_width / height 是画面逻辑尺寸，framebuffer_width / height 是屏幕
      缓冲区像素尺寸；后者为 0（窗口最小化）时不得对屏幕申请 pass
    * time 与共用 UBO 中的时间四元组一致
*/
typedef struct je_srp_frame_data_t
{
    je_srp_t* srp;
    je_game_world_t* world;
    /* OPTIONAL: 图形线程启动失败时为 nullptr */ je_gl_context_t* graphic_context;
    je_gl_command_buffer_t* update_command;
    size_t screen_width;
    size_t screen_height;
    size_t framebuffer_width;
    size_t framebuffer_height;
    float time[4];
} je_srp_frame_data_t;
typedef je_srp_frame_data_t je_SrpFrameData;

/*
je_srp_camera_data_t [类型]
相机数据 = 该相机在管线相机切片中的行 + SRP 计算的事实 + 渲染设置；仅回调期间有效
    * camera 只作标识与相等比较，不得用于索引组件；需要组件数据请声明到管线的
      相机视图（components），或用切片查询迭代
    * components 按管线声明的相机视图顺序；视图中的可选组件在该相机上不存在时为 nullptr
    * 事实（只读）：final_target 为 nullptr 表示屏幕；target_width / height 是
      final_target 像素尺寸，display_width / height 是布局尺寸，pixel_scale_x / y
      为二者之比；viewport 是归一化视口 (x, y, width, height)；
      view / projection / view_projection / inv_projection 为行主序 float[4][4]
      （行向量约定 v * M，平移位于第 3 行），与共用 UBO 中的布局一致；
      world_position 是相机世界坐标；frustum_plane_normals / distances 由
      view_projection 提取，是 GPU 实际裁剪的 6 个平面（法向指向视锥内部），顺序为
      左、右、下、上、近、远。近平面是裁剪空间 z = 0 的那个面（引擎的 NDC z ∈ [0, 1]，
      所有后端一致）：透视相机落在视图空间 z = znear；正交相机落在 z = 0——
      ortho_projection 本身不在 znear 处裁剪，相机原点前方的物体都不会被近平面剔除；
      camera_uniform 是绑定位置 0 的相机 UBO，本帧内容已上传
    * 设置（仅 CAMERA_SETUP 期间可改，供管线后续的 pass 读取）：scene_target 为 nullptr
      表示几何直接画到 final_target；clear 是该相机的清屏意图（SRP 缺省取自 Camera::Clear：
      有则清颜色，深度总是清），清屏色为 clear_color_value，pass 把它原样传给
      je_srp_camera_pass_begin 或按自己的需要另行决定；skip 为 true 时该相机在本管线下
      不再执行
*/
typedef struct je_srp_camera_data_t
{
    je_game_entity_t camera;

    void* const* components;
    size_t component_count;

    /* ---- 事实 ---- */
    je_gl_frame_buffer_t* /* OPTIONAL: nullptr 表示屏幕 */ final_target;
    size_t target_width;
    size_t target_height;
    size_t display_width;
    size_t display_height;
    float pixel_scale_x;
    float pixel_scale_y;
    float viewport[4];
    float view[4][4];
    float projection[4][4];
    float view_projection[4][4];
    float inv_projection[4][4];
    float znear;
    float zfar;
    float world_position[3];
    float frustum_plane_normals[6][3];
    float frustum_plane_distances[6];
    je_gl_uniform_buffer_t* camera_uniform;

    /* ---- 设置（CAMERA_SETUP 可改） ---- */
    je_gl_frame_buffer_t* /* OPTIONAL: nullptr 表示直接画到 final_target */ scene_target;
    je_srp_clear_t clear;
    float clear_color_value[4];
    bool skip;

    /* ---- 内部：je_srp_camera_pass_begin 取命令缓冲用的渲染分支（同相机的各管线共用），
            首次渲染该相机时分配，CAMERA_SETUP 期间为 nullptr；调用方不得读写 ---- */
    je_render_branch_t* /* OPTIONAL */ _m_branch;
} je_srp_camera_data_t;
typedef je_srp_camera_data_t je_SrpCameraData;

/*
je_srp_context_t [类型]
pass 回调的上下文；仅在回调执行期间有效，自身携带回调内各接口所需的全部状态
    * frame 总是有效；camera 在 FRAME_* 事件为 nullptr
*/
typedef struct je_srp_context_t
{
    je_srp_pass_event_t event;
    je_srp_frame_data_t* frame;
    je_srp_pipeline_t* pipeline;
    je_srp_camera_data_t* /* OPTIONAL: FRAME_* 事件为 nullptr */ camera;

    /* ---- 内部：je_srp_target_get 的租约上下文 id（帧本身，或某条管线下的一台相机）；
            调用方不得读写 ---- */
    uint64_t _m_target_context;
} je_srp_context_t;
typedef je_srp_context_t je_SrpContext;

/*
je_srp_pass_func_t [类型别名]
pass 回调：由 SRP 在其 GraphicUpdate 所在线程按事件顺序调用
    * userdata 是注册时传入的用户数据，原样回传
*/
typedef void (*je_srp_pass_func_t)(je_srp_context_t* context, void* userdata);
typedef je_srp_pass_func_t je_SrpPassFunc;

/*
je_srp_free_func_t [类型别名]
解除注册时的清理回调：以注册时的 userdata 调用一次，用于释放 userdata
    * 由 SRP 在其 GraphicUpdate 所在线程的帧边界调用（SRP 系统销毁时在析构线程）
    * 仅对注册成功的对象调用；可为 nullptr 表示不需要清理
    * 回调内可以调用解除接口（含解除自己）。SRP 系统销毁期间（析构线程上）不得调用
      je_srp_pipeline_register / je_srp_pass_register：此后不会再有帧边界落地变更，
      新注册的记录会被直接丢弃而泄漏，Debug 构建断言失败
*/
typedef void (*je_srp_free_func_t)(void* userdata);
typedef je_srp_free_func_t je_SrpFreeFunc;

/*
je_srp_pipeline_desc_t [类型]
管线注册描述
    * name 用于诊断与 je_srp_pipeline_find；注册时拷贝，允许重名（find 返回首个匹配）
    * camera_requirements 是管线相机切片的需求：前 camera_view_count 项是视图
      （即回调中 components 的内容与顺序，kind 只能是 CONTAINS 或 MAYNOT），其余是
      归属规则（CONTAINS / EXCEPT / ANYOF_n）；必须包含 CONTAINS Camera::Projection
    * SRP 交给管线处理的相机 = 管线相机切片 ∩ SRP 可处理的相机，按 rend_queue 升序
    * 相机切片需求相同的管线共用同一份切片查询缓存
请参见：
    je_srp_pipeline_register
    je_ecs_requirements_collect
*/
typedef struct je_srp_pipeline_desc_t
{
    const char* name;
    const je_component_requirement_t* camera_requirements;
    size_t camera_requirement_count;
    size_t camera_view_count;
    /* OPTIONAL */ je_srp_free_func_t on_release;
    /* OPTIONAL */ void* userdata;
} je_srp_pipeline_desc_t;
typedef je_srp_pipeline_desc_t je_SrpPipelineDesc;

/*
je_srp_pass_desc_t [类型]
pass 注册描述
    * name 用于诊断与 je_srp_pass_find；注册时拷贝，允许重名（find 范围为所在管线）
    * queue_index 是同管线、同事件内的排序序，越小越先；相同时按注册顺序
*/
typedef struct je_srp_pass_desc_t
{
    const char* name;
    je_srp_pass_event_t event;
    int queue_index;
    je_srp_pass_func_t execute;
    /* OPTIONAL */ je_srp_free_func_t on_release;
    /* OPTIONAL */ void* userdata;
} je_srp_pass_desc_t;
typedef je_srp_pass_desc_t je_SrpPassDesc;

/*
je_srp_target_desc_t [类型]
瞬态渲染目标描述
    * width / height 为 0 时该轴取相对尺寸：上下文像素尺寸 × scale，最小 1 像素
      （相机上下文取视口像素尺寸 target × viewport，帧上下文取 framebuffer_*）；
      非 0 时为绝对像素尺寸，对应的 scale 不生效
    * color_formats / color_attachment_count 描述颜色附件（至少 1 个）；
      depth_attachment 决定是否带深度附件
*/
typedef struct je_srp_target_desc_t
{
    size_t width;
    size_t height;
    float scale_x;
    float scale_y;
    size_t color_attachment_count;
    const je_gl_texture_format_t* color_formats;
    bool depth_attachment;
} je_srp_target_desc_t;
typedef je_srp_target_desc_t je_SrpTargetDesc;

/*
je_srp_draw_uniforms_t [类型]
一次绘制的内建 uniform：JE_M / JE_MV / JE_MVP / JE_LOCAL_SCALE / JE_UV_TILING /
JE_UV_OFFSET / JE_COLOR / JE_ARRAY_LAYER
    * 矩阵项是 OPTIONAL：nullptr 表示不设置；其余项总是写入；
      着色器未声明的项由实现跳过
    * 矩阵为行主序 float[4][4]，行向量约定 v * M
请参见：
    je_srp_draw_uniforms_set
    je_srp_mesh_draw
*/
typedef struct je_srp_draw_uniforms_t
{
    /* OPTIONAL */ const float (*model)[4];
    /* OPTIONAL */ const float (*model_view)[4];
    /* OPTIONAL */ const float (*model_view_projection)[4];
    float local_scale[3];
    float uv_tiling[2];
    float uv_offset[2];
    float color[4];
    float array_layer;
} je_srp_draw_uniforms_t;
typedef je_srp_draw_uniforms_t je_SrpDrawUniforms;

/*
je_srp_mesh_draw_desc_t [类型]
一次绘制描述
    * 绘制数量为 vertex 的 m_index_count
    * override_pipeline 为 nullptr 时使用 je_srp_gl_pipeline_get(shader, vertex)
请参见：
    je_srp_mesh_draw
*/
typedef struct je_srp_mesh_draw_desc_t
{
    je_gl_command_buffer_t* command;
    je_gl_vertex_t* vertex;
    je_gl_shader_t* shader;
    const je_srp_draw_uniforms_t* uniforms;
    /* OPTIONAL: nullptr 表示按 (shader, vertex) 取缓存的 GPU pipeline */ je_gl_pipeline_t* override_pipeline;
    uint32_t instance_count;
} je_srp_mesh_draw_desc_t;
typedef je_srp_mesh_draw_desc_t je_SrpMeshDrawDesc;

/*
je_srp_system_get [基本接口]
从指定世界获取 SRP 系统实例
    * 世界未安装 Graphic::ScriptableRenderPipelineSystem 时返回 nullptr
    * 系统经世界命令缓冲落地：通过 je_ecs_world_system_instance_add 添加后，要到
      下一次世界更新才能在此获取到，此前返回 nullptr
请参见：
    je_srp_t
    je_ecs_world_system_instance_add
*/
JE_API /* OPTIONAL */ je_srp_t* je_srp_system_get(je_game_world_t* world);

/*
je_srp_pipeline_register [基本接口]
注册一条渲染管线
    * 句柄立即可用于注册 pass；管线从下一帧起参与渲染
    * 多条管线的相机切片可以重叠（同一相机被多条管线声明）：各管线按注册顺序依次
      处理该相机，共用它在 SRP 中本帧的渲染分支与相机 UBO，命令缓冲按申请顺序提交；
      因此先注册的管线对该相机的输出先于后注册的管线
    * 可从任意线程调用；SRP 系统销毁时仍注册的管线在此清理（调用 on_release）
请参见：
    je_srp_pipeline_unregister
    je_srp_pipeline_desc_t
*/
JE_API je_srp_pipeline_t* /* NOT NULL */ je_srp_pipeline_register(
    je_srp_t* srp,
    const je_srp_pipeline_desc_t* desc);

/*
je_srp_pipeline_unregister [基本接口]
解除管线及其全部 pass，从下一帧起不再执行
    * 管线已解除时返回 false；pipeline 须属于 srp
    * on_release（先各 pass、后管线）在帧边界由 SRP 所在线程调用；userdata 须在其中
      释放，而不是在本函数返回后
    * 可从任意线程调用
请参见：
    je_srp_pipeline_register
*/
JE_API bool je_srp_pipeline_unregister(
    je_srp_t* srp,
    je_srp_pipeline_t* pipeline);

/*
je_srp_pipeline_find [基本接口]
按名字查找管线；未找到或已解除受理时返回 nullptr
    * 允许重名时返回首个匹配（注册顺序）
*/
JE_API /* OPTIONAL */ je_srp_pipeline_t* je_srp_pipeline_find(
    je_srp_t* srp,
    const char* name);

/*
je_srp_pass_register [基本接口]
向管线注册一个 pass，从下一帧起执行
    * 回调由 SRP 在其 GraphicUpdate 所在线程执行；执行期间 SRP 不持锁，
      回调内可调用任何 je_srp_* 接口（变更从下一帧起生效）
    * event 必须是 je_srp_pass_event_t 的枚举值
    * 可从任意线程调用
请参见：
    je_srp_pass_desc_t
    je_srp_pass_event_t
*/
JE_API je_srp_pass_t* /* NOT NULL */ je_srp_pass_register(
    je_srp_pipeline_t* pipeline,
    const je_srp_pass_desc_t* desc);

/*
je_srp_pass_unregister [基本接口]
解除 pass，从下一帧起不再执行
    * pass 已解除时返回 false；pass 须属于 pipeline
    * 其余约定同 je_srp_pipeline_unregister
*/
JE_API bool je_srp_pass_unregister(
    je_srp_pipeline_t* pipeline,
    je_srp_pass_t* pass);

/*
je_srp_pass_enabled_set [基本接口]
启用或停用 pass（停用的 pass 不执行但保留注册），从下一帧起生效
*/
JE_API void je_srp_pass_enabled_set(
    je_srp_pipeline_t* pipeline,
    je_srp_pass_t* pass,
    bool enabled);

/*
je_srp_pass_find [基本接口]
在管线内按名字查找 pass；未找到或已解除受理时返回 nullptr
    * 允许重名时返回首个匹配（注册顺序）
*/
JE_API /* OPTIONAL */ je_srp_pass_t* je_srp_pass_find(
    je_srp_pipeline_t* pipeline,
    const char* name);

/*
je_srp_frame_priority_set [基本接口]
设置帧分支的提交优先级（FRAME_POST 的绘制落在该分支），从下一帧起生效
    * 与其它注册变更一样在帧边界落地，不影响正在进行的帧；缺省 INT32_MAX，即排在全部相机之后
*/
JE_API void je_srp_frame_priority_set(
    je_srp_t* srp,
    int priority);

/*
je_srp_camera_pass_begin [基本接口]
为当前相机 pass 申请一个命令缓冲并开启 pass；CAMERA_CULL 及之后的事件可用
    * CAMERA_SETUP 阶段该相机的渲染分支尚未分配，没有命令缓冲
    * 命令缓冲取自该相机在本帧的渲染分支（各管线、各 pass 共用，按申请顺序提交）
    * target 为 nullptr 表示 final_target；画中间目标（含 scene_target）须显式传入
    * 视口：画到 final_target 时取相机视口矩形（与投影尺寸同一取整规则），其它目标取整幅
    * 按 clear 清屏，随后绑定 camera_uniform（绑定位置 0）；pass 可再绑定其它 UBO 覆盖。
      pass 在提交时自动结束
    * 清屏颜色取 clear_color（如 G-buffer 的法线清屏值）；nullptr 时取相机的 clear_color_value
请参见：
    je_srp_camera_data_t
    je_srp_frame_pass_begin
    je_graphic_branch_new_command_buffer
*/
JE_API je_gl_command_buffer_t* /* NOT NULL */ je_srp_camera_pass_begin(
    const je_srp_context_t* context,
    /* OPTIONAL: nullptr 表示 final_target */ je_gl_frame_buffer_t* target,
    je_srp_clear_t clear,
    /* OPTIONAL: nullptr 表示相机的 clear_color_value；clear 含 COLOR 时使用 */ const float clear_color[4]);

/*
je_srp_frame_pass_begin [基本接口]
在帧分支上申请一个命令缓冲并开启 pass；仅 FRAME_POST 事件可用
    * target 为 nullptr 表示屏幕；viewport 为 nullptr 表示整幅目标
    * clear_color 仅在 clear 含 COLOR 时读取
    * 帧缓冲尺寸为 0 时不得对屏幕申请 pass
请参见：
    je_srp_frame_priority_set
*/
JE_API je_gl_command_buffer_t* /* NOT NULL */ je_srp_frame_pass_begin(
    const je_srp_context_t* context,
    /* OPTIONAL: nullptr 表示屏幕 */ je_gl_frame_buffer_t* target,
    /* OPTIONAL: nullptr 表示整幅目标 */ const je_gl_viewport_t* viewport,
    je_srp_clear_t clear,
    /* OPTIONAL: clear 含 COLOR 时使用 */ const float clear_color[4]);

/*
je_srp_target_get [基本接口]
取得瞬态渲染目标；借用引用，本帧内有效
    * slot 是当前上下文内的目标名，同一上下文内任何 pass 以同 slot 请求都得到同一目标，
      pass 之间以此传递中间目标；同一 slot 的描述必须一致
    * 上下文是帧本身（FRAME_PRE 与 FRAME_POST 共享同一个帧上下文），或某条管线下的
      一台相机——按 (管线, 相机) 隔离：同一相机被多条管线声明时，各管线的同名 slot
      是不同目标，管线之间不会意外别名彼此的中间目标。跨管线共享目标请走
      scene_target（先处理的管线设置、后处理的管线读取）或管线自己的数据，不要靠 slot
    * 池按描述复用目标，闲置 60 帧后回收；引用计数保证在飞帧安全
    * 返回值归 SRP 所有，不得 close；需要跨帧持有的目标请自行创建
请参见：
    je_srp_target_desc_t
    je_graphic_framebuf_attachment_texture_get
*/
JE_API je_gl_frame_buffer_t* /* NOT NULL */ je_srp_target_get(
    const je_srp_context_t* context,
    uint32_t slot,
    const je_srp_target_desc_t* desc);

/*
je_srp_camera_frustum_test_sphere / je_srp_camera_frustum_test_aabb [基本接口]
包围球 / 轴对齐包围盒与相机视锥相交（或位于其内）时返回 true
    * 视锥平面取自 camera 的 frustum_plane_normals / distances，即 GPU 实际裁剪的平面
      （近平面的位置见 je_srp_camera_data_t），所以测试通过而被 GPU 裁掉、或反之的情况
      只来自测试本身的保守性（球 / AABB 比实际几何大），不来自平面
    * center / min / max 为世界坐标
*/
JE_API bool je_srp_camera_frustum_test_sphere(
    const je_srp_camera_data_t* camera,
    const float center[3],
    float radius);
JE_API bool je_srp_camera_frustum_test_aabb(
    const je_srp_camera_data_t* camera,
    const float min[3],
    const float max[3]);

/*
je_srp_gl_pipeline_get [基本接口]
取得 (着色器, 顶点拓扑) 对应的 GPU pipeline
    * 固定功能状态取自着色器，拓扑取自顶点类型；SRP 缓存并持有，调用方不得 close
    * 缓存项在 SRP 系统的生命周期内不淘汰，只在系统销毁时统一 close。GPU pipeline 持有着色器
      的引用，因此一个 (着色器, 拓扑) 组合经本函数（或 je_srp_mesh_draw /
      je_srp_fullscreen_draw）用过之后，其着色器程序会一直驻留到 SRP 系统销毁——调用方随后
      对着色器 je_graphic_shader_close 也不会让它释放。当前引擎的着色器集合在运行期是固定的，
      这样没有问题；若日后需要动态加载 / 卸载着色器，这里要引入淘汰策略
请参见：
    je_graphic_pipeline_create
*/
JE_API je_gl_pipeline_t* /* NOT NULL */ je_srp_gl_pipeline_get(
    const je_srp_context_t* context,
    je_gl_shader_t* shader,
    je_gl_vertex_t* vertex);

/*
je_srp_draw_uniforms_set [基本接口]
向已绑定的 GPU pipeline 写入内建 uniform（着色器未声明的项跳过）
请参见：
    je_srp_draw_uniforms_t
*/
JE_API void je_srp_draw_uniforms_set(
    je_gl_command_buffer_t* command,
    je_gl_pipeline_t* pipeline,
    const je_srp_draw_uniforms_t* uniforms);

/*
je_srp_mesh_draw [基本接口]
一次绘制：绑定 pipeline（override_pipeline 或 je_srp_gl_pipeline_get）与顶点，写入
内建 uniform，然后 draw_indexed
    * 纹理由调用方此前用 je_graphic_cmd_bind_texture_* 绑定，pass 内持续有效
    * 需要自定义 uniform 时：je_srp_gl_pipeline_get + je_graphic_cmd_bind_pipeline /
      je_graphic_cmd_bind_vertex，je_srp_draw_uniforms_set，
      je_graphic_cmd_set_uniform_*，最后 je_graphic_cmd_draw_indexed
请参见：
    je_srp_mesh_draw_desc_t
*/
JE_API void je_srp_mesh_draw(
    const je_srp_context_t* context,
    const je_srp_mesh_draw_desc_t* desc);

/*
je_srp_fullscreen_draw [基本接口]
用给定着色器画一个覆盖当前 pass 视口的全屏四边形
    * 四边形顶点布局：pos float3（NDC ±1）+ uv float2；着色器的顶点输入须以其为前缀
    * 固定功能状态（含剔除模式）取自着色器；四边形的正面与引擎精灵四边形同向
      （COUNTER_CLOCKWISE），按 CULL (BACK) 写的着色器可以直接用于全屏 pass
    * JE_M / JE_MV / JE_MVP 置为单位矩阵，其余内建 uniform 取缺省值
    * 纹理由调用方此前绑定
*/
JE_API void je_srp_fullscreen_draw(
    const je_srp_context_t* context,
    je_gl_command_buffer_t* command,
    je_gl_shader_t* shader);

/*
je_srp_slice_collection_query [基本接口]
借出 SRP 系统的切片查询缓存，供 pass 迭代切片（C++ 封装的 srp::Context::query_entity）
    * 语义同 je_ecs_world_slice_dependence_query：返回 false 时由调用方初始化
      requirements 并调用 je_ecs_world_collection_update；取得的缓存仅当前帧有效
    * 仅可在 pass 回调内、SRP 所在线程调用
请参见：
    je_ecs_world_slice_dependence_query
    je_ecs_world_collection_update
*/
JE_API bool je_srp_slice_collection_query(
    je_srp_t* srp,
    je_type_hash_t slice_type_hash,
    je_requirement_collection_t** out_collection);

JE_FORCE_CAPI_END

#ifdef __cplusplus
#include "jeecs/components.hpp"

#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace jeecs
{
    namespace graphic
    {
        // SRP 的 C++ 封装：对 je_srp_* 的零开销包装，外加类型化的切片声明。
        namespace srp
        {
            class Context;

            namespace detail
            {
                // 把行里的组件指针还原为视图声明的类型：T& 解引用，U* 原样
                template <typename ComponentT>
                inline ComponentT cast_component(void* component)
                {
                    using origin_type = typing::origin_t<ComponentT>;
                    if constexpr (std::is_reference_v<ComponentT>)
                        return *static_cast<origin_type*>(component);
                    else
                        return static_cast<origin_type*>(component);
                }
            }

            // pass 回调上下文的零开销视图；仅在回调期间有效。
            class Context
            {
                je_srp_context_t* _m_context;

                template <typename CameraView, size_t... Index>
                typename CameraView::components camera_row_impl(std::index_sequence<Index...>) const
                {
                    using components = typename CameraView::components;
                    return components{
                        detail::cast_component<std::tuple_element_t<Index, components>>(
                            _m_context->camera->components[Index])... };
                }

            public:
                explicit Context(je_srp_context_t* context) noexcept
                    : _m_context(context)
                {
                    assert(_m_context != nullptr);
                }

                je_srp_context_t* handle() const noexcept { return _m_context; }
                je_srp_pass_event_t event() const noexcept { return _m_context->event; }
                je_srp_frame_data_t* frame() const noexcept { return _m_context->frame; }
                je_srp_pipeline_t* pipeline() const noexcept { return _m_context->pipeline; }

                /* OPTIONAL: FRAME_* 事件为 nullptr */
                je_srp_camera_data_t* camera() const noexcept
                {
                    return _m_context->camera;
                }

                // 相机在管线相机切片中的行，按 CameraView 解包；CameraView 须与注册管线时的一致
                template <typename CameraView>
                typename CameraView::components camera_row() const
                {
                    assert(_m_context->camera != nullptr);
                    return camera_row_impl<CameraView>(
                        std::make_index_sequence<std::tuple_size_v<typename CameraView::components>>{});
                }

                je_gl_command_buffer_t* camera_pass_begin(
                    /* OPTIONAL: nullptr 表示 final_target */ je_gl_frame_buffer_t* target,
                    je_srp_clear_t clear) const
                {
                    return je_srp_camera_pass_begin(_m_context, target, clear, nullptr);
                }
                // clear_color 为 nullptr 时取相机的 clear_color_value
                je_gl_command_buffer_t* camera_pass_begin(
                    /* OPTIONAL: nullptr 表示 final_target */ je_gl_frame_buffer_t* target,
                    je_srp_clear_t clear,
                    /* OPTIONAL */ const float clear_color[4]) const
                {
                    return je_srp_camera_pass_begin(_m_context, target, clear, clear_color);
                }
                je_gl_command_buffer_t* frame_pass_begin(
                    /* OPTIONAL: nullptr 表示屏幕 */ je_gl_frame_buffer_t* target,
                    /* OPTIONAL: nullptr 表示整幅目标 */ const je_gl_viewport_t* viewport,
                    je_srp_clear_t clear) const
                {
                    return je_srp_frame_pass_begin(_m_context, target, viewport, clear, nullptr);
                }
                je_gl_command_buffer_t* frame_pass_begin(
                    /* OPTIONAL: nullptr 表示屏幕 */ je_gl_frame_buffer_t* target,
                    /* OPTIONAL: nullptr 表示整幅目标 */ const je_gl_viewport_t* viewport,
                    je_srp_clear_t clear,
                    /* OPTIONAL: clear 含 COLOR 时使用 */ const float clear_color[4]) const
                {
                    return je_srp_frame_pass_begin(_m_context, target, viewport, clear, clear_color);
                }
                je_gl_frame_buffer_t* target_get(
                    uint32_t slot, const je_srp_target_desc_t* desc) const
                {
                    return je_srp_target_get(_m_context, slot, desc);
                }

                // 迭代切片：借 SRP 系统的切片缓存（同帧同切片只刷新一次）；返回值仅本回调内有效。
                // 返回 entity_slice（带实体句柄），与 game_system::query_entity 同义——pass 构建绘制
                // 列表时几乎总要实体句柄作排序键，所以这里只提供这一种，命名跟随 game_system。
                // 取缓存须经 je_srp_slice_collection_query：公共头里 je_srp_t 不完整，不能当
                // game_system 用；未命中后的初始化与系统侧共用 collection::init_slice_cache
                template <typename View, typename... Requirements>
                typename collection<View, Requirements...>::entity_slice query_entity() const
                {
                    using slice_collection = collection<View, Requirements...>;
                    je_requirement_collection_t* requirement_collection;
                    if (!je_srp_slice_collection_query(_m_context->frame->srp,
                            typeid(slice_collection).hash_code(), &requirement_collection))
                    {
                        slice_collection::init_slice_cache(
                            _m_context->frame->world, requirement_collection);
                    }
                    return typename slice_collection::entity_slice(requirement_collection);
                }

                void mesh_draw(const je_srp_mesh_draw_desc_t* desc) const
                {
                    je_srp_mesh_draw(_m_context, desc);
                }
                void fullscreen_draw(je_gl_command_buffer_t* command, je_gl_shader_t* shader) const
                {
                    je_srp_fullscreen_draw(_m_context, command, shader);
                }
                je_gl_pipeline_t* gl_pipeline_get(je_gl_shader_t* shader, je_gl_vertex_t* vertex) const
                {
                    return je_srp_gl_pipeline_get(_m_context, shader, vertex);
                }
                static void draw_uniforms_set(
                    je_gl_command_buffer_t* command,
                    je_gl_pipeline_t* pipeline,
                    const je_srp_draw_uniforms_t* uniforms)
                {
                    je_srp_draw_uniforms_set(command, pipeline, uniforms);
                }
            };

            namespace detail
            {
                template <typename Func>
                inline je_srp_pass_t* pass_register_impl(
                    je_srp_pipeline_t* pipeline,
                    const std::string& name,
                    je_srp_pass_event_t event,
                    int queue_index,
                    Func&& func)
                {
                    using func_type = std::decay_t<Func>;
                    static_assert(std::is_invocable_v<const func_type&, const Context&>,
                        "pass function must be callable as void(const srp::Context&)");

                    auto* holder = new func_type(std::forward<Func>(func));
                    const je_srp_pass_desc_t desc{
                        name.c_str(),
                        event,
                        queue_index,
                        [](je_srp_context_t* context, void* userdata)
                            { (*static_cast<func_type*>(userdata))(Context(context)); },
                        [](void* userdata) { delete static_cast<func_type*>(userdata); },
                        holder };
                    return je_srp_pass_register(pipeline, &desc);
                }
            }

            // 管线相机视图：首项固定为 Camera::Projection&（SRP 的要求），其后是管线自己的相机组件
            template <typename... Components>
            using camera_view = slice_requirement::view<Camera::Projection&, Components...>;

            // 注册管线：CameraView 决定回调中 components 的内容与顺序；Requirements 是归属规则。
            // 需求列表与 collection<CameraView, Requirements...> 的同一份逻辑收集
            // （collect_requirements），二者描述同一个切片
            template <typename CameraView, typename... Requirements>
            inline je_srp_pipeline_t* pipeline_register(
                je_srp_t* srp,
                std::string_view name,
                /* OPTIONAL */ je_srp_free_func_t on_release,
                /* OPTIONAL */ void* userdata)
            {
                using slice_collection = collection<CameraView, Requirements...>;
                static_assert(slice_requirement::traits::is_view<CameraView>,
                    "CameraView must be a slice view (view typesof(...))");

                basic::vector<je_component_requirement_t> requirements;
                const size_t view_count = slice_collection::collect_requirements(&requirements);

                const std::string name_string(name);
                const je_srp_pipeline_desc_t desc{
                    name_string.c_str(),
                    requirements.data(),
                    requirements.size(),
                    view_count,
                    on_release,
                    userdata };
                return je_srp_pipeline_register(srp, &desc);
            }

            // 注册 pass：func 以 const srp::Context& 为参数，可捕获；堆上持有，解除时释放
            template <typename Func>
            inline je_srp_pass_t* pass_register(
                je_srp_pipeline_t* pipeline,
                std::string_view name,
                je_srp_pass_event_t event,
                int queue_index,
                Func&& func)
            {
                return detail::pass_register_impl(
                    pipeline, std::string(name), event, queue_index, std::forward<Func>(func));
            }
            template <typename Func>
            inline je_srp_pass_t* pass_register(
                je_srp_pipeline_t* pipeline,
                std::string_view name,
                je_srp_pass_event_t event,
                Func&& func)
            {
                return pass_register(pipeline, name, event, 0, std::forward<Func>(func));
            }

            inline je_srp_t* system_get(game_world world)
            {
                return je_srp_system_get(world.handle());
            }
            inline bool pipeline_unregister(je_srp_t* srp, je_srp_pipeline_t* pipeline)
            {
                return je_srp_pipeline_unregister(srp, pipeline);
            }
            inline je_srp_pipeline_t* pipeline_find(je_srp_t* srp, std::string_view name)
            {
                const std::string name_string(name);
                return je_srp_pipeline_find(srp, name_string.c_str());
            }
            inline je_srp_pass_t* pass_find(je_srp_pipeline_t* pipeline, std::string_view name)
            {
                const std::string name_string(name);
                return je_srp_pass_find(pipeline, name_string.c_str());
            }
            inline bool pass_unregister(je_srp_pipeline_t* pipeline, je_srp_pass_t* pass)
            {
                return je_srp_pass_unregister(pipeline, pass);
            }
            inline void pass_enabled_set(je_srp_pipeline_t* pipeline, je_srp_pass_t* pass, bool enabled)
            {
                je_srp_pass_enabled_set(pipeline, pass, enabled);
            }
            inline void frame_priority_set(je_srp_t* srp, int priority)
            {
                je_srp_frame_priority_set(srp, priority);
            }

            // 内建 uniform 的缺省值：不设矩阵、缩放 (1, 1, 1)、不平铺不偏移、白色、层号 0
            inline je_srp_draw_uniforms_t default_draw_uniforms() noexcept
            {
                je_srp_draw_uniforms_t uniforms{};
                uniforms.local_scale[0] = uniforms.local_scale[1] = uniforms.local_scale[2] = 1.f;
                uniforms.uv_tiling[0] = uniforms.uv_tiling[1] = 1.f;
                uniforms.color[0] = uniforms.color[1] = uniforms.color[2] = uniforms.color[3] = 1.f;
                return uniforms;
            }

            inline bool frustum_test_sphere(
                const je_srp_camera_data_t* camera, const math::vec3& center, float radius)
            {
                const float c[3] = { center.x, center.y, center.z };
                return je_srp_camera_frustum_test_sphere(camera, c, radius);
            }
            inline bool frustum_test_aabb(
                const je_srp_camera_data_t* camera, const math::vec3& min, const math::vec3& max)
            {
                const float lo[3] = { min.x, min.y, min.z };
                const float hi[3] = { max.x, max.y, max.z };
                return je_srp_camera_frustum_test_aabb(camera, lo, hi);
            }
        }
    }
}
#endif
