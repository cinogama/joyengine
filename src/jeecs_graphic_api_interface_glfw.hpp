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

            je_io_window_size_deploy(x, y);

            if (x == 0 || y == 0)
                context->_m_window_state_paused = true;
            else
                context->_m_window_state_paused = false;
            context->_m_window_resized = true;
        }
        // 后备帧缓冲的像素尺寸变化。窗口在缩放比例不同的显示器之间移动时，窗口坐标
        // 尺寸不变（不触发窗口尺寸回调），后备帧缓冲的像素尺寸却会变；对图形后端
        // 而言这与窗口尺寸变化是同一件事，所以置同一个标志
        static void glfw_callback_framebuffer_size_changed(
            GLFWwindow* fw, int /*width*/, int /*height*/)
        {
            glfw* context = static_cast<glfw*>(glfwGetWindowUserPointer(fw));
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

            int interface_width = initial_window.m_width;
            int interface_height = initial_window.m_height;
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
#if JE4_CURRENT_PLATFORM != JE4_PLATFORM_WEBGL
            // 关闭时后备帧缓冲不跟随显示器的内容缩放，与窗口坐标 1:1（其余平台本来如此）；
            // 只在 macOS 这类屏幕坐标可以相对像素缩放的平台上有效
            glfwWindowHint(GLFW_SCALE_FRAMEBUFFER,
                config->m_scale_framebuffer ? GLFW_TRUE : GLFW_FALSE);
#endif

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

                auto apply_window_size = [this, &window_update]()
                {
                    int current_width = 0, current_height = 0;
                    glfwGetWindowSize(_m_windows, &current_width, &current_height);
                    if (window_update.m_width != current_width
                        || window_update.m_height != current_height)
                    {
                        glfwSetWindowSize(
                            _m_windows, window_update.m_width, window_update.m_height);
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

        // 后备帧缓冲的像素尺寸。macOS 上窗口坐标是「点」，Retina 屏幕的帧缓冲像素
        // 是 点 × 后备缩放（2）；其余平台与窗口尺寸相同。
        virtual void load_framebuffer_size(int* width, int* height) const override
        {
            glfwGetFramebufferSize(_m_windows, width, height);
        }

#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
        // 窗口当前所在屏幕的后备缩放（Retina 为 2，否则为 1）。GLFW 给它自建的 layer 设置
        // contentsScale 用的是同一个值（cocoa_window.m 里的 backingScaleFactor）。
        double load_backing_scale() const
        {
            using backing_scale_fn_t = double (*)(id, SEL);
            return reinterpret_cast<backing_scale_fn_t>(objc_msgSend)(
                reinterpret_cast<id>(glfwGetCocoaWindow(_m_windows)),
                sel_registerName("backingScaleFactor"));
        }
#endif
    };
}
