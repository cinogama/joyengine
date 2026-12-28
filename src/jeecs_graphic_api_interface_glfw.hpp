#pragma once

#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/clock.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/io.hpp"
#include "jeecs/logging.hpp"
#include "jeecs/prefix.hpp"

#include "jeecs_graphic_api_interface.hpp"

#include <GLFW/glfw3.h>

#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WINDOWS
#   if defined(JE_ENABLE_DX11_GAPI)
#       define GLFW_EXPOSE_NATIVE_WIN32 1
#   endif
#elif JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
#   define GLFW_EXPOSE_NATIVE_COCOA 1
#endif
#include <GLFW/glfw3native.h>

#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
#   include <objc/message.h>
#   include <objc/runtime.h>
#endif

#include <cmath>
#include <string>

namespace jeecs::graphic
{
    class glfw : public basic_interface
    {
        JECS_DISABLE_MOVE_AND_COPY(glfw);

        enum class mouse_lock_state_t
        {
            NO_SPECIFY,
            LOCKED,
            UNLOCKED,
        };

        GLFWwindow* _m_windows;
        bool _m_window_resized;
        bool _m_window_state_paused;
        // 固定分辨率模式：屏幕缓冲区不随窗口尺寸/DPI 变化
        bool _m_fixed_framebuffer;
        int _m_fixed_framebuffer_width;
        int _m_fixed_framebuffer_height;
        mouse_lock_state_t _m_mouse_locked;
        je_io_window_state_t _m_last_reported_state;
        bool _m_state_reported;
        std::string _m_applied_title;

        // 原生全屏（macOS 独立 Space）状态；其他平台上保持 false
        bool _m_native_fullscreen;
        bool _m_native_fullscreen_confirmed;
        bool _m_native_fullscreen_exiting;

        // 进入全屏/无边框全屏前保存的普通窗口几何信息，用于退出时恢复
        int _m_windowed_x;
        int _m_windowed_y;
        int _m_windowed_width;
        int _m_windowed_height;

        inline static std::mutex _m_glfw_instance_mx;
        inline static size_t _m_glfw_taking_count = 0;

        struct __physical_gamepad
        {
            je_io_gamepad_handle_t handle;

            __physical_gamepad()
                : handle(nullptr)
            {
            }
        };
        __physical_gamepad _m_gamepads[GLFW_JOYSTICK_LAST + 1];
        // The global glfwSetJoystickCallback receives no user pointer, so route
        // through this static pointer to the owning instance (single-window app).
        inline static glfw* _m_active = nullptr;

        static void _glfw_open_gamepad(int jid)
        {
            auto* self = _m_active;
            if (self == nullptr || jid < 0 || jid > GLFW_JOYSTICK_LAST)
                return;

            auto& slot = self->_m_gamepads[jid];
            if (slot.handle != nullptr)
                return;

            if (glfwJoystickIsGamepad(jid) == GLFW_FALSE)
                return;

            const char* name = glfwGetGamepadName(jid);
            const char* guid = glfwGetJoystickGUID(jid);

            slot.handle = je_io_gamepad_create(
                name != nullptr ? name : "Physical gamepad",
                guid != nullptr ? guid : nullptr);
        }
        static void _glfw_close_gamepad(int jid)
        {
            auto* self = _m_active;
            if (self == nullptr || jid < 0 || jid > GLFW_JOYSTICK_LAST)
                return;

            auto& slot = self->_m_gamepads[jid];
            if (slot.handle != nullptr)
            {
                je_io_gamepad_close(slot.handle);
                slot.handle = nullptr;
            }
        }
        static void glfw_callback_joystick(int jid, int event)
        {
            if (event == GLFW_CONNECTED)
                _glfw_open_gamepad(jid);
            else if (event == GLFW_DISCONNECTED)
                _glfw_close_gamepad(jid);
        }

