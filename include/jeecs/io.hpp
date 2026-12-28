#pragma once

// ============================================================================
// jeecs/io.hpp —— 输入/输出：键鼠/手柄/窗口 je_io_* C API 与输入枚举、jeecs::input C++ 查询/辅助
// ============================================================================

#include "jeecs/prefix.hpp"
#include "jeecs/clock.hpp"
#ifdef __cplusplus
#   include "jeecs/basic.hpp"
#   include "jeecs/math.hpp"
#endif

// ---- 输入码（input）C 枚举 ----
// 原 jeecs::input 的 enum class 已迁移为 C 枚举（je_*），C++ 直接使用。
// 枚举项加 JE_<KIND>_ 前缀以避免不同输入码间的同名冲突（如 LEFT/RIGHT/A/B）。
typedef enum je_mousecode_t {
    JE_MOUSE_LEFT,
    JE_MOUSE_MID,
    JE_MOUSE_RIGHT,

    JE_MOUSE_CUSTOM_0 = 16,
    JE_MOUSE_CUSTOM_1,
    JE_MOUSE_CUSTOM_2,
    JE_MOUSE_CUSTOM_3,
    JE_MOUSE_CUSTOM_4,
    JE_MOUSE_CUSTOM_5,
    JE_MOUSE_CUSTOM_6,
    JE_MOUSE_CUSTOM_7,
    JE_MOUSE_CUSTOM_8,

    JE_MOUSE_COUNT,
} je_mousecode_t;

typedef enum je_keycode_t {
    JE_KEY_UNKNOWN = 0,

    JE_KEY_APOSTROPHE = '\'',
    JE_KEY_COMMA = ',',
    JE_KEY_MINUS = '-',
    JE_KEY_PERIOD = '.',
    JE_KEY_SLASH = '/',

    JE_KEY_A = 'A',
    JE_KEY_B,
    JE_KEY_C,
    JE_KEY_D,
    JE_KEY_E,
    JE_KEY_F,
    JE_KEY_G,
    JE_KEY_H,
    JE_KEY_I,
    JE_KEY_J,
    JE_KEY_K,
    JE_KEY_L,
    JE_KEY_M,
    JE_KEY_N,
    JE_KEY_O,
    JE_KEY_P,
    JE_KEY_Q,
    JE_KEY_R,
    JE_KEY_S,
    JE_KEY_T,
    JE_KEY_U,
    JE_KEY_V,
    JE_KEY_W,
    JE_KEY_X,
    JE_KEY_Y,
    JE_KEY_Z,
    JE_KEY_1 = '1',
    JE_KEY_2,
    JE_KEY_3,
    JE_KEY_4,
    JE_KEY_5,
    JE_KEY_6,
    JE_KEY_7,
    JE_KEY_8,
    JE_KEY_9,
    JE_KEY_0,
    JE_KEY_SPACE = ' ',

    JE_KEY_SEMICOLON = ';',
    JE_KEY_EQUAL = '=',
    JE_KEY_LEFT_BRACKET = '[',
    JE_KEY_BACKSLASH = '\\',
    JE_KEY_RIGHT_BRACKET = ']',
    JE_KEY_GRAVE_ACCENT = '`',

    JE_KEY_L_SHIFT = 128,
    JE_KEY_R_SHIFT,
    JE_KEY_L_CTRL,
    JE_KEY_R_CTRL,
    JE_KEY_L_ALT,
    JE_KEY_R_ALT,
    JE_KEY_TAB,
    JE_KEY_ENTER,
    JE_KEY_ESC,
    JE_KEY_BACKSPACE,

    JE_KEY_NP_0,
    JE_KEY_NP_1,
    JE_KEY_NP_2,
    JE_KEY_NP_3,
    JE_KEY_NP_4,
    JE_KEY_NP_5,
    JE_KEY_NP_6,
    JE_KEY_NP_7,
    JE_KEY_NP_8,
    JE_KEY_NP_9,
    JE_KEY_NP_DECIMAL,
    JE_KEY_NP_DIVIDE,
    JE_KEY_NP_MULTIPLY,
    JE_KEY_NP_SUBTRACT,
    JE_KEY_NP_ADD,
    JE_KEY_NP_ENTER,

    JE_KEY_UP,
    JE_KEY_DOWN,
    JE_KEY_LEFT,
    JE_KEY_RIGHT,

    JE_KEY_F1,
    JE_KEY_F2,
    JE_KEY_F3,
    JE_KEY_F4,
    JE_KEY_F5,
    JE_KEY_F6,
    JE_KEY_F7,
    JE_KEY_F8,
    JE_KEY_F9,
    JE_KEY_F10,
    JE_KEY_F11,
    JE_KEY_F12,
    JE_KEY_F13,
    JE_KEY_F14,
    JE_KEY_F15,
    JE_KEY_F16,

    JE_KEY_CUSTOM_0 = 256,
    JE_KEY_CUSTOM_1,
    JE_KEY_CUSTOM_2,
    JE_KEY_CUSTOM_3,
    JE_KEY_CUSTOM_4,
    JE_KEY_CUSTOM_5,
    JE_KEY_CUSTOM_6,
    JE_KEY_CUSTOM_7,
    JE_KEY_CUSTOM_8,

    JE_KEY_COUNT,
} je_keycode_t;

