#define JE_IMPL
#include "jeecs/clock.hpp"
#include "jeecs/io.hpp"
#include "jeecs/logging.hpp"
#include "jeecs/math.hpp"
#include "jeecs/typing.hpp"
#include "jeecs_utils_spin.hpp"

#include <optional>
#include <list>
#include <queue>
#include <shared_mutex>

namespace jeecs::io {};

using namespace std;
using namespace jeecs;
using namespace jeecs::io;

struct je_gamepad_state_t
{
    bool _enabled;
    string _name;
    string _guid;
    je_timestamp_ms_t
        _last_update_time;

    bool _key_states[(uint8_t)JE_GAMEPAD_COUNT];

    struct je_gamepad_stick_state_t
    {
        math::vec2 _position;
        float _deadzone;
    };
    je_gamepad_stick_state_t _stick_states[(uint8_t)JE_JOY_COUNT];
};

namespace jeecs::io 
{
    namespace 
    {
        struct MouseState
        {
            bool _key_states[(uint8_t)JE_MOUSE_COUNT];
            int _pos_x;
            int _pos_y;
            float _wheel_x;
            float _wheel_y;
        };

        struct GlobalState
        {
            shared_mutex _gamepads_mx;
            queue<je_io_gamepad_handle_t> _gamepads_free_slot;
            list<je_gamepad_state_t> _gamepads;

            MouseState _mouses[input::MAX_MOUSE_GROUP_COUNT];
            bool _key_states[(uint16_t)JE_KEY_COUNT];

            mutable utils::spin_lock _window_mx;

            // 窗口的当前/上一次已知实际状态；默认对应引擎默认的 640x480 普通窗口
            int _windows_width;
            int _windows_height;
            int _requested_windows_width;
            int _requested_windows_height;

            // 屏幕画面逻辑尺寸与屏幕缓冲区像素尺寸
            int _screen_width;
            int _screen_height;
            int _framebuffer_width;
            int _framebuffer_height;

            // 待取走的帧缓冲像素尺寸请求；两者均为 0 表示无请求
            int _requested_framebuffer_width;
            int _requested_framebuffer_height;
            // 是否有待取走的显式窗口尺寸请求（一次性快照标记）
            bool _window_size_requested;

            int _windows_pos_x,
                _windows_pos_y;

            bool _shoudle_lock_mouse;

            // bool _should_update_windowpos;
            // int _new_windows_pos_x,
            //     _new_windows_pos_y;

            string _window_title;
            bool _window_resizable;
            je_io_window_state_t _window_state;
            je_io_window_state_t _requested_window_state;

            // 窗口尺寸/标题/状态/可调整大小共用的更新标记
            bool _should_update_window;

            GlobalState()
                : _gamepads_free_slot()
                , _gamepads()
                , _mouses{}
                , _key_states{}
                , _windows_width(640)
                , _windows_height(480)
                , _requested_windows_width(640)
                , _requested_windows_height(480)
                , _screen_width(640)
                , _screen_height(480)
                , _framebuffer_width(640)
                , _framebuffer_height(480)
                , _requested_framebuffer_width(0)
                , _requested_framebuffer_height(0)
                , _window_size_requested(false)
                , _windows_pos_x(0)
                , _windows_pos_y(0)
                , _shoudle_lock_mouse(false)
                , _window_title()
                , _window_resizable(true)
                , _window_state(JE_IO_WINDOW_STATE_WINDOWED)
                , _requested_window_state(JE_IO_WINDOW_STATE_WINDOWED)
                , _should_update_window(false)
            {
            }
        };

        GlobalState _state;
    }
}

