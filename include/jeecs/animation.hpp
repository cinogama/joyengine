#pragma once

// ============================================================================
// jeecs/animation.hpp —— 动画：动画集资源与播放器运行时状态（je_animation_* C API）
// =============================================================================

#include "jeecs/prefix.hpp"
#include "jeecs/typing.hpp"
#include "jeecs/file.hpp"
#include "jeecs/cache.hpp"

JE_FORCE_CAPI

/////////////////////////// ANIMATION RESOURCE /////////////////////////////////

/*
je_animation_value_type_t [类型]
动画轨道中一个数据值的类型标记，与缓存文档中写入的 type 字段一致
*/
typedef enum je_animation_value_type_t
{
    JE_ANIMATION_VALUE_INT = 0,
    JE_ANIMATION_VALUE_FLOAT,
    JE_ANIMATION_VALUE_VEC2,
    JE_ANIMATION_VALUE_VEC3,
    JE_ANIMATION_VALUE_VEC4,
    JE_ANIMATION_VALUE_QUAT4,
} je_animation_value_type_t;

/*
je_animation_interp_mode_t [类型]
关键帧与其下一个关键帧之间的插值方式：
    * CONSTANT —— 保持当前值直到下一个关键帧（阶跃）
    * LINEAR   —— 线性插值；QUAT4 为 slerp，INT 为线性后取整
    * HERMITE  —— 三次 hermite 插值，使用关键帧切线（QUAT4/INT 不支持）
*/
typedef enum je_animation_interp_mode_t
{
    JE_ANIMATION_INTERP_CONSTANT = 0,
    JE_ANIMATION_INTERP_LINEAR,
    JE_ANIMATION_INTERP_HERMITE,
} je_animation_interp_mode_t;

/*
je_animation_tangent_mode_t [类型]
hermite 关键帧切线的来源；生成缓存时 AUTO/LINEAR 被烘焙为具体导数值
*/
typedef enum je_animation_tangent_mode_t
{
    JE_ANIMATION_TANGENT_AUTO = 0,   // Catmull-Rom 自动切线
    JE_ANIMATION_TANGENT_LINEAR,     // 与相邻关键帧线性连接
    JE_ANIMATION_TANGENT_FREE,       // 使用源文件提供的导数值
} je_animation_tangent_mode_t;

/*
je_animation_loop_mode_t [类型]
动作播放到结尾时的循环方式
*/
typedef enum je_animation_loop_mode_t
{
    JE_ANIMATION_LOOP_NONE = 0,   // 停在结尾并结束播放
    JE_ANIMATION_LOOP_REPEAT,     // 回绕到开头继续
    JE_ANIMATION_LOOP_PINGPONG,   // 到达结尾后反向播放
} je_animation_loop_mode_t;

/*
je_animation_track_kind_t [类型]
动画轨道的作用目标类型
*/
typedef enum je_animation_track_kind_t
{
    JE_ANIMATION_TRACK_MEMBER = 0,   // 组件成员轨道
    JE_ANIMATION_TRACK_UNIFORM,      // 着色器 uniform 轨道
} je_animation_track_kind_t;

/*
je_animation_value_t [类型]
动画轨道中的一个数据值。按 m_type 解释 m_value：
    * INT   —— i32
    * FLOAT —— f32
    * VEC2  —— v2[0..1]
    * VEC3  —— v3[0..2]
    * VEC4  —— v4[0..3]
    * QUAT4 —— q4[0..3]（x, y, z, w）
*/
typedef struct je_animation_value_t
{
    uint8_t m_type;
    union
    {
        int32_t i32;
        float f32;
        float v2[2];
        float v3[3];
        float v4[4];
        float q4[4];
    } m_value;
} je_animation_value_t;