        void _poll_gamepads()
        {
            GLFWgamepadstate state;
            for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid)
            {
                auto handle = _m_gamepads[jid].handle;
                if (handle == nullptr || !je_io_gamepad_is_active(handle, nullptr))
                    continue;

                if (glfwGetGamepadState(jid, &state) == GLFW_FALSE)
                    continue;

                using namespace jeecs::input;

                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_A,     state.buttons[GLFW_GAMEPAD_BUTTON_A] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_B,     state.buttons[GLFW_GAMEPAD_BUTTON_B] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_X,     state.buttons[GLFW_GAMEPAD_BUTTON_X] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_Y,     state.buttons[GLFW_GAMEPAD_BUTTON_Y] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_LB,    state.buttons[GLFW_GAMEPAD_BUTTON_LEFT_BUMPER] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_RB,    state.buttons[GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_LS,    state.buttons[GLFW_GAMEPAD_BUTTON_LEFT_THUMB] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_RS,    state.buttons[GLFW_GAMEPAD_BUTTON_RIGHT_THUMB] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_SELECT, state.buttons[GLFW_GAMEPAD_BUTTON_BACK] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_START, state.buttons[GLFW_GAMEPAD_BUTTON_START] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_GUIDE, state.buttons[GLFW_GAMEPAD_BUTTON_GUIDE] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_UP,    state.buttons[GLFW_GAMEPAD_BUTTON_DPAD_UP] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_DOWN,  state.buttons[GLFW_GAMEPAD_BUTTON_DPAD_DOWN] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_LEFT,  state.buttons[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] != 0);
                je_io_gamepad_button_state_deploy(handle, JE_GAMEPAD_RIGHT, state.buttons[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] != 0);

                je_io_gamepad_stick_deploy(handle, JE_JOY_L,
                    state.axes[GLFW_GAMEPAD_AXIS_LEFT_X], state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y]);
                je_io_gamepad_stick_deploy(handle, JE_JOY_R,
                    state.axes[GLFW_GAMEPAD_AXIS_RIGHT_X], state.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y]);
                // Triggers are reported by GLFW in [0,1]; store as x-only per je_joystickcode_t semantics.
                je_io_gamepad_stick_deploy(handle, JE_JOY_LT,
                    state.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER], 0.f);
                je_io_gamepad_stick_deploy(handle, JE_JOY_RT,
                    state.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER], 0.f);
            }
        }

        GLFWmonitor* _pick_fullscreen_monitor() const
        {
            if (auto* monitor = glfwGetWindowMonitor(_m_windows))
                return monitor;

            int window_x = 0, window_y = 0, window_w = 0, window_h = 0;
            glfwGetWindowPos(_m_windows, &window_x, &window_y);
            glfwGetWindowSize(_m_windows, &window_w, &window_h);
            const int center_x = window_x + window_w / 2;
            const int center_y = window_y + window_h / 2;

            int monitor_count = 0;
            if (GLFWmonitor** monitors = glfwGetMonitors(&monitor_count))
            {
                for (int i = 0; i < monitor_count; ++i)
                {
                    int monitor_x = 0, monitor_y = 0;
                    glfwGetMonitorPos(monitors[i], &monitor_x, &monitor_y);
                    if (const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]))
                    {
                        if (center_x >= monitor_x
                            && center_x < monitor_x + mode->width
                            && center_y >= monitor_y
                            && center_y < monitor_y + mode->height)
                            return monitors[i];
                    }
                }
            }
            return glfwGetPrimaryMonitor();
        }
        void _save_windowed_geometry()
        {
            if (glfwGetWindowMonitor(_m_windows) != nullptr || _m_native_fullscreen)
                return;

            glfwGetWindowPos(_m_windows, &_m_windowed_x, &_m_windowed_y);
            glfwGetWindowSize(_m_windows, &_m_windowed_width, &_m_windowed_height);
        }
        // 查询当前窗口（或主显示器）的窗口坐标到 backing 像素的像素比
        void _query_pixel_scale(float* out_scale_x, float* out_scale_y) const
        {
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WEBGL
            *out_scale_x = 1.f;
            *out_scale_y = 1.f;
#else
            float scale_x = 1.f, scale_y = 1.f;
            if (_m_windows != nullptr)
                glfwGetWindowContentScale(_m_windows, &scale_x, &scale_y);
            else if (GLFWmonitor* primary_monitor = glfwGetPrimaryMonitor())
                glfwGetMonitorContentScale(primary_monitor, &scale_x, &scale_y);
            *out_scale_x = scale_x > 0.f ? scale_x : 1.f;
            *out_scale_y = scale_y > 0.f ? scale_y : 1.f;
#endif
        }
        // 部署跟随窗口模式的尺寸：窗口尺寸、画面尺寸 = 窗口尺寸、帧缓冲尺寸 = backing 像素
        void _deploy_follow_window_sizes(int window_width, int window_height)
        {
            je_io_window_size_deploy(window_width, window_height);
            je_io_screen_size_deploy(window_width, window_height);
            if (_m_windows != nullptr)
            {
                int fb_width = 0, fb_height = 0;
                glfwGetFramebufferSize(_m_windows, &fb_width, &fb_height);
                je_io_framebuffer_size_deploy(fb_width, fb_height);
            }
            else
                je_io_framebuffer_size_deploy(window_width, window_height);
        }
        // 部署固定分辨率模式的尺寸：画面尺寸 = 帧缓冲尺寸 = 固定分辨率
        void _deploy_fixed_framebuffer_sizes()
        {
            je_io_screen_size_deploy(
                _m_fixed_framebuffer_width, _m_fixed_framebuffer_height);
            je_io_framebuffer_size_deploy(
                _m_fixed_framebuffer_width, _m_fixed_framebuffer_height);
        }
        void _update_pause_state()
        {
            if (_m_windows == nullptr)
                return;

            int window_width = 0, window_height = 0;
            glfwGetWindowSize(_m_windows, &window_width, &window_height);

            if (_m_fixed_framebuffer)
                _m_window_state_paused = (window_width == 0 || window_height == 0);
            else
            {
                int fb_width = 0, fb_height = 0;
                glfwGetFramebufferSize(_m_windows, &fb_width, &fb_height);
                _m_window_state_paused = (window_width == 0 || window_height == 0
                    || fb_width == 0 || fb_height == 0);
            }
        }

        void _restore_windowed_geometry()
        {
            int width = _m_windowed_width;
            int height = _m_windowed_height;
            if (width <= 0 || height <= 0)
            {
                je_io_window_size_load(&width, &height);
                if (width <= 0 || height <= 0)
                {
                    width = 640;
                    height = 480;
                }
            }
            glfwSetWindowMonitor(
                _m_windows, nullptr,
                _m_windowed_x, _m_windowed_y,
                width, height, 0);
        }
        bool _native_fullscreen_active() const
        {
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
            void* ns_window = glfwGetCocoaWindow(_m_windows);
            if (ns_window == nullptr)
                return false;

            using get_style_mask_fn_t = unsigned long (*)(id, SEL);
            const auto style_mask =
                reinterpret_cast<get_style_mask_fn_t>(objc_msgSend)(
                    reinterpret_cast<id>(ns_window),
                    sel_registerName("styleMask"));
            return (style_mask & (1UL << 14)) != 0; // NSWindowStyleMaskFullScreen
#else
            return false;
#endif
        }
        void _toggle_native_fullscreen()
        {
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
            void* ns_window = glfwGetCocoaWindow(_m_windows);
            if (ns_window == nullptr)
                return;

            using toggle_fullscreen_fn_t = void (*)(id, SEL, id);
            reinterpret_cast<toggle_fullscreen_fn_t>(objc_msgSend)(
                reinterpret_cast<id>(ns_window),
                sel_registerName("toggleFullScreen:"),
                nullptr);
#endif
        }
        void _sync_native_fullscreen_state()
        {
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
            if (_m_windows == nullptr)
                return;

            const bool native_now = _native_fullscreen_active();
            if (_m_native_fullscreen_exiting)
            {
                if (!native_now)
                    _m_native_fullscreen_exiting = false;
            }
            else if (native_now)
            {
                _m_native_fullscreen = true;
                _m_native_fullscreen_confirmed = true;
            }
            else if (_m_native_fullscreen && _m_native_fullscreen_confirmed)
            {
                _m_native_fullscreen = false;
                _m_native_fullscreen_confirmed = false;
            }
#endif
        }
        je_io_window_state_t _detect_window_state() const
        {
#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
            if (_m_native_fullscreen)
                return JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE;
            if (glfwGetWindowMonitor(_m_windows) != nullptr)
                return JE_IO_WINDOW_STATE_FULLSCREEN;
            if (glfwGetWindowAttrib(_m_windows, GLFW_ICONIFIED) == GLFW_TRUE)
                return JE_IO_WINDOW_STATE_MINIMIZED;
            if (glfwGetWindowAttrib(_m_windows, GLFW_MAXIMIZED) == GLFW_TRUE)
                return JE_IO_WINDOW_STATE_MAXIMIZED;
            return JE_IO_WINDOW_STATE_WINDOWED;
#else
            return JE_IO_WINDOW_STATE_WINDOWED;
#endif
        }
        void _report_window_state()
        {
            if (_m_windows == nullptr)
                return;

#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
            _sync_native_fullscreen_state();
#endif
            const auto state = _detect_window_state();
            if (!_m_state_reported || state != _m_last_reported_state)
            {
                _m_last_reported_state = state;
                _m_state_reported = true;
                je_io_window_state_deploy(state);
            }
        }
        void _apply_window_state(je_io_window_state_t state)
        {
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WEBGL
            (void)state;
            return;
#else
            const bool was_native_fullscreen = _m_native_fullscreen;
            const bool monitor_fullscreen =
                glfwGetWindowMonitor(_m_windows) != nullptr;
            const bool maximized =
                glfwGetWindowAttrib(_m_windows, GLFW_MAXIMIZED) == GLFW_TRUE;
            const bool minimized =
                glfwGetWindowAttrib(_m_windows, GLFW_ICONIFIED) == GLFW_TRUE;

            if (was_native_fullscreen
                && state != JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE)
            {
                _toggle_native_fullscreen();
                _m_native_fullscreen = false;
                _m_native_fullscreen_confirmed = false;
                _m_native_fullscreen_exiting = true;

                // 原生全屏退出由系统异步完成，等待系统恢复窗口状态
                if (state == JE_IO_WINDOW_STATE_WINDOWED
                    || state == JE_IO_WINDOW_STATE_MINIMIZED)
                {
                    if (state == JE_IO_WINDOW_STATE_MINIMIZED)
                        glfwIconifyWindow(_m_windows);
                    _report_window_state();
                    return;
                }
            }

            switch (state)
            {
            case JE_IO_WINDOW_STATE_WINDOWED:
                if (monitor_fullscreen)
                    _restore_windowed_geometry();
                else if (minimized || maximized)
                    glfwRestoreWindow(_m_windows);
                break;
            case JE_IO_WINDOW_STATE_MAXIMIZED:
                if (monitor_fullscreen)
                    _restore_windowed_geometry();
                if (minimized)
                    glfwRestoreWindow(_m_windows);
                glfwMaximizeWindow(_m_windows);
                break;
            case JE_IO_WINDOW_STATE_MINIMIZED:
                if (monitor_fullscreen)
                    _restore_windowed_geometry();
                glfwIconifyWindow(_m_windows);
                break;
            case JE_IO_WINDOW_STATE_FULLSCREEN:
            case JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE:
            {
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
                if (state == JE_IO_WINDOW_STATE_FULLSCREEN_NATIVE)
                {
                    if (!_m_native_fullscreen)
                    {
                        if (monitor_fullscreen)
                            _restore_windowed_geometry();
                        else
                            _save_windowed_geometry();
                        if (minimized)
                            glfwRestoreWindow(_m_windows);

                        _m_native_fullscreen = true;
                        _m_native_fullscreen_confirmed = false;
                        _m_native_fullscreen_exiting = false;
                        _toggle_native_fullscreen();
                    }
                    break;
                }
#endif
                if (monitor_fullscreen)
                    break;

                _save_windowed_geometry();
                if (minimized)
                    glfwRestoreWindow(_m_windows);
                if (GLFWmonitor* monitor = _pick_fullscreen_monitor())
                {
                    if (const GLFWvidmode* mode = glfwGetVideoMode(monitor))
                        glfwSetWindowMonitor(
                            _m_windows, monitor, 0, 0,
                            mode->width, mode->height, mode->refreshRate);
                }
                break;
            }
            default:
                break;
            }
            _report_window_state();
#endif
        }

    public:
        enum interface_type
        {
            HOLD,
            OPENGL330,
            OPENGLES300,
            VULKAN120,
            DIRECTX11,
            METAL,
        };

    public:
        static void glfw_callback_windows_size_changed(GLFWwindow* fw, int x, int y)
        {
            glfw* context = static_cast<glfw*>(glfwGetWindowUserPointer(fw));

            if (context->_m_fixed_framebuffer)
            {
                // 固定分辨率模式：窗口尺寸变化只影响呈递表面，画面/帧缓冲尺寸保持不变
                je_io_window_size_deploy(x, y);
            }
            else
                context->_deploy_follow_window_sizes(x, y);

            context->_update_pause_state();
            context->_m_window_resized = true;
        }
        static void glfw_callback_framebuffer_size_changed(GLFWwindow* fw, int x, int y)
        {
            glfw* context = static_cast<glfw*>(glfwGetWindowUserPointer(fw));
            if (context->_m_fixed_framebuffer)
                return;

            je_io_framebuffer_size_deploy(x, y);
            context->_update_pause_state();
            context->_m_window_resized = true;
        }
        static void glfw_callback_windows_pos_changed(GLFWwindow* fw, int x, int y)
        {
            // glfw* context = reinterpret_cast<glfw*>(glfwGetWindowUserPointer(fw));

            je_io_window_pos_deploy(x, y);
        }
        static void glfw_callback_mouse_pos_changed(GLFWwindow* fw, double x, double y)
        {
            je_io_mouse_pos_deploy(0, (int)x, (int)y);
        }
        static void glfw_callback_mouse_key_clicked(GLFWwindow* fw, int key, int state, int mod)
        {
            je_mousecode_t code;
            switch (key)
            {
            case GLFW_MOUSE_BUTTON_LEFT:
                code = JE_MOUSE_LEFT;
                break;
            case GLFW_MOUSE_BUTTON_MIDDLE:
                code = JE_MOUSE_MID;
                break;
            case GLFW_MOUSE_BUTTON_RIGHT:
                code = JE_MOUSE_RIGHT;
                break;
            default:
                // do nothing.
                return;
            }
            je_io_mouse_state_deploy(0, code, state != 0);
        }
        static void glfw_callback_mouse_scroll_changed(GLFWwindow* fw, double xoffset, double yoffset)
        {
            float ox, oy;
            je_io_wheel_load(0, &ox, &oy);
            je_io_wheel_deploy(0, ox + (float)xoffset, oy + (float)yoffset);
        }
        static void glfw_callback_keyboard_stage_changed(GLFWwindow* fw, int key, int w, int stage, int v)
        {
            static_assert(GLFW_KEY_A == 'A');
            static_assert(GLFW_KEY_0 == '0');

            je_keycode_t code;

            switch (key)
            {
            case GLFW_KEY_LEFT_SHIFT:
                code = JE_KEY_L_SHIFT;
                break;
            case GLFW_KEY_RIGHT_SHIFT:
                code = JE_KEY_R_SHIFT;
                break;
            case GLFW_KEY_LEFT_ALT:
                code = JE_KEY_L_ALT;
                break;
            case GLFW_KEY_RIGHT_ALT:
                code = JE_KEY_R_ALT;
                break;
            case GLFW_KEY_LEFT_CONTROL:
                code = JE_KEY_L_CTRL;
                break;
            case GLFW_KEY_RIGHT_CONTROL:
                code = JE_KEY_R_CTRL;
                break;
            case GLFW_KEY_TAB:
                code = JE_KEY_TAB;
                break;
            case GLFW_KEY_ENTER:
                code = JE_KEY_ENTER;
                break;
            case GLFW_KEY_ESCAPE:
                code = JE_KEY_ESC;
                break;
            case GLFW_KEY_BACKSPACE:
                code = JE_KEY_BACKSPACE;
                break;
            case GLFW_KEY_KP_0:
            case GLFW_KEY_KP_1:
            case GLFW_KEY_KP_2:
            case GLFW_KEY_KP_3:
            case GLFW_KEY_KP_4:
            case GLFW_KEY_KP_5:
            case GLFW_KEY_KP_6:
            case GLFW_KEY_KP_7:
            case GLFW_KEY_KP_8:
            case GLFW_KEY_KP_9:
                code = (je_keycode_t)(
                    (uint16_t)JE_KEY_NP_0 + (key - GLFW_KEY_KP_0));
                break;
            case GLFW_KEY_KP_ADD:
                code = JE_KEY_NP_ADD;
                break;
            case GLFW_KEY_KP_SUBTRACT:
                code = JE_KEY_NP_SUBTRACT;
                break;
            case GLFW_KEY_KP_MULTIPLY:
                code = JE_KEY_NP_MULTIPLY;
                break;
            case GLFW_KEY_KP_DIVIDE:
                code = JE_KEY_NP_DIVIDE;
                break;
            case GLFW_KEY_KP_DECIMAL:
                code = JE_KEY_NP_DECIMAL;
                break;
            case GLFW_KEY_KP_ENTER:
                code = JE_KEY_NP_ENTER;
                break;
            case GLFW_KEY_UP:
                code = JE_KEY_UP;
                break;
            case GLFW_KEY_DOWN:
                code = JE_KEY_DOWN;
                break;
            case GLFW_KEY_LEFT:
                code = JE_KEY_LEFT;
                break;
            case GLFW_KEY_RIGHT:
                code = JE_KEY_RIGHT;
                break;
            case GLFW_KEY_F1:
            case GLFW_KEY_F2:
            case GLFW_KEY_F3:
            case GLFW_KEY_F4:
            case GLFW_KEY_F5:
            case GLFW_KEY_F6:
            case GLFW_KEY_F7:
            case GLFW_KEY_F8:
            case GLFW_KEY_F9:
            case GLFW_KEY_F10:
            case GLFW_KEY_F11:
            case GLFW_KEY_F12:
            case GLFW_KEY_F13:
            case GLFW_KEY_F14:
            case GLFW_KEY_F15:
            case GLFW_KEY_F16:
                code = (je_keycode_t)(
                    (uint16_t)JE_KEY_F1 + (key - GLFW_KEY_F1));
                break;
            default:
                if (key >= 0 && key <= 127)
                    code = (je_keycode_t)key;
                else
                    return;
                break;
            }

            je_io_key_state_deploy(code, stage != 0);
        }
    public:
        glfw(interface_type type)
            : _m_windows(nullptr)
            , _m_window_resized(true)
            , _m_window_state_paused(false)
            , _m_fixed_framebuffer(false)
            , _m_fixed_framebuffer_width(0)
            , _m_fixed_framebuffer_height(0)
            , _m_mouse_locked(mouse_lock_state_t::NO_SPECIFY)
            , _m_last_reported_state(JE_IO_WINDOW_STATE_WINDOWED)
            , _m_state_reported(false)
            , _m_applied_title()
            , _m_native_fullscreen(false)
            , _m_native_fullscreen_confirmed(false)
            , _m_native_fullscreen_exiting(false)
            , _m_windowed_x(0)
            , _m_windowed_y(0)
            , _m_windowed_width(0)
            , _m_windowed_height(0)
        {
            if (type == interface_type::HOLD)
                return;

            do
            {
                std::lock_guard g1(_m_glfw_instance_mx);

                if (0 == _m_glfw_taking_count++)
                {
                    if (!glfwInit())
                        jeecs::debug::logfatal("Failed to init glfw.");

#ifndef NDEBUG
                    glfwSetErrorCallback([](int ecode, const char* desc) {
                        jeecs::debug::logwarn("Glfw error %d: %s", ecode, desc);
                        });
#endif
                }

            } while (0);

            switch (type)
            {
            case interface_type::OPENGL330:
                glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
                // Request an sRGB-capable default framebuffer so the GL
                // backend can enable GL_FRAMEBUFFER_SRGB for linear output.
                glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_TRUE);
                glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
                glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
                glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
                glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
                glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_NATIVE_CONTEXT_API);
                break;
            case interface_type::OPENGLES300:
                glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
                glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
                glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
                glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WINDOWS
                // ATTENTION: Windows等平台上，运行opengles的时候，环境要求EGL
                //          但是opengles的支持仅限于移动端设备和Windows借助ARMEMU
                //          所以这里只针对Windows做了处理
                glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_EGL_CONTEXT_API);