typedef enum je_gamepadcode_t {
    JE_GAMEPAD_UP,
    JE_GAMEPAD_DOWN,
    JE_GAMEPAD_LEFT,
    JE_GAMEPAD_RIGHT,

    JE_GAMEPAD_A,
    JE_GAMEPAD_B,
    JE_GAMEPAD_X,
    JE_GAMEPAD_Y,

    JE_GAMEPAD_LB,
    JE_GAMEPAD_RB,
    JE_GAMEPAD_LS,
    JE_GAMEPAD_RS,

    JE_GAMEPAD_SELECT,
    JE_GAMEPAD_START,
    JE_GAMEPAD_GUIDE,

    JE_GAMEPAD_COUNT,
} je_gamepadcode_t;

typedef enum je_joystickcode_t {
    JE_JOY_L,
    JE_JOY_R,
    JE_JOY_LT, // Use x value only.
    JE_JOY_RT, // Use x value only.

    JE_JOY_COUNT,
} je_joystickcode_t;

/*
je_io_window_state_t [枚举]
窗口的显示状态/模式，窗口状态是窗口的持久属性，可在创建窗口前请求，
也可在运行时切换，而不需要重建窗口或重启图形线程。
    * JE_IO_WINDOW_STATE_WINDOWED：普通带边框窗口
    * JE_IO_WINDOW_STATE_MAXIMIZED：最大化窗口，保留标题栏/菜单栏并占据工作区；
        macOS 上对应 zoom（而非原生全屏 Space）
    * JE_IO_WINDOW_STATE_MINIMIZED：最小化窗口
    * JE_IO_WINDOW_STATE_FULLSCREEN：无边框全屏窗口，覆盖当前显示器并使用桌面分辨率，
        不切换显示模式；macOS 上不会进入原生全屏 Space
    * JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE：平台原生全屏；
        macOS 上进入原生全屏 Space（NSWindow toggleFullScreen:）；
        Windows/Linux 上退化为平台全屏（独占/监视器全屏，取决于后端实现）
*/
typedef enum je_io_window_state_t {
    JE_IO_WINDOW_STATE_WINDOWED,
    JE_IO_WINDOW_STATE_MAXIMIZED,
    JE_IO_WINDOW_STATE_MINIMIZED,
    JE_IO_WINDOW_STATE_FULLSCREEN,
    JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE,
} je_io_window_state_t;

/*
je_io_window_update_t [类型]
窗口属性更新请求快照，由 je_io_window_fetch_update_request 填充
    * 窗口尺寸、标题、状态和是否可调整大小共用一个更新标记，
      任意一项被请求更新时该标记置位，由图形后端一次性取走全部属性
    * m_title 指向线程局部的字符串副本，仅在当前线程内有效，
      直到下一次调用 je_io_window_fetch_update_request 或 je_io_window_title_load
    * m_framebuffer_width / m_framebuffer_height 为帧缓冲像素尺寸请求，
      两者均为 0 表示无请求；仅 je_io_framebuffer_size_update_request 置位后的
      一次快照中非零（取走后清零）
    * m_size_requested 为 true 表示本次窗口尺寸请求由
      je_io_window_size_update_request 显式指定（一次性快照；标题等其它属性更新时为 false）
*/
typedef struct je_io_window_update_t
{
    int m_width;
    int m_height;
    const char* m_title;
    bool m_resizable;
    je_io_window_state_t m_state;

    int m_framebuffer_width;
    int m_framebuffer_height;
    bool m_size_requested;
} je_io_window_update_t;
JE_FORCE_CAPI