/*
je_animation_key_t [类型]
轨道上的一个关键帧：
    * m_interp / m_tangent_mode 描述此关键帧到下一个关键帧的区段
    * m_tangents 为每通道 (入导数, 出导数) 共 通道数*2 个 float，
      仅 HERMITE 区段且切线已烘焙/显式提供时非空
    * m_value 为 QUAT4 时存储四元数 (x, y, z, w)，
      由生成器从源文件中的欧拉角换算
*/
typedef struct je_animation_key_t
{
    float m_time;
    je_animation_value_t m_value;
    uint8_t m_interp;        // je_animation_interp_mode_t
    uint8_t m_tangent_mode;  // je_animation_tangent_mode_t
    float* m_tangents;       // OPTIONAL：仅 HERMITE 区段持有
} je_animation_key_t;

/*
je_animation_track_t [类型]
动画中的一个轨道：一列作用于同一目标的关键帧
    * MEMBER 轨道的 m_component_type / m_member_info 在加载时解析并校验，
      无效条目不会保留；实体缺少对应组件时该轨道无效果
    * UNIFORM 轨道通过 Renderer::Shaders 写入自定义 uniform，
      注意其修改的是共享的着色器资源
    * m_offset_mode 为 true 时在原值上叠加，否则直接赋值
    * m_keys 按 m_time 升序排列
*/
typedef struct je_animation_track_t
{
    uint8_t m_kind;  // je_animation_track_kind_t
    bool m_offset_mode;

    const je_type_info_t* m_component_type;  // MEMBER 轨道
    const je_member_info_t* m_member_info;   // MEMBER 轨道

    const char* m_uniform_name;  // UNIFORM 轨道

    uint8_t m_value_type;  // je_animation_value_type_t
    je_animation_key_t* m_keys;
    size_t m_key_count;
} je_animation_track_t;

/*
je_animation_event_t [类型]
动作时间轴上的一个命名事件点，播放越过该时刻时触发，
经 je_animation_animator_events_get 获取
*/
typedef struct je_animation_event_t
{
    float m_time;
    const char* m_name;
} je_animation_event_t;

/*
je_animation_action_data_t [类型]
动画集中的一个动作：一列轨道与事件共享同一条时间轴
    * m_duration 等于所有关键帧与事件时间的最大值
*/
typedef struct je_animation_action_data_t
{
    const char* m_name;
    float m_duration;
    uint8_t m_loop_mode;  // je_animation_loop_mode_t
    je_animation_track_t* m_tracks;
    size_t m_track_count;
    je_animation_event_t* m_events;
    size_t m_event_count;
} je_animation_action_data_t;

/*
je_animation_t [类型]
动画集的只读数据，由 je_animation_open 创建、je_animation_close 释放
    * 该结构不包含任何 C++ 容器，动画数据以连续数组持有
    * 数据在加载完成后不再修改，可被多个组件/实体共享
*/
typedef struct je_animation_t
{
    je_animation_action_data_t* m_actions;
    size_t m_action_count;
} je_animation_t;

/*
je_animation_open [基本接口]
加载 path 指向的动画集：
    * 读取 <path>.je4cache；缓存缺失/失效时先调用
      builtin/script/internal/cache/animation.wo 生成
    * 空路径返回一个不含任何动作的空动画
    * 其他失败情况返回 nullptr 并记录日志
    * 返回的数据使用 je_animation_close 释放
*/
JE_API /* OPTIONAL */ je_animation_t* je_animation_open(const char* path);

/*
je_animation_close [基本接口]
释放 je_animation_open 返回的动画集数据
*/
JE_API void je_animation_close(je_animation_t* animation);

/*
je_animation_action_find [基本接口]
按名称查找动作，找不到返回 nullptr
*/
JE_API /* OPTIONAL */ const je_animation_action_data_t* je_animation_action_find(
    const je_animation_t* animation,
    const char* name);

/////////////////////////// ANIMATOR STATE /////////////////////////////////////

/*
je_animation_animator_t [类型]
动画播放器的运行时状态（不透明句柄），由 Animation::Animator 组件持有：
    * 记录当前动作与播放进度、循环方向、暂停/结束状态、crossfade 过渡、
      已加载的动画集以及本帧触发的事件
    * 由 je_animation_animator_create 创建、je_animation_animator_close 释放
    * 播放控制与状态查询接口（je_animation_animator_*）只操作该句柄，
      不通过实体访问组件；Animation::Animator 的成员方法转发调用这些接口
请参见：
    je_animation_animator_create
    je_animation_animator_close
*/
typedef struct je_animation_animator_t je_animation_animator_t;