#else
                glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_NATIVE_CONTEXT_API);
#endif

                break;
            case interface_type::VULKAN120:
            case interface_type::DIRECTX11:
            case interface_type::METAL:
                glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
                break;
            default:
                jeecs::debug::logfatal("Unknown glfw interface type.");
                break;
            }
#ifndef NDEBUG
            glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
        }

        virtual void create_interface(const je_gl_interface_config_t* config) override
        {
            _m_mouse_locked = mouse_lock_state_t::NO_SPECIFY;

            auto* primary_monitor = glfwGetPrimaryMonitor();

            je_io_window_update_t initial_window = {};
            (void)je_io_window_fetch_update_request(&initial_window);

            if ((config->m_framebuffer_width == 0) != (config->m_framebuffer_height == 0))
                jeecs::debug::logfatal(
                    "Invalid graphic interface config: m_framebuffer_width (%zu) and "
                    "m_framebuffer_height (%zu) must both be 0 (follow window) or both "
                    "be non-zero (fixed resolution).",
                    config->m_framebuffer_width,
                    config->m_framebuffer_height);

            _m_fixed_framebuffer = config->m_framebuffer_width != 0
                && config->m_framebuffer_height != 0;
            _m_fixed_framebuffer_width = (int)config->m_framebuffer_width;
            _m_fixed_framebuffer_height = (int)config->m_framebuffer_height;

            const bool has_framebuffer_request =
                initial_window.m_framebuffer_width > 0
                && initial_window.m_framebuffer_height > 0;

            float monitor_scale_x = 1.f, monitor_scale_y = 1.f;
            if (has_framebuffer_request || _m_fixed_framebuffer)
                _query_pixel_scale(&monitor_scale_x, &monitor_scale_y);

            if (has_framebuffer_request && _m_fixed_framebuffer)
            {
                // 分辨率请求在窗口创建前覆盖固定分辨率的初始值
                _m_fixed_framebuffer_width = initial_window.m_framebuffer_width;
                _m_fixed_framebuffer_height = initial_window.m_framebuffer_height;
            }

            int interface_width = initial_window.m_width;
            int interface_height = initial_window.m_height;

            if (has_framebuffer_request)
            {
                // 帧缓冲像素分辨率请求：按平台像素比换算窗口尺寸
                interface_width = (int)std::lround(
                    (double)initial_window.m_framebuffer_width / (double)monitor_scale_x);
                interface_height = (int)std::lround(
                    (double)initial_window.m_framebuffer_height / (double)monitor_scale_y);
            }
            else if (_m_fixed_framebuffer && !initial_window.m_size_requested)
            {
                // 固定分辨率模式且未显式指定窗口尺寸：窗口按固定分辨率 / 平台像素比推导
                interface_width = (int)std::lround(
                    (double)_m_fixed_framebuffer_width / (double)monitor_scale_x);
                interface_height = (int)std::lround(
                    (double)_m_fixed_framebuffer_height / (double)monitor_scale_y);
            }
            if (interface_width < 1)
                interface_width = 1;
            if (interface_height < 1)
                interface_height = 1;

            bool window_resizable = initial_window.m_resizable;
            je_io_window_state_t initial_state = initial_window.m_state;
            std::string window_title = initial_window.m_title;

#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WEBGL
            assert(interface_width != 0 && interface_height != 0);
            initial_state = JE_IO_WINDOW_STATE_WINDOWED;
#else
            auto* primary_monitor_video_mode = glfwGetVideoMode(primary_monitor);

            if (interface_width == 0)
                interface_width = primary_monitor_video_mode->width;
            if (interface_height == 0)
                interface_height = primary_monitor_video_mode->height;

            glfwWindowHint(GLFW_REFRESH_RATE,
                config->m_fps == 0
                ? primary_monitor_video_mode->refreshRate
                : (int)config->m_fps);
#endif
            glfwWindowHint(GLFW_RESIZABLE, window_resizable ? GLFW_TRUE : GLFW_FALSE);
            glfwWindowHint(GLFW_MAXIMIZED,
                initial_state == JE_IO_WINDOW_STATE_MAXIMIZED ? GLFW_TRUE : GLFW_FALSE);
            glfwWindowHint(GLFW_SAMPLES, (int)config->m_msaa);

            _m_windows = glfwCreateWindow(
                interface_width,
                interface_height,
                window_title.c_str(),
                NULL, NULL);
            _m_applied_title = window_title;

#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WEBGL
            // Do nothing.
#else
            const char* reason;
            auto err_code = glfwGetError(&reason);
            if (err_code != GLFW_NO_ERROR)
            {
                jeecs::debug::logfatal("Glfw reports an error(%d): %s.",
                    err_code, reason);
                je_clock_sleep_for(1.);
                abort();
            }
#endif

            // Try load icon from @/icon.png or !/builtin/icon/icon.png.
            // Do nothing if both not exist.
            auto icon = jeecs::graphic::texture2d::load(nullptr, "@/icon.png");

            if (!icon.has_value())
                icon = jeecs::graphic::texture2d::load(nullptr, "!/builtin/icon/icon.png");

            if (icon.has_value())
            {
                auto& icon_texture = icon.value();

                GLFWimage icon_data;
                icon_data.width = (int)icon_texture->width();
                icon_data.height = (int)icon_texture->height();
                // Here need a y-direct flip.
                auto* image_pixels = icon_texture->resource()->m_initial_pixels;
                icon_data.pixels = (unsigned char*)malloc((size_t)icon_data.width * (size_t)icon_data.height * 4);
                assert(icon_data.pixels != nullptr);

                for (size_t iy = 0; iy < (size_t)icon_data.height; ++iy)
                {
                    size_t target_place_offset = iy * (size_t)icon_data.width * 4;
                    size_t origin_place_offset = ((size_t)icon_data.height - iy - 1) * (size_t)icon_data.width * 4;
                    memcpy(
                        icon_data.pixels + target_place_offset, 
                        image_pixels + origin_place_offset, 
                        static_cast<size_t>(icon_data.width) * 4);
                }

                glfwSetWindowIcon(_m_windows, 1, &icon_data);

                free(icon_data.pixels);
            }

            if (glfwGetWindowAttrib(_m_windows, GLFW_CLIENT_API) != GLFW_NO_API)
            {
                glfwMakeContextCurrent(_m_windows);
                // Donot sync for webgl, and donot process mouse event.
#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
                if (config->m_fps == 0)
                    glfwSwapInterval(1);
                else
#endif
                    glfwSwapInterval(0);
            }
            
            glfwSetWindowSizeCallback(_m_windows, glfw_callback_windows_size_changed);
            glfwSetFramebufferSizeCallback(_m_windows, glfw_callback_framebuffer_size_changed);
            glfwSetWindowPosCallback(_m_windows, glfw_callback_windows_pos_changed);
            glfwSetKeyCallback(_m_windows, glfw_callback_keyboard_stage_changed);
            glfwSetWindowUserPointer(_m_windows, this);

            if (initial_state != JE_IO_WINDOW_STATE_WINDOWED)
                _apply_window_state(initial_state);
            else
                _report_window_state();

            int window_x, window_y;
            glfwGetWindowPos(_m_windows, &window_x, &window_y);
            glfw_callback_windows_pos_changed(_m_windows, window_x, window_y);

            int actual_width = interface_width, actual_height = interface_height;
            glfwGetWindowSize(_m_windows, &actual_width, &actual_height);
            glfw_callback_windows_size_changed(_m_windows, actual_width, actual_height);
            if (_m_fixed_framebuffer)
                _deploy_fixed_framebuffer_sizes();

            // We will process mouse event in javascript(WebGL).
#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
            glfwSetCursorPosCallback(_m_windows, glfw_callback_mouse_pos_changed);
            glfwSetMouseButtonCallback(_m_windows, glfw_callback_mouse_key_clicked);
            glfwSetScrollCallback(_m_windows, glfw_callback_mouse_scroll_changed);

            // Physical gamepad support: register the connect/disconnect callback
            // and pick up any devices that were already connected before the window
            // was created. GLFW's gamepad API is not supported on Emscripten.
            _m_active = this;
            for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid)
            {
                if (glfwJoystickPresent(jid) == GLFW_TRUE)
                    _glfw_open_gamepad(jid);
            }
            glfwSetJoystickCallback(glfw_callback_joystick);
