#pragma once

#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/game.hpp"
#include "jeecs/graphic.hpp"

#include <memory>

namespace jeecs::graphic
{
    // Scriptable Render Pipeline 系统：帧编排与摄像机渲染前准备。
    // 任务注册、摄像机遍历与帧上下文等实现细节全部位于对应 cpp。
    struct ScriptableRenderPipelineSystem final : BasePipelineInterface
    {
        explicit ScriptableRenderPipelineSystem(game_world world);
        ~ScriptableRenderPipelineSystem();

        void GraphicUpdate();

    private:
        friend struct SrpAccess;

        struct impl;
        std::unique_ptr<impl> m_impl;
    };
}