void je_io_key_state_deploy(je_keycode_t keycode, bool keydown)
{
    _state._key_states[(uint16_t)keycode] = keydown;
}
void je_io_mouse_pos_deploy(size_t group, int x, int y)
{
    if (group < input::MAX_MOUSE_GROUP_COUNT)
    {
        auto &mouse_stat = _state._mouses[group];
        mouse_stat._pos_x = x;
        mouse_stat._pos_y = y;
    }
}
void je_io_wheel_deploy(size_t group, float x, float y)
{
    if (group < input::MAX_MOUSE_GROUP_COUNT)
    {
        auto &mouse_stat = _state._mouses[group];
        mouse_stat._wheel_x = x;
        mouse_stat._wheel_y = y;
    }
}
void je_io_window_size_deploy(int x, int y)
{
    lock_guard g(_state._window_mx);

    const int previous_width = _state._windows_width;
    const int previous_height = _state._windows_height;
    const bool request_was_actual =
        _state._requested_windows_width == previous_width
        && _state._requested_windows_height == previous_height;

    _state._windows_width = x;
    _state._windows_height = y;

    // 若没有尚未应用的大小请求（或请求值本来就和实际值一致），
    // 将请求值同步为实际值，避免外部调整窗口大小后重新套用旧尺寸
    if (!_state._should_update_window || request_was_actual)
    {
        _state._requested_windows_width = x;
        _state._requested_windows_height = y;
    }
}
void je_io_screen_size_deploy(int x, int y)
{
    lock_guard g(_state._window_mx);
    _state._screen_width = x;
    _state._screen_height = y;
}
void je_io_framebuffer_size_deploy(int x, int y)
{
    lock_guard g(_state._window_mx);
    _state._framebuffer_width = x;
    _state._framebuffer_height = y;
}
void je_io_window_pos_deploy(int x, int y)
{
    lock_guard g(_state._window_mx);
    _state._windows_pos_x = x;
    _state._windows_pos_y = y;
}
void je_io_mouse_lock_update_request(bool lock)
{
    _state._shoudle_lock_mouse = lock;
}

bool je_io_key_down_load(je_keycode_t keycode)
{
    return _state._key_states[(uint16_t)keycode];
}

void je_io_mouse_pos_load(size_t group, int *out_x, int *out_y)
{
    if (group < input::MAX_MOUSE_GROUP_COUNT)
    {
        auto &mouse_stat = _state._mouses[group];
        *out_x = mouse_stat._pos_x;
        *out_y = mouse_stat._pos_y;
    }
    else
    {
        *out_x = 0;
        *out_y = 0;
    }
}
void je_io_wheel_load(size_t group, float *out_x, float *out_y)
{
    if (group < input::MAX_MOUSE_GROUP_COUNT)
    {
        auto &mouse_stat = _state._mouses[group];
        *out_x = mouse_stat._wheel_x;
        *out_y = mouse_stat._wheel_y;
    }
    else
    {
        *out_x = 0.0f;
        *out_y = 0.0f;
    }
}
bool je_io_mouse_lock_load()
{
    return _state._shoudle_lock_mouse;
}
void je_io_window_size_load(int *out_x, int *out_y)
{
    lock_guard g(_state._window_mx);
    *out_x = _state._windows_width;
    *out_y = _state._windows_height;
}
void je_io_screen_size_load(int *out_x, int *out_y)
{
    lock_guard g(_state._window_mx);
    *out_x = _state._screen_width;
    *out_y = _state._screen_height;
}
void je_io_framebuffer_size_load(int *out_x, int *out_y)
{
    lock_guard g(_state._window_mx);
    *out_x = _state._framebuffer_width;
    *out_y = _state._framebuffer_height;
}
void je_io_window_pos_load(int *out_x, int *out_y)
{
    lock_guard g(_state._window_mx);
    *out_x = _state._windows_pos_x;
    *out_y = _state._windows_pos_y;
}
void je_io_window_size_update_request(int x, int y)
{
    lock_guard g(_state._window_mx);
    _state._requested_windows_width = x;
    _state._requested_windows_height = y;
    // 窗口尺寸请求与帧缓冲尺寸请求互斥：最后一次请求生效
    _state._requested_framebuffer_width = 0;
    _state._requested_framebuffer_height = 0;
    _state._window_size_requested = true;
    _state._should_update_window = true;
}
void je_io_framebuffer_size_update_request(int x, int y)
{
    lock_guard g(_state._window_mx);
    _state._requested_framebuffer_width = x;
    _state._requested_framebuffer_height = y;
    _state._window_size_requested = false;
    _state._should_update_window = true;
}

void je_io_window_title_update_request(const char *title)
{
    lock_guard g(_state._window_mx);
    _state._window_title = title;
    _state._should_update_window = true;
}

const char *je_io_window_title_load()
{
    thread_local string window_title_snapshot;
    lock_guard g(_state._window_mx);
    window_title_snapshot = _state._window_title;
    return window_title_snapshot.c_str();
}

