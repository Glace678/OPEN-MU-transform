// 职责：计算 CPU 几何的平面阴影横向投影。
// 入口：ProjectShadowX。
// 上游：旧版动态绘制与 CPU 准备网格。
// 下游：RenderBodyShadow；对应的 GPU 分支使用同一数学约束。
// 不变量：接近奇点或比率越界时保留原横坐标。
#pragma once

#include <cmath>

namespace Render::Skeletal
{
inline float ProjectShadowX(float x, float z, float sx, float sy)
{
    constexpr float minimumDenominator = 0.001f;
    constexpr float maximumProjectionRatio = 8.f;
    const float denom = z - sy;
    const float ratio = std::abs(denom) > minimumDenominator ? z / denom : 0.f;
    return std::abs(ratio) <= maximumProjectionRatio ? x + ratio * (x + sx) : x;
}

} // namespace Render::Skeletal