/*
je_io_key_state_deploy [基本接口]
更新指定键的状态信息
*/
JE_API void je_io_key_state_deploy(je_keycode_t keycode, bool keydown);

/*
je_io_mouse_pos_deploy [基本接口]
更新鼠标（或触摸位置点）的坐标
    * 此操作`不会`影响光标的实际位置
*/
JE_API void je_io_mouse_pos_deploy(size_t group, int x, int y);

/*
je_io_mouse_state_deploy [基本接口]
更新鼠标（或触摸点）的状态
*/
JE_API void je_io_mouse_state_deploy(size_t group, je_mousecode_t key, bool keydown);

/*
je_io_window_size_deploy [基本接口]
更新窗口大小
    * 此操作`不会`影响窗口的实际大小
*/
JE_API void je_io_window_size_deploy(int x, int y);

/*
je_io_screen_size_deploy [基本接口]
更新屏幕画面的逻辑尺寸
    * 窗口坐标单位；跟随窗口模式下等于窗口尺寸，固定分辨率模式下等于固定分辨率
    * 此操作`不会`影响窗口或屏幕缓冲区的实际大小
*/
JE_API void je_io_screen_size_deploy(int x, int y);

/*
je_io_framebuffer_size_deploy [基本接口]
更新屏幕缓冲区的像素尺寸
    * 像素单位；跟随窗口模式下为窗口尺寸按平台像素比缩放后的 backing 像素尺寸，
      固定分辨率模式下为固定分辨率
    * 此操作`不会`影响窗口或屏幕缓冲区的实际大小
*/
JE_API void je_io_framebuffer_size_deploy(int x, int y);

/*
je_io_window_pos_deploy [基本接口]
更新窗口位置
    * 此操作`不会`影响窗口的实际位置
*/
JE_API void je_io_window_pos_deploy(int x, int y);

/*
je_io_wheel_deploy [基本接口]
更新鼠标滚轮的计数
*/
JE_API void je_io_wheel_deploy(size_t group, float x, float y);

/*
je_io_key_down_load [基本接口]
获取指定的按键是否被按下
*/
JE_API bool je_io_key_down_load(je_keycode_t keycode);

/*
je_io_mouse_pos_load [基本接口]
获取鼠标的坐标
*/
JE_API void je_io_mouse_pos_load(size_t group, int* out_x, int* out_y);

/*
je_io_mouse_state_load [基本接口]
获取鼠标的按键状态
*/
JE_API bool je_io_mouse_state_load(size_t group, je_mousecode_t key);

/*
je_io_window_size_load [基本接口]
获取窗口的大小
    * 在窗口创建前调用时返回默认/上一次已知的窗口大小
*/
JE_API void je_io_window_size_load(int* out_x, int* out_y);

/*
je_io_screen_size_load [基本接口]
获取屏幕画面的逻辑尺寸
    * 窗口坐标单位；跟随窗口模式下等于窗口尺寸，固定分辨率模式下等于固定分辨率
    * UI 布局与 ImGui 逻辑坐标使用此尺寸
*/
JE_API void je_io_screen_size_load(int* out_x, int* out_y);

/*
je_io_framebuffer_size_load [基本接口]
获取屏幕缓冲区的像素尺寸
    * 像素单位；屏幕渲染目标/视口/回读的尺寸以此为准
    * 窗口最小化等情况下可为 0；窗口创建前返回默认/上一次已知值
*/
JE_API void je_io_framebuffer_size_load(int* out_x, int* out_y);

/*
je_io_window_pos_load [基本接口]
获取窗口的位置
*/
JE_API void je_io_window_pos_load(int* out_x, int* out_y);

/*
je_io_wheel_load [基本接口]
获取鼠标滚轮的计数
*/
JE_API void je_io_wheel_load(size_t group, float* out_x, float* out_y);