void je_io_window_state_update_request(je_io_window_state_t state)
{
    lock_guard g(_state._window_mx);
    _state._requested_window_state = state;
    _state._should_update_window = true;
}
void je_io_window_state_deploy(je_io_window_state_t state)
{
    lock_guard g(_state._window_mx);

    const bool request_was_actual =
        _state._requested_window_state == _state._window_state;

    _state._window_state = state;

    // 若没有尚未应用的状态切换请求（或请求值本来就和实际状态一致），
    // 同步请求状态为实际状态（例如用户通过系统操作切换了窗口状态）
    if (!_state._should_update_window || request_was_actual)
        _state._requested_window_state = state;
}
je_io_window_state_t je_io_window_state_load()
{
    lock_guard g(_state._window_mx);
    return _state._window_state;
}

void je_io_window_resizable_update_request(bool resizable)
{
    lock_guard g(_state._window_mx);
    _state._window_resizable = resizable;
    _state._should_update_window = true;
}
bool je_io_window_resizable_load()
{
    lock_guard g(_state._window_mx);
    return _state._window_resizable;
}

bool je_io_window_fetch_update_request(je_io_window_update_t *out_update)
{
    thread_local string requested_title_snapshot;
    lock_guard g(_state._window_mx);

    out_update->m_width = _state._requested_windows_width;
    out_update->m_height = _state._requested_windows_height;
    requested_title_snapshot = _state._window_title;
    out_update->m_title = requested_title_snapshot.c_str();
    out_update->m_resizable = _state._window_resizable;
    out_update->m_state = _state._requested_window_state;

    out_update->m_framebuffer_width = _state._requested_framebuffer_width;
    out_update->m_framebuffer_height = _state._requested_framebuffer_height;
    out_update->m_size_requested = _state._window_size_requested;

    // 帧缓冲请求与显式窗口尺寸请求均为一次性快照
    _state._requested_framebuffer_width = 0;
    _state._requested_framebuffer_height = 0;
    _state._window_size_requested = false;

    const bool has_update = _state._should_update_window;
    _state._should_update_window = false;
    return has_update;
}

bool je_io_mouse_state_load(size_t group, je_mousecode_t key)
{
    if (group < input::MAX_MOUSE_GROUP_COUNT)
        return _state._mouses[group]._key_states[(size_t)key];
    return false;
}

void je_io_mouse_state_deploy(size_t group, je_mousecode_t key, bool keydown)
{
    if (group < input::MAX_MOUSE_GROUP_COUNT)
        _state._mouses[group]._key_states[(size_t)key] = keydown;
}

