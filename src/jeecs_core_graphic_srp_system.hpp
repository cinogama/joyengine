#pragma once

#ifndef JE_IMPL
#   define JE_IMPL
#endif
#include "jeecs/game.hpp"
#include "jeecs/graphic.hpp"

#include <memory>

namespace jeecs::graphic
{
    // ScriptableRenderPipelineSystem（SRP）系统：帧流程与相机处理。
    // 系统拥有整个帧结构（落地注册变更 → FRAME_PRE → 相机矩阵 → 各管线相机循环 →
    // FRAME_POST）；对外接口见 include/jeecs/srp.hpp，内部状态见 jeecs_srp_internal.hpp。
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
