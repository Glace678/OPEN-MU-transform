// 职责：区分真实帧概率与固定步概率。
// 入口：VisualChance。
// 上游：产生粒子、飘带和子技能的动作。
// 下游：当前模拟随机流或传统帧率判定。
// 不变量：固定步只消费可播种的模拟随机流，不依赖外层刷新率。
#pragma once
#include "EffectStep.h"
#include "Engine/AI/ZzzAI.h"
#include <cstdlib>
namespace Render::Effects
{
inline bool VisualChance(int frames)
{
    if (!Step::referenceDepth)
        return rand_fps_check(frames);
    if (frames <= 1)
        return frames == 1;
    const auto threshold = (static_cast<double>(RAND_MAX) + 1.) / frames;
    return std::rand() < threshold;
}
}