#endif
        }
        virtual void swap_for_opengl() override
        {
            glfwSwapBuffers(_m_windows);
        }
        virtual update_result update() override
        {
            if (je_io_mouse_lock_load())
            {
                if (_m_mouse_locked != mouse_lock_state_t::LOCKED)
                {
                    glfwSetInputMode(_m_windows, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                    _m_mouse_locked = mouse_lock_state_t::LOCKED;
                }
            }
            else
            {
                if (_m_mouse_locked != mouse_lock_state_t::UNLOCKED)
                {
                    glfwSetInputMode(_m_windows, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    _m_mouse_locked = mouse_lock_state_t::UNLOCKED;
                }
            }

            je_io_window_update_t window_update = {};
            if (je_io_window_fetch_update_request(&window_update))
            {
                if (_m_applied_title != window_update.m_title)
                {
                    glfwSetWindowTitle(_m_windows, window_update.m_title);
                    _m_applied_title = window_update.m_title;
                }

#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
                const bool current_resizable =
                    glfwGetWindowAttrib(_m_windows, GLFW_RESIZABLE) == GLFW_TRUE;
                if (current_resizable != window_update.m_resizable)
                    glfwSetWindowAttrib(_m_windows, GLFW_RESIZABLE,
                        window_update.m_resizable ? GLFW_TRUE : GLFW_FALSE);

                const auto current_state = _detect_window_state();
                const bool need_state_change =
                    window_update.m_state != current_state;

                int target_width = window_update.m_width;
                int target_height = window_update.m_height;
                if (window_update.m_framebuffer_width > 0
                    && window_update.m_framebuffer_height > 0)
                {
                    // 帧缓冲像素分辨率请求：按平台像素比换算窗口尺寸
                    float scale_x = 1.f, scale_y = 1.f;
                    _query_pixel_scale(&scale_x, &scale_y);

                    target_width = (int)std::lround(
                        (double)window_update.m_framebuffer_width / (double)scale_x);
                    target_height = (int)std::lround(
                        (double)window_update.m_framebuffer_height / (double)scale_y);
                    if (target_width < 1)
                        target_width = 1;
                    if (target_height < 1)
                        target_height = 1;

                    if (_m_fixed_framebuffer)
                    {
                        _m_fixed_framebuffer_width = window_update.m_framebuffer_width;
                        _m_fixed_framebuffer_height = window_update.m_framebuffer_height;
                        _deploy_fixed_framebuffer_sizes();
                        _m_window_resized = true;
                    }
                }

                auto apply_window_size = [this, target_width, target_height]()
                {
                    int current_width = 0, current_height = 0;
                    glfwGetWindowSize(_m_windows, &current_width, &current_height);
                    if (target_width != current_width
                        || target_height != current_height)
                    {
                        glfwSetWindowSize(
                            _m_windows, target_width, target_height);
                    }
                };

                if (need_state_change
                    && window_update.m_state == JE_IO_WINDOW_STATE_WINDOWED)
                {
                    // 恢复普通窗口后再应用尺寸，避免尺寸被全屏/最大化状态吞掉
                    _apply_window_state(window_update.m_state);
                    apply_window_size();
                }
                else
                {
                    apply_window_size();
                    if (need_state_change)
                        _apply_window_state(window_update.m_state);
                }
#else
                if (window_update.m_framebuffer_width > 0
                    && window_update.m_framebuffer_height > 0)
                {
                    glfwSetWindowSize(
                        _m_windows,
                        window_update.m_framebuffer_width,
                        window_update.m_framebuffer_height);
                    if (_m_fixed_framebuffer)
                    {
                        _m_fixed_framebuffer_width = window_update.m_framebuffer_width;
                        _m_fixed_framebuffer_height = window_update.m_framebuffer_height;
                        _deploy_fixed_framebuffer_sizes();
                        _m_window_resized = true;
                    }
                }
                else
                    glfwSetWindowSize(
                        _m_windows, window_update.m_width, window_update.m_height);
#endif
            }

            glfwPollEvents();
#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
            _report_window_state();
#endif
#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
            _poll_gamepads();
#endif
            if (glfwWindowShouldClose(_m_windows) == GLFW_TRUE)
            {
                glfwSetWindowShouldClose(_m_windows, GLFW_FALSE);
                return update_result::CLOSE;
            }

            if (_m_window_state_paused)
                return update_result::PAUSE;

            if (_m_window_resized)
            {
                _m_window_resized = false;
                return update_result::RESIZE;
            }

            return update_result::NORMAL;
        }
        virtual void shutdown(bool reboot) override
        {
#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
            if (_m_active == this)
            {
                glfwSetJoystickCallback(nullptr);
                _m_active = nullptr;
            }
            for (int jid = 0; jid <= GLFW_JOYSTICK_LAST; ++jid)
                _glfw_close_gamepad(jid);
#endif
            glfwDestroyWindow(_m_windows);
            if (!reboot)
            {
                do
                {
                    std::lock_guard g1(_m_glfw_instance_mx);

                    if (0 == --_m_glfw_taking_count)
                        glfwTerminate();

                } while (0);
            }
        }
        virtual void* interface_handle() const override
        {
            return _m_windows;
        }
        virtual void get_present_size(int* out_width, int* out_height) const override
        {
            if (_m_windows == nullptr)
            {
                *out_width = 0;
                *out_height = 0;
                return;
            }
            glfwGetFramebufferSize(_m_windows, out_width, out_height);
        }
    };
}