je_io_gamepad_handle_t je_io_gamepad_create(
    /* OPTIONAL */ const char *name_may_null, /* OPTIONAL */ const char *guid_may_null)
{
    lock_guard g(_state._gamepads_mx);

    je_io_gamepad_handle_t gamepad;
    do
    {
        if (_state._gamepads_free_slot.empty())
        {
            gamepad = &_state._gamepads.emplace_back();
        }
        else
        {
            gamepad = _state._gamepads_free_slot.front();
            _state._gamepads_free_slot.pop();
        }
    } while (0);

    if (name_may_null != nullptr)
        gamepad->_name = name_may_null;
    else
    {
        char name[48];
        int result = snprintf(name, sizeof(name), "Default virtual gamepad %p", gamepad);
        assert(result > 0 && result < (int)sizeof(name));
        (void)result;

        gamepad->_name = name;
    }

    if (guid_may_null != nullptr)
        gamepad->_guid = guid_may_null;
    else
    {
        auto uuid_instance = typing::uuid::generate();

        char uuid[48];
        int result = snprintf(uuid, sizeof(uuid), "%016llX-%016llX", 
            static_cast<long long unsigned int>(uuid_instance.a),
            static_cast<long long unsigned int>(uuid_instance.b));
        assert(result > 0 && result < (int)sizeof(uuid));
        (void)result;

        gamepad->_guid = uuid;
    }

    gamepad->_last_update_time = je_clock_time_stamp();

    for (size_t i = 0; i < (uint8_t)JE_GAMEPAD_COUNT; ++i)
        gamepad->_key_states[i] = false;

    for (size_t i = 0; i < (uint8_t)JE_JOY_COUNT; ++i)
    {
        auto &stick = gamepad->_stick_states[i];
        stick._position = math::vec2();
        stick._deadzone = 0.f;
    }

    debug::loginfo("Gamepad device: '%s'[%s](%p) created.",
                          gamepad->_name.c_str(), gamepad->_guid.c_str(), gamepad);

    gamepad->_enabled = true;
    return gamepad;
}
void je_io_gamepad_close(je_io_gamepad_handle_t gamepad)
{
    if (!gamepad->_enabled)
    {
        debug::logerr("Gamepad: `%p` is already closed.", gamepad);
        return;
    }
    gamepad->_enabled = false;

    debug::loginfo("Gamepad device: '%s'[%s](%p) closed.",
                          gamepad->_name.c_str(), gamepad->_guid.c_str(), gamepad);

    lock_guard g(_state._gamepads_mx);
    _state._gamepads_free_slot.push(gamepad);
}
const char *je_io_gamepad_name(je_io_gamepad_handle_t gamepad)
{
    return gamepad->_name.c_str();
}
const char *je_io_gamepad_guid(je_io_gamepad_handle_t gamepad)
{
    return gamepad->_guid.c_str();
}
size_t je_io_gamepad_load(size_t count, /* OPTIONAL: If count == 0 */ je_io_gamepad_handle_t *out_gamepads)
{
    shared_lock g(_state._gamepads_mx);

    if (count == 0)
        return _state._gamepads.size();

    auto fetch_count = min(count, _state._gamepads.size());
    auto iter = _state._gamepads.begin();

    for (size_t i = 0; i < fetch_count; ++i)
    {
        out_gamepads[i] = &(*iter);
        ++iter;
    }
    return fetch_count;
}
bool je_io_gamepad_is_active(
    je_io_gamepad_handle_t gamepad,
    /* OPTIONAL */ je_timestamp_ms_t *out_last_pushed_time_may_null)
{
    if (out_last_pushed_time_may_null != nullptr)
        *out_last_pushed_time_may_null = gamepad->_last_update_time;

    return gamepad->_enabled;
}
bool je_io_gamepad_button_down_load(
    je_io_gamepad_handle_t gamepad, je_gamepadcode_t code)
{
    if (!gamepad->_enabled)
        return false;

    return gamepad->_key_states[(size_t)code];
}
void je_io_gamepad_button_state_deploy(
    je_io_gamepad_handle_t gamepad, je_gamepadcode_t code, bool down)
{
    if (!gamepad->_enabled)
    {
        debug::logerr("Cannot update for closed gamepad: %p.", gamepad);
        return;
    }

    if ((gamepad->_key_states[(size_t)code] = down))
        gamepad->_last_update_time = je_clock_time_stamp();
}

void je_io_gamepad_stick_load(
    je_io_gamepad_handle_t gamepad, je_joystickcode_t stickid, float *out_x, float *out_y)
{
    if (!gamepad->_enabled)
    {
        *out_x = 0.f;
        *out_y = 0.f;
        return;
    }
    auto &stick = gamepad->_stick_states[(uint8_t)stickid];
    *out_x = stick._position.x;
    *out_y = stick._position.y;
}
void je_io_gamepad_stick_deploy(
    je_io_gamepad_handle_t gamepad, je_joystickcode_t stickid, float x, float y)
{
    if (!gamepad->_enabled)
    {
        debug::logerr("Cannot update for closed gamepad: %p.", gamepad);
        return;
    }

    const math::vec2 stick_position(x, y);
    auto &stick = gamepad->_stick_states[(uint8_t)stickid];

    auto length = stick_position.length();
    if (stick_position.length() <= stick._deadzone)
        stick._position = math::vec2(0.f, 0.f);
    else
    {
        stick._position = stick_position / max(length, 1.f);
        gamepad->_last_update_time = je_clock_time_stamp();
    }
}

void je_io_gamepad_stick_deadzone_update_request(
    je_io_gamepad_handle_t gamepad, je_joystickcode_t stickid, float deadzone)
{
    if (!gamepad->_enabled)
    {
        debug::logerr("Cannot update for closed gamepad: %p.", gamepad);
        return;
    }
    gamepad->_stick_states[(uint8_t)stickid]._deadzone = deadzone;
}
