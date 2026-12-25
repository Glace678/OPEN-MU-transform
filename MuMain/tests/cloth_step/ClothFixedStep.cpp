// 职责：通过实际 Move2 和阴影绘制取样入口验证锁步、插值、卡顿与跨图。
// 不变量：逐刻逐点比较速度和位置，不以末帧或整体形状代替逐刻验收。
#include "stdafx.h"
#include "Engine/Physics/PhysicsManager.h"
#include "ClothFixture.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>

int RunClothRegression();
int RunClothBenchmark(int rate);
bool CheckMeshInterpolation();
bool CheckFreeMeshLooseFlush();

namespace
{
using namespace ClothFixture;
constexpr int ticks = 250;
using State = std::array<float, 6>;
using Pose = std::array<State, count>;
using Timeline = std::array<Pose, ticks+1>;
constexpr float tolerance = 1.e-5f;

class Probe : public CPhysicsCloth
{
public:
    float MaxStretch()
    {
        float maxRatio = 0.f;
        for (const auto& edge : m_pLink)
        {
            vec3_t delta;
            const float distance = m_pVertices[edge.m_nVertices[0]].GetDistance(&m_pVertices[edge.m_nVertices[1]],
                                                                                &delta);
            maxRatio = (std::max)(maxRatio, distance / edge.m_fDistance[1]);
        }
        return maxRatio;
    }
};

bool Read(Probe& cloth, Pose& pose)
{
    for (int i = 0; i < count; ++i)
    {
        vec3_t pos, vel;
        cloth.GetSimulationState(i, pos, vel);
        pose[i] = {pos[0], pos[1], pos[2], vel[0], vel[1], vel[2]};
        for (float value : pose[i])
            if (!std::isfinite(value)) return false;
    }
    return true;
}

bool Smooth(Probe& cloth, const Pose& previous, const Pose& current, double time, std::uint64_t tick)
{
    const float alpha = static_cast<float>((std::clamp)(time / periodMs - tick, 0., 1.));
    for (int i = 0; i < count; ++i)
    {
        vec3_t out;
        cloth.GetPosition(i, &out);
        for (int axis = 0; axis < 3; ++axis)
        {
            const float start = previous[i][axis];
            const float predicted = start + (current[i][axis] - start) * alpha;
            if (!std::isfinite(out[axis]) || std::abs(out[axis] - predicted) > tolerance) return false;
        }
    }
    return true;
}

bool Trace(Timeline& trace, int rate)
{
    Scene scene;
    Probe cloth;
    CPhysicsManager::s_fWind = 0.45f;
    if (!Attach(cloth, scene.owner, PCT_ELASTIC_HALLOWEEN | PCT_HEAVY)) return false;
    if (!Read(cloth, trace[0])) return false;
    std::uint64_t prior = 0;
    for (int frame = 1; frame <= rate * 10; ++frame)
    {
        WorldTime = 1000. * frame / rate;
        FPS_ANIMATION_FACTOR = 25.f / rate;
        if (!cloth.Move2(timeStep, substeps)) return false;
        const auto tick = cloth.GetSimulationTick();
        if (tick != prior && !Read(cloth, trace[tick])) return false;
        if (rate == 240 && !Smooth(cloth, trace[tick ? tick-1 : 0], trace[tick], WorldTime, tick)) return false;
        prior = tick;
    }
    return prior == ticks;
}

bool Rates()
{
    auto reference = std::make_unique<Timeline>();
    if (!Trace(*reference, 25)) return false;
    for (int rate : {25, 30, 60, 144, 240})
    {
        auto current = std::make_unique<Timeline>();
        if (!Trace(*current, rate)) return false;
        float positionError = 0.f, speedError = 0.f;
        for (int tick = 1; tick <= ticks; ++tick)
        {
            for (int point = 0; point < count; ++point)
            {
                for (int field = 0; field < 6; ++field)
                {
                    auto& error = field < 3 ? positionError : speedError;
                    const float a = (*reference)[tick][point][field];
                    const float b = (*current)[tick][point][field];
                    error = (std::max)(error, std::abs(a - b));
                }
            }
        }
        std::fprintf(stderr, "cloth rate=%d, ticks=%d, max_position=%.9g, max_velocity=%.9g\n",
                    rate, ticks, positionError, speedError);
        if (positionError > tolerance || speedError > tolerance) return false;
    }
    return true;
}

bool MovingPins()
{
    for (int rate : {25, 60, 144, 240})
    {
        Scene scene;
        Probe cloth;
        if (!Attach(cloth, scene.owner, PCT_COTTON)) return false;
        const double origin = -26.;
        for (int frame = 1; frame <= rate * 10; ++frame)
        {
            WorldTime = frame * 1000. / rate;
            scene.bone[0][0][3] = static_cast<float>(WorldTime / 512.);
            scene.owner.Position[0] = scene.bone[0][0][3];
            if (!cloth.Move2(timeStep, substeps)) return false;
            const auto tick = cloth.GetSimulationTick();
            if (!tick) continue;
            vec3_t pos, vel;
            cloth.GetSimulationState(0, pos, vel);
            const double expected = origin + tick * periodMs / 512.;
            if (std::abs(pos[0] - expected) > tolerance) return false;
        }
    }
    return true;
}

bool StallAndWarp()
{
    Scene scene;
    Probe cloth;
    if (!Attach(cloth, scene.owner, PCT_COTTON | PCT_HEAVY)) return false;
    for (int frame = 1; frame <= 30; ++frame)
    {
        WorldTime = periodMs * frame;
        if (!cloth.Move2(timeStep, substeps)) return false;
    }
    WorldTime += 2500.;
    Pose after{};
    if (!cloth.Move2(timeStep, substeps) || !Read(cloth, after)) return false;
    const float stretch = cloth.MaxStretch();
    std::fprintf(stderr, "cloth stall=2500ms max_link_ratio=%.6f envelope=1.50\n", stretch);
    if (stretch > 1.5f) return false;
    scene.owner.Position[0] += 1600.f;
    scene.bone[0][0][3] += 1600.f;
    scene.owner.Teleport = 1;
    ++gMapManager.WorldActive;
    WorldTime += 4.2;
    if (!cloth.Move2(timeStep, substeps)) return false;
    for (int point = 0; point < count; ++point)
    {
        vec3_t pos, vel, draw;
        cloth.GetSimulationState(point, pos, vel);
        cloth.GetPosition(point, &draw);
        if (std::abs(pos[0] - after[point][0] - 1600.f) > 0.001f) return false;
        for (int axis = 0; axis < 3; ++axis)
            if (pos[axis] != draw[axis] || vel[axis] != 0.f) return false;
    }
    return true;
}
}

int main(int argc, char** argv)
{
    if (argc == 3 && std::string_view(argv[1]) == "--benchmark")
        return RunClothBenchmark(std::atoi(argv[2]));
    if (argc == 2 && std::string_view(argv[1]) == "--regress")
        return RunClothRegression();
    return Rates() && MovingPins() && StallAndWarp() && CheckMeshInterpolation()
        && CheckFreeMeshLooseFlush() ? EXIT_SUCCESS : EXIT_FAILURE;
}