/*
je_animation_animator_create [基本接口]
创建动画播放器的运行时状态（空动画、未播放）
    * 使用完毕后需要调用 je_animation_animator_close 释放
    * Animation::Animator 组件在其构造时创建并持有
请参见：
    je_animation_animator_close
*/
JE_API je_animation_animator_t* je_animation_animator_create(void);

/*
je_animation_animator_close [基本接口]
释放 je_animation_animator_create 创建的动画播放器运行时状态
*/
JE_API void je_animation_animator_close(je_animation_animator_t* animator);

/*
je_animation_animator_play [基本接口]
立即播放指定动作，重置进度并清除淡入淡出
    * 由 Animation::AnimatorSystem 在下一帧开始推进
    * 未找到动作时系统记录警告并停止播放
*/
JE_API void je_animation_animator_play(
    je_animation_animator_t* animator,
    const char* action_name);

/*
je_animation_animator_crossfade [基本接口]
在 fade_duration 秒内从当前动作平滑过渡到指定动作；
当前无动作、已结束或时长为 0 时等价于 je_animation_animator_play
*/
JE_API void je_animation_animator_crossfade(
    je_animation_animator_t* animator,
    const char* action_name,
    float fade_duration);

/*
je_animation_animator_stop / pause / resume [基本接口]
停止（清除动作与进度）/ 暂停 / 恢复当前的动画播放
*/
JE_API void je_animation_animator_stop(je_animation_animator_t* animator);
JE_API void je_animation_animator_pause(je_animation_animator_t* animator);
JE_API void je_animation_animator_resume(je_animation_animator_t* animator);

/*
je_animation_animator_is_playing [基本接口]
动画是否正在播放（已指定动作、未暂停且未结束）
*/
JE_API bool je_animation_animator_is_playing(
    const je_animation_animator_t* animator);

/*
je_animation_animator_action_get [基本接口]
获取当前动作名，未播放时返回 nullptr
*/
JE_API /* OPTIONAL */ const char* je_animation_animator_action_get(
    const je_animation_animator_t* animator);

/*
je_animation_animator_duration_get / progress_get [基本接口]
当前动作的总时长与播放进度 (0..1)，未播放时为 0
    * 动画集由 Animation::AnimatorSystem 根据组件绑定惰性加载，
      首次更新前查询返回 0
*/
JE_API float je_animation_animator_duration_get(
    const je_animation_animator_t* animator);
JE_API float je_animation_animator_progress_get(
    const je_animation_animator_t* animator);

/*
je_animation_animator_events_get [基本接口]
获取本帧内动画播放越过事件点而触发的事件名：
    * 复制至多 out_event_names_capacity 个事件名到 out_event_names，
      返回本帧事件总数；返回值大于容量时说明缓冲不足
    * 读取不会消费事件，同一帧内任意多个系统读取都得到相同结果
    * 事件名在该 AnimatorSystem 的下一次更新前有效
*/
JE_API size_t je_animation_animator_events_get(
    const je_animation_animator_t* animator,
    /* OPTIONAL */ const char** out_event_names, // 仅当容量为 0（只查询数量）时可为空
    size_t out_event_names_capacity);

typedef je_animation_value_type_t je_AnimationValueType;
typedef je_animation_interp_mode_t je_AnimationInterpMode;
typedef je_animation_tangent_mode_t je_AnimationTangentMode;
typedef je_animation_loop_mode_t je_AnimationLoopMode;
typedef je_animation_track_kind_t je_AnimationTrackKind;
typedef je_animation_value_t je_AnimationValue;
typedef je_animation_key_t je_AnimationKey;
typedef je_animation_track_t je_AnimationTrack;
typedef je_animation_event_t je_AnimationEvent;
typedef je_animation_action_data_t je_AnimationActionData;
typedef je_animation_t je_Animation;
typedef je_animation_animator_t je_AnimationAnimator;

JE_FORCE_CAPI_END
