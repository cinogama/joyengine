#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/graphic.hpp"
#include "jeecs/gui.hpp"
#include "jeecs/prefix.hpp"

namespace jeecs::graphic
{
    class basic_interface
    {
        JECS_DISABLE_MOVE_AND_COPY(basic_interface);

    public:
        basic_interface()
        {
        }
        virtual ~basic_interface() = default;

    public:
        enum update_result : uint8_t
        {
            NORMAL = 0,
            PAUSE,
            RESIZE,
            CLOSE,
        };

        virtual void create_interface(
            const je_gl_interface_config_t *config) = 0;

        virtual update_result update() = 0;
        virtual void shutdown(bool reboot) = 0;

        virtual void swap_for_opengl() = 0;
        virtual void *interface_handle() const = 0;

        // 后备帧缓冲（默认帧缓冲 / drawable / 交换链 surface）的像素尺寸。
        // 窗口坐标与帧缓冲像素可以不一致：macOS Retina 上像素 = 点 × 后备缩放。
        // 屏幕目标的视口以窗口坐标记录，图形后端按「帧缓冲像素 / 窗口坐标」把它
        // 换算到像素；所有支持的平台上这个比例两轴相同。
        virtual void load_framebuffer_size(int *width, int *height) const = 0;
    };

    // 轮询一次窗口事件并折算为帧动作；CLOSE / PAUSE 的处理只在这里定义一次：
    //   CLOSE  → 询问 GUI 退出回调，同意则 STOP，否则按正常帧继续
    //   PAUSE  → SKIP
    //   RESIZE → 窗口坐标尺寸或后备帧缓冲的像素尺寸发生了变化（后者见于窗口跨缩放
    //            比例不同的显示器移动）：调用 on_resize 完成该后端自己的尺寸调整，
    //            帧动作不变
    //   NORMAL → CONTINUE
    template<typename OnResize>
    inline je_gl_update_action_t jegl_poll_frame_action(
        basic_interface* backend, OnResize&& on_resize)
    {
        switch (backend->update())
        {
        case basic_interface::update_result::CLOSE:
            return je_gui_backend_shutdown_callback()
                ? je_gl_update_action_t::JE_GL_UPDATE_STOP
                : je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;
        case basic_interface::update_result::PAUSE:
            return je_gl_update_action_t::JE_GL_UPDATE_SKIP;
        case basic_interface::update_result::RESIZE:
            on_resize();
            return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;
        case basic_interface::update_result::NORMAL:
            return je_gl_update_action_t::JE_GL_UPDATE_CONTINUE;
        default:
            abort();
        }
    }
}