/*
je_io_mouse_lock_update_request [基本接口]
设置是否需要将鼠标锁定
*/
JE_API void je_io_mouse_lock_update_request(bool lock);

/*
je_io_mouse_lock_load [基本接口]
获取当前是否应该锁定鼠标
*/
JE_API bool je_io_mouse_lock_load(void);

/*
je_io_window_size_update_request [基本接口]
请求对窗口大小进行调整
    * 可在窗口创建前调用以指定初始窗口大小，也可在运行时调用；
        运行时不会重建窗口或重启图形线程
    * 会置位窗口共用更新标记，图形后端通过 je_io_window_fetch_update_request 取走
*/
JE_API void je_io_window_size_update_request(int x, int y);

/*
je_io_framebuffer_size_update_request [基本接口]
请求将屏幕缓冲区调整为指定像素尺寸
    * 可在窗口创建前调用以指定初始分辨率，也可在运行时调用
    * 图形后端按平台像素比将像素分辨率换算为窗口尺寸并调整窗口：
      跟随窗口模式下窗口与帧缓冲同步变化，固定分辨率模式下更新固定分辨率
    * 会置位窗口共用更新标记，图形后端通过 je_io_window_fetch_update_request 取走
*/
JE_API void je_io_framebuffer_size_update_request(int x, int y);

/*
je_io_window_title_update_request [基本接口]
请求对窗口标题进行调整
    * 可在窗口创建前调用以指定初始标题，也可在运行时调用
    * 会置位窗口共用更新标记，图形后端通过 je_io_window_fetch_update_request 取走
*/
JE_API void je_io_window_title_update_request(const char* title);

/*
je_io_window_title_load [基本接口]
获取当前窗口标题
    * 尚未设置时返回空字符串
    * 返回的指针在下次调用此函数前有效，仅在当前线程内可用
*/
JE_API const char* je_io_window_title_load(void);

/*
je_io_window_state_update_request [基本接口]
请求将窗口切换到指定状态
    * 可在窗口创建前调用以指定初始状态，也可在运行时调用；
        运行时不会重建窗口或重启图形线程
    * 会置位窗口共用更新标记，图形后端通过 je_io_window_fetch_update_request 取走
*/
JE_API void je_io_window_state_update_request(je_io_window_state_t state);

/*
je_io_window_state_deploy [基本接口]
更新窗口的当前实际状态
    * 此操作不会改变窗口状态，仅由图形后端报告窗口状态变化
*/
JE_API void je_io_window_state_deploy(je_io_window_state_t state);

/*
je_io_window_state_load [基本接口]
获取窗口的当前实际状态
*/
JE_API je_io_window_state_t je_io_window_state_load(void);

/*
je_io_window_resizable_update_request [基本接口]
请求是否允许用户调整窗口大小
    * 可在窗口创建前调用，也可在运行时调用
    * 会置位窗口共用更新标记，图形后端通过 je_io_window_fetch_update_request 取走
*/
JE_API void je_io_window_resizable_update_request(bool resizable);

/*
je_io_window_resizable_load [基本接口]
获取当前窗口是否允许用户调整大小
*/
JE_API bool je_io_window_resizable_load(void);

/*
je_io_window_fetch_update_request [基本接口]
获取当前是否有待处理的窗口属性更新请求，并填充窗口属性快照
    * 供图形后端在创建窗口时及主循环中调用
    * 窗口尺寸、标题、状态和是否可调整大小共用一个更新标记；
      调用后清除该标记
    * 无论是否返回 true，out_update 都会填入当前窗口属性请求快照；
      返回 true 表示自上次调用后至少有一项属性被请求更新
*/
JE_API bool je_io_window_fetch_update_request(je_io_window_update_t* out_update);

/*
je_io_gamepad_handle_t [类型]
指示虚拟手柄实例
*/
typedef struct je_gamepad_state_t* je_io_gamepad_handle_t;

/*
je_io_gamepad_create [基本接口]
创建一个虚拟手柄实例
    * name 可用于以可读形式分辨不同的控制器设备，如果为 nullptr，则分配一个默认的名称
    * guid 可用于区分不同的物理设备，如果为nullptr，则由引擎生成。
*/
JE_API je_io_gamepad_handle_t je_io_gamepad_create(
    /* OPTIONAL */ const char* name_may_null, /* OPTIONAL */ const char* guid_may_null);
