// 职责：记录上一模拟步的位姿。
// 入口：Remember 与 Sample。
// 上游：技能及普通特效的固定步更新。
// 下游：只读绘制副本。
// 不变量：转角走最短弧；地图、世代、瞬移不跨界插值。
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Render::Effects
{
struct EffectPresentation
{
    std::array<float, 3> position{}, angle{};
    float                scale{}, alpha{};
    std::uint64_t        generation{}, epoch{};
    double               time{};
    bool                 valid{};

    template <class Slot> void Remember(const Slot& current, std::uint64_t stamp, std::uint64_t map, double tick)
    {
        if (valid && stamp == generation && epoch == map && time == tick)
            return;
        valid      = true;
        time       = tick;
        epoch      = map;
        generation = stamp;
        std::copy_n(current.Position, 3, position.begin());
        std::copy_n(current.Angle, 3, angle.begin());
        scale = current.Scale;
        alpha = current.Alpha;
    }

    template <class Slot> void Sample(Slot& draw, std::uint64_t stamp, std::uint64_t map, float t) const
    {
        if (!valid || generation != stamp || epoch != map)
            return;
        const float     dx       = draw.Position[0] - position[0];
        const float     dy       = draw.Position[1] - position[1];
        const float     dz       = draw.Position[2] - position[2];
        constexpr float teleport = 800.f;
        if (dx * dx + dy * dy + dz * dz >= teleport * teleport)
            return;
        for (int axis = 0; axis < 3; ++axis)
        {
            draw.Position[axis] = std::lerp(position[axis], draw.Position[axis], t);
            const float arc     = std::remainder(draw.Angle[axis] - angle[axis], 360.f);
            draw.Angle[axis]    = angle[axis] + t * arc;
        }
        draw.Scale = std::lerp(scale, draw.Scale, t);
        draw.Alpha = std::lerp(alpha, draw.Alpha, t);
    }
};
}
