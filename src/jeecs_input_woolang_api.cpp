#define JE_IMPL
#include "jeecs/clock.hpp"
#include "jeecs/io.hpp"
#include "jeecs/prefix.hpp"

#include <list>
#include <optional>
#include <unordered_map>
#include <vector>

using namespace std;
using namespace jeecs;

// INPUTS
WOORT_API woort_api wojeapi_input_keydown(void)
{
    return woort_ret_bool(input::keydown((je_keycode_t)woort_int(0)));
}

WOORT_API woort_api wojeapi_input_mousedown(void)
{
    return woort_ret_bool(input::mousedown(
        (size_t)woort_int(0), (je_mousecode_t)woort_int(1)));
}

WOORT_API woort_api wojeapi_wheel_count(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto wheel = input::wheel((size_t)woort_int(0));

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_float(result, 0, wheel.x);
    woort_struct_set_float(result, 1, wheel.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_window_size(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto winsz = input::windowsize();

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_int(result, 0, (woort_Int)winsz.x);
    woort_struct_set_int(result, 1, (woort_Int)winsz.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_screen_size(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto screensz = input::screensize();

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_int(result, 0, (woort_Int)screensz.x);
    woort_struct_set_int(result, 1, (woort_Int)screensz.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_framebuffer_size(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto framebuffersz = input::framebuffersize();

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_int(result, 0, (woort_Int)framebuffersz.x);
    woort_struct_set_int(result, 1, (woort_Int)framebuffersz.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_window_pos(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto winpos = input::windowpos();

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_int(result, 0, (woort_Int)winpos.x);
    woort_struct_set_int(result, 1, (woort_Int)winpos.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_mouse_pos(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto mousepos = input::mousepos((size_t)woort_int(0));

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_int(result, 0, (woort_Int)mousepos.x);
    woort_struct_set_int(result, 1, (woort_Int)mousepos.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_mouse_view_pos(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto mouseview = input::mouseviewpos((size_t)woort_int(0));

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_float(result, 0, mouseview.x);
    woort_struct_set_float(result, 1, mouseview.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_set_lock_mouse(void)
{
    je_io_mouse_lock_update_request(woort_bool(0));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_get_lock_mouse(void)
{
    return woort_ret_bool(je_io_mouse_lock_load());
}

WOORT_API woort_api wojeapi_input_gamepad_button(void)
{
    input::gamepad* gamepad =
        (input::gamepad*)woort_gcpointer(0);
    je_gamepadcode_t kcode =
        (je_gamepadcode_t)woort_int(1);

    return woort_ret_bool(gamepad->button(kcode));
}

WOORT_API woort_api wojeapi_input_gamepad_axis(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    input::gamepad* gamepad =
        (input::gamepad*)woort_gcpointer(0);
    je_joystickcode_t kcode =
        (je_joystickcode_t)woort_int(1);

    auto axis = gamepad->stick(kcode);

    const woort_value result = s + 0;

    woort_set_struct(result, 2);

    woort_struct_set_float(result, 0, axis.x);
    woort_struct_set_float(result, 1, axis.y);

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_gamepad_actived(void)
{
    input::gamepad* gamepad =
        (input::gamepad*)woort_gcpointer(0);

    je_timestamp_ms_t actived;
    if (gamepad->actived(&actived))
        return woort_ret_option_int(actived);

    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_input_gamepad_get_all(void)
{
    woort_value s;

    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    auto gamepads = input::gamepad::all();

    const woort_value result = s + 0;
    const woort_value elem = s + 1;

    woort_set_vec(result);
    for (auto& gamepad : gamepads)
    {
        woort_set_gchandle(
            elem,
            new input::gamepad(gamepad),
            WOORT_IGNORE,
            [](void* p)
            {
                delete (input::gamepad*)p;
            },
            nullptr);
        woort_vec_push(result, elem);
    }

    return woort_ret_value(result);
}

WOORT_API woort_api wojeapi_input_gamepad_last(void)
{
    auto gamepad = input::gamepad::last();
    if (gamepad.has_value())
    {
        return woort_ret_option_gchandle(
            new input::gamepad(gamepad.value()),
            WOORT_IGNORE,
            [](void* p)
            {
                delete (input::gamepad*)p;
            },
            nullptr);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_input_gamepad_create(void)
{
    const char* name = woort_string(0);
    je_io_gamepad_handle_t handle = je_io_gamepad_create(
        (name != nullptr && name[0] != '\0') ? name : nullptr, nullptr);

    return woort_ret_gchandle(
        new input::gamepad(handle),
        WOORT_IGNORE,
        [](void* p)
        {
            delete (input::gamepad*)p;
        },
        nullptr);
}

WOORT_API woort_api wojeapi_input_gamepad_close(void)
{
    input::gamepad* gamepad =
        (input::gamepad*)woort_gcpointer(0);

    je_io_gamepad_close(gamepad->handle());

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_window_size_update_request(void)
{
    je_io_window_size_update_request((int)woort_int(0), (int)woort_int(1));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_framebuffer_size_update_request(void)
{
    je_io_framebuffer_size_update_request(
        (int)woort_int(0), (int)woort_int(1));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_window_state_update_request(void)
{
    je_io_window_state_update_request((je_io_window_state_t)woort_int(0));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_window_title_update_request(void)
{
    je_io_window_title_update_request(woort_string(0));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_window_size_deploy(void)
{
    je_io_window_size_deploy((int)woort_int(0), (int)woort_int(1));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_screen_size_deploy(void)
{
    je_io_screen_size_deploy((int)woort_int(0), (int)woort_int(1));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_framebuffer_size_deploy(void)
{
    je_io_framebuffer_size_deploy((int)woort_int(0), (int)woort_int(1));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_window_pos_deploy(void)
{
    je_io_window_pos_deploy((int)woort_int(0), (int)woort_int(1));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_window_state_deploy(void)
{
    je_io_window_state_deploy((je_io_window_state_t)woort_int(0));
    return woort_ret_void();
}

// Input state deployments (pushed by host/editor/platform glue)
WOORT_API woort_api wojeapi_input_mouse_state_deploy(void)
{
    auto group = (size_t)woort_int(0);
    auto key = (je_mousecode_t)woort_int(1);
    auto down = woort_bool(2);

    je_io_mouse_state_deploy(group, key, down);

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_mouse_pos_deploy(void)
{
    auto group = (size_t)woort_int(0);
    auto x = (int)woort_int(1);
    auto y = (int)woort_int(2);

    je_io_mouse_pos_deploy(group, x, y);

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_wheel_deploy(void)
{
    auto group = (size_t)woort_int(0);
    je_io_wheel_deploy(group, woort_float(1), woort_float(2));

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_key_state_deploy(void)
{
    auto key = (je_keycode_t)woort_int(0);
    auto down = woort_bool(1);

    je_io_key_state_deploy(key, down);

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_gamepad_button_state_deploy(void)
{
    input::gamepad* gamepad =
        (input::gamepad*)woort_gcpointer(0);
    auto code = (je_gamepadcode_t)woort_int(1);
    auto down = woort_bool(2);

    je_io_gamepad_button_state_deploy(gamepad->handle(), code, down);

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_input_gamepad_stick_deploy(void)
{
    input::gamepad* gamepad =
        (input::gamepad*)woort_gcpointer(0);
    auto stickid = (je_joystickcode_t)woort_int(1);
    auto x = woort_float(2);
    auto y = woort_float(3);

    je_io_gamepad_stick_deploy(gamepad->handle(), stickid, x, y);

    return woort_ret_void();
}