/*
je_io_gamepad_close [基本接口]
关闭一个虚拟手柄实例
*/
JE_API void je_io_gamepad_close(je_io_gamepad_handle_t gamepad);

/*
je_io_gamepad_name [基本接口]
获取指定虚拟手柄的名称
    * 名称在创建时指定，用于以可读形式分辨不同的控制器设备
参见：
    je_io_gamepad_create
*/
JE_API const char* je_io_gamepad_name(je_io_gamepad_handle_t gamepad);
/*
je_io_gamepad_guid [基本接口]
获取指定虚拟手柄的GUID
    * GUID在创建时指定，用于区分不同的物理设备
参见：
    je_io_gamepad_create
*/
JE_API const char* je_io_gamepad_guid(je_io_gamepad_handle_t gamepad);
/*
je_io_gamepad_load [基本接口]
获取所有虚拟手柄的句柄
    * count 用于指示传入的out_gamepads可容纳的最大数量，如果实际手柄数量大于count，
        则只返回前count个句柄；如果实际手柄数量小于count，则返回实际数量。
    * 作为特例，当 count 为 0 时，out_gamepads 可以为 nullptr，此时函数返回实际手柄数量。
*/
JE_API size_t je_io_gamepad_load(size_t count, /* OPTIONAL: If count == 0 */ je_io_gamepad_handle_t* out_gamepads);

/*
je_io_gamepad_is_active [基本接口]
检查指定的虚拟手柄，其对应的实际设备是否存在
    * 虚拟手柄和输入设备的对应关系通过 je_io_gamepad_create 构建，
        其不一定是实际的物理游戏手柄；例如，可以将键盘按键的按动情况
        映射到虚拟手柄上。当 je_io_gamepad_close 调用时，虚拟手柄实例
        会被销毁，此时 je_io_gamepad_is_active 返回 false。
    * 如果 out_last_pushed_time_may_null 不为 nullptr，则将返回手柄的最后
        操作时间。
参见：
    je_io_gamepad_create
    je_io_gamepad_close
*/
JE_API bool je_io_gamepad_is_active(
    je_io_gamepad_handle_t gamepad,
    /* OPTIONAL */ je_timestamp_ms_t* out_last_pushed_time_may_null);
/*
je_io_gamepad_button_down_load [基本接口]
获取指定虚拟手柄的指定按键是否被按下
    * code 是一个枚举值，用于指示按键的类型
    * 若指定的按键不存在，则始终返回 false
    * 如果手柄已经被断开（je_io_gamepad_close），调用此接口依然是合法的，但返回值始终是 false
参见：
    je_io_gamepad_close
*/
JE_API bool je_io_gamepad_button_down_load(
    je_io_gamepad_handle_t gamepad, je_gamepadcode_t code);
/*
je_io_gamepad_button_state_deploy [基本接口]
更新指定的虚拟手柄按键状态，可以被 je_io_gamepad_button_down_load 获取
    * code 是一个枚举值，用于指示按键的类型
    * 不允许对已经断开（je_io_gamepad_close）的手柄进行此操作
    * 如果输入坐标的模长大于1，坐标将被归一化
参见：
    je_io_gamepad_button_down_load
    je_io_gamepad_close
*/
JE_API void je_io_gamepad_button_state_deploy(
    je_io_gamepad_handle_t gamepad, je_gamepadcode_t code, bool down);

/*
je_io_gamepad_stick_load [基本接口]
获取指定虚拟手柄的指定摇杆的坐标
    * stickid 是一个枚举值，用于指示摇杆的类型
    * out_x 和 out_y 用于接收摇杆的坐标，坐标的模长取值范围是 [0, 1]
    * 如果手柄已经被断开（je_io_gamepad_close），调用此接口依然是合法的，但获取到的坐标都将是 0
    * 获取扳机键（LT, RT）时，请使用 x 值，y 值始终为 0
参见：
    je_io_gamepad_close
*/
JE_API void je_io_gamepad_stick_load(
    je_io_gamepad_handle_t gamepad, je_joystickcode_t stickid, float* out_x, float* out_y);
/*
je_io_gamepad_stick_deploy [基本接口]
更新指定虚拟手柄的指定摇杆的坐标
    * stickid 是一个枚举值，用于指示摇杆的类型
    * x 和 y 是摇杆的坐标，应当确保坐标的模长不大于1
    * 不允许对已经断开（je_io_gamepad_close）的手柄进行此操作
    * 获取扳机键（LT, RT）时，请使用 x 值，并保持y 值始终为 0
    * 当摇杆向上拨动时，y 值应当为正数；当摇杆向右拨动时，x 值应当为正数；
    * 当扳机键按下时，x 值应当为正数
参见：
    je_io_gamepad_close
*/
JE_API void je_io_gamepad_stick_deploy(
    je_io_gamepad_handle_t gamepad, je_joystickcode_t stickid, float x, float y);

/*
je_io_gamepad_stick_deadzone_update_request [基本接口]
设置指定虚拟手柄的指定摇杆的死区
    * stickid 是一个枚举值，用于指示摇杆的类型
    * 当设置摇杆的坐标（je_io_gamepad_stick_deploy）时，如果坐标的模长小于死区，则坐标将被视为0
*/
JE_API void je_io_gamepad_stick_deadzone_update_request(
    je_io_gamepad_handle_t gamepad, je_joystickcode_t stickid, float deadzone);
typedef je_mousecode_t je_Mousecode;
typedef je_keycode_t je_Keycode;
typedef je_gamepadcode_t je_Gamepadcode;
typedef je_joystickcode_t je_Joystickcode;
typedef je_io_gamepad_handle_t je_IoGamepadHandle;
typedef je_io_window_state_t je_IoWindowState;
typedef je_io_window_update_t je_IoWindowUpdate;

JE_FORCE_CAPI_END
#ifdef __cplusplus
namespace jeecs
{
    /*
    jeecs::input [命名空间]
    此处定义引擎IO相关的接口、常量等
    */
    namespace input
    {
        constexpr size_t MAX_MOUSE_GROUP_COUNT = 16;

        // 原 je_mousecode_t/je_keycode_t/je_gamepadcode_t/je_joystickcode_t 的 enum class 已迁移为
        // C 枚举 je_mousecode_t/je_keycode_t/je_gamepadcode_t/je_joystickcode_t（见文件顶部 C ABI 段）。

        inline bool keydown(je_keycode_t key)
        {
            return je_io_key_down_load(key);
        }
        inline bool mousedown(size_t group, je_mousecode_t key)
        {
            return je_io_mouse_state_load(group, key);
        }
        inline math::vec2 wheel(size_t group)
        {
            float x, y;
            je_io_wheel_load(group, &x, &y);
            return { x, y };
        }
        inline math::ivec2 mousepos(size_t group)
        {
            int x, y;
            je_io_mouse_pos_load(group, &x, &y);
            return { x, y };
        }
        inline math::vec2 mouseviewpos(size_t group)
        {
            int x, y, w, h;
            je_io_mouse_pos_load(group, &x, &y);
            je_io_window_size_load(&w, &h);
            return { ((float)x / (float)w - 0.5f) * 2.0f, ((float)y / (float)h - 0.5f) * -2.0f };
        }
        inline math::ivec2 windowsize()
        {
            int x, y;
            je_io_window_size_load(&x, &y);
            return { x, y };
        }
        inline math::ivec2 screensize()
        {
            int x, y;
            je_io_screen_size_load(&x, &y);
            return { x, y };
        }
        inline math::ivec2 framebuffersize()
        {
            int x, y;
            je_io_framebuffer_size_load(&x, &y);
            return { x, y };
        }
        inline math::ivec2 windowpos()
        {
            int x, y;
            je_io_window_pos_load(&x, &y);
            return { x, y };
        }

        template <je_type_hash_t hash_v1, int v2>
        static bool _isUp(bool keystate)
        {
            static bool lastframekeydown;
            bool res = (!keystate) && lastframekeydown;
            lastframekeydown = keystate;
            return res;
        }
        template <je_type_hash_t hash_v1, int v2>
        static bool _firstDown(bool keystate)
        {
            static bool lastframekeydown;
            bool res = (keystate) && !lastframekeydown;
            lastframekeydown = keystate;
            return res;
        }
        template <je_type_hash_t hash_v1, int v2>
        static bool _doubleClick(bool keystate, float i = 0.1f)
        {
            static je_timestamp_ms_t lact_click_tm = je_clock_time_stamp();
            static bool release_for_next_click = false;

            auto cur_time = je_clock_time_stamp();

            // 1. first click.
            if (keystate)
            {
                if (release_for_next_click && cur_time - lact_click_tm < (je_timestamp_ms_t)(i * 1000.f))
                {
                    // Is Double click!
                    lact_click_tm = 0; // reset the time.
                    release_for_next_click = false;
                    return true;
                }
                // Release for a long time, re calc the time
                if (!release_for_next_click || cur_time - lact_click_tm > (je_timestamp_ms_t)(i * 1000.f))
                {
                    lact_click_tm = cur_time;
                    release_for_next_click = false;
                }
            }
            else
            {
                if (!release_for_next_click && cur_time - lact_click_tm < (je_timestamp_ms_t)(i * 1000.f))
                    release_for_next_click = true;
            }
            return false;
        }

        [[maybe_unused]] void is_up(...);
        [[maybe_unused]] void first_down(...);
        [[maybe_unused]] void double_click(...); // just for fool ide

        class gamepad
        {
            je_io_gamepad_handle_t m_gamepad_handle;

        public:
            gamepad(je_io_gamepad_handle_t gamepad_handle)
                : m_gamepad_handle(gamepad_handle)
            {
            }
            gamepad(const gamepad&) = default;
            gamepad(gamepad&&) = default;
            gamepad& operator=(const gamepad&) = default;
            gamepad& operator=(gamepad&&) = default;
            ~gamepad() = default;

            je_io_gamepad_handle_t handle() const noexcept
            {
                return m_gamepad_handle;
            }

            bool button(je_gamepadcode_t button) const
            {
                return je_io_gamepad_button_down_load(m_gamepad_handle, button);
            }
            math::vec2 stick(je_joystickcode_t stick) const
            {
                float x, y;
                je_io_gamepad_stick_load(m_gamepad_handle, stick, &x, &y);
                return { x, y };
            }
            bool actived(je_timestamp_ms_t* out_last_update_time_may_null) const
            {
                return je_io_gamepad_is_active(
                    m_gamepad_handle, out_last_update_time_may_null);
            }

        private:
            static std::vector<je_io_gamepad_handle_t> _get_all_handle()
            {
                size_t current_gamepad_count = je_io_gamepad_load(0, nullptr);
                std::vector<je_io_gamepad_handle_t> gamepad_handles(current_gamepad_count);

                je_io_gamepad_load(current_gamepad_count, gamepad_handles.data());
                return gamepad_handles;
            }

        public:
            static std::vector<gamepad> all()
            {
                auto gamepad_handles = _get_all_handle();

                std::vector<gamepad> gamepads;
                gamepads.reserve(gamepad_handles.size());

                for (auto& handle : gamepad_handles)
                {
                    gamepads.emplace_back(handle);
                }
                return gamepads;
            }
            static std::optional<gamepad> last()
            {
                auto gamepad_handles = _get_all_handle();

                je_timestamp_ms_t last_update_time = 0;
                size_t last_index = SIZE_MAX;

                const size_t size = gamepad_handles.size();
                const je_io_gamepad_handle_t* data = gamepad_handles.data();

                for (size_t i = 0; i < size; ++i)
                {
                    je_timestamp_ms_t cur_time;
                    if (je_io_gamepad_is_active(data[i], &cur_time))
                    {
                        if (cur_time > last_update_time)
                        {
                            last_update_time = cur_time;
                            last_index = i;
                        }
                    }
                }

                if (last_index != SIZE_MAX)
                    return gamepad(gamepad_handles[last_index]);

                return std::nullopt;
            }
        };

#define is_up _isUp<jeecs::basic::hash_compile_time(__FILE__), __LINE__>
#define first_down _firstDown<jeecs::basic::hash_compile_time(__FILE__), __LINE__>
#define double_click _doubleClick<jeecs::basic::hash_compile_time(__FILE__), __LINE__>
    }
}
#endif // __cplusplus
